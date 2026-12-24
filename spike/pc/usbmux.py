"""Reach a TCP port on the iPhone over USB, through Apple's Windows service.

Run directly to forward 127.0.0.1:2222 on the PC to SSH (22) on the iPhone.
"""
import plistlib
import socket
import struct
import sys
import threading


def recv_exact(s, n):
    buf = bytearray(n)
    view = memoryview(buf)
    while n:
        got = s.recv_into(view, n)
        if not got:
            raise ConnectionError("connection closed")
        view, n = view[got:], n - got
    return bytes(buf)


def _request(s, **msg):
    body = plistlib.dumps(dict(msg, ClientVersionString="spike", ProgName="spike", kLibUSBMuxVersion=3))
    s.sendall(struct.pack("<4I", len(body) + 16, 1, 8, 1) + body)
    size = struct.unpack("<4I", recv_exact(s, 16))[0]
    return plistlib.loads(recv_exact(s, size - 16))


def _open():
    return socket.create_connection(("127.0.0.1", 27015), 3)


def connect(port):
    with _open() as s:
        devices = _request(s, MessageType="ListDevices")["DeviceList"]
    usb = [d["DeviceID"] for d in devices if d["Properties"].get("ConnectionType") == "USB"]
    if not usb:
        raise ConnectionError("no iPhone connected over USB")
    s = _open()
    code = _request(s, MessageType="Connect", DeviceID=usb[0], PortNumber=socket.htons(port))["Number"]
    if code:
        s.close()
        raise ConnectionError(f"iPhone port {port} is not open (code {code})")
    s.settimeout(None)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    return s


def _pump(a, b):
    try:
        while data := a.recv(65536):
            b.sendall(data)
    except OSError:
        pass
    for s in (a, b):
        try:
            s.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass


def forward(local, remote):
    with socket.create_server(("127.0.0.1", local)) as server:
        print(f"127.0.0.1:{local} -> iPhone:{remote}  (Ctrl+C to stop)", flush=True)
        while True:
            client, _ = server.accept()
            try:
                phone = connect(remote)
            except OSError as e:
                print(e, flush=True)
                client.close()
                continue
            for pair in ((client, phone), (phone, client)):
                threading.Thread(target=_pump, args=pair, daemon=True).start()


if __name__ == "__main__":
    args = [int(a) for a in sys.argv[1:]] or [2222, 22]
    forward(*args)
