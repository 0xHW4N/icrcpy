"""Measures the real iPhone (~20 s): goes Home, then swipes the home screen left and right."""
import ctypes
import threading
import time

import sdl2

import viewer

W, H = 506, 900  # window size used by viewer.py for a 750x1334 phone


def push(kind, **fields):
    e = sdl2.SDL_Event()
    e.type = kind
    for name, v in fields.items():
        part, field = name.split("__")
        setattr(getattr(e, part), field, v)
    sdl2.SDL_PushEvent(ctypes.byref(e))


def swipe(x0, x1, y):
    push(sdl2.SDL_MOUSEBUTTONDOWN, button__button=1, button__x=x0, button__y=y)
    for i in range(1, 16):
        time.sleep(0.012)
        push(sdl2.SDL_MOUSEMOTION, motion__x=x0 + (x1 - x0) * i // 15, motion__y=y)
    push(sdl2.SDL_MOUSEBUTTONUP, button__button=1, button__x=x1, button__y=y)


def script():
    time.sleep(2.5)
    for kind in (sdl2.SDL_MOUSEBUTTONDOWN, sdl2.SDL_MOUSEBUTTONUP):
        push(kind, button__button=3)
        time.sleep(0.08)
    time.sleep(1.5)
    for i in range(10):
        a, b = (int(W * .85), int(W * .15))
        swipe(*((a, b) if i % 2 == 0 else (b, a)), int(H * .45))
        time.sleep(1.3)
    push(sdl2.SDL_QUIT)


class CheckedVideo(viewer.Video):
    """Also reports what arrived, so a black screen is not mistaken for success."""
    seen = 0
    previous = b""

    def take(self):
        item = super().take()
        if item:
            CheckedVideo.seen += 1
            starts.append(item[1])
            luma = bytes(item[0].planes[0])[::997]
            changes.append(sum(abs(a - b) for a, b in zip(luma, self.previous)) / len(luma))
            self.previous = luma
            if CheckedVideo.seen in (1, 60, 200):
                luma = bytes(item[0].planes[0])[::97]
                print(f"frame {CheckedVideo.seen}: {item[0].width}x{item[0].height} brightness "
                      f"min {min(luma)} max {max(luma)} distinct {len(set(luma))}", flush=True)
        return item


class CountedStats(viewer.Stats):
    def summary(self):
        moving = sorted(b - a for a, b in zip(starts, starts[1:]) if b - a < 100_000)
        big = sum(c > 5 for c in changes[1:])
        return (f"{super().summary()}\ntouch samples (ms): {[round(t) for t in self.touch]}\n"
                f"while moving: {1e6 * len(moving) / sum(moving):.0f} fps, frame gap median "
                f"{moving[len(moving) // 2] / 1000:.1f} p95 {moving[int(len(moving) * .95)] / 1000:.1f} ms\n"
                f"frames with a large picture change: {big}")


starts, changes = [], []
viewer.Video, viewer.Stats = CheckedVideo, CountedStats
threading.Thread(target=script, daemon=True).start()
viewer.main()
