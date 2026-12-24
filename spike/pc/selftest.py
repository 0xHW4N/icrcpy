"""Checks viewer.py without an iPhone: a fake phone streams H.264 and records input (~8 s)."""
import ctypes
import socket
import struct
import threading
import time
from fractions import Fraction

import av
import sdl2

import viewer
from usbmux import recv_exact

W, H, SKEW = 750, 1334, 5_000_000_000  # SKEW: the phone's clock differs from the PC's
got, acks, pings = [], [0], [0]


def video(s):
    s.sendall(struct.pack("<2I", W, H))
    enc = av.CodecContext.create("libx264", "w")
    enc.width, enc.height, enc.pix_fmt, enc.time_base = W, H, "yuv420p", Fraction(1, 60)
    enc.options = {"preset": "ultrafast", "tune": "zerolatency"}
    threading.Thread(target=count_acks, args=(s,), daemon=True).start()
    try:
        for i in range(100000):
            f = av.VideoFrame(W, H, "yuv420p")
            for p, val in zip(f.planes, (i % 200 + 20, 90, 200)):
                p.update(bytes([val]) * p.buffer_size)
            f.pts = i
            t0 = viewer.now()
            for pkt in enc.encode(f):
                data = bytes(pkt)
                s.sendall(viewer.FRAME.pack(len(data), 0, viewer.now() - t0, 0, t0 + SKEW) + data)
            time.sleep(1 / 60)
    except OSError:
        pass


def count_acks(s):
    try:
        while recv_exact(s, 1):
            acks[0] += 1
    except OSError:
        pass


def control(s):
    try:
        while True:
            raw = recv_exact(s, 16)
            action, seq = struct.unpack("<2I", raw[:8])
            if action == viewer.PING:
                pings[0] += 1
            else:
                fmt = "<2I" if action in (viewer.KEY_DOWN, viewer.KEY_UP) else "<2f"
                got.append((action, *(round(v, 2) for v in struct.unpack(fmt, raw[8:]))))
            if action in (viewer.PING, viewer.DOWN):
                s.sendall(viewer.REPLY.pack(seq, action, viewer.now() + SKEW))
    except OSError:
        pass


def phone(server):
    while True:
        s, _ = server.accept()
        kind = recv_exact(s, 1)
        threading.Thread(target=video if kind == b"V" else control, args=(s,), daemon=True).start()


def user():
    time.sleep(3)

    def push(kind, **fields):
        e = sdl2.SDL_Event()
        e.type = kind
        for path, v in fields.items():
            obj = e
            *parents, last = path.split("__")
            for name in parents:
                obj = getattr(obj, name)
            setattr(obj, last, v)
        sdl2.SDL_PushEvent(ctypes.byref(e))
        time.sleep(0.05)

    push(sdl2.SDL_MOUSEBUTTONDOWN, button__button=1, button__x=0, button__y=0)
    push(sdl2.SDL_MOUSEMOTION, motion__x=253, motion__y=450)
    push(sdl2.SDL_MOUSEBUTTONUP, button__button=1, button__x=253, button__y=450)
    push(sdl2.SDL_KEYDOWN, key__keysym__scancode=sdl2.SDL_SCANCODE_A)
    push(sdl2.SDL_KEYUP, key__keysym__scancode=sdl2.SDL_SCANCODE_A)
    push(sdl2.SDL_MOUSEBUTTONDOWN, button__button=3)
    push(sdl2.SDL_MOUSEBUTTONUP, button__button=3)
    time.sleep(2)
    push(sdl2.SDL_QUIT)


server = socket.create_server(("127.0.0.1", 0))
threading.Thread(target=phone, args=(server,), daemon=True).start()


def fake_connect(_port):
    s = socket.create_connection(server.getsockname())
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    return s


viewer.connect = fake_connect
threading.Thread(target=user, daemon=True).start()
viewer.main()

expected = [(0, 0, 0), (1, .5, .5), (2, .5, .5), (3, 7, 4), (4, 7, 4), (3, 12, 64), (4, 12, 64)]
print("input received:", got)
print("acks", acks[0], "pings", pings[0])
# a real mouse over the window may add moves, so compare without them
clean = [g for g in got if g[0] != 1]
assert clean == [e for e in expected if e[0] != 1], "input mismatch"
assert (1, .5, .5) in got, "move missing"
assert acks[0] > 100 and pings[0] > 5, "stream or ping missing"
print("SELFTEST OK")
