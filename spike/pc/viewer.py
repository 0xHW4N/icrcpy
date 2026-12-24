"""THROWAWAY latency spike, PC side: shows the iPhone and sends mouse/keyboard.

Left mouse = touch, right click = Home, keyboard = keyboard.
Stage timings appear in the window title; a summary is printed on exit.
"""
import ctypes
import statistics
import struct
import threading
import time

import av
import sdl2

from usbmux import connect, recv_exact

PORT = 27183
FRAME = struct.Struct("<4IQ")   # size, capture us, encode us, key, capture start (phone clock)
REPLY = struct.Struct("<2IQ")   # seq, action, phone clock
DOWN, MOVE, UP, KEY_DOWN, KEY_UP, PING = range(6)


def now():
    return time.perf_counter_ns() // 1000


class Control:
    def __init__(self):
        self.sock = connect(PORT)
        self.sock.sendall(b"C")
        self.seq = 0
        self.sent = {}
        self.best_rtt = 1 << 60
        self.offset = None       # phone clock - PC clock
        self.touch = None        # (PC send time, phone inject time) awaiting its first frame
        threading.Thread(target=self._replies, daemon=True).start()

    def send(self, action, a=0, b=0, fmt="2f"):
        self.seq += 1
        if action in (DOWN, PING):
            self.sent[self.seq] = now()
        self.sock.sendall(struct.pack("<2I" + fmt, action, self.seq, a, b))

    def _replies(self):
        try:
            while True:
                seq, action, phone = REPLY.unpack(recv_exact(self.sock, REPLY.size))
                t0, t1 = self.sent.pop(seq), now()
                if action == DOWN:
                    self.touch = (t0, phone)
                elif t1 - t0 < self.best_rtt:
                    self.best_rtt = t1 - t0
                    self.offset = phone - (t0 + t1) // 2
        except OSError:
            pass


class Video:
    def __init__(self):
        self.sock = connect(PORT)
        self.sock.sendall(b"V")
        self.size = struct.unpack("<2I", recv_exact(self.sock, 8))
        self.latest = None
        self.replaced = 0
        self.error = None
        self.lock = threading.Lock()
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        try:
            codec = av.CodecContext.create("h264", "r")
            codec.thread_count = 1
            codec.options = {"flags": "low_delay"}
            while True:
                size, cap, enc, _key, start = FRAME.unpack(recv_exact(self.sock, FRAME.size))
                data = recv_exact(self.sock, size)
                arrived = now()
                frames = codec.decode(av.Packet(data))
                self.sock.sendall(b"\1")   # ack after decoding: bounds the whole pipeline
                decoded = now()
                for frame in frames:
                    with self.lock:
                        self.replaced += self.latest is not None
                        self.latest = (frame, start, cap, enc, arrived, decoded)
        except Exception as e:
            self.error = e

    def take(self):
        with self.lock:
            item, self.latest = self.latest, None
        return item


class Stats:
    NAMES = ("capture", "encode", "usb", "decode", "show", "total")

    def __init__(self):
        self.all = {n: [] for n in self.NAMES}
        self.touch = []
        self.shown = 0

    def add(self, *us):
        self.shown += 1
        for name, v in zip(self.NAMES, us):
            self.all[name].append(v / 1000)

    def summary(self):
        if not self.all["total"]:
            return "no frames shown"
        rows = [f"{'stage':<9}{'median':>9}{'p95':>9}  (ms, {self.shown} frames)"]
        for n, v in [*self.all.items(), ("touch>pic", self.touch)]:
            if v:
                rows.append(f"{n:<9}{statistics.median(v):>9.1f}{sorted(v)[int(len(v) * .95)]:>9.1f}")
        return "\n".join(rows)


def u8(plane):
    return ctypes.cast(plane.buffer_ptr, ctypes.POINTER(ctypes.c_uint8))


def main():
    ctypes.windll.winmm.timeBeginPeriod(1)
    video, control, stats = Video(), Control(), Stats()
    w, h = video.size
    if sdl2.SDL_Init(sdl2.SDL_INIT_VIDEO):
        raise SystemExit(sdl2.SDL_GetError().decode())
    sdl2.SDL_SetHint(sdl2.SDL_HINT_RENDER_SCALE_QUALITY, b"1")
    height = min(h, 900)
    window = sdl2.SDL_CreateWindow(b"iPhone", sdl2.SDL_WINDOWPOS_CENTERED, sdl2.SDL_WINDOWPOS_CENTERED,
                                   w * height // h, height, sdl2.SDL_WINDOW_RESIZABLE)
    renderer = sdl2.SDL_CreateRenderer(window, -1, sdl2.SDL_RENDERER_ACCELERATED)
    sdl2.SDL_SetYUVConversionMode(2)  # BT.709; PySDL2 does not export the name
    texture = sdl2.SDL_CreateTexture(renderer, sdl2.SDL_PIXELFORMAT_IYUV, sdl2.SDL_TEXTUREACCESS_STREAMING, w, h)
    event = sdl2.SDL_Event()
    pressed, last_ping, last_title, title_shown = False, 0, now(), 0
    last_frame_start = 0

    def point(x, y):
        ww, wh = ctypes.c_int(), ctypes.c_int()
        sdl2.SDL_GetWindowSize(window, ww, wh)
        return x / max(ww.value, 1), y / max(wh.value, 1)

    try:
        while not video.error:
            has = sdl2.SDL_WaitEventTimeout(event, 1)
            while has:
                t = event.type
                if t == sdl2.SDL_QUIT:
                    return
                if t in (sdl2.SDL_MOUSEBUTTONDOWN, sdl2.SDL_MOUSEBUTTONUP):
                    down = t == sdl2.SDL_MOUSEBUTTONDOWN
                    if event.button.button == sdl2.SDL_BUTTON_LEFT and down != pressed:
                        pressed = down
                        sdl2.SDL_CaptureMouse(sdl2.SDL_TRUE if down else sdl2.SDL_FALSE)
                        control.send(DOWN if down else UP, *point(event.button.x, event.button.y))
                    elif event.button.button == sdl2.SDL_BUTTON_RIGHT:
                        control.send(KEY_DOWN if down else KEY_UP, 0x0C, 0x40, "2I")  # Home
                elif t == sdl2.SDL_MOUSEMOTION and pressed:
                    control.send(MOVE, *point(event.motion.x, event.motion.y))
                elif t in (sdl2.SDL_KEYDOWN, sdl2.SDL_KEYUP) and not event.key.repeat:
                    # SDL scancodes are USB HID keyboard usages (below 232)
                    if event.key.keysym.scancode < 232:
                        control.send(KEY_DOWN if t == sdl2.SDL_KEYDOWN else KEY_UP,
                                     0x07, event.key.keysym.scancode, "2I")
                has = sdl2.SDL_PollEvent(event)

            if now() - last_ping > 200_000:
                last_ping = now()
                control.send(PING)

            item = video.take()
            if item:
                frame, start, cap, enc, arrived, decoded = item
                y, u, v = frame.planes[:3]
                sdl2.SDL_UpdateYUVTexture(texture, None, u8(y), y.line_size, u8(u), u.line_size, u8(v), v.line_size)
                sdl2.SDL_RenderCopy(renderer, texture, None, None)
                sdl2.SDL_RenderPresent(renderer)
                shown = now()
                if control.offset is not None:
                    pc_start = start - control.offset
                    stats.add(cap, enc, arrived - pc_start - cap - enc, decoded - arrived, shown - decoded,
                              shown - pc_start)
                    touch = control.touch
                    if touch and start >= touch[1]:
                        control.touch = None
                        # only meaningful when the screen was still before the touch
                        if touch[1] - last_frame_start > 300_000 and start - touch[1] < 500_000:
                            stats.touch.append((shown - touch[0]) / 1000)
                last_frame_start = start

            if now() - last_title > 1_000_000 and stats.shown > title_shown:
                fps = (stats.shown - title_shown) * 1e6 / (now() - last_title)
                recent = {n: statistics.median(v[title_shown:]) for n, v in stats.all.items()}
                text = f"{fps:.0f} fps | " + " ".join(f"{n} {ms:.0f}" for n, ms in recent.items()) + " ms"
                if stats.touch:
                    text += f" | touch {statistics.median(stats.touch):.0f} ms"
                sdl2.SDL_SetWindowTitle(window, text.encode())
                last_title, title_shown = now(), stats.shown
        print("video stopped:", video.error)
    finally:
        if pressed:
            try:
                control.send(UP, 0.5, 0.5)
            except OSError:
                pass
        print(stats.summary())
        print(f"frames skipped in favour of a newer one: {video.replaced}")
        sdl2.SDL_Quit()


if __name__ == "__main__":
    main()
