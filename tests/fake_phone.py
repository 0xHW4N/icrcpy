"""Stands in for Apple's USB service and the iPhone daemon, so the PC program can be tested alone."""
import plistlib
import random
import socket
import struct
import threading
import time
from fractions import Fraction

import av

W, H = 376, 668
SKEW_US = 5_000_000_000  # the phone's clock differs from the PC's
VIDEO, CONTROL = 1, 2
OK, BAD_VERSION, BUSY = 0, 1, 2
TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP, KEY_DOWN, KEY_UP, PING, CLIP_SET, CLIP_WATCH = range(1, 9)
TOUCH_ACK, PONG, ORIENTATION, SCREEN, CLIP_SET_DONE, CLIP_TEXT, CLIP_NONE = range(1, 8)
VERSION = 2
HELLO, WELCOME = struct.Struct("<4s2I"), struct.Struct("<4s4I")
FRAME, EVENT = struct.Struct("<4IQ"), struct.Struct("<2IQ")


def phone_us():
    return time.perf_counter_ns() // 1000 + SKEW_US


def recv_exact(s, n):
    data = b""
    while len(data) < n:
        chunk = s.recv(n - len(data))
        if not chunk:
            raise ConnectionError
        data += chunk
    return data


class FakePhone:
    """scenario: normal, no-device, port-closed, bad-version, busy, drop, corrupt, oversize, rotate, screen-off
    clipboard: the text on the phone; copies: what Cmd+C puts there; clip_answers=False: no reply to clipboard messages
    rotation: how it is held; state_delay: seconds until it tells its rotation and screen; still: only one picture"""

    def __init__(self, scenario="normal", clipboard="", copies=None, clip_answers=True, rotation=None,
                 state_delay=0, still=False):
        self.scenario = scenario
        self.clipboard, self.copies, self.clip_answers = clipboard, copies, clip_answers
        self.rotation = (90 if scenario == "rotate" else 0) if rotation is None else rotation
        self.state_delay, self.still = state_delay, still
        self.watch = None  # sends "nothing changed" when it runs out
        self.server = socket.create_server(("127.0.0.1", 0))
        self.port = self.server.getsockname()[1]
        self.acks, self.controls, self.sent = [], [], 0
        self.video_connections = 0
        self.want_key = True
        self.control_socket = None
        self.spoiled = False
        self.screen = scenario != "screen-off"
        threading.Thread(target=self._accept, daemon=True).start()

    def close(self):
        self.server.close()

    def event(self, kind, value):
        self.control_socket.sendall(EVENT.pack(kind, value, phone_us()))

    def _accept(self):
        while True:
            try:
                s, _ = self.server.accept()
            except OSError:
                return
            s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            threading.Thread(target=self._serve, args=(s,), daemon=True).start()

    def _serve(self, s):
        try:
            while True:
                size, _, _, tag = struct.unpack("<4I", recv_exact(s, 16))
                request = plistlib.loads(recv_exact(s, size - 16))
                if request["MessageType"] == "ListDevices":
                    devices = [] if self.scenario == "no-device" else [
                        {"DeviceID": n, "MessageType": "Attached", "Properties": {
                            "ConnectionType": kind, "DeviceID": n, "SerialNumber": f"udid{n}"}}
                        for n, kind in ((7, "Network"), (2, "USB"))]
                    self._reply(s, tag, {"DeviceList": devices})
                    continue
                assert request["DeviceID"] == 2 and socket.ntohs(request["PortNumber"]) == 27183, request
                refused = self.scenario == "port-closed"
                self._reply(s, tag, {"MessageType": "Result", "Number": 3 if refused else 0})
                if refused:
                    return
                break
            magic, version, kind = HELLO.unpack(recv_exact(s, HELLO.size))
            assert (magic, version) == (b"IOSM", VERSION)
            result = {"bad-version": BAD_VERSION, "busy": BUSY}.get(self.scenario, OK)
            s.sendall(WELCOME.pack(b"IOSM", VERSION, result, W, H))
            if result == OK:
                (self._video if kind == VIDEO else self._control)(s)
        except (OSError, ConnectionError):
            pass
        finally:
            s.close()

    @staticmethod
    def _reply(s, tag, message):
        body = plistlib.dumps(message)
        s.sendall(struct.pack("<4I", len(body) + 16, 1, 8, tag) + body)

    def _control(self, s):
        self.control_socket = s
        time.sleep(self.state_delay)
        self.event(ORIENTATION, self.rotation)
        self.event(SCREEN, int(self.screen))
        while True:
            raw = recv_exact(s, 16)
            kind, seq = struct.unpack("<2I", raw[:8])
            if kind in (CLIP_SET, CLIP_WATCH):
                self._clipboard(kind, struct.unpack("<I", raw[8:12])[0], s)
                continue
            if kind != PING:
                self.controls.append((kind, *struct.unpack("<2I" if kind in (KEY_DOWN, KEY_UP) else "<2f", raw[8:])))
            if self.controls[-1:] == [(KEY_DOWN, 0x0C, 0x30)] and kind == KEY_DOWN:  # the lock button
                self.screen = not self.screen
                self.event(SCREEN, int(self.screen))
            if self.copies is not None and kind == KEY_DOWN and self.controls[-1] == (KEY_DOWN, 7, 6):
                self._copied()
            if kind in (PING, TOUCH_DOWN):
                self.event(PONG if kind == PING else TOUCH_ACK, seq)

    def _clipboard(self, kind, size, s):
        self.controls.append((kind, size))
        if kind == CLIP_SET:
            self.clipboard = recv_exact(s, size).decode()
            if self.clip_answers:
                self.event(CLIP_SET_DONE, 1)
        elif self.clip_answers:
            self.watch = threading.Timer(1, self.event, (CLIP_NONE, 0))
            self.watch.daemon = True
            self.watch.start()

    def _copied(self):
        self.clipboard = self.copies
        if self.watch:
            self.watch.cancel()
            text = self.clipboard.encode()
            self.control_socket.sendall(EVENT.pack(CLIP_TEXT, len(text), phone_us()) + text)

    def _read_acks(self, s):
        try:
            while True:
                ack = recv_exact(s, 1)[0]
                self.acks.append(ack)
                self.want_key |= ack == 2
        except (OSError, ConnectionError):
            pass

    def _video(self, s):
        self.video_connections += 1
        threading.Thread(target=self._read_acks, args=(s,), daemon=True).start()
        encoder = av.CodecContext.create("libx264", "w")
        encoder.width, encoder.height, encoder.pix_fmt = W, H, "yuv420p"
        encoder.time_base = Fraction(1, 60)
        encoder.thread_count = 1
        encoder.options = {"preset": "ultrafast", "tune": "zerolatency", "forced-idr": "1"}
        self.want_key, began = True, time.monotonic()
        for i in range(1_000_000):
            if self.scenario == "drop" and self.video_connections == 1 and time.monotonic() - began > 1.5:
                self.control_socket.close()
                return
            if self.scenario == "oversize" and not self.spoiled and i == 20:
                self.spoiled = True
                s.sendall(FRAME.pack(0xFFFFFFFF, 0, 0, 0, phone_us()) + b"x" * 1000)
            t0 = phone_us()
            packets = encoder.encode(self._picture(i))
            data, key = b"".join(bytes(p) for p in packets), any(p.is_keyframe for p in packets)
            if self.scenario == "corrupt" and i == 30:
                data = b"\0\0\0\1\x41" + random.Random(1).randbytes(3000)
                key = False
            t1 = phone_us()
            s.sendall(FRAME.pack(len(data), 0, t1 - t0, key, t0) + data)
            self.sent += 1
            if self.still:
                return threading.Event().wait(20)
            time.sleep(1 / 60)

    def _picture(self, i):
        """Top half red, bottom half blue (portrait), with slightly changing brightness."""
        f = av.VideoFrame(W, H, "yuv420p")
        for plane, (top, bottom) in zip(f.planes, ((63 + i % 8, 32 + i % 8), (102, 240), (240, 118))):
            rows = plane.height // 2
            plane.update(bytes([top]) * (plane.line_size * rows) +
                         bytes([bottom]) * (plane.buffer_size - plane.line_size * rows))
        f.pts = i
        if self.want_key:
            self.want_key = False
            f.pict_type = av.video.frame.PictureType.I
        return f
