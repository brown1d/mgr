"""Compile trusted MGR bitmaps to fixed terminal cells. Never open PTY-supplied paths."""
import json
from pathlib import Path
import sys

root, output = map(Path, sys.argv[1:])
with output.open("w") as out:
    print("static const Face catalog[] = {", file=out)
    for path in sorted(root.iterdir()):
        if not path.is_file():
            continue
        raw = path.read_bytes()
        if raw[:1] != b"\x18":
            continue
        _, width, height, _, count, start = raw[:6]
        stride = ((width * count + 31) // 32) * 4
        if not stride or not height or len(raw) < 6 + stride * height:
            raise ValueError(path)
        print("{" + json.dumps(path.name) + ", {", file=out)
        for y in range(16):
            base = 6 + ((2*y+1)*height//32)*stride
            row = bytearray(96)
            for char in range(max(start, 32), min(start+count, 128)):
                for x in range(8):
                    bit = (char-start)*width + (2*x+1)*width//16
                    if raw[base+bit//8] & (128 >> (bit%8)):
                        row[char-32] |= 128 >> x
            print(",".join(map(str, row)) + ",", file=out)
        print("}},", file=out)
    print("};", file=out)

with output.with_name("icons.inc").open("w") as out:
    icons = root.parent / "icon"
    print("static const struct { const char *name; int w, h; const uint8_t *data; } icons[] = {", file=out)
    for path in sorted(icons.rglob("*")):
        if not path.is_file():
            continue
        raw = path.read_bytes()
        if raw[:2] != b"yz" or raw[6] != 33:
            continue
        w, h = [(raw[i]-32)*64 + raw[i+1]-32 for i in (2, 4)]
        size = ((w+7)//8)*h
        if not (0 < w <= 2048 and 0 < h <= 2048 and size <= len(raw)-8):
            continue
        print("{" + json.dumps(path.relative_to(icons).as_posix()) +
              f", {w}, {h}, (const uint8_t[]){{" + ",".join(map(str, raw[8:8+size])) + "}},", file=out)
    print("};", file=out)
