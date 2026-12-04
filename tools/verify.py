import struct, sys
def pool(b, off):
    t, hs, size, n, ns, flags, ss, sts = struct.unpack_from('<HHIIIIII', b, off)
    assert t == 1 and hs == 28, (t, hs)
    out = []
    for i in range(n):
        o = struct.unpack_from('<I', b, off + 28 + 4*i)[0] + off + ss
        l = struct.unpack_from('<H', b, o)[0]
        out.append(b[o+2:o+2+2*l].decode('utf-16-le'))
        assert b[o+2+2*l:o+4+2*l] == b'\0\0'
    return out, size
def axml(b):
    t, hs, size = struct.unpack_from('<HHI', b, 0); assert t == 3 and size == len(b)
    off = 8; S, sz = pool(b, off); off += sz; ids = []; depth = 0; lines = []
    while off < len(b):
        t, hs, size = struct.unpack_from('<HHI', b, off)
        if t == 0x180: ids = list(struct.unpack_from('<%dI' % ((size-8)//4), b, off+8))
        elif t == 0x102:
            ns, name, ast, asz, cnt = struct.unpack_from('<IIHHH', b, off+16)
            assert ast == 20 and asz == 20 and size == 36 + 20*cnt
            attrs = []; prev = -1
            for k in range(cnt):
                ans, an, raw, vs, r0, dt, data = struct.unpack_from('<IIIHBBI', b, off+36+20*k)
                rid = ids[an] if an < len(ids) else 0
                if rid: assert rid > prev, 'unsorted'; prev = rid
                v = S[data] if dt == 3 else hex(data)
                attrs.append(f'{"android:" if ans != 0xFFFFFFFF else ""}{S[an]}={v!r}(t{dt:#x},id {rid:#x})')
            lines.append('  '*depth + f'<{S[name]} ' + ' '.join(attrs) + '>'); depth += 1
        elif t == 0x103: depth -= 1
        off += size
    assert depth == 0
    print('\n'.join(lines))
def arsc(b):
    t, hs, size, npk = struct.unpack_from('<HHII', b, 0); assert t == 2 and hs == 12 and size == len(b) and npk == 1
    g, gs = pool(b, 12); off = 12 + gs
    t, hs, size, pid = struct.unpack_from('<HHII', b, off); assert t == 0x200 and hs == 288 and off + size == len(b)
    name = b[off+12:off+12+256].decode('utf-16-le').rstrip('\0')
    to, lpt, ko, lpk, tio = struct.unpack_from('<IIIII', b, off+268)
    types, _ = pool(b, off+to); keys, _ = pool(b, off+ko)
    p = off + hs
    p += pool(b, off+to)[1] + pool(b, off+ko)[1]
    while p < off + size:
        t, h, sz = struct.unpack_from('<HHI', b, p)
        if t == 0x201:
            tid, fl, res, ec, es = struct.unpack_from('<BBHII', b, p+8)
            csize = struct.unpack_from('<I', b, p+20)[0]; assert h == 20 + csize
            for ei in range(ec):
                eo = struct.unpack_from('<I', b, p+h+4*ei)[0]
                if eo == 0xFFFFFFFF: continue
                esz, efl, key = struct.unpack_from('<HHI', b, p+es+eo)
                vs, r0, dt, data = struct.unpack_from('<HBBI', b, p+es+eo+esz)
                print(f'res 0x{pid:02x}{tid:02x}{ei:04x} {types[tid-1]}/{keys[key]} -> {g[data]} (pkg {name})')
        p += sz
    assert p == off + size
axml(open(sys.argv[1], 'rb').read()); arsc(open(sys.argv[2], 'rb').read())
