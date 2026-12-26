"""Compare SDL readback with the original packed MGR bitmaps."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

assets = Path(__file__).resolve().parents[1] / 'assets'


def region(path, x, y, w, h):
    bmp = path.read_bytes()
    base = struct.unpack_from('<I', bmp, 10)[0]
    width, height, planes, depth = struct.unpack_from('<iiHH', bmp, 18)
    assert (width, height, planes) == (1152, 900, 1) and depth in (24, 32)
    step = depth // 8
    for j in range(y, y+h):
        offset = base + ((height-j-1)*width + x)*step
        row = bmp[offset:offset+w*step]
        yield bytes(b for i in range(0, len(row), step) for b in row[i:i+3])


def bitmap(name, w, h, ink):
    bits = (assets / name).read_bytes()[8:]
    for y in range(h):
        row = bits[y*((w+7)//8):]
        yield b''.join(ink if row[x//8] & (128 >> (x%8)) else bytes.fromhex('401000')
                       for x in range(w))


def verify(folder, cup):
    stars = set()
    for i in range(1, 9):
        frame = folder / f'{i:04}.bmp'
        for name, x, y, w, h, ink in [
            (f'ball_{i}', 485, 134, 181, 181, '3cb4ff'),
            ('cr', 340, 633, 472, 83, '006cff')
        ]:
            assert list(region(frame, x, y, w, h)) == list(bitmap(name, w, h, bytes.fromhex(ink))), name
        stars.add(b''.join(region(frame, 440, 360, 260, 180)))
    assert len(stars) == 8
    mask = (assets / 'mouse_cup').read_bytes()[8:]
    for y, row in enumerate(region(folder / f'{cup:04}.bmp', 576, 450, 16, 16)):
        for x in range(16):
            pos, bit = y*4+x//8, 128 >> (x%8)
            if (mask[pos] | mask[pos+64]) & bit:
                expected = 255 if mask[pos+64] & bit else 0
                assert row[3*x:3*x+3] == bytes([expected])*3


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run([sys.argv[1], '--test-startup', directory], check=True)
        verify(Path(directory), 9)
