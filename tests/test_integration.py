"""Runs icrcpy.exe against fake iPhones. All cases run at the same time (~10 s)."""
import ctypes
import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import time
import traceback
from concurrent.futures import ThreadPoolExecutor

import av

from fake_phone import CLIP_SET, CLIP_WATCH, KEY_DOWN, KEY_UP, ORIENTATION, TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP, FakePhone, H, W

EXE = pathlib.Path(__file__).parent.parent / "dist" / "icrcpy.exe"
CASES = []


def case(f):
    CASES.append(f)
    return f


def run(phone, *args, seconds=3, port=None):
    command = [EXE, "--mux-port", str(port or phone.port), "--exit-after", str(seconds), *map(str, args)]
    done = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", timeout=seconds + 15)
    assert done.returncode == 0, f"exit code {done.returncode}: {done.stdout[-500:]} {done.stderr[-500:]}"
    return done.stdout


def headless(scenario, **options):
    phone = FakePhone(scenario)
    try:
        lines = [json.loads(line) for line in run(phone, "--headless", **options).splitlines()]
    finally:
        phone.close()
    return phone, [x["status"] for x in lines if "status" in x], lines


@case
def the_program_has_an_icon():
    assert ctypes.windll.shell32.ExtractIconExW(str(EXE), -1, None, None, 0) == 1


@case
def frames_arrive_and_are_acknowledged():
    phone, statuses, lines = headless("normal")
    assert statuses[-1] == "Streaming", statuses
    assert lines[-1]["frames"] >= 60, lines[-1]
    assert lines[-1]["clock_offset_ok"], lines[-1]
    assert set(phone.acks) == {1} and phone.sent - len(phone.acks) <= 3, (phone.sent, len(phone.acks))


def reports(scenario, expected):
    def check():
        _, statuses, lines = headless(scenario, seconds=2)
        assert statuses[-1] == expected, statuses
        assert lines[-1]["frames"] == 0
    check.__name__ = f"{scenario}_is_reported"
    CASES.append(check)


for pair in (("no-device", "NoDevice"), ("port-closed", "PortClosed"), ("bad-version", "BadVersion"), ("busy", "Busy")):
    reports(*pair)


@case
def a_missing_apple_service_is_reported():
    phone = FakePhone()
    phone.close()
    lines = [json.loads(line) for line in run(phone, "--headless", seconds=2, port=1).splitlines()]
    assert [x["status"] for x in lines if "status" in x][-1] == "NoService", lines


@case
def a_dropped_connection_comes_back():
    phone, statuses, lines = headless("drop", seconds=5)
    assert phone.video_connections == 2, phone.video_connections
    assert statuses.count("Streaming") == 2 and statuses[-1] == "Streaming", statuses


@case
def a_broken_frame_asks_for_a_key_frame():
    phone, statuses, lines = headless("corrupt")
    assert phone.acks.count(2) == 1, phone.acks
    assert phone.video_connections == 1 and statuses[-1] == "Streaming"
    assert lines[-1]["frames"] >= 60, lines[-1]


@case
def an_absurd_frame_size_reconnects():
    phone, statuses, lines = headless("oversize", seconds=4)
    assert phone.video_connections == 2, phone.video_connections
    assert statuses[-1] == "Streaming", statuses


@case
def rotation_is_received():
    _, _, lines = headless("rotate", seconds=2)
    assert lines[-1]["rotation"] == 90, lines[-1]


@case
def a_dark_screen_is_reported():
    _, statuses, _ = headless("screen-off", seconds=2)
    assert statuses[-1] == "ScreenOff", statuses


# --- window tests: no visible window, SDL's dummy driver draws in memory ---

BAR = 56  # the test driver has a display scale of 1


def window(phone, *args, script="", seconds=3, during=None, settings=None, clipboard=None):
    """Runs the real window code. script lines: "<ms> <command> [args]"; positions are relative to the
    area left of the button bar. settings: a file to use, otherwise a new one that keeps
    screenshots out of the user's pictures. clipboard: the file that stands in for the PC's clipboard."""
    with tempfile.TemporaryDirectory() as folder:
        path = pathlib.Path(folder)
        (path / "script.txt").write_text(script, "utf-8")
        shot = path / "shot.bmp"
        (path / "settings.ini").write_text(f"screenshot_dir={path / 'shots'}\n", "utf-8")
        command = [EXE, "--mux-port", str(phone.port), "--exit-after", str(seconds), "--script", path / "script.txt",
                   "--settings", settings or path / "settings.ini",
                   "--clipboard-file", clipboard or path / "clipboard.txt",
                   *(shot if a == "SHOT" else a for a in args)]
        env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_RENDER_DRIVER="software")
        process = subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if during:
            during(phone)
        out, err = process.communicate(timeout=seconds + 15)
        phone.close()
        phone.errors = err.decode()
        assert process.returncode == 0, (process.returncode, out[-500:], err[-500:])
        return out.decode(), (Bmp(shot.read_bytes()) if shot.exists() else None)


class Bmp:
    def __init__(self, data):
        self.offset, = struct.unpack_from("<I", data, 10)
        self.width, height = struct.unpack_from("<2i", data, 18)
        bits, = struct.unpack_from("<H", data, 28)
        self.height, self.up, self.step, self.data = abs(height), height > 0, bits // 8, data
        self.row = (self.width * self.step + 3) // 4 * 4

    def color(self, x, y):
        """Name of the colour at a relative position left of the bar."""
        return self.pixel(int(x * (self.width - BAR - 1)), int(y * (self.height - 1)))

    def pixel(self, px, py):
        py = self.height - 1 - py if self.up else py
        b, g, r = self.data[self.offset + py * self.row + px * self.step:][:3]
        return "red" if r > 150 > max(g, b) else "blue" if b > 150 > max(r, g) else "black" if max(r, g, b) < 30 else (r, g, b)


@case
def the_picture_is_shown_upright():
    _, bmp = window(FakePhone(), "--screenshot", "SHOT")
    assert bmp.height > bmp.width - BAR, (bmp.width, bmp.height)
    assert (bmp.color(.5, .2), bmp.color(.5, .8)) == ("red", "blue"), (bmp.color(.5, .2), bmp.color(.5, .8))


@case
def a_rotated_phone_is_shown_turned():
    # turned 90 degrees clockwise, the top (red) half is on the right
    _, bmp = window(FakePhone("rotate"), "--screenshot", "SHOT")
    assert bmp.width - BAR > bmp.height, (bmp.width, bmp.height)
    assert (bmp.color(.2, .5), bmp.color(.8, .5)) == ("blue", "red"), (bmp.color(.2, .5), bmp.color(.8, .5))


def balance(phone):
    kinds = [c[0] for c in phone.controls]
    return kinds.count(TOUCH_DOWN), kinds.count(TOUCH_UP), kinds.count(KEY_DOWN), kinds.count(KEY_UP)


@case
def losing_focus_releases_touch_and_keys():
    phone = FakePhone()
    window(phone, script="1000 down 0.5 0.5\n1050 key 4 1\n1100 focus-lost\n1200 move 0.6 0.6\n1250 up 0.6 0.6\n1300 key 4 0")
    assert balance(phone) == (1, 1, 1, 1), phone.controls
    assert TOUCH_MOVE not in [c[0] for c in phone.controls], phone.controls


@case
def minimizing_and_restoring_survives():
    phone = FakePhone()
    window(phone, script="1000 down 0.5 0.5\n1100 minimize\n1500 restore\n1700 down 0.5 0.5\n1750 up 0.5 0.5")
    assert balance(phone)[:2] == (2, 2), phone.controls
    assert len(phone.acks) > 60


@case
def rotating_during_a_drag_lifts_the_finger():
    phone = FakePhone()

    def turn(p):
        time.sleep(1.7)
        p.event(ORIENTATION, 90)
    window(phone, script="1000 down 0.5 0.25\n1050 move 0.5 0.3\n2600 move 0.9 0.9\n2650 up 0.9 0.9", seconds=4, during=turn)
    assert balance(phone)[:2] == (1, 1), phone.controls
    kind, x, y = phone.controls[-1]
    assert kind == TOUCH_UP and abs(x - .5) < .02 and abs(y - .3) < .02, phone.controls


@case
def unplugging_during_a_drag_leaves_nothing_pressed():
    phone = FakePhone("drop")
    window(phone, script="1000 down 0.5 0.5\n3800 move 0.6 0.6\n4000 down 0.5 0.5\n4050 up 0.5 0.5", seconds=5)
    assert phone.video_connections == 2
    kinds = [c[0] for c in phone.controls]
    assert kinds == [TOUCH_DOWN, TOUCH_DOWN, TOUCH_UP], phone.controls


@case
def closing_the_window_releases_everything():
    phone = FakePhone()
    window(phone, script="1000 down 0.5 0.5\n1100 quit", seconds=10)
    assert balance(phone)[:2] == (1, 1), phone.controls


def click(at, button):
    return f"{at} press {button}\n{at + 50} release {button}\n"


HOME, LOCK = (0x0C, 0x40), (0x0C, 0x30)


@case
def the_bar_is_not_touched_through():
    phone = FakePhone()
    window(phone, script=click(1000, "pin") + click(1200, "camera") + click(1400, "gear") + "1600 down 1.05 0.5\n1650 up 1.05 0.5")
    assert phone.controls == [], phone.controls


@case
def a_drag_may_cross_the_bar():
    phone = FakePhone()
    window(phone, script="1000 down 0.5 0.5\n1050 move 1.05 0.5\n1100 up 1.05 0.5")
    assert balance(phone) == (1, 1, 0, 0), phone.controls
    assert phone.controls[-1][1] > .99, phone.controls


@case
def the_home_button_presses_home():
    phone = FakePhone()
    window(phone, script=click(1000, "home"))
    assert phone.controls == [(KEY_DOWN, *HOME), (KEY_UP, *HOME)], phone.controls


@case
def the_lock_button_locks_and_wakes():
    phone = FakePhone()
    window(phone, script=click(1000, "lock") + click(1800, "lock"), seconds=4)
    assert phone.screen
    assert phone.controls == [(k, *u) for u in (LOCK, LOCK, HOME) for k in (KEY_DOWN, KEY_UP)], phone.controls


@case
def buttons_for_the_phone_rest_without_a_phone():
    phone = FakePhone("drop")  # connected again after about 3 seconds
    window(phone, script=click(1700, "home") + click(1900, "lock"), seconds=5)
    assert phone.video_connections == 2 and phone.controls == [], phone.controls


def read(settings):
    return dict(line.split("=", 1) for line in settings.read_text("utf-8").splitlines())


@case
def the_pin_and_the_place_are_remembered():
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "settings.ini"
        window(FakePhone(), script=click(1000, "pin"), settings=file, seconds=2)
        saved = read(file)
        assert saved["pinned"] == "1" and saved["window"].count(",") == 3, saved
        file.write_text("pinned=1\nwindow=31,42,500,600\n")
        window(FakePhone(), settings=file, seconds=2)
        assert read(file)["window"] == "31,42,500,600", read(file)
        file.write_text("pinned=1\nwindow=-5000,42,500,600\n")  # on a display that is gone
        window(FakePhone(), settings=file, seconds=2)
        assert int(read(file)["window"].split(",")[0]) >= 0, read(file)
        window(FakePhone(), script=click(1000, "pin"), settings=file, seconds=2)
        assert read(file)["pinned"] == "0" and "window" not in read(file), read(file)


@case
def a_phone_held_sideways_does_not_change_a_remembered_window():
    for phone, seconds in ((FakePhone(rotation=90, state_delay=.1), 2), (FakePhone("drop", rotation=90, state_delay=.1), 5)):
        with tempfile.TemporaryDirectory() as folder:
            file = pathlib.Path(folder) / "settings.ini"
            file.write_text("pinned=1\nwindow=31,42,850,440\n")
            window(phone, settings=file, seconds=seconds)
            assert read(file)["window"] == "31,42,850,440", (phone.scenario, read(file))


@case
def a_picture_that_comes_before_the_state_is_shown():
    _, bmp = window(FakePhone(state_delay=.4, still=True), "--screenshot", "SHOT", script="1800 shot")
    assert (bmp.color(.5, .2), bmp.color(.5, .8)) == ("red", "blue"), (bmp.color(.5, .2), bmp.color(.5, .8))


@case
def a_phone_that_never_tells_its_state_is_shown_anyway():
    _, bmp = window(FakePhone(state_delay=9), "--screenshot", "SHOT", script="2200 shot")
    assert bmp.color(.5, .2) == "red", bmp.color(.5, .2)


@case
def messages_and_bar_follow_the_theme():
    for theme, background in (("light", (0xf3, 0xf3, 0xf5)), ("dark", (0x1c, 0x1c, 0x1e))):
        with tempfile.TemporaryDirectory() as folder:
            file = pathlib.Path(folder) / "settings.ini"
            file.write_text(f"theme={theme}\n")
            _, bmp = window(FakePhone("no-device"), "--screenshot", "SHOT", script="1000 shot", settings=file, seconds=2)
            expected = "black" if theme == "dark" and max(background) < 30 else background
            assert bmp.pixel(3, 3) == bmp.pixel(bmp.width - 3, bmp.height // 2) == expected, (theme, bmp.pixel(3, 3))


@case
def fullscreen_hides_the_bar():
    phone = FakePhone()
    _, bmp = window(phone, "--screenshot", "SHOT", script="1000 key 226 1\n1020 key 9 1\n1040 key 9 0\n1060 key 226 0\n2000 shot")
    assert bmp.pixel(bmp.width - 3, 3) == "black", bmp.pixel(bmp.width - 3, 3)


def take(phone, folder, script=click(1200, "camera"), theme="dark", **options):
    """Runs the window with its own screenshot folder; returns that folder's pictures and the window."""
    shots, file = pathlib.Path(folder) / "스크린샷", pathlib.Path(folder) / "settings.ini"
    file.write_text(f"theme={theme}\nscreenshot_dir={shots}\n", "utf-8")
    look = ("--screenshot", "SHOT") if " shot" in script else ()  # without that line it would quit early
    _, bmp = window(phone, *look, script=script, settings=file, **options)
    return sorted(shots.glob("*")) if shots.is_dir() else [], bmp


def png_colors(file, *places):
    with av.open(str(file)) as png:
        frame = next(png.decode(video=0)).reformat(format="rgb24")
    plane, data = frame.planes[0], bytes(frame.planes[0])

    def color(x, y):
        r, g, b = data[int(y * (frame.height - 1)) * plane.line_size + int(x * (frame.width - 1)) * 3:][:3]
        return "red" if r > 150 > max(g, b) else "blue" if b > 150 > max(r, g) else (r, g, b)
    return (frame.width, frame.height), [color(*p) for p in places]


@case
def a_screenshot_has_the_phones_size_and_no_bar():
    with tempfile.TemporaryDirectory() as folder:
        files, _ = take(FakePhone(), folder)
        assert len(files) == 1 and files[0].name.startswith("icrcpy_20") and files[0].suffix == ".png", files
        size, colors = png_colors(files[0], (0, 0), (1, .45), (0, .55), (1, 1))
        assert size == (W, H) and colors == ["red", "red", "blue", "blue"], (size, colors)


@case
def a_screenshot_of_a_turned_phone_stands_upright():
    with tempfile.TemporaryDirectory() as folder:
        files, _ = take(FakePhone("rotate"), folder)
        size, colors = png_colors(files[0], (0, 0), (.45, 1), (.55, 0), (1, 1))
        assert size == (H, W) and colors == ["blue", "blue", "red", "red"], (size, colors)


@case
def saving_does_not_stop_the_picture():
    phone = FakePhone()
    with tempfile.TemporaryDirectory() as folder:
        files, _ = take(phone, folder, script="".join(click(1000 + 300 * n, "camera") for n in range(4)))
        assert len(files) == 4, files
    assert phone.sent - len(phone.acks) <= 3 and len(phone.acks) > 100, (phone.sent, len(phone.acks))


@case
def there_is_no_screenshot_without_a_picture():
    for scenario in ("screen-off", "no-device"):
        with tempfile.TemporaryDirectory() as folder:
            files, bmp = take(FakePhone(scenario), folder, script=click(1000, "camera") + "1300 shot", seconds=2)
            assert files == [], files
            assert notice(bmp), scenario


def notice(bmp):
    """Whether a card of the dark theme is shown near the lower edge."""
    row = bmp.height - 30
    return sum(bmp.pixel(x, row) == (0x2a, 0x2a, 0x2d) for x in range(bmp.width - BAR)) > 50


@case
def a_notice_comes_and_goes():
    for at, expected in ((1700, True), (4300, False)):
        with tempfile.TemporaryDirectory() as folder:
            _, bmp = take(FakePhone(), folder, script=click(1200, "camera") + f"{at} shot", seconds=5)
            assert notice(bmp) == expected, at


@case
def an_unusable_folder_is_survived():
    phone = FakePhone()
    with tempfile.TemporaryDirectory() as folder:
        (pathlib.Path(folder) / "스크린샷").write_text("in the way")
        _, bmp = take(phone, folder, script=click(1200, "camera") + "1700 shot")
        assert notice(bmp)
    assert len(phone.errors.splitlines()) == 1, phone.errors
    assert len(phone.acks) > 100, len(phone.acks)


def key(at, usage):
    return f"{at} key {usage} 1\n{at + 20} key {usage} 0\n"


@case
def settings_keep_input_from_the_phone():
    phone = FakePhone()
    window(phone, script="900 down 0.5 0.5\n" + click(1000, "gear") + key(1200, 4) + "1300 down 0.5 0.9\n1350 move 0.5 0.8\n"
           "1400 up 0.5 0.8\n1450 right-down 0.5 0.9\n1500 right-up 0.5 0.9\n" + click(1600, "home") + click(1700, "lock")
           + click(1900, "gear") + key(2200, 5))
    kinds = [c[0] for c in phone.controls]
    assert kinds == [TOUCH_DOWN, TOUCH_UP, KEY_DOWN, KEY_UP] and phone.controls[-1][2] == 5, phone.controls


@case
def escape_closes_the_menu_then_the_settings():
    phone = FakePhone()
    window(phone, script=click(1000, "gear") + click(1200, "theme") + key(1400, 41) + key(1500, 4) + key(1600, 41) + key(1700, 5))
    assert [c[2] for c in phone.controls] == [5, 5], phone.controls


@case
def choosing_a_theme_repaints_and_is_saved():
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "settings.ini"
        file.write_text("theme=light\n")
        _, bmp = window(FakePhone(), "--screenshot", "SHOT", settings=file,
                        script=click(1000, "gear") + click(1200, "theme") + click(1400, "option2") + "1700 shot")
        assert read(file)["theme"] == "dark", read(file)
        assert bmp.pixel(3, 3) == bmp.pixel(bmp.width - 3, 3) == (0x1c, 0x1c, 0x1e), (bmp.pixel(3, 3), bmp.pixel(bmp.width - 3, 3))


@case
def choosing_language_folder_and_right_button_is_saved():
    phone = FakePhone()
    with tempfile.TemporaryDirectory() as folder:
        file, shots = pathlib.Path(folder) / "settings.ini", pathlib.Path(folder) / "새 폴더"
        file.write_text("language=ko\n")
        window(phone, settings=file, seconds=4, script=click(1000, "gear") + click(1200, "language") + click(1400, "option2")
               + click(1600, "right-button") + click(1800, "option1") + f"2000 folder {shots}\n" + click(2200, "gear")
               + "2500 right-down 0.5 0.5\n2550 right-up 0.5 0.5")
        saved = read(file)
        assert (saved["language"], saved["right_button"], saved["screenshot_dir"]) == ("en", "screenshot", str(shots)), saved
        assert len(list(shots.glob("*.png"))) == 1
    assert phone.controls == [], phone.controls


@case
def settings_survive_a_lost_connection_and_a_rotation():
    phone = FakePhone("drop")

    def turn(p):
        time.sleep(1.4)  # while it is still connected
        p.event(ORIENTATION, 90)
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "settings.ini"
        file.write_text("theme=light\n")
        window(phone, settings=file, seconds=5, during=turn,
               script=click(900, "gear") + click(1100, "theme") + click(2300, "option2") + click(3600, "theme") + click(3800, "option1")
               + click(4000, "right-button") + click(4200, "option1"))
        assert phone.video_connections == 2
        assert (read(file)["theme"], read(file)["right_button"]) == ("light", "screenshot"), read(file)
    assert phone.controls == [], phone.controls


CTRL, CMD, A, C, V = (7, 224), (7, 227), (7, 4), (7, 6), (7, 25)


def shortcut(at, letter):
    return f"{at} key 224 1\n{at + 20} key {letter[1]} 1\n{at + 40} key {letter[1]} 0\n{at + 60} key 224 0\n"


def clipboard_test(phone, script, before=None, **options):
    """Returns what the PC's clipboard holds afterwards, None if nothing was ever put there, and the window."""
    with tempfile.TemporaryDirectory() as folder:
        file, ini = pathlib.Path(folder) / "clipboard.txt", pathlib.Path(folder) / "settings.ini"
        ini.write_text("theme=dark\n")
        if before is not None:
            file.write_bytes(before.encode())
        look = ("--screenshot", "SHOT") if " shot" in script else ()
        _, bmp = window(phone, *look, script=script, clipboard=file, settings=ini, **options)
        assert balance(phone)[2] == balance(phone)[3], phone.controls
        return file.read_bytes().decode() if file.exists() else None, bmp


def order(phone, *wanted):
    places = [phone.controls.index(w) for w in wanted]
    assert places == sorted(places), phone.controls


@case
def copy_brings_korean_text_to_the_pc():
    phone = FakePhone(copies="안녕하세요\nhello 👋")
    text, _ = clipboard_test(phone, shortcut(1000, C), before="old")
    assert text == "안녕하세요\nhello 👋", text
    order(phone, (CLIP_WATCH, 0), (KEY_DOWN, *CMD), (KEY_DOWN, *C), (KEY_UP, *C), (KEY_UP, *CMD))


@case
def copy_without_a_selection_keeps_the_pc_clipboard():
    phone = FakePhone(clipboard="something older")
    text, bmp = clipboard_test(phone, shortcut(1000, C) + "2700 shot", before="keep", seconds=4)
    assert text == "keep" and not notice(bmp), text


@case
def copy_without_an_answer_is_reported():
    text, bmp = clipboard_test(FakePhone(clip_answers=False), shortcut(1000, C) + "3500 shot", before="keep", seconds=4)
    assert text == "keep" and notice(bmp), text


@case
def paste_sets_the_phone_first_then_presses_cmd_v():
    phone = FakePhone()
    text = "붙여\n넣기 👍"
    clipboard_test(phone, shortcut(1000, V) + key(1065, 4), before="붙여\r\n넣기 👍")
    assert phone.clipboard == text, phone.clipboard
    order(phone, (CLIP_SET, len(text.encode())), (KEY_DOWN, *CMD), (KEY_DOWN, *V), (KEY_UP, *CMD), (KEY_DOWN, *A))


@case
def an_empty_pc_clipboard_pastes_what_the_phone_has():
    phone = FakePhone(clipboard="on the phone")
    clipboard_test(phone, shortcut(1000, V))
    assert phone.clipboard == "on the phone"
    order(phone, (KEY_DOWN, *CMD), (KEY_DOWN, *V))


@case
def a_text_of_1_mb_is_sent_but_not_more():
    phone = FakePhone()
    clipboard_test(phone, shortcut(1000, V), before="x" * (1 << 20))
    assert len(phone.clipboard) == 1 << 20 and (KEY_DOWN, *V) in phone.controls
    phone = FakePhone()
    _, bmp = clipboard_test(phone, shortcut(1000, V) + key(1200, 4) + "1500 shot", before="x" * ((1 << 20) + 1))
    assert notice(bmp) and phone.clipboard == ""
    assert (KEY_DOWN, *V) not in phone.controls and (KEY_DOWN, *A) in phone.controls, phone.controls


@case
def a_paste_without_an_answer_frees_the_keyboard():
    phone = FakePhone(clip_answers=False)
    _, bmp = clipboard_test(phone, shortcut(1000, V) + key(1200, 4) + "2500 shot", before="text", seconds=4)
    assert (KEY_DOWN, *V) not in phone.controls and (KEY_DOWN, *A) in phone.controls, phone.controls
    assert notice(bmp)


@case
def losing_the_connection_during_a_paste_frees_the_keyboard():
    phone = FakePhone("drop", clip_answers=False)
    clipboard_test(phone, shortcut(1350, V) + key(3800, 4), before="text", seconds=5)
    assert phone.video_connections == 2 and phone.controls[-2:] == [(KEY_DOWN, *A), (KEY_UP, *A)], phone.controls


@case
def the_benchmark_reports():
    out, _ = window(FakePhone(), "--bench", "1", seconds=10)
    assert "capture" in out and "touch>picture" in out and "fps while moving" in out, out


def attempt(f):
    try:
        f()
        return f.__name__, None
    except Exception:
        return f.__name__, traceback.format_exc()


if __name__ == "__main__":
    chosen = [c for c in CASES if len(sys.argv) < 2 or sys.argv[1] in c.__name__]
    with ThreadPoolExecutor(8) as pool:
        results = list(pool.map(attempt, chosen))
    for name, error in results:
        print("FAIL" if error else "ok  ", name)
        if error:
            print(error)
    failed = sum(error is not None for _, error in results)
    print(f"{len(results) - failed} passed, {failed} failed")
    sys.exit(failed > 0)
