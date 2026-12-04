#!/usr/bin/env python3
"""Build an APK without the Android SDK: binary AndroidManifest.xml, resources.arsc (icon only), zip."""
import struct, sys, zipfile, os, io
from PIL import Image, ImageDraw

PKG = 'io.github.metric_ambient.pocketcardclub'
LABEL = "Card Club"
OUT = sys.argv[1]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---------------- string pool ----------------
def string_pool(strings):
    offs, data = [], b''
    for s in strings:
        offs.append(len(data))
        u = s.encode('utf-16-le')
        assert len(s) < 0x8000
        data += struct.pack('<H', len(u) // 2) + u + b'\x00\x00'
    while len(data) % 4: data += b'\x00'
    hdr_size = 28
    strings_start = hdr_size + 4 * len(strings)
    size = strings_start + len(data)
    out = struct.pack('<HHIIIIII', 0x0001, hdr_size, size, len(strings), 0, 0, strings_start, 0)
    out += b''.join(struct.pack('<I', o) for o in offs) + data
    return out

# ---------------- binary XML ----------------
ANDROID_NS = 'http://schemas.android.com/apk/res/android'
ATTR_IDS = {
    'theme': 0x01010000, 'label': 0x01010001, 'icon': 0x01010002, 'name': 0x01010003,
    'hasCode': 0x0101000c, 'exported': 0x01010010, 'screenOrientation': 0x0101001e,
    'configChanges': 0x0101001f, 'value': 0x01010024, 'minSdkVersion': 0x0101020c,
    'versionCode': 0x0101021b, 'versionName': 0x0101021c, 'targetSdkVersion': 0x01010270,
    'extractNativeLibs': 0x010104ea,
}
T_REF, T_STR, T_DEC, T_HEX, T_BOOL = 0x01, 0x03, 0x10, 0x11, 0x12

# (tag, [(android?, attr, type, value)], children)
# The icon is mipmap/app_icon, stored as entry 1 of the mipmap type (0x7f010001); entry 0 is left empty.
ICON_ID = 0x7f010001
ICON_PATH = 'res/mipmap/app_icon.png'
manifest = ('manifest', [(False, 'package', T_STR, PKG), (True, 'versionCode', T_DEC, 20), (True, 'versionName', T_STR, '3.17')], [
    ('uses-sdk', [(True, 'minSdkVersion', T_DEC, 26), (True, 'targetSdkVersion', T_DEC, 29)], []),
    ('application', [(True, 'label', T_STR, LABEL), (True, 'icon', T_REF, ICON_ID), (True, 'hasCode', T_BOOL, False),
                     (True, 'theme', T_REF, 0x01030007), (True, 'extractNativeLibs', T_BOOL, True)], [
        ('activity', [(True, 'name', T_STR, 'android.app.NativeActivity'), (True, 'label', T_STR, LABEL),
                      (True, 'configChanges', T_HEX, 0x1FF0), (True, 'exported', T_BOOL, True)], [
            ('meta-data', [(True, 'name', T_STR, 'android.app.lib_name'), (True, 'value', T_STR, 'holdem')], []),
            ('intent-filter', [], [
                ('action', [(True, 'name', T_STR, 'android.intent.action.MAIN')], []),
                ('category', [(True, 'name', T_STR, 'android.intent.category.LAUNCHER')], []),
            ]),
        ]),
    ]),
])

def build_axml(root):
    # collect strings: res-id attr names first (ordered), then the rest
    attr_names = []
    others = []
    def walk(n):
        tag, attrs, kids = n
        for a in attrs:
            if a[0] and a[1] not in attr_names: attr_names.append(a[1])
        for k in kids: walk(k)
    walk(root)
    attr_names.sort(key=lambda a: ATTR_IDS[a])
    strings = list(attr_names)
    def add(s):
        if s not in strings: strings.append(s)
        return strings.index(s)
    add('android'); add(ANDROID_NS)
    def walk2(n):
        tag, attrs, kids = n
        add(tag)
        for a in attrs:
            add(a[1])
            if a[2] == T_STR: add(a[3])
        for k in kids: walk2(k)
    walk2(root)
    idx = strings.index
    body = b''
    resmap = struct.pack('<HHI', 0x0180, 8, 8 + 4 * len(attr_names)) + b''.join(struct.pack('<I', ATTR_IDS[a]) for a in attr_names)
    line = [1]
    def start_ns():
        return struct.pack('<HHIIIII', 0x0100, 16, 24, 1, 0xFFFFFFFF, idx('android'), idx(ANDROID_NS))
    def end_ns():
        return struct.pack('<HHIIIII', 0x0101, 16, 24, 1, 0xFFFFFFFF, idx('android'), idx(ANDROID_NS))
    def elem(n):
        tag, attrs, kids = n
        line[0] += 1
        # sort: non-android (no res id) first, then by resource id
        attrs = sorted(attrs, key=lambda a: ATTR_IDS[a[1]] if a[0] else -1)
        ab = b''
        for is_android, name, t, v in attrs:
            ns = idx(ANDROID_NS) if is_android else 0xFFFFFFFF
            if t == T_STR: raw, data = idx(v), idx(v)
            elif t == T_BOOL: raw, data = 0xFFFFFFFF, 0xFFFFFFFF if v else 0
            else: raw, data = 0xFFFFFFFF, v
            ab += struct.pack('<IIIHBBI', ns, idx(name), raw, 8, 0, t, data)
        out = struct.pack('<HHIII', 0x0102, 16, 16 + 20 + len(ab), line[0], 0xFFFFFFFF)
        out += struct.pack('<IIHHHHHH', 0xFFFFFFFF, idx(tag), 20, 20, len(attrs), 0, 0, 0) + ab
        for k in kids: out += elem(k)
        out += struct.pack('<HHIIIII', 0x0103, 16, 24, line[0], 0xFFFFFFFF, 0xFFFFFFFF, idx(tag))
        return out
    body = string_pool(strings) + resmap + start_ns() + elem(root) + end_ns()
    return struct.pack('<HHI', 0x0003, 8, 8 + len(body)) + body

# ---------------- resources.arsc (one image: the app icon) ----------------
def build_arsc():
    gpool = string_pool([ICON_PATH])
    tpool = string_pool(['mipmap'])
    kpool = string_pool(['app_icon'])
    typespec = struct.pack('<HHIBBHI', 0x0202, 16, 16 + 8, 1, 0, 0, 2) + struct.pack('<II', 0, 0)
    config = struct.pack('<I', 64) + b'\x00' * 60
    entry = struct.pack('<HHI', 8, 0, 0) + struct.pack('<HBBI', 8, 0, 0x03, 0)
    type_hdr = 8 + 4 + 4 + 4 + len(config)
    entries_start = type_hdr + 8
    typechunk = struct.pack('<HHIBBHII', 0x0201, type_hdr, entries_start + len(entry), 1, 0, 0, 2, entries_start) + config
    typechunk += struct.pack('<II', 0xFFFFFFFF, 0) + entry  # entry 0 empty, entry 1 = the icon
    name = PKG.encode('utf-16-le').ljust(256, b'\x00')
    pkg_hdr = 288
    type_off = pkg_hdr
    key_off = pkg_hdr + len(tpool)
    pkg_body = tpool + kpool + typespec + typechunk
    pkg = struct.pack('<HHII', 0x0200, pkg_hdr, pkg_hdr + len(pkg_body), 0x7f) + name + struct.pack('<IIIII', type_off, 1, key_off, 1, 0) + pkg_body
    assert len(pkg) == pkg_hdr + len(pkg_body)
    body = gpool + pkg
    return struct.pack('<HHII', 0x0002, 12, 12 + len(body), 1) + body

# ---------------- icon ----------------
def build_icon(size=192):
    from PIL import ImageFont
    s = 4; S = size * s
    bg = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    # harlequin blue tile
    import numpy as np
    yy, xx = np.mgrid[0:S, 0:S].astype(float); d = S / 3.2
    par = ((np.floor((xx + yy) / d) + np.floor((xx - yy + 8 * S) / d)) % 2)[..., None]
    arr = np.where(par > 0, np.array([43, 73, 198]), np.array([93, 99, 170])).astype(np.uint8)
    tile = Image.fromarray(arr, 'RGB')
    grad = Image.new('L', (S, S)); gd = ImageDraw.Draw(grad)
    for y in range(S): gd.line([(0, y), (S, y)], fill=int(255 - 70 * y / S))
    tile = Image.composite(tile, Image.new('RGB', (S, S), (10, 20, 70)), grad)
    mask = Image.new('L', (S, S), 0); ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), int(S * .22), fill=255)
    bg.paste(tile, (0, 0), mask)
    import math
    SUITF = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
    RANKF = '/usr/share/fonts/opentype/inter/Inter-Bold.otf'
    def card(rank, suit, col, ang, cx, cy):
        cw, chh = int(S * .40), int(S * .56)
        pad = 60
        im = Image.new('RGBA', (cw + 2 * pad, chh + 2 * pad), (0, 0, 0, 0))
        sh = Image.new('RGBA', im.size, (0, 0, 0, 0))
        ImageDraw.Draw(sh).rounded_rectangle((pad + 6, pad + 10, pad + cw + 6, pad + chh + 10), int(cw * .1), fill=(0, 0, 30, 110))
        from PIL import ImageFilter
        sh = sh.filter(ImageFilter.GaussianBlur(10))
        im.alpha_composite(sh)
        face = Image.new('RGBA', (cw, chh), (0, 0, 0, 0))
        fd = ImageDraw.Draw(face)
        fd.rounded_rectangle((0, 0, cw - 1, chh - 1), int(cw * .1), fill=(252, 252, 250, 255), outline=(170, 172, 190, 255), width=3)
        rf = ImageFont.truetype(RANKF, int(chh * .2)); sf = ImageFont.truetype(SUITF, int(chh * .15)); bf = ImageFont.truetype(SUITF, int(chh * .46))
        ix = int(cw * .17)
        def index(dr):
            dr.text((ix, int(chh * .05)), rank, font=rf, fill=col, anchor='mt')
            dr.text((ix, int(chh * .27)), suit, font=sf, fill=col, anchor='mt')
        index(fd)
        corner = Image.new('RGBA', (cw, chh), (0, 0, 0, 0)); index(ImageDraw.Draw(corner))
        face.alpha_composite(corner.rotate(180))
        fd.text((cw // 2, int(chh * .52)), suit, font=bf, fill=col, anchor='mm')
        im.alpha_composite(face, (pad, pad))
        im = im.rotate(ang, resample=Image.BICUBIC, expand=True)
        bg.alpha_composite(im, (int(cx - im.width / 2), int(cy - im.height / 2)))
    card('K', '♥', (214, 30, 58), 13, S * .39, S * .47)
    card('A', '♠', (24, 30, 70), -9, S * .61, S * .5)
    # chip, tucked bottom-left so it never covers a card index
    cx, cy, r = S * .24, S * .8, S * .14
    cd = ImageDraw.Draw(bg)
    cd.ellipse((cx - r, cy - r * .5 + r * .24, cx + r, cy + r * .5 + r * .24), fill=(120, 20, 34))
    cd.rectangle((cx - r, cy, cx + r, cy + r * .24), fill=(150, 26, 42))
    cd.ellipse((cx - r, cy - r * .5, cx + r, cy + r * .5), fill=(216, 56, 74))
    for k in range(6):
        a2 = k * math.pi / 3 + .3
        x, y = cx + math.cos(a2) * r * .8, cy + math.sin(a2) * r * .5 * .8
        cd.ellipse((x - r * .13, y - r * .075, x + r * .13, y + r * .075), fill=(255, 255, 255))
    cd.ellipse((cx - r * .52, cy - r * .26, cx + r * .52, cy + r * .26), fill=(236, 84, 102))
    im = bg.resize((size, size), Image.LANCZOS)
    b = io.BytesIO(); im.save(b, 'PNG', optimize=True)
    im.save(os.path.join(os.path.dirname(OUT), 'icon_preview.png'))
    return b.getvalue()

axml = build_axml(manifest)
arsc = build_arsc()
icon = build_icon()
with zipfile.ZipFile(OUT, 'w') as z:
    z.writestr(zipfile.ZipInfo('AndroidManifest.xml', (2026, 11, 16, 0, 0, 0)), axml, compress_type=zipfile.ZIP_DEFLATED)
    z.writestr(zipfile.ZipInfo('resources.arsc', (2026, 11, 16, 0, 0, 0)), arsc, compress_type=zipfile.ZIP_STORED)
    z.writestr(zipfile.ZipInfo(ICON_PATH, (2026, 11, 16, 0, 0, 0)), icon, compress_type=zipfile.ZIP_STORED)
    # fonts + venue pictures, shared by both CPU types (see tools/mkdata.py)
    z.write(os.path.join(ROOT, 'build', 'gamedata.bin'), 'assets/gamedata.bin', compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    for abi in ('arm64-v8a', 'x86_64'):
        z.write(os.path.join(ROOT, 'build', abi, 'libholdem.so'), f'lib/{abi}/libholdem.so', compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
open(os.path.join(os.path.dirname(OUT), 'AndroidManifest.bin'), 'wb').write(axml)
open(os.path.join(os.path.dirname(OUT), 'resources.bin'), 'wb').write(arsc)
print('ok', len(axml), len(arsc), len(icon))
