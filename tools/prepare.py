"""Refresh the offline CMake inputs from the original, pinned archives."""
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile

root = Path(__file__).resolve().parents[1]
archive = root / 'upstream/mgrsrc-0.69.tgz'
out = root / 'portable'
out.mkdir(exist_ok=True)


def run(tool, *args):
    subprocess.run([sys.executable, root / 'tools' / tool, *args], check=True)


with tempfile.TemporaryDirectory() as temp:
    work = Path(temp)
    run('clients.py', root / 'upstream', work)
    # Expose the complete original source tree for review even on case-folding disks.
    with tarfile.open(archive) as tar:
        for member in tar:
            if not member.isfile():
                continue
            path = Path(member.name)
            if path.is_absolute() or '..' in path.parts:
                raise ValueError(path)
            parts = [part + '-uppercase' if part in ('Movie', 'Misc', 'Pixrect') else part
                     for part in path.parts]
            target = root / 'bellcore' / Path(*parts)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(tar.extractfile(member).read())
    for item in work.iterdir():
        if item.name in ('doc', 'MGR-HOWTO.txt', 'src'):
            continue
        if item.is_dir():
            shutil.copytree(item, out / item.name, dirs_exist_ok=True)
        else:
            shutil.copyfile(item, out / item.name)
    generated = out / 'generated'
    generated.mkdir(exist_ok=True)
    run('import.py', archive, root / 'assets/default-8x16', generated / 'original.h')
    run('fonts.py', work / 'font', generated / 'faces.inc')
    run('docs.py', out / 'manuals')
