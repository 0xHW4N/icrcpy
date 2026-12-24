"""Prints the probe's log from the iPhone. With --lock, first presses the lock button twice."""
import sys
import time

import usbmux
import viewer


def read_log():
    with usbmux.connect(27184) as s:
        data = b""
        while chunk := s.recv(65536):
            data += chunk
    return data.decode(errors="replace")


if "--lock" in sys.argv:
    control = viewer.Control()
    for pause in (3, 2):
        control.send(viewer.KEY_DOWN, 0x0C, 0x30, "2I")
        time.sleep(0.1)
        control.send(viewer.KEY_UP, 0x0C, 0x30, "2I")
        time.sleep(pause)
print(read_log())
