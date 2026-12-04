import sys
from PIL import Image, ImageDraw, ImageFont
BASE = 64
SYM = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def load(path, var=None):
    f = ImageFont.truetype(path, BASE)
    if var: f.set_variation_by_name(var)
    return f
def build(name, path, squash=1.0, var=None, track=0):
    f = load(path, var); sym = ImageFont.truetype(SYM, BASE)
    chars = [(c, chr(c), f) for c in range(32, 127)]
    for code, u in [(1, '♠'), (2, '♥'), (3, '♦'), (4, '♣'), (5, '●'), (6, '▶'), (7, '◀')]:
        chars.append((code, u, sym))
    bits = bytearray(); meta = {}
    asc, desc = f.getmetrics()
    for code, ch, fnt in chars:
        bbox = fnt.getbbox(ch, anchor='ls')
        adv = fnt.getlength(ch) * squash
        if bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
            meta[code] = (0, 0, 0, 0, int(round(adv)), len(bits)); continue
        w = bbox[2]-bbox[0]; h = bbox[3]-bbox[1]
        im = Image.new('L', (w, h), 0)
        ImageDraw.Draw(im).text((-bbox[0], -bbox[1]), ch, font=fnt, fill=255, anchor='ls')
        xo = bbox[0]
        if squash != 1.0 and fnt is f:
            nw = max(1, int(round(w * squash)))
            im = im.resize((nw, h), Image.LANCZOS); w = nw; xo = int(round(bbox[0] * squash))
        meta[code] = (w, h, xo, bbox[1], int(round(adv)), len(bits))
        bits += im.tobytes()
    out = [f'static const unsigned char {name}_BITS[{len(bits)}] = {{']
    for i in range(0, len(bits), 40):
        out.append(','.join(str(b) for b in bits[i:i+40]) + ',')
    out.append('};')
    out.append(f'static const int {name}_META[128][6] = {{')
    for c in range(128):
        out.append('{%d,%d,%d,%d,%d,%d},' % meta.get(c, (0,0,0,0,0,0)))
    out.append('};')
    return '\n'.join(out)
src = '#define FONT_BASE %d\n' % BASE
src += build('FB', '/usr/share/fonts/opentype/inter/Inter-Bold.otf') + '\n'
src += build('FM', '/usr/share/fonts/opentype/inter/Inter-Medium.otf') + '\n'
src += build('FC', '/usr/share/fonts/opentype/inter/InterDisplay-ExtraBold.otf', squash=0.66) + '\n'
src += build('FS', '/usr/share/fonts/truetype/google-fonts/Lora-Variable.ttf', var=b'Bold') + '\n'
src += 'static const unsigned char *FONT_BITS[4] = { FB_BITS, FM_BITS, FC_BITS, FS_BITS };\n'
src += 'static const int (*FONT_META[4])[6] = { FB_META, FM_META, FC_META, FS_META };\n'
open(sys.argv[1], 'w').write(src)
