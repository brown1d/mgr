"""Import selected Bellcore primitives without expanding case-colliding paths on macOS."""
import hashlib, pathlib, re, sys, tarfile

archive, font, output = map(pathlib.Path, sys.argv[1:])
if hashlib.sha256(archive.read_bytes()).hexdigest() != '0cf7781ceb5bde1e24ac488c8466eeea055b24c2a091a8b8de6831b7a3dda612':
    sys.exit("unexpected MGR archive")
with tarfile.open(archive) as tar:
    template = tar.extractfile("src/libbitblit/newport1/blit.C").read().decode()
    window = tar.extractfile("src/mgr/intersect.c").read().decode()
ops = re.findall(r'^5define (\w+)\(d,s\)\s+(.+)$', template, re.M)
if len(ops) != 16:
    sys.exit("invalid opcode table")
glyphs = font.read_bytes()
if glyphs[:6] != bytes([24,8,16,5,95,32]) or len(glyphs) != 1542:
    sys.exit("expected MGR default-8x16")
with output.open('w') as f:
    print(template[:template.index('*/')+2], file=f)
    print('static inline uint32_t raster(unsigned op, uint32_t d, uint32_t s) { switch(op & 15) {', file=f)
    for i, (name, expr) in enumerate(ops):
        print(f'case {i}: return (uint32_t){expr}; /* {name} */', file=f)
    print('} return 0; }', file=f)
    print('#ifndef BLIT_ONLY',file=f)
    print(window[:window.index('/*}}}')], file=f)
    body = window.split('int mousein(',1)[1].split('{',1)[1].split('/*}}}',1)[0]
    print('static int mousein(int x,int y,const Pane *win,int how) {', file=f)
    print(body.replace('W(x0)','win->x').replace('W(y0)','win->y')
          .replace('BIT_WIDE(win->border)','pw(win)-1').replace('BIT_HIGH(win->border)','ph(win)-1'),file=f)
    print('static const uint8_t font[] = {', ','.join(map(str,glyphs[6:])), '};',file=f)
    for name, height in [('def_pattern',4), ('mouse_arrow',32), ('mouse_box',32),
                         ('mouse_cup',32), ('mouse_cut',32), ('mouse_bull',8)]:
        icon = (font.parent / name).read_bytes()
        if icon[:8] != b'yz @ ' + bytes([32+height]) + b'! ' or len(icon)!=8+4*height:
            sys.exit('invalid 32-wide MGR bitmap: '+name)
        print('static const uint8_t '+name+'[] = {', ','.join(map(str,icon[8:])), '};',file=f)

    print('#endif',file=f)

# newport1's clipper. Keep the original order and signed size semantics.
clip = template.split('/* clip width and height */')[1].split('/* end of clipping code */')[0]
clip = re.sub(r'dprintf\(stderr,.*?\);', '', clip, flags=re.S)
notice = template[:template.index('*/')+2]
# Preserve the original edge masks. Use explicit 32-bit words for both hosts.
masks = template[template.index('lmask = GETLSB'):template.index('dst = dst_map->data')]
masks = masks.replace('(DATA) ~0','UINT32_MAX').replace('BITS','31')
output.with_name('clip.inc').write_text(notice+'\n'+clip.replace('return(-1);','return;')+masks)
with tarfile.open(archive) as tar:
    parser = tar.extractfile("src/mgr/put_window.c").read().decode()
fields = parser[parser.index("case '0': case '1'"):parser.index('case E_NULL:')]
# Bound arithmetic before the original decimal conversion, and reject extra fields.
fields = fields.replace("if(n >= 0)", "if(n > 999999 || n < -999999){ p->bad=true; break; }\n if(n >= 0)")
fields = fields.replace("W(esc_cnt)++;", "W(esc_cnt)++; else p->bad=true;")
output.with_name('escape.inc').write_text(parser[:parser.index('case ESC :')].split('/* Terminal emulator')[0]+'\n'+fields)

# Original byte-aligned monochrome MGR yz images, MSB first.
with output.with_name('startup.h').open('w') as f:
    for name, count, width, height in [('ball', 8, 181, 181), ('cr', 1, 472, 83)]:
        stride = (width + 7) // 8
        print(f'static const uint8_t {name}[{count}][{stride * height}] = {{', file=f)
        for i in range(count):
            path = font.parent / (name if count == 1 else f'{name}_{i+1}')
            data = path.read_bytes()
            dims = (*divmod(width, 64), *divmod(height, 64))
            header = b'yz' + bytes(32 + n for n in dims) + b'! '
            if data[:8] != header or len(data) != 8 + stride * height:
                sys.exit(f'invalid opening bitmap {path}')
            print('{', file=f)
            for j in range(8, len(data), stride):
                print(','.join(map(str, data[j:j+stride])) + ',', file=f)
            print('},', file=f)
        print('};', file=f)
