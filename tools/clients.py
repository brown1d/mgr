"""Extract archived clients intact and prepare separate compatibility sources."""
import hashlib
import re
from pathlib import Path, PurePosixPath
import sys
import tarfile

src, out = map(Path, sys.argv[1:])
(out / "mgr").mkdir(parents=True, exist_ok=True)
for name in ["mgr.h", "window.h"]:
    (out / "mgr" / name).write_bytes((src / name).read_bytes())

groups = {
    "clients/examples": "mgreyes hilbert grid bounce grav stringart art_data",
    "clients/portable/simple": "clock maze chess",
    "clients/tests": "test_rop",
    "libmgr": ("m_getevent m_getwindows m_getwindowp m_getscreen m_getfonts "
               "term oldinfo m_tty m_parse m_setup is_mgr_term ckmgrterm"),
}
with tarfile.open(src / "mgrsrc-0.69.tgz") as tar:
    for directory, files in groups.items():
        for name in files.split():
            data = tar.extractfile(f"src/{directory}/{name}.c").read()
            (out / f"{name}.c").write_bytes(data)

# Preserve directory boundaries (several clients share source names).

for filename, digest in [
    ("mgrusr-0.69.tgz", "48b9a6e64a7970e7e4055e9290d626bf87f961128c5502ae545b7acf158656fc"),
    ("mgrusr-morefonts-0.69.tgz", "0a3aca193f0070b6ded4b8c136f3df45fcddc4cdfc92a94b7132647a506f70d0"),
    ("mgrsrc-0.69.tgz", "0cf7781ceb5bde1e24ac488c8466eeea055b24c2a091a8b8de6831b7a3dda612"),
]:
    path = src / filename
    if digest and hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(filename)
    with tarfile.open(path) as archive:
        for item in archive:
            name = PurePosixPath(item.name)
            if not item.isfile() or name.is_absolute() or ".." in name.parts:
                continue
            if name.parts[:2] == ("include", "mgr"):
                if name.name == "share.h":
                    (out / "compat/movie/mgr").mkdir(parents=True, exist_ok=True)
                    (out / "compat/movie/mgr/share.h").write_bytes(archive.extractfile(item).read())
                if name.name not in ("hfont.h", "font.h"):
                    continue
                name = name.relative_to("include")
            elif name.parts[0] not in ("font", "hfont", "icon", "src", "doc", "MGR-HOWTO.txt"):
                continue
            # Avoid case collisions between Misc/misc and the original device ports.
            if name.parts[0] == "src" and name.parts[1] not in ("clients", "tools", "libmgr"):
                continue
            if name.parts[:3] == ("src", "clients", "Movie"):
                name = PurePosixPath("src/clients/movie", *name.parts[3:])
            if name.parts[:3] == ("src", "clients", "Misc"):
                name = PurePosixPath("src/clients/fontutils", *name.parts[3:])
            dest = out / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            data = archive.extractfile(item).read()
            if not dest.exists() or dest.read_bytes() != data:
                dest.write_bytes(data)

# Build adapted copies separately from the archived translation units.

for source in (out / "src/clients").rglob("*"):
    if not source.is_file() or source.suffix not in (".c", ".h", ".xbm"):
        continue
    dest = out / "compat" / source.relative_to(out / "src/clients")
    dest.parent.mkdir(parents=True, exist_ok=True)
    code = source.read_bytes().decode("latin1")
    if source.name == "dmgr.c":
        code = code.replace('#include "term.h"', '#include <mgr/mgr.h>\nstatic void pause_page(void){FILE *tty=fopen("/dev/tty","r");m_flush();if(tty){getc(tty);fclose(tty);}}')
        code = code.replace(r'getpass("\007")', 'pause_page()').replace('int clean();','void clean(int);')
        code = code.replace('int\nclean(n)', 'void\nclean(n)')
    if source.name == "pbmtoprt.c":
        code = code.replace('  pbm_init(&argc, argv);', '')
        code = code.replace('strcmp(ptype, printer[i].name) && i<PRINTERS', 'i<PRINTERS && strcmp(ptype, printer[i].name)')
        code = code.replace('lastcol=cols-1;', 'lastcol=cols;')
        code = code.replace('readpbmrow=my_readpbmrow;', 'readpbmrow=pbm_readpbmrow;')
        code = code.replace("usage(); break;", "return 0;")
    if source.name == "set_colormap.c":
        code = code.replace("#include <pixrect/pixrect_hs.h>", "#include <mgr/mgr.h>")
        code = code[:code.index("struct pixrect *screen;")] + """
        if (!is_mgr_term()) return 1;
        m_setup(M_FLUSH);
        for (int i=0;i<24;i++){
            m_setcolorrgb(i,red[i],green[i],blue[i],255);
            m_setcolorrgb(232+i,rred[i],rgreen[i],rblue[i],255);
        }
        return 0;
        }
        """
    if source.name == "ak_eyes.c":
        code = code.replace("int lastx, lasty;", "int lastx=-1, lasty=-1;")
        code = code.replace("#include <signal.h>", "#include <signal.h>\n#include <unistd.h>")
        code = code.replace("int clean(), timer();","void clean(int), timer(int);")
        code = code.replace("\ntimer()","\nvoid timer(int sig)").replace("\nclean()","\nvoid clean(int sig)")
    if source.name == "setcolormap2.c" or (source.name == "colormap.c" and source.parent.name == "simple"):
        code = code.replace("#include <mgr/bitblit.h>", "").replace("char *getenv(char *);", "")
        code = re.sub(r'\} else \{\s*/\* directly .*?bit_destroy\( bm\);', '} else { return 1;', code, flags=re.S)
        code = code.replace("m_setup( 0);", "m_setup(M_FLUSH);")
    if source.parent.name == "gropbm" and source.name == "hfont.c":
        continue  # Both Hershey readers are adapted together below.
    if source.name == "vgafont2mgr.c":
        code = code.replace("size = (int) stb.st_size;", """if (stb.st_size < 256 || stb.st_size > 256*255 || stb.st_size % 256)
            return 1;
        size = (int) stb.st_size;""")
    if source.name == "widths.c":
        code = code.replace("  char ln[1024];", '  if (argc != 3) { fputs("usage: widths name encoding\\n", stderr); return 2; }\n  char ln[1024];')
    if source.name == "hfont.c" and source.parent.name == "tests":
        code = code.replace("if (argc<2)", "if (argc<2 || strlen(argv[1])>252)")
        code = code.replace("sfont=hfont_scale", "if (!rfont) return 1;\n    sfont=hfont_scale")
    if source.name == "menus.c":
        code = re.sub(r"\bselect\b", "include_entry", code)
        code = code.replace('open(sprintf(buff,"%s/%s",ARG,MENU_NAME),0)', '(snprintf(buff,sizeof buff,"%s/%s",ARG,MENU_NAME), open(buff,0))')
        code = code.replace("COPY(load,pos,sprintf(buff,", "sprintf(buff,").replace("strlen(tmp)+1,E_SNARF));", "(int)strlen(tmp)+1,E_SNARF); COPY(load,pos,buff);")
        code = code.replace("sprintf(tmp,", "snprintf(tmp,sizeof tmp,")
    if source.name == "scores.c":
        code = code.replace('sprintf(buf, "%s/scores", LIB);', """if (!getenv("HOME") || snprintf(buf, sizeof buf, "%s/.mgrbd-scores", getenv("HOME")) >= (int)sizeof buf) return;""")
        code = code.replace("tops[NUMHIGH],", "tops[NUMHIGH+1],").replace("%[^", "%79[^")
        code = code.replace('sprintf(next.desc, "%s ", getenv("USER"));', 'snprintf(next.desc, sizeof next.desc, "%s ", getenv("USER") ? getenv("USER") : "player");')
    if source.name in ("ascfnt.c", "fntasc.c", "menus.c"):
        code = re.sub(r"(?:extern )?char\s+\*(?:malloc|sprintf)\(\);", "", code)
    if source.name in ("vcr.c", "do.c"):
        code = re.sub(r'debug = (?:\(int\) )?getenv\("DEBUG"\);', 'debug = getenv("DEBUG") != NULL;', code)
    if source.name == "to_binary.c":
        code = code.replace("fwrite(args,2,6,stdout);", "fputnshort(args,6,stdout);")
        code = code.replace("while(gets(line))", "while(fgets(line, sizeof line, stdin))")
        code = code.replace("switch (*line)", 'line[strcspn(line, "\\r\\n")] = 0; switch (*line)')
        code = code.replace("c1 = index", "if (!p[1] || !strchr(digits,p[0]) || !strchr(digits,p[1])) return 1;\n        c1 = index")
    if source.name == "shared.c" and source.parent.name == "xbd":
        code = code.replace("strcpy(filename, ptr);", "snprintf(filename, sizeof(filename)-16, \"%s\", ptr);")
    code = re.sub(r"extern\s+(?:int\s+)?errno;", "#include <errno.h>", code)
    if source.name == "dvistuff.c":
        code = code.replace("char *mktemp();", "")
        code = code[:code.index('    strcpy(dviTmpFileNameBuffer')] + """
    if (!(tmpFile = tmpfile())) {
""" + code[code.index('\tperror("fopen");', code.index("mktemp(dviTmpFileNameBuffer)")):]
    if source.name in ("pilot.c", "pgs.c"):
        code = code.replace("getwd(path);", "if (!getcwd(path, sizeof(path))) exit(1);")
    code = re.sub(r"\bvoid(\s+main\s*\()", r"int\1", code)
    code = code.replace("#include <malloc.h>", "#include <stdlib.h>")
    code = code.replace("extern char  *malloc();", "").replace("char *malloc(), *strcpy();", "")
    if source.name == "mgrshowfont.c":
        code = code.replace("m_loadfont(EXAMPLE_FONT,oldfontname);", "if (oldfontname) m_loadfont(EXAMPLE_FONT,oldfontname);")
        code = code.replace("2*border+icon_width", "2*border+7+icon_width").replace("2*border+4*ICON_GAP", "2*border+15+4*ICON_GAP")
    if source.name == "mgrfont2vga.c":
        code = code.replace("row*pcount + uc", "row*pcount + uc - fh.start")
    if source.name == "getpty.c" and source.parent.name == "hpmgr":
        code = code.split("/*{{{  getapty")[0]
        code = code.replace("FD_SET(1, &ibits)", "FD_SET(0, &ibits)").replace("select(16,", "select(rem+1,")
        code = code.replace("if (rem < 0)", "if (shellid < 0 || rem < 0 || rem >= FD_SETSIZE)")
    if source.name == "proto.h" and source.parent.name == "libtex":
        code = code.replace("error( );", "error(int, int, const char *, ...);").replace("panic( );", "panic(const char *, ...);")
    if source.name == "texmgr.c":
        code = code.replace("#include <mgr/bitblit.h>", "")
    if source.name == "close.c":
        code = "static int clean(), sigalrm(), goto_spot(), in_win(), m_setid(), usage(), setupwindow();\n" + code
    if source.name == "ify.c":
        code = "static int in_win();\n" + code.replace("static int in_win();", "")
    if source.name == "pgs.c":
        code = code.replace("void cleanup(char *);", 'void cleanup(char *);\nstatic void interrupted(int sig) { cleanup("Interrupted"); }')
        code = code.replace(", cleanup);", ", interrupted);")
    if source.name == "bdftomgr.c":
        code = """#include <stdio.h>
static char *read_line(char *line, size_t size) {
    if (!fgets(line, size, stdin)) return NULL;
    size_t end = strcspn(line, "\\r\\n");
    if (end == size - 1) return NULL;
    line[end] = 0;
    return line;
}
""" + code.replace("gets( line)", "read_line(line, sizeof line)")
    data = code.encode("latin1")
    if not dest.exists() or dest.read_bytes() != data:
        dest.write_bytes(data)

# Generate groff special-character cases as in gropbm/table.c.
special = out / "compat/portable/gropbm/special.c"
with special.open("w") as f:
    for face in ("special.s", "greek.s"):
        for index, line in enumerate((out / "hfont" / face).read_bytes().splitlines()):
            if index and b" " not in line[:2]:
                print(f"case INT({line[0]},{line[1]}): r[0]={index+32}; break;", file=f)

for source in [out / "src/libmgr/hfont.c", out / "src/clients/portable/gropbm/hfont.c"]:
    code = source.read_text(encoding="latin1")
    code = code.replace("char fullname[_POSIX_PATH_MAX];", "char fullname[4096];")
    code = code.replace('''    strcpy(fullname,HFONTDIR);
    strcat(fullname,"/");
    strcat(fullname,name);
    fp=fopen(fullname,"r");''', '''    const char *root = getenv("MGR_DATA");
    if (snprintf(fullname, sizeof fullname, "%s/hfont/%s", root ? root : HFONTROOT, name)
        >= (int)sizeof fullname) { free(f); return NULL; }
    fp=fopen(fullname,"r");
    if (!fp && !root && snprintf(fullname, sizeof fullname, "%s/%s", HFONTDIR, name)
        < (int)sizeof fullname) fp=fopen(fullname,"r");''')
    code = code.replace("if (fp==(FILE*)0) return((hfont_raw*)0);",
                        "if (!fp) { free(f); return NULL; }")
    code = code.replace("font->y=pairs;", """if (pairs < 0 || num + pairs >= HFONT_MAXVECTORS) {
      free(f); fclose(fp); return NULL;
    }
    font->y=pairs;""").replace("fclose(fp); return ((hfont_raw*)0);", "free(f); fclose(fp); return NULL;")
    folder = "libmgr" if source.parent.name == "libmgr" else "portable/gropbm"
    dest = out / "compat" / folder / "hfont.c"
    dest.parent.mkdir(parents=True, exist_ok=True)
    if not dest.exists() or dest.read_text(encoding="latin1") != code:
        dest.write_text(code, encoding="latin1")
