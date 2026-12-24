"""Device check A: python probe_cmd.py [create] [remove] [sockets] [a r k space lang back ...]"""
import sys
import time

import usbmux

COMMANDS = {"create": (0xFF, 1), "remove": (0xFF, 2), "sockets": (0xFF, 3), "a": (0, 0x04), "r": (0, 0x15),
            "k": (0, 0x0E), "space": (0, 0x2C), "back": (0, 0x2A), "lang": (1, 0x2C), "hangul": (0, 0x90)}

with usbmux.connect(27185) as s:
    for name in sys.argv[1:]:
        s.sendall(bytes(COMMANDS[name]))
        time.sleep(2 if name in ("create", "sockets") else 0.4)
