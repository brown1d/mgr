from pathlib import Path
import subprocess
import sys
import tempfile

build = Path(sys.argv[1]).resolve()


def run(name, data=b"", *args):
    return subprocess.run([build / name, *args], input=data, stdout=subprocess.PIPE,
                          check=True, timeout=5).stdout


raw = b"\x81\x80\x55\x00\x7f\x80"
image = run("pbmrawtomgr", b"P4\n9 3\n" + raw)
assert image == b"yz ) #! " + raw
assert run("unsqueeze", run("squeeze", image)) == image
rotated = run("rotate", image)
assert rotated[:8] == b"yz # )! " and rotated[8] == 32
for _ in range(3):
    rotated = run("rotate", rotated)
assert rotated == image
movie = b"B 1 2 3 4 5 6 7 8 9\nL 1 2 3 4 5 6\nW 1 2 3 4 5 6\n"
assert run("to_ascii", run("to_binary", movie)).split() == movie.split()
font = (Path(__file__).resolve().parents[1] / "portable/font/default-8x16").read_bytes()
vga = run("mgrfont2vga", font)
assert len(vga) == 4096
assert vga[65*16:66*16] == font[6+65-32::96]
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "test.vga"
    path.write_bytes(vga)
    assert run("mgrfont2vga", run("vgafont2mgr", b"", path)) == vga

import struct
page = b"P1\n8 1\n10000001\n"
assert run("pbmstream", page * 2, "cat") == b"P4\n8 1\n\x81" * 2
assert run("pnmstream", b"P3\n1 1\n255\n10 20 30\n") == b"P6\n1 1\n255\n\x0a\x14\x1e"
assert run("pbmtoprt", page).endswith(b"\x80"+bytes(6)+b"\x80\x0c")
frame = struct.pack(">5H2I", 0x70, 1, 8, 2, 1, 0x80000000, 0x01000000)
bitmap = b'yz ( "! \x80\x01'
assert run("play_data", frame, "--dump") == bitmap
assert run("play_data", run("shrink", frame, "1"), "--dump") == run("shrink_map", bitmap, "1")
assert run("time_it", struct.pack(">HIHI", 128, 200, 128, 350)) == b"1.50 seconds\n"
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "frame"
    run("get_maps", frame, "-f", path)
    assert path.read_bytes() == bitmap
assert run("tjfilter", bitmap) == b"\033*640S\033*rA\033*b1W\x80\033*b1W\x01\033*rB\n"
assert run("epsfilter", bitmap).endswith(b"\x80" + bytes(6) + b"\x40\n\x0c\x1b@")
assert b"\x1b*b1W\x80\x1b*b1W\x01" in run("hp_raster", bitmap)
assert b"^P00088001^G" in run("lasergrafix", bitmap)
for monitor in ("ether", "mgrstat"):
    assert len(list(map(int, run(monitor, b"", "--once").split()))) == 2
export = b"hs 8\nvs 2\nbasel 1\nchar 33\nhs 3\nvs 2\nva -1\nbits ***\nbits  * \n"
face = run("ft2fnt", export)
assert face[:6] == bytes([22, 8, 2, 1, 96, 32]) and face[7::96] == b"\xe0\x40"
