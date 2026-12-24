"""Device check A helper: python check_a.py OUT.png [key names...]; saves the screen after pressing keys."""
import sys
import time
from fractions import Fraction

import av

import viewer

KEYS = {"a": [0x04], "r": [0x15], "k": [0x0E], "enter": [0x28], "space": [0x2C], "lang": [0xE0, 0x2C], "back": [0x2A]}

control = viewer.Control()
time.sleep(0.3)
for name in sys.argv[2:]:
    if name.startswith("tap:"):
        x, y = map(float, name[4:].split(","))
        control.send(viewer.DOWN, x, y)
        time.sleep(0.08)
        control.send(viewer.UP, x, y)
        time.sleep(1.5)
        continue
    keys = KEYS[name]
    for k in keys:
        control.send(viewer.KEY_DOWN, 0x07, k, "2I")
        time.sleep(0.04)
    for k in reversed(keys):
        control.send(viewer.KEY_UP, 0x07, k, "2I")
        time.sleep(0.04)
    time.sleep(0.5)
video = viewer.Video()
time.sleep(1)
item = video.take()
if not item:
    sys.exit(f"no picture: {video.error}")
picture = item[0].reformat(375, 667, "rgb24")
png = av.CodecContext.create("png", "w")
png.width, png.height, png.pix_fmt, png.time_base = 375, 667, "rgb24", Fraction(1, 1)
picture.pts = 0
with open(sys.argv[1], "wb") as f:
    f.write(b"".join(bytes(p) for p in [*png.encode(picture), *png.encode(None)]))
print("saved", item[0].width, item[0].height)
