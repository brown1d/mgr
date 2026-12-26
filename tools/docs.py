"""Build a standalone manual tree without compiling or running archived tools."""
import argparse
import html
from pathlib import Path, PurePosixPath
import re
import subprocess
import tarfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
parser.add_argument("--html", action="store_true")
args = parser.parse_args()
out = args.output
out.mkdir(parents=True, exist_ok=True)
pages = {p.name: p.read_bytes() for p in (root / "man").glob("*.[135]")}
for row in (root / "man/commands.tsv").read_text().splitlines():
    command, usage, description = row.split("\t")
    title = description.split(". ", 1)[0]
    pages[command + ".1"] = f""".TH {command.upper()} 1 "MGR Modern 0.7"
.SH NAME
{command} \\- {title.rstrip('.')}
.SH SYNOPSIS
.B {command}
{usage}
.SH DESCRIPTION
{description}
.SH SEE ALSO
.BR mgr (1),
.BR libmgr (3)
""".encode()
with tarfile.open(root / "upstream/mgrsrc-0.69.tgz") as tar:
    for member in tar:
        path = PurePosixPath(member.name)
        if not member.isfile():
            continue
        if member.name in ("doc/manual.out", "MGR-HOWTO.txt"):
            data = tar.extractfile(member).read()
            (out / path.name).write_bytes(re.sub(rb".\x08", b"", data))
        if not (member.name.startswith("src/") or member.name.startswith("doc/croff/")):
            continue
        name = path.name
        if name == "xbd.man":
            name = "mgrbd.6"
        if name == "mphoon.man":
            name = "mphoon.1"
        elif name != "mgrbd.6" and not re.fullmatch(r"[\w-]+\.[135]", name):
            continue
        if name in pages or "MDmgrload" in path.parts:
            name = "historic-" + name
        if name in pages:
            raise ValueError(name)
        pages[name] = tar.extractfile(member).read()

links = []
for name, data in sorted(pages.items()):
    dest = out / "man" / ("man" + name[-1]) / name
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)
    if args.html:
        rendered = subprocess.run(["mandoc", "-Thtml"], input=data, stdout=subprocess.PIPE)
        if rendered.returncode > 3 or not rendered.stdout:
            raise ValueError(name)
        (out / (name + ".html")).write_bytes(rendered.stdout)
        links.append(f'<li><a href="{name}.html">{html.escape(name)}</a></li>')
if args.html:
    (out / "index.html").write_text("""<!doctype html><meta charset="utf-8">
<title>MGR Modern manuals</title>
<style>body{max-width:60rem;margin:3rem auto;font:18px/1.6 system-ui}ul{columns:14rem}</style>
<h1>MGR Modern 0.7</h1>
<p>Start with <a href="mgr.1.html">mgr(1)</a>, <a href="libmgr.3.html">libmgr(3)</a>
and <a href="mgrblit.3.html">mgrblit(3)</a>.</p>
<p><a href="manual.out" type="text/plain">Bellcore C application interface</a> ·
<a href="MGR-HOWTO.txt">MGR HOWTO</a></p>
<p>The historical reference includes programs and devices unavailable on SDL.</p>
<ul>""" + "\n".join(links) + "</ul>\n")
print(f"Generated {len(pages)} manual pages in {out}")
