#!/usr/bin/env python3
"""Tiny deferred-shading software rasterizer for the low-poly venue preview pictures.
Outputs RGB565 (Bayer-dithered) arrays for the game plus PNG previews."""
import numpy as np, math, sys, os
from PIL import Image

RW, RH = 640, 400          # render size (2x supersampled)
OW, OH = 320, 200          # output size

def hsh(a, b):
    return np.modf(np.abs(np.sin(a * 127.1 + b * 311.7) * 43758.5453))[0]

def norm(v):
    v = np.asarray(v, float); return v / np.linalg.norm(v)

class Scene:
    def __init__(self):
        self.tris = []   # (p0,p1,p2,mat)
        self.mats = []
        self.lights = []
        self.ambient = np.array([.18, .17, .2])
    def mat(self, albedo=None, emit=None, shine=0.0):
        self.mats.append(dict(albedo=albedo, emit=emit, shine=shine)); return len(self.mats) - 1
    def tri(self, a, b, c, m): self.tris.append((np.array(a, float), np.array(b, float), np.array(c, float), m))
    def quad(self, a, b, c, d, m): self.tri(a, b, c, m); self.tri(a, c, d, m)
    def box(self, mn, mx, m, mtop=None, skip=()):
        x0, y0, z0 = mn; x1, y1, z1 = mx
        P = lambda x, y, z: (x, y, z)
        if 'top' not in skip: self.quad(P(x0,y1,z0),P(x1,y1,z0),P(x1,y1,z1),P(x0,y1,z1), mtop if mtop is not None else m)
        if 'bottom' not in skip: self.quad(P(x0,y0,z0),P(x0,y0,z1),P(x1,y0,z1),P(x1,y0,z0), m)
        self.quad(P(x0,y0,z0),P(x1,y0,z0),P(x1,y1,z0),P(x0,y1,z0), m)
        self.quad(P(x0,y0,z1),P(x0,y1,z1),P(x1,y1,z1),P(x1,y0,z1), m)
        self.quad(P(x0,y0,z0),P(x0,y1,z0),P(x0,y1,z1),P(x0,y0,z1), m)
        self.quad(P(x1,y0,z0),P(x1,y0,z1),P(x1,y1,z1),P(x1,y1,z0), m)
    def cyl(self, c, rx, rz, y0, y1, n, mside, mtop=None, mbot=None, rtop=None):
        cx, cz = c
        k = 1 if rtop is None else rtop
        pts = [(math.cos(2*math.pi*i/n), math.sin(2*math.pi*i/n)) for i in range(n)]
        for i in range(n):
            a, b = pts[i], pts[(i+1) % n]
            self.quad((cx+a[0]*rx, y0, cz+a[1]*rz), (cx+b[0]*rx, y0, cz+b[1]*rz),
                      (cx+b[0]*rx*k, y1, cz+b[1]*rz*k), (cx+a[0]*rx*k, y1, cz+a[1]*rz*k), mside)
            if mtop is not None: self.tri((cx, y1, cz), (cx+b[0]*rx*k, y1, cz+b[1]*rz*k), (cx+a[0]*rx*k, y1, cz+a[1]*rz*k), mtop)
            if mbot is not None: self.tri((cx, y0, cz), (cx+a[0]*rx, y0, cz+a[1]*rz), (cx+b[0]*rx, y0, cz+b[1]*rz), mbot)
    def ring(self, c, r0x, r0z, r1x, r1z, y, n, m):
        cx, cz = c
        for i in range(n):
            a = 2*math.pi*i/n; b = 2*math.pi*(i+1)/n
            ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
            self.quad((cx+ca*r0x, y, cz+sa*r0z), (cx+ca*r1x, y, cz+sa*r1z), (cx+cb*r1x, y, cz+sb*r1z), (cx+cb*r0x, y, cz+sb*r0z), m)
    def disc_v(self, c, r, axis_u, axis_v, n, m):
        c = np.array(c, float); u = np.array(axis_u, float); v = np.array(axis_v, float)
        for i in range(n):
            a = 2*math.pi*i/n; b = 2*math.pi*(i+1)/n
            self.tri(c, c + r*(math.cos(a)*u + math.sin(a)*v), c + r*(math.cos(b)*u + math.sin(b)*v), m)
    def light(self, pos, col, power, rng=4.0):
        self.lights.append((np.array(pos, float), np.array(col, float) * power, rng))

    # ---------------- rendering ----------------
    def render(self, cam, look, fov=60.0, exposure=1.25, grade=(1.04, 1.0, .94)):
        cam = np.array(cam, float); fwd = norm(np.array(look, float) - cam)
        right = norm(np.cross(fwd, [0, 1, 0])); up = np.cross(right, fwd)
        Rm = np.stack([right, up, fwd])
        f = (RW / 2) / math.tan(math.radians(fov) / 2)
        zb = np.full((RH, RW), np.inf); pos = np.zeros((RH, RW, 3)); nrm = np.zeros((RH, RW, 3)); mid = np.full((RH, RW), -1, int)
        ys, xs = np.mgrid[0:RH, 0:RW]; px = xs + .5; py = ys + .5
        near = 0.05
        for (a, b, c, m) in self.tris:
            n = np.cross(b - a, c - a); ln = np.linalg.norm(n)
            if ln < 1e-12: continue
            n = n / ln
            if np.dot(n, cam - a) < 0: n = -n
            poly = [(p, Rm @ (p - cam)) for p in (a, b, c)]
            # clip against near plane
            out = []
            for i in range(len(poly)):
                (pw, pc), (qw, qc) = poly[i], poly[(i+1) % len(poly)]
                ina, inb = pc[2] > near, qc[2] > near
                if ina: out.append((pw, pc))
                if ina != inb:
                    t = (near - pc[2]) / (qc[2] - pc[2])
                    out.append((pw + (qw - pw) * t, pc + (qc - pc) * t))
            if len(out) < 3: continue
            for k in range(1, len(out) - 1):
                V = [out[0], out[k], out[k+1]]
                sx = [RW/2 + f * v[1][0] / v[1][2] for v in V]; sy = [RH/2 - f * v[1][1] / v[1][2] for v in V]
                x0 = max(int(math.floor(min(sx))), 0); x1 = min(int(math.ceil(max(sx))), RW)
                y0 = max(int(math.floor(min(sy))), 0); y1 = min(int(math.ceil(max(sy))), RH)
                if x0 >= x1 or y0 >= y1: continue
                area = (sx[1]-sx[0])*(sy[2]-sy[0]) - (sy[1]-sy[0])*(sx[2]-sx[0])
                if abs(area) < 1e-9: continue
                X = px[y0:y1, x0:x1]; Y = py[y0:y1, x0:x1]
                w0 = ((sx[1]-X)*(sy[2]-Y) - (sy[1]-Y)*(sx[2]-X)) / area
                w1 = ((sx[2]-X)*(sy[0]-Y) - (sy[2]-Y)*(sx[0]-X)) / area
                w2 = 1 - w0 - w1
                inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
                if not inside.any(): continue
                iz = w0 / V[0][1][2] + w1 / V[1][1][2] + w2 / V[2][1][2]
                z = 1 / np.where(iz > 0, iz, 1e-9)
                zsub = zb[y0:y1, x0:x1]
                upd = inside & (z < zsub)
                if not upd.any(): continue
                Pw = (w0[..., None] * V[0][0] / V[0][1][2] + w1[..., None] * V[1][0] / V[1][1][2] + w2[..., None] * V[2][0] / V[2][1][2]) * z[..., None]
                zsub[upd] = z[upd]
                pos[y0:y1, x0:x1][upd] = Pw[upd]
                nrm[y0:y1, x0:x1][upd] = n
                mid[y0:y1, x0:x1][upd] = m
        # shading
        img = np.zeros((RH, RW, 3))
        for m, M in enumerate(self.mats):
            sel = mid == m
            if not sel.any(): continue
            P = pos[sel]; N = nrm[sel]
            if M['emit'] is not None:
                e = M['emit'](P, N) if callable(M['emit']) else np.broadcast_to(np.array(M['emit'], float), P.shape)
                img[sel] = e; continue
            alb = M['albedo'](P, N) if callable(M['albedo']) else np.broadcast_to(np.array(M['albedo'], float), P.shape)
            lit = np.broadcast_to(self.ambient, P.shape).copy()
            # hemisphere-ish: upward faces a touch brighter
            lit *= (0.85 + 0.15 * N[:, 1:2])
            for (lp, lc, rng) in self.lights:
                L = lp - P; d2 = (L * L).sum(1, keepdims=True); d = np.sqrt(d2); L = L / d
                ndl = np.clip((N * L).sum(1, keepdims=True), 0, 1)
                att = 1 / (1 + d2 / (rng * rng) * 4)
                lit += lc * ndl * att
                if M['shine'] > 0:
                    V = cam - P; V = V / np.linalg.norm(V, axis=1, keepdims=True)
                    Hh = L + V; Hh = Hh / np.linalg.norm(Hh, axis=1, keepdims=True)
                    lit += lc * M['shine'] * np.clip((N * Hh).sum(1, keepdims=True), 0, 1) ** 24 * att
            img[sel] = alb * lit
        img = 1 - np.exp(-img * exposure)
        img *= np.array(grade)
        # gentle vignette
        vy, vx = np.mgrid[0:RH, 0:RW]
        vd = ((vx - RW/2) / (RW/2)) ** 2 + ((vy - RH/2) / (RH/2)) ** 2
        img *= (1 - 0.22 * vd)[..., None]
        img = np.clip(img, 0, 1)
        img[mid < 0] = (0.02, 0.02, 0.04)
        return img

# ---------------- procedural textures ----------------
def plane_uv(P, N):
    ax = np.abs(N).argmax(1)
    u = np.where(ax == 0, P[:, 2], P[:, 0]); v = np.where(ax == 1, P[:, 2], P[:, 1])
    return u, v
def C(*c): return np.array(c, float)
def brick(base, mortar=C(.55, .52, .48)):
    def f(P, N):
        u, v = plane_uv(P, N); bw, bh = .26, .085
        row = np.floor(v / bh); u2 = u + (row % 2) * bw / 2; col = np.floor(u2 / bw)
        fu = (u2 / bw) % 1 * bw; fv = (v / bh) % 1 * bh
        h = hsh(row, col)[:, None]
        c = base * (0.78 + 0.38 * h)
        m = ((fu < .014) | (fv < .012))[:, None]
        return np.where(m, mortar, c)
    return f
def planks(base, w=.16, dark=.55, axis_swap=False):
    def f(P, N):
        u, v = plane_uv(P, N)
        if axis_swap: u, v = v, u
        b = np.floor(v / w); off = hsh(b, 3.0) * 2.0
        seg = np.floor((u + off) / 1.6)
        h = hsh(b, seg)[:, None]
        grain = (np.sin((u + off) * 23 + h[:, 0] * 30) * .04)[:, None]
        c = base * (0.82 + 0.3 * h + grain)
        seam = ((v / w) % 1 < .045) | (((u + off) / 1.6) % 1 < .006)
        return np.where(seam[:, None], c * dark, c)
    return f
def checker(c1, c2, s=.5):
    def f(P, N):
        u, v = plane_uv(P, N)
        k = ((np.floor(u / s) + np.floor(v / s)) % 2)[:, None]
        n = (hsh(np.floor(u / s), np.floor(v / s)) * .08)[:, None]
        return np.where(k > 0, c1, c2) * (0.95 + n)
    return f
def carpet(c1, c2, c3, s=.6):
    def f(P, N):
        u, v = plane_uv(P, N)
        fu = (u / s) % 1 - .5; fv = (v / s) % 1 - .5
        d = np.abs(fu) + np.abs(fv)
        r = np.sqrt(fu * fu + fv * fv)
        c = np.where((d < .22)[:, None], c2, c1)
        c = np.where(((r > .36) & (r < .42))[:, None], c3, c)
        c = np.where((d < .08)[:, None], c3, c)
        return c
    return f
def stripes(c1, c2, w=.18):
    def f(P, N):
        u, v = plane_uv(P, N)
        return np.where(((u / w) % 2 < 1)[:, None], c1, c2)
    return f
def wainscot(lower, upper, h=1.0, rail=C(.35, .22, .12)):
    def f(P, N):
        lo = lower(P, N) if callable(lower) else np.broadcast_to(lower, P.shape)
        up = upper(P, N) if callable(upper) else np.broadcast_to(upper, P.shape)
        y = P[:, 1:2]
        c = np.where(y < h, lo, up)
        return np.where((np.abs(y - h) < .04), rail, c)
    return f
def felt_tex(c):
    def f(P, N):
        r = np.sqrt((P[:, 0] / 1.2) ** 2 + (P[:, 2] / .75) ** 2)[:, None]
        n = hsh(np.floor(P[:, 0] * 60), np.floor(P[:, 2] * 60))[:, None] * .06
        return c * (1.08 - .25 * r * r + n)
    return f
def shadowed(fn, cx=0, cz=0, rx=1.5, rz=1.05, amt=.55):
    def f(P, N):
        c = fn(P, N) if callable(fn) else np.broadcast_to(fn, P.shape).copy()
        r = np.sqrt(((P[:, 0] - cx) / rx) ** 2 + ((P[:, 2] - cz) / rz) ** 2)
        s = 1 - amt * np.clip(1.2 - r, 0, 1)
        return c * s[:, None]
    return f

# window views (emissive), local uv 0..1
def local_uv(o, ex, ey):
    o = np.array(o, float); ex = np.array(ex, float); ey = np.array(ey, float)
    def g(P):
        d = P - o
        return (d @ ex) / (ex @ ex), (d @ ey) / (ey @ ey)
    return g
def view_sunset(uvf, seed=0):
    def f(P, N):
        u, v = uvf(P)
        sky = np.stack([.95 - .35 * v, .55 - .25 * v + .05, .45 + .25 * v], 1)
        sun = (np.sqrt((u - .62) ** 2 * 3 + (v - .5) ** 2 * 6) < .09)[:, None]
        sky = np.where(sun, C(1.4, 1.2, .8), sky)
        sea = np.stack([.18 + .2 * (v < .42) * (np.sin(u * 90 + v * 300) > .85) + .1 * v, .28 + .25 * v, .48 + .2 * v], 1)
        c = np.where((v < .42)[:, None], sea, sky)
        return c * 1.25
    return f
def view_desert(uvf):
    def f(P, N):
        u, v = uvf(P)
        sky = np.stack([1.0 - .25 * v, .72 - .2 * v, .45 + .3 * v], 1)
        mesa = .38 + .16 * ((u > .15) & (u < .42)) + .1 * ((u > .62) & (u < .78)) + .02 * np.sin(u * 20)
        land = np.where((v < mesa)[:, None], C(.62, .34, .2), sky)
        sand = (v < .3)[:, None]
        land = np.where(sand, C(.85, .6, .36) * (0.9 + .1 * np.sin(u * 30)[:, None]), land)
        cact = (((np.abs(u - .3) < .018) & (v < .5) & (v > .2)) | ((np.abs(u - .27) < .012) & (v > .36) & (v < .44)) |
                ((np.abs(u - .245) < .01) & (v > .4) & (v < .48)) | ((np.abs(u - .82) < .014) & (v < .42) & (v > .2)))[:, None]
        land = np.where(cact, C(.16, .3, .14), land)
        return land * 1.2
    return f
def view_city(uvf):
    def f(P, N):
        u, v = uvf(P)
        sky = np.stack([.06 + .08 * (1 - v), .08 + .1 * (1 - v), .2 + .22 * (1 - v)], 1)
        col = np.floor(u * 22); hgt = .18 + .62 * hsh(col, 1.0) ** 1.5
        bld = (v < hgt)[:, None]
        wx = (u * 22 * 4) % 1; wy = (v * 40) % 1
        lit = (hsh(np.floor(u * 88), np.floor(v * 40)) > .55) & (wx > .3) & (wy > .35)
        b = np.where(lit[:, None], C(1.1, .85, .45), C(.05, .06, .1) + .03 * hsh(col, 2.0)[:, None])
        c = np.where(bld, b, sky)
        star = (hsh(np.floor(u * 200), np.floor(v * 120)) > .995) & (v > .7)
        return np.where(star[:, None], C(1, 1, 1), c) * 1.1
    return f
def view_water(uvf):
    def f(P, N):
        u, v = uvf(P)
        sky = np.stack([.55 + .3 * v, .75 + .15 * v, .95 + 0 * v], 1)
        sea = np.stack([.12 + 0 * v, .35 + .3 * v, .5 + .3 * v], 1) * (1 + .15 * (np.sin(u * 40 + v * 90) > .7)[:, None])
        shore = ((v > .44) & (v < .5 + .03 * np.sin(u * 9)))[:, None]
        c = np.where((v < .45)[:, None], sea, sky)
        return np.where(shore, C(.25, .45, .2), c) * 1.15
    return f
def view_screen(c1, c2):
    def f(P, N):
        y = P[:, 1:2]
        t = np.clip((y - 1.0) / 2.0, 0, 1)
        return c1 * (1 - t) + c2 * t
    return f

# ---------------- props ----------------
def poker_table(S, felt, rail, wood, cx=0.0, cz=0.0, rx=1.25, rz=.78, chips=True):
    S.cyl((cx, cz), rx, rz, .80, .80, 32, felt, mtop=felt)
    S.ring((cx, cz), rx, rz, rx + .14, rz + .14, .845, 32, rail)
    S.cyl((cx, cz), rx + .14, rz + .14, .72, .845, 32, rail)
    S.cyl((cx, cz), rx, rz, .80, .845, 32, rail)
    S.cyl((cx, cz), rx + .1, rz + .1, .66, .72, 24, wood, mbot=wood)
    S.box((cx - .22, 0, cz - .22), (cx + .22, .66, cz + .22), wood)
    S.cyl((cx, cz), .55, .4, 0, .04, 16, wood, mtop=wood)
    if chips:
        red = S.mat(C(.75, .12, .12), shine=.3); blue = S.mat(C(.15, .25, .7), shine=.3); white = S.mat(C(.9, .9, .88))
        for (x, z, m, h) in [(-.35, .25, red, .06), (-.25, .3, blue, .04), (.4, -.2, red, .05), (.5, -.12, white, .03), (.0, .38, blue, .05)]:
            S.cyl((cx + x, cz + z), .045, .045, .8, .8 + h, 10, m, mtop=m)
        card = S.mat(C(.95, .95, .93))
        for i in range(3):
            x = cx - .2 + i * .14
            S.quad((x, .803, cz - .05), (x + .1, .803, cz - .05), (x + .1, .803, cz + .09), (x, .803, cz + .09), card)
def chair(S, x, z, ang, mat, mseat=None):
    ca, sa = math.cos(ang), math.sin(ang)
    def P(lx, y, lz): return (x + lx * ca - lz * sa, y, z + lx * sa + lz * ca)
    ms = mseat if mseat is not None else mat
    def lbox(a, b, m):
        (ax, ay, az), (bx, by, bz) = a, b
        pts = [P(ax, ay, az), P(bx, ay, az), P(bx, ay, bz), P(ax, ay, bz)]
        top = [P(ax, by, az), P(bx, by, az), P(bx, by, bz), P(ax, by, bz)]
        S.quad(*top[::-1], m); S.quad(*pts, m)
        for i in range(4):
            S.quad(pts[i], pts[(i + 1) % 4], top[(i + 1) % 4], top[i], m)
    lbox((-.22, .42, -.22), (.22, .5, .22), ms)
    lbox((-.22, .5, .17), (.22, 1.0, .23), ms)
    for lx, lz in [(-.19, -.19), (.19, -.19), (-.19, .19), (.19, .19)]:
        lbox((lx - .025, 0, lz - .025), (lx + .025, .42, lz + .025), mat)
def chairs_around(S, mat, mseat=None, n=7, rx=1.75, rz=1.25, skip=()):
    for i in range(n):
        if i in skip: continue
        a = 2 * math.pi * i / n + .3
        x, z = math.cos(a) * rx, math.sin(a) * rz
        chair(S, x, z, math.atan2(-z, -x) + math.pi / 2, mat, mseat)
def hanging_lamp(S, x, z, y, shade, bulb, col, power, rng=3.5, r=.35):
    S.cyl((x, z), r, r, y, y + .28, 14, shade, rtop=.35)
    S.cyl((x, z), r * .5, r * .5, y - .02, y, 10, bulb, mbot=bulb)
    S.box((x - .01, y + .28, z - .01), (x + .01, 3.0, z + .01), shade)
    S.light((x, y - .1, z), col, power, rng)
def room(S, w, d, h, floor, walls, ceil, skip=()):
    x0, x1, z0, z1 = -w / 2, w / 2, -d / 2, d / 2
    S.quad((x0, 0, z0), (x0, 0, z1), (x1, 0, z1), (x1, 0, z0), floor)
    S.quad((x0, h, z0), (x1, h, z0), (x1, h, z1), (x0, h, z1), ceil)
    if 'back' not in skip: S.quad((x0, 0, z0), (x1, 0, z0), (x1, h, z0), (x0, h, z0), walls)
    if 'left' not in skip: S.quad((x0, 0, z0), (x0, h, z0), (x0, h, z1), (x0, 0, z1), walls)
    if 'right' not in skip: S.quad((x1, 0, z0), (x1, 0, z1), (x1, h, z1), (x1, h, z0), walls)
    if 'front' not in skip: S.quad((x0, 0, z1), (x0, h, z1), (x1, h, z1), (x1, 0, z1), walls)
def window_back(S, x0, x1, y0, y1, z, view, frame, n=1):
    o = (x0, y0, z + .01); ex = (x1 - x0, 0, 0); ey = (0, y1 - y0, 0)
    m = S.mat(emit=view(local_uv(o, ex, ey)))
    S.quad((x0, y0, z + .01), (x1, y0, z + .01), (x1, y1, z + .01), (x0, y1, z + .01), m)
    t = .06
    S.box((x0 - t, y0 - t, z), (x1 + t, y0, z + .08), frame); S.box((x0 - t, y1, z), (x1 + t, y1 + t, z + .08), frame)
    S.box((x0 - t, y0, z), (x0, y1, z + .08), frame); S.box((x1, y0, z), (x1 + t, y1, z + .08), frame)
    for i in range(1, n):
        xm = x0 + (x1 - x0) * i / n
        S.box((xm - t / 2, y0, z), (xm + t / 2, y1, z + .07), frame)
def window_left(S, z0, z1, y0, y1, x, view, frame, n=1):
    o = (x + .01, y0, z1); ex = (0, 0, z0 - z1); ey = (0, y1 - y0, 0)
    m = S.mat(emit=view(local_uv(o, ex, ey)))
    S.quad((x + .01, y0, z0), (x + .01, y1, z0), (x + .01, y1, z1), (x + .01, y0, z1), m)
    t = .06
    S.box((x, y0 - t, z0 - t), (x + .08, y0, z1 + t), frame); S.box((x, y1, z0 - t), (x + .08, y1 + t, z1 + t), frame)
    S.box((x, y0, z0 - t), (x + .08, y1, z0), frame); S.box((x, y0, z1), (x + .08, y1, z1 + t), frame)
    for i in range(1, n):
        zm = z0 + (z1 - z0) * i / n
        S.box((x, y0, zm - t / 2), (x + .07, y1, zm + t / 2), frame)
def sofa(S, x0, z0, x1, z1, m, back='z0'):
    S.box((x0, 0, z0), (x1, .45, z1), m)
    if back == 'z0': S.box((x0, .45, z0), (x1, .9, z0 + .22), m)
    elif back == 'x0': S.box((x0, .45, z0), (x0 + .22, .9, z1), m)
    if back == 'z0':
        S.box((x0, .45, z0), (x0 + .18, .65, z1), m); S.box((x1 - .18, .45, z0), (x1, .65, z1), m)
    else:
        S.box((x0, .45, z0), (x1, .65, z0 + .18), m); S.box((x0, .45, z1 - .18), (x1, .65, z1), m)

# ---------------- the eight venues ----------------
CAM = ((3.1, 1.75, 3.3), (-.3, .55, -.5))

def v_backroom():
    S = Scene(); S.ambient = C(.10, .09, .1)
    room(S, 8, 8, 3, S.mat(shadowed(planks(C(.32, .22, .15), w=.2))), S.mat(brick(C(.52, .24, .17))), S.mat(C(.12, .1, .1)))
    poker_table(S, S.mat(felt_tex(C(.12, .45, .22))), S.mat(C(.12, .08, .07), shine=.4), S.mat(planks(C(.3, .18, .1))))
    chairs_around(S, S.mat(C(.22, .14, .09)), S.mat(C(.45, .12, .1)), skip=(1,))
    crate = S.mat(planks(C(.55, .4, .22), w=.12, axis_swap=True))
    S.box((-3.9, 0, -3.9), (-3.1, .8, -3.1), crate); S.box((-3.85, .8, -3.85), (-3.25, 1.45, -3.25), crate); S.box((-3.0, 0, -3.9), (-2.3, .7, -3.2), crate)
    S.box((2.6, 0, -3.95), (3.9, 2.2, -3.7), S.mat(C(.25, .27, .3), shine=.2))
    S.box((2.7, .1, -3.7), (3.8, 2.1, -3.69), S.mat(C(.33, .35, .38), shine=.3))
    poster = S.mat(C(.85, .78, .55)); S.quad((-1.2, 1.4, -3.98), (-.4, 1.4, -3.98), (-.4, 2.4, -3.98), (-1.2, 2.4, -3.98), poster)
    hanging_lamp(S, 0, 0, 1.9, S.mat(C(.15, .35, .2), shine=.5), S.mat(emit=C(1.6, 1.4, .9)), C(1.0, .82, .55), 4.2, rng=2.4)
    S.light((-3, 2.5, -3), C(.4, .45, .7), .5, 3)
    return S.render(*CAM, exposure=1.3)

def v_riverboat():
    S = Scene(); S.ambient = C(.16, .14, .13)
    wall = S.mat(wainscot(planks(C(.42, .24, .12), w=.14, axis_swap=True), C(.6, .2, .18), 1.1, C(.75, .58, .25)))
    room(S, 8, 8, 2.8, S.mat(shadowed(carpet(C(.42, .08, .1), C(.6, .45, .2), C(.25, .05, .08), .7))), wall, S.mat(planks(C(.4, .26, .14), w=.25)))
    for x in (-2.4, -.4, 1.6):
        c = (x, 1.6, -3.98); m = S.mat(emit=view_water(local_uv((x - .4, 1.2, -3.97), (.8, 0, 0), (0, .8, 0))))
        S.disc_v((x, 1.6, -3.97), .36, (1, 0, 0), (0, 1, 0), 18, m)
        brass = S.mat(C(.85, .62, .25), shine=.8)
        for i in range(18):
            a = 2 * math.pi * i / 18; b = 2 * math.pi * (i + 1) / 18
            S.quad((x + .36 * math.cos(a), 1.6 + .36 * math.sin(a), -3.96), (x + .45 * math.cos(a), 1.6 + .45 * math.sin(a), -3.96),
                   (x + .45 * math.cos(b), 1.6 + .45 * math.sin(b), -3.96), (x + .36 * math.cos(b), 1.6 + .36 * math.sin(b), -3.96), brass)
        S.light((x, 1.6, -3.4), C(.5, .65, .9), .6, 2.5)
    for z in (-2.2, .2):
        m = S.mat(emit=view_water(local_uv((-3.97, 1.2, z + .4), (0, 0, -.8), (0, .8, 0))))
        S.disc_v((-3.97, 1.6, z), .36, (0, 0, 1), (0, 1, 0), 18, m)
    poker_table(S, S.mat(felt_tex(C(.1, .42, .3))), S.mat(C(.35, .12, .08), shine=.5), S.mat(planks(C(.4, .22, .1))))
    chairs_around(S, S.mat(C(.3, .17, .08)), S.mat(C(.55, .1, .12)), skip=(1,))
    S.box((-3.95, 0, 1.2), (-3.3, 1.0, 3.9), S.mat(planks(C(.45, .27, .12), w=.1)))
    hanging_lamp(S, 0, 0, 2.0, S.mat(C(.85, .65, .3), shine=.8), S.mat(emit=C(1.6, 1.3, .8)), C(1.0, .78, .5), 3.5, rng=2.6)
    S.light((2.5, 2.2, -2.5), C(1.0, .8, .5), 1.0, 3)
    return S.render(*CAM)

def v_saloon():
    S = Scene(); S.ambient = C(.2, .15, .11)
    room(S, 8, 8, 3.2, S.mat(shadowed(planks(C(.5, .33, .18), w=.18))), S.mat(planks(C(.55, .34, .17), w=.2, axis_swap=True)), S.mat(planks(C(.35, .22, .12), w=.3)))
    frame = S.mat(C(.3, .18, .08))
    window_back(S, -2.6, -.6, 1.0, 2.4, -4, view_desert, frame, n=2)
    window_left(S, -2.4, -.2, 1.0, 2.4, -4, view_desert, frame, n=2)
    S.light((-1.6, 1.8, -3.2), C(1.0, .7, .4), 1.6, 3.5); S.light((-3.2, 1.8, -1.3), C(1.0, .7, .4), 1.2, 3.0)
    bar = S.mat(planks(C(.45, .25, .1), w=.12)); top = S.mat(C(.3, .15, .06), shine=.6)
    S.box((1.2, 0, -3.3), (3.9, 1.1, -2.7), bar, mtop=top)
    S.box((1.0, 1.2, -3.98), (3.9, 1.25, -3.6), bar); S.box((1.0, 1.85, -3.98), (3.9, 1.9, -3.6), bar)
    glass = [S.mat(C(.2, .45, .2), shine=1.0), S.mat(C(.5, .3, .1), shine=1.0), S.mat(C(.6, .6, .6), shine=1.0)]
    for i in range(9):
        S.cyl((1.25 + i * .3, -3.78), .05, .05, 1.25, 1.55 + (i % 3) * .05, 8, glass[i % 3], mtop=glass[i % 3])
        S.cyl((1.4 + i * .28, -3.78), .045, .045, 1.9, 2.15, 8, glass[(i + 1) % 3], mtop=glass[(i + 1) % 3])
    poster = S.mat(C(.88, .8, .6))
    S.quad((.2, 1.3, -3.98), (.8, 1.3, -3.98), (.8, 2.1, -3.98), (.2, 2.1, -3.98), poster)
    poker_table(S, S.mat(felt_tex(C(.14, .4, .2))), S.mat(C(.25, .13, .06), shine=.3), S.mat(planks(C(.42, .25, .11))))
    chairs_around(S, S.mat(planks(C(.45, .28, .12))), skip=(1,))
    wheel = S.mat(C(.35, .2, .1))
    hanging_lamp(S, 0, 0, 2.2, S.mat(C(.25, .25, .22), shine=.4), S.mat(emit=C(1.6, 1.2, .7)), C(1.0, .72, .4), 3.0, rng=2.8)
    return S.render(*CAM, grade=(1.08, .98, .86))

def v_boardwalk():
    S = Scene(); S.ambient = C(.2, .19, .21)
    wall = S.mat(wainscot(C(.85, .85, .8), stripes(C(.62, .82, .74), C(.86, .92, .86), .16), 1.0, C(.95, .95, .92)))
    room(S, 8, 8, 3, S.mat(shadowed(checker(C(.9, .88, .82), C(.15, .3, .35), .45))), wall, S.mat(C(.9, .9, .88)))
    frame = S.mat(C(.95, .95, .95))
    window_back(S, -3.6, .6, .7, 2.6, -4, view_sunset, frame, n=4)
    window_left(S, -3.4, -.6, .7, 2.6, -4, view_sunset, frame, n=3)
    S.light((-1.6, 1.8, -3), C(1.0, .65, .5), 2.4, 4.0); S.light((-3, 1.8, -2), C(1.0, .6, .55), 1.4, 3)
    poker_table(S, S.mat(felt_tex(C(.1, .38, .35))), S.mat(C(.1, .15, .25), shine=.4), S.mat(C(.85, .85, .82)))
    chairs_around(S, S.mat(C(.9, .9, .88)), S.mat(C(.2, .5, .55)), skip=(1,))
    plant = S.mat(C(.18, .45, .2)); pot = S.mat(C(.75, .45, .3))
    S.cyl((3.3, -3.3), .25, .25, 0, .45, 10, pot, mtop=pot)
    for i in range(5):
        a = i * 1.25
        S.tri((3.3, .45, -3.3), (3.3 + .55 * math.cos(a), 1.3, -3.3 + .55 * math.sin(a)), (3.3 + .3 * math.cos(a + .5), 1.5, -3.3 + .3 * math.sin(a + .5)), plant)
    fan = S.mat(C(.9, .9, .9))
    for i in range(4):
        a = i * math.pi / 2 + .4
        S.quad((0, 2.6, 0), (.9 * math.cos(a), 2.6, .9 * math.sin(a)), (.9 * math.cos(a + .25), 2.6, .9 * math.sin(a + .25)), (0, 2.6, 0), fan)
    S.cyl((0, 0), .12, .12, 2.55, 3, 8, fan)
    S.light((0, 2.3, 0), C(1, .9, .8), 1.4, 3)
    return S.render(*CAM, grade=(1.05, .98, .98))

def v_casino():
    S = Scene(); S.ambient = C(.17, .12, .12)
    wall = S.mat(wainscot(planks(C(.4, .12, .1), w=.25, axis_swap=True), stripes(C(.7, .55, .3), C(.62, .45, .25), .12), 1.1, C(.9, .7, .3)))
    room(S, 9, 9, 3.4, S.mat(shadowed(carpet(C(.45, .05, .12), C(.85, .6, .15), C(.12, .2, .45), .55))), wall, S.mat(C(.35, .25, .18)))
    for i in range(5):
        x = -3.9 + i * .85
        body = S.mat(C(.75, .7, .72), shine=.8)
        S.box((x, 0, -4.45), (x + .7, 1.7, -3.85), body)
        scr = S.mat(emit=view_screen(C(.2, .3, 1.2), C(1.4, .5, 1.0)))
        S.quad((x + .1, 1.05, -3.84), (x + .6, 1.05, -3.84), (x + .6, 1.5, -3.84), (x + .1, 1.5, -3.84), scr)
        S.box((x + .05, 1.7, -4.4), (x + .65, 1.95, -3.9), S.mat(emit=C(1.3, .9, .3)))
        S.light((x + .35, 1.3, -3.4), C(.7, .5, 1.0), .35, 1.6)
    poker_table(S, S.mat(felt_tex(C(.1, .4, .2))), S.mat(C(.18, .05, .05), shine=.6), S.mat(C(.25, .1, .06)))
    chairs_around(S, S.mat(C(.8, .65, .3), shine=.6), S.mat(C(.5, .05, .08)), skip=(1,))
    gold = S.mat(C(.95, .75, .3), shine=1.0); crystal = S.mat(emit=C(1.6, 1.4, 1.0))
    S.cyl((0, 0), .6, .6, 2.55, 2.65, 16, gold, mbot=gold)
    for i in range(12):
        a = 2 * math.pi * i / 12
        x, z = .65 * math.cos(a), .65 * math.sin(a)
        S.box((x - .04, 2.35, z - .04), (x + .04, 2.55, z + .04), crystal)
    S.box((-.02, 2.65, -.02), (.02, 3.4, .02), gold)
    S.light((0, 2.2, 0), C(1.0, .85, .6), 3.6, 3.2)
    S.light((3, 2.6, 3), C(1.0, .7, .5), 1.0, 3)
    return S.render(*CAM, fov=62)

def v_penthouse():
    S = Scene(); S.ambient = C(.08, .09, .14)
    room(S, 9, 9, 3.2, S.mat(shadowed(planks(C(.22, .14, .1), w=.22), amt=.4)), S.mat(C(.55, .52, .5)), S.mat(C(.2, .2, .22)))
    frame = S.mat(C(.1, .1, .12), shine=.5)
    window_back(S, -4.4, 1.6, .15, 3.0, -4.5, view_city, frame, n=5)
    window_left(S, -4.4, .5, .15, 3.0, -4.5, view_city, frame, n=4)
    S.light((-1.5, 1.5, -3.5), C(.35, .4, .9), 1.3, 4.0); S.light((-3.5, 1.5, -1.5), C(.35, .4, .9), 1.0, 3.5)
    poker_table(S, S.mat(felt_tex(C(.12, .25, .45))), S.mat(C(.06, .06, .07), shine=.7), S.mat(C(.12, .12, .14), shine=.5))
    chairs_around(S, S.mat(C(.1, .1, .1), shine=.6), S.mat(C(.85, .82, .75)), skip=(1,))
    sofa(S, 1.8, -4.3, 4.3, -3.4, S.mat(C(.8, .76, .68)))
    lamp = S.mat(emit=C(1.6, 1.3, .9))
    S.cyl((3.8, -2.8), .03, .03, 0, 1.5, 6, S.mat(C(.2, .2, .2))); S.cyl((3.8, -2.8), .25, .25, 1.5, 1.8, 12, lamp, rtop=.7)
    S.light((3.8, 1.6, -2.8), C(1.0, .8, .55), 1.4, 2.5)
    S.light((0, 2.4, 0), C(1.0, .85, .65), 2.4, 2.4)
    rug = S.mat(C(.65, .6, .55)); S.quad((-2, .01, -1.6), (-2, .01, 1.6), (2, .01, 1.6), (2, .01, -1.6), S.mat(shadowed(C(.6, .56, .5))))
    return S.render(*CAM, exposure=1.35, grade=(.98, 1.0, 1.08))

def v_palace():
    S = Scene(); S.ambient = C(.22, .2, .18)
    wall = S.mat(wainscot(C(.82, .78, .7), stripes(C(.92, .88, .78), C(.88, .83, .72), .3), .9, C(.9, .72, .3)))
    room(S, 9, 9, 3.8, S.mat(shadowed(checker(C(.95, .94, .9), C(.25, .22, .22), .6), amt=.35)), wall, S.mat(C(.9, .85, .72)))
    gold = S.mat(C(.95, .75, .3), shine=1.0); marble = S.mat(C(.93, .92, .88), shine=.6)
    for x in (-3.0, -1.0, 1.0, 3.0):
        S.cyl((x, -4.1), .22, .22, 0, 3.8, 14, marble); S.box((x - .3, 0, -4.4), (x + .3, .3, -3.8), gold); S.box((x - .3, 3.5, -4.4), (x + .3, 3.8, -3.8), gold)
    for z in (-2.0, 0.0, 2.0):
        S.cyl((-4.1, z), .22, .22, 0, 3.8, 14, marble)
    curtain = S.mat(lambda P, N: C(.6, .06, .1) * (0.75 + .25 * np.sin(P[:, 0:1] * 25 + P[:, 2:3] * 25)))
    S.quad((-2.6, 0, -4.44), (-1.4, 0, -4.44), (-1.4, 3.6, -4.44), (-2.6, 3.6, -4.44), curtain)
    S.quad((1.4, 0, -4.44), (2.6, 0, -4.44), (2.6, 3.6, -4.44), (1.4, 3.6, -4.44), curtain)
    poker_table(S, S.mat(felt_tex(C(.38, .07, .12))), S.mat(C(.12, .05, .05), shine=.6), S.mat(C(.95, .75, .3), shine=.8))
    chairs_around(S, gold, S.mat(C(.5, .07, .12)), skip=(1,))
    crystal = S.mat(emit=C(1.7, 1.5, 1.1))
    for ring_r, yy, cnt in ((.75, 2.9, 14), (.45, 3.1, 10)):
        S.cyl((0, 0), ring_r, ring_r, yy, yy + .06, 16, gold)
        for i in range(cnt):
            a = 2 * math.pi * i / cnt; x, z = ring_r * math.cos(a), ring_r * math.sin(a)
            S.box((x - .035, yy - .2, z - .035), (x + .035, yy, z + .035), crystal)
    S.box((-.02, 3.1, -.02), (.02, 3.8, .02), gold)
    S.light((0, 2.6, 0), C(1.0, .88, .65), 4.0, 3.4)
    S.light((-3, 3, 3), C(1.0, .9, .75), 1.0, 4)
    return S.render((3.3, 1.8, 3.5), (-.3, .7, -.6), fov=62, exposure=1.2)

def v_championship():
    S = Scene(); S.ambient = C(.05, .05, .08)
    room(S, 12, 12, 5, S.mat(shadowed(C(.12, .12, .16), rx=2.2, rz=1.7, amt=-.6)), S.mat(C(.08, .08, .12)), S.mat(C(.03, .03, .05)))
    stage = S.mat(C(.15, .16, .22), shine=.5)
    S.cyl((0, 0), 2.6, 2.2, 0, .18, 28, stage, mtop=S.mat(lambda P, N: C(.2, .22, .35) * (1.2 - .3 * np.sqrt(P[:, 0:1] ** 2 + P[:, 2:3] ** 2) / 2.5)))
    S.ring((0, 0), 2.6, 2.2, 2.75, 2.35, .181, 28, S.mat(emit=C(.3, .6, 1.6)))
    # table raised on stage
    poker_table(S, S.mat(felt_tex(C(.1, .2, .45))), S.mat(C(.05, .05, .06), shine=.8), S.mat(C(.1, .1, .12)))
    chairs_around(S, S.mat(C(.1, .1, .12), shine=.6), S.mat(C(.15, .15, .18)), skip=(1,))
    scr = S.mat(emit=view_screen(C(.15, .35, 1.4), C(.5, .2, 1.2)))
    for x0 in (-4.5, -1.2, 2.1):
        S.quad((x0, 1.1, -5.95), (x0 + 2.6, 1.1, -5.95), (x0 + 2.6, 2.6, -5.95), (x0, 2.6, -5.95), scr)
        S.light((x0 + 1.3, 2.4, -5), C(.3, .4, 1.0), 1.0, 3.5)
    seat = S.mat(lambda P, N: C(.14, .12, .2) * (0.6 + .4 * hsh(np.floor(P[:, 0] * 2.5), np.floor(P[:, 1] * 3))[:, None]))
    for k in range(5):
        S.box((-5.95 + k * .0, 0, -5.9), (-5.95 + (5 - k) * .45, .35 + k * .35, 5.9), seat)
    spot = S.mat(emit=C(2.2, 2.1, 1.8))
    for (x, z) in ((-3, -3), (3, -3), (-3, 3)):
        S.cyl((x, z), .18, .18, 4.6, 4.9, 10, S.mat(C(.1, .1, .1)), mbot=spot)
    S.light((0, 3.6, 0), C(1.0, .95, .85), 6.0, 3.0)
    S.light((0, 2.0, 0), C(.4, .5, 1.0), 1.4, 2.2)
    return S.render((3.6, 1.9, 4.0), (-.4, .8, -1.2), fov=62, exposure=1.35)

VENUES = [v_backroom, v_riverboat, v_saloon, v_boardwalk, v_casino, v_penthouse, v_palace, v_championship]

BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - .5

def to565(img):
    small = img.reshape(OH, 2, OW, 2, 3).mean((1, 3))
    yy, xx = np.mgrid[0:OH, 0:OW]
    d = BAYER[yy % 4, xx % 4][..., None]
    r = np.clip(np.floor(small[..., 0:1] * 31 + .5 + d * .9), 0, 31)
    g = np.clip(np.floor(small[..., 1:2] * 63 + .5 + d * .9), 0, 63)
    b = np.clip(np.floor(small[..., 2:3] * 31 + .5 + d * .9), 0, 31)
    v = (r.astype(np.uint16) << 11) | (g.astype(np.uint16) << 5) | b.astype(np.uint16)
    prev = np.concatenate([r / 31, g / 63, b / 31], 2)
    return v[..., 0], prev

if __name__ == '__main__':
    out_h, prev_dir = sys.argv[1], sys.argv[2]
    which = [int(a) for a in sys.argv[3:]] or list(range(len(VENUES)))
    lines = ['#define VEN_W %d\n#define VEN_H %d' % (OW, OH)]
    for i in which:
        img = VENUES[i]()
        v, prev = to565(img)
        Image.fromarray((prev * 255).astype(np.uint8)).save(os.path.join(prev_dir, f'venue{i}.png'))
        if len(which) == len(VENUES):
            flat = v.flatten()
            lines.append(f'static const unsigned short VEN{i}[{OW*OH}] = {{')
            for k in range(0, len(flat), 40):
                lines.append(','.join(str(int(x)) for x in flat[k:k+40]) + ',')
            lines.append('};')
        print('rendered', i, flush=True)
    if len(which) == len(VENUES):
        lines.append('static const unsigned short *VEN_IMG[8] = { VEN0, VEN1, VEN2, VEN3, VEN4, VEN5, VEN6, VEN7 };')
        open(out_h, 'w').write('\n'.join(lines) + '\n')
