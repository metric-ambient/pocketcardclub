/* Software renderer: anti-aliased shapes, images and scaled font atlases. Pixels are RGBA8888 in memory. */
#include "gamedata_meta.h"
/* the big tables (glyph bitmaps, venue pictures) come from assets/gamedata.bin at startup,
   so the APK carries them once instead of once per CPU type */
static u8 *gdBuf;
static u32 gd_u32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static int gamedata_load(const u8 *b, long n) {
    if (gdBuf) return 1;
    if (n < 12 || gd_u32(b) != GD_MAGIC || gd_u32(b + 4) != GD_VERSION || gd_u32(b + 8) != GD_CHUNKS) return 0;
    for (int i = 0; i < GD_CHUNKS; i++) { u32 o = gd_u32(b + 12 + 8 * i), l = gd_u32(b + 16 + 8 * i); if (o + l > (u32)n || (o & 15)) return 0; }
    gdBuf = (u8 *)malloc(n);   /* own, aligned copy that lives for the whole run */
    if (!gdBuf) return 0;
    memcpy(gdBuf, b, n);
    for (int i = 0; i < 4; i++) FONT_BITS[i] = gdBuf + gd_u32(gdBuf + 12 + 8 * i);
    for (int i = 0; i < GD_NVEN; i++) VEN_IMG[i] = (const unsigned short *)(gdBuf + gd_u32(gdBuf + 12 + 8 * (4 + i)));
    return 1;
}

static u32 *fb; static int FW, FH;
static int clx0, cly0, clx1, cly1;

#define RGB(r, g, b) (0xFF000000u | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))
#define HEX(h) RGB(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255)

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float fminf_(float a, float b) { return a < b ? a : b; }
static inline float fmaxf_(float a, float b) { return a > b ? a : b; }
static inline float fclamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float fabs_(float v) { return v < 0 ? -v : v; }
static inline float fsqrt(float v) { return __builtin_sqrtf(v); }
static inline int ifloor(float v) { int i = (int)v; return (v < (float)i) ? i - 1 : i; }
static inline int iceil(float v) { int i = (int)v; return (v > (float)i) ? i + 1 : i; }
static inline int iround(float v) { return ifloor(v + 0.5f); }
static float fsin(float x) { /* range-reduced polynomial, plenty for animation */
    const float TP = 6.2831853f;
    x -= TP * (float)ifloor(x / TP + .5f);
    float x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}
static float fcos(float x) { return fsin(x + 1.5707963f); }
static float ease_out(float t) { t = fclamp(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }

static float fatan2(float y, float x) {
    float ax = fabs_(x), ay = fabs_(y), mx = fmaxf_(ax, ay), mn = fminf_(ax, ay);
    if (mx == 0) return 0;
    float a = mn / mx, s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0) r = 3.14159274f - r;
    if (y < 0) r = -r;
    return r;
}

static void set_clip(int x0, int y0, int x1, int y1) { clx0 = imax(0, x0); cly0 = imax(0, y0); clx1 = imin(FW, x1); cly1 = imin(FH, y1); }
static void reset_clip(void) { set_clip(0, 0, FW, FH); }

static inline u32 lerpc(u32 a, u32 b, float t) {
    if (t <= 0) return a; if (t >= 1) return b;
    int it = (int)(t * 256);
    u32 r = ((a & 255) * (256 - it) + (b & 255) * it) >> 8;
    u32 g = (((a >> 8) & 255) * (256 - it) + ((b >> 8) & 255) * it) >> 8;
    u32 bb = (((a >> 16) & 255) * (256 - it) + ((b >> 16) & 255) * it) >> 8;
    return 0xFF000000u | (bb << 16) | (g << 8) | r;
}
static inline u32 scalec(u32 a, float k) {
    int r = (int)((a & 255) * k), g = (int)(((a >> 8) & 255) * k), b = (int)(((a >> 16) & 255) * k);
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    return RGB(r, g, b);
}
static inline void blendpx(u32 *p, u32 c, int a) {
    if (a <= 0) return;
    if (a >= 255) { *p = c; return; }
    u32 d = *p;
    u32 rb = ((c & 0xFF00FF) * a + (d & 0xFF00FF) * (255 - a)) >> 8 & 0xFF00FF;
    u32 g = ((c & 0x00FF00) * a + (d & 0x00FF00) * (255 - a)) >> 8 & 0x00FF00;
    *p = 0xFF000000u | rb | g;
}

static void fill_rect(int x0, int y0, int x1, int y1, u32 c) {
    x0 = imax(x0, clx0); y0 = imax(y0, cly0); x1 = imin(x1, clx1); y1 = imin(y1, cly1);
    for (int y = y0; y < y1; y++) { u32 *p = fb + (size_t)y * FW; for (int x = x0; x < x1; x++) p[x] = c; }
}
static void shade_rect(int x0, int y0, int x1, int y1, u32 c, float a) {
    int ia = (int)(a * 255);
    x0 = imax(x0, clx0); y0 = imax(y0, cly0); x1 = imin(x1, clx1); y1 = imin(y1, cly1);
    for (int y = y0; y < y1; y++) { u32 *p = fb + (size_t)y * FW; for (int x = x0; x < x1; x++) blendpx(p + x, c, ia); }
}
static void vgrad_rect(int x0, int y0, int x1, int y1, u32 ct, u32 cb) {
    int h = y1 - y0; if (h <= 0) return;
    int ya = imax(y0, cly0), yb = imin(y1, cly1), xa = imax(x0, clx0), xb = imin(x1, clx1);
    for (int y = ya; y < yb; y++) {
        u32 c = lerpc(ct, cb, (y - y0 + 0.5f) / h);
        u32 *p = fb + (size_t)y * FW; for (int x = xa; x < xb; x++) p[x] = c;
    }
}

static inline float sd_rrect(float px, float py, float cx, float cy, float hw, float hh, float r) {
    float qx = fabs_(px - cx) - hw + r, qy = fabs_(py - cy) - hh + r;
    float ox = fmaxf_(qx, 0), oy = fmaxf_(qy, 0);
    return fsqrt(ox * ox + oy * oy) + fminf_(fmaxf_(qx, qy), 0) - r;
}
/* filled rounded rect, vertical gradient, alpha 0..1 (fast interior) */
static void rrect(float x0, float y0, float x1, float y1, float r, u32 ct, u32 cb, float alpha) {
    if (x1 <= x0 || y1 <= y0 || alpha <= 0) return;
    float cx = (x0 + x1) * .5f, cy = (y0 + y1) * .5f, hw = (x1 - x0) * .5f, hh = (y1 - y0) * .5f;
    r = fminf_(r, fminf_(hw, hh));
    int ia = (int)(alpha * 255);
    int ix0 = imax(ifloor(x0), clx0), iy0 = imax(ifloor(y0), cly0), ix1 = imin(iceil(x1), clx1), iy1 = imin(iceil(y1), cly1);
    for (int y = iy0; y < iy1; y++) {
        float py = y + .5f;
        u32 c = lerpc(ct, cb, (py - y0) / (y1 - y0));
        u32 *row = fb + (size_t)y * FW;
        int rowMid = py >= y0 + r && py <= y1 - r, rowIn = py >= y0 + .5f && py <= y1 - .5f;
        for (int x = ix0; x < ix1; x++) {
            float px = x + .5f;
            if ((rowIn && px >= x0 + r && px <= x1 - r) || (rowMid && px >= x0 + .5f && px <= x1 - .5f)) { blendpx(row + x, c, ia); continue; }
            float d = sd_rrect(px, py, cx, cy, hw, hh, r);
            float cov = fclamp(.5f - d, 0, 1);
            if (cov > 0) blendpx(row + x, c, (int)(cov * ia));
        }
    }
}
static void rrect_stroke(float x0, float y0, float x1, float y1, float r, float sw, u32 c, float alpha) {
    float cx = (x0 + x1) * .5f, cy = (y0 + y1) * .5f, hw = (x1 - x0) * .5f, hh = (y1 - y0) * .5f;
    r = fminf_(r, fminf_(hw, hh));
    int ix0 = imax(ifloor(x0) - 1, clx0), iy0 = imax(ifloor(y0) - 1, cly0), ix1 = imin(iceil(x1) + 1, clx1), iy1 = imin(iceil(y1) + 1, cly1);
    for (int y = iy0; y < iy1; y++) {
        u32 *row = fb + (size_t)y * FW;
        float py = y + .5f;
        int inner = py > y0 + sw + r + 1 && py < y1 - sw - r - 1;
        for (int x = ix0; x < ix1; x++) {
            if (inner && x > x0 + sw + 1 && x < x1 - sw - 2) { x = (int)(x1 - sw - 2); continue; }
            float d = sd_rrect(x + .5f, py, cx, cy, hw, hh, r);
            float cov = fclamp(.5f - d, 0, 1) - fclamp(.5f - (d + sw), 0, 1);
            if (cov > 0) blendpx(row + x, c, (int)(cov * alpha * 255));
        }
    }
}
/* rotated rounded rect: center, half sizes, angle (radians), gradient along local y */
static void rrect_rot(float cx, float cy, float hw, float hh, float r, float ang, u32 ct, u32 cb, float alpha) {
    float ca = fcos(ang), sa = fsin(ang);
    float ex = fabs_(hw * ca) + fabs_(hh * sa) + 2, ey = fabs_(hw * sa) + fabs_(hh * ca) + 2;
    int ix0 = imax(ifloor(cx - ex), clx0), ix1 = imin(iceil(cx + ex), clx1), iy0 = imax(ifloor(cy - ey), cly0), iy1 = imin(iceil(cy + ey), cly1);
    r = fminf_(r, fminf_(hw, hh));
    for (int y = iy0; y < iy1; y++) {
        u32 *row = fb + (size_t)y * FW;
        float dy = y + .5f - cy;
        for (int x = ix0; x < ix1; x++) {
            float dx = x + .5f - cx;
            float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
            float d = sd_rrect(lx, ly, 0, 0, hw, hh, r);
            float cov = fclamp(.5f - d, 0, 1);
            if (cov > 0) blendpx(row + x, lerpc(ct, cb, (ly + hh) / (2 * hh)), (int)(cov * alpha * 255));
        }
    }
}
static void ellipse(float cx, float cy, float rx, float ry, u32 cin, u32 cout, float alpha) {
    int ix0 = imax(ifloor(cx - rx), clx0), iy0 = imax(ifloor(cy - ry), cly0), ix1 = imin(iceil(cx + rx), clx1), iy1 = imin(iceil(cy + ry), cly1);
    float mr = fminf_(rx, ry);
    for (int y = iy0; y < iy1; y++) {
        u32 *row = fb + (size_t)y * FW;
        float dy = (y + .5f - cy) / ry;
        for (int x = ix0; x < ix1; x++) {
            float dx = (x + .5f - cx) / rx, k = fsqrt(dx * dx + dy * dy);
            float cov = fclamp((1 - k) * mr + .5f, 0, 1);
            if (cov > 0) blendpx(row + x, lerpc(cin, cout, k * k), (int)(cov * alpha * 255));
        }
    }
}
static void ring(float cx, float cy, float ro, float ri, u32 ct, u32 cb, float alpha) {
    int ix0 = imax(ifloor(cx - ro), clx0), iy0 = imax(ifloor(cy - ro), cly0), ix1 = imin(iceil(cx + ro), clx1), iy1 = imin(iceil(cy + ro), cly1);
    for (int y = iy0; y < iy1; y++) {
        u32 *row = fb + (size_t)y * FW;
        float py = y + .5f - cy;
        u32 c = lerpc(ct, cb, (py + ro) / (2 * ro));
        for (int x = ix0; x < ix1; x++) {
            float px = x + .5f - cx, d = fsqrt(px * px + py * py);
            float cov = fclamp(ro - d + .5f, 0, 1);
            if (ri > 0) cov *= fclamp(d - ri + .5f, 0, 1);
            if (cov > 0) blendpx(row + x, c, (int)(cov * alpha * 255));
        }
    }
}
static void tri(float ax, float ay, float bx, float by, float cx, float cy, u32 c, float alpha) {
    int ix0 = imax(ifloor(fminf_(ax, fminf_(bx, cx))), clx0), ix1 = imin(iceil(fmaxf_(ax, fmaxf_(bx, cx))), clx1);
    int iy0 = imax(ifloor(fminf_(ay, fminf_(by, cy))), cly0), iy1 = imin(iceil(fmaxf_(ay, fmaxf_(by, cy))), cly1);
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (area == 0) return;
    float sgn = area > 0 ? 1.f : -1.f;
    for (int y = iy0; y < iy1; y++) {
        u32 *row = fb + (size_t)y * FW;
        for (int x = ix0; x < ix1; x++) {
            int n = 0;
            for (int sy = 0; sy < 4; sy++) for (int sx = 0; sx < 4; sx++) {
                float px = x + (sx + .5f) * .25f, py = y + (sy + .5f) * .25f;
                float e0 = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * sgn;
                float e1 = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * sgn;
                float e2 = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * sgn;
                if (e0 >= 0 && e1 >= 0 && e2 >= 0) n++;
            }
            if (n) blendpx(row + x, c, (int)(n / 16.f * alpha * 255));
        }
    }
}
/* blit RGB565 image scaled (bilinear) into rect; bright multiplies color */
static void blit565(const u16 *img, int iw, int ih, float dx0, float dy0, float dx1, float dy1, float alpha, float bright) {
    int ix0 = imax(ifloor(dx0), clx0), ix1 = imin(iceil(dx1), clx1), iy0 = imax(ifloor(dy0), cly0), iy1 = imin(iceil(dy1), cly1);
    float sx = iw / (dx1 - dx0), sy = ih / (dy1 - dy0);
    int ia = (int)(alpha * 255), kb = (int)(bright * 256);
    for (int y = iy0; y < iy1; y++) {
        float fy = (y + .5f - dy0) * sy - .5f; int y0i = ifloor(fy); float ty = fy - y0i;
        int ya = imax(0, imin(ih - 1, y0i)), yb = imax(0, imin(ih - 1, y0i + 1));
        int wy = (int)(ty * 256);
        u32 *row = fb + (size_t)y * FW;
        for (int x = ix0; x < ix1; x++) {
            float fx = (x + .5f - dx0) * sx - .5f; int x0i = ifloor(fx); float tx = fx - x0i;
            int xa = imax(0, imin(iw - 1, x0i)), xb = imax(0, imin(iw - 1, x0i + 1));
            int wx = (int)(tx * 256);
            u16 p00 = img[ya * iw + xa], p01 = img[ya * iw + xb], p10 = img[yb * iw + xa], p11 = img[yb * iw + xb];
#define CH(p, s, m) (((p) >> (s)) & (m))
            int r = ((CH(p00, 11, 31) * (256 - wx) + CH(p01, 11, 31) * wx) * (256 - wy) + (CH(p10, 11, 31) * (256 - wx) + CH(p11, 11, 31) * wx) * wy) >> 16;
            int g = ((CH(p00, 5, 63) * (256 - wx) + CH(p01, 5, 63) * wx) * (256 - wy) + (CH(p10, 5, 63) * (256 - wx) + CH(p11, 5, 63) * wx) * wy) >> 16;
            int b = ((CH(p00, 0, 31) * (256 - wx) + CH(p01, 0, 31) * wx) * (256 - wy) + (CH(p10, 0, 31) * (256 - wx) + CH(p11, 0, 31) * wx) * wy) >> 16;
#undef CH
            r = (r * 527 + 23) >> 6; g = (g * 259 + 33) >> 6; b = (b * 527 + 23) >> 6;
            r = r * kb >> 8; g = g * kb >> 8; b = b * kb >> 8;
            if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
            blendpx(row + x, RGB(r, g, b), ia);
        }
    }
}

/* ---------- fonts ---------- */
enum { F_BOLD, F_MED, F_COND, F_SERIF };
typedef struct { int fid, px; u32 used; u8 *bits[128]; u8 done[128]; short w[128], h[128], xo[128], yo[128]; float adv[128]; } SFont;
#define NFC 48
static SFont fcache[NFC]; static int nfc; static u32 fuse;
static float g_track; /* extra letter spacing in px */

static void resample_axis(const float *src, int n, float *dst, int dn, float k, float frac) {
    for (int i = 0; i < dn; i++) {
        float a = (i - frac) / k, b = (i + 1 - frac) / k, s = 0;
        int p0 = ifloor(a), p1 = iceil(b);
        for (int p = imax(p0, 0); p < imin(p1, n); p++) {
            float lo = fmaxf_(a, (float)p), hi = fminf_(b, (float)(p + 1));
            if (hi > lo) s += src[p] * (hi - lo);
        }
        dst[i] = s / (b - a);
    }
}
/* quantize to ~4% steps so animated / fitted text reuses cached sizes */
static int qpx(int px) { if (px < 4) return 4; if (px <= 24) return px; int st = px / 24 + 1; return (px + st / 2) / st * st; }
static SFont *getfont(int fid, int px) {
    px = qpx(px);
    fuse++;
    for (int i = 0; i < nfc; i++) if (fcache[i].fid == fid && fcache[i].px == px) { fcache[i].used = fuse; return &fcache[i]; }
    SFont *f;
    if (nfc < NFC) f = &fcache[nfc++];
    else { f = &fcache[0]; for (int i = 1; i < NFC; i++) if (fcache[i].used < f->used) f = &fcache[i]; for (int c = 0; c < 128; c++) free(f->bits[c]); }
    memset(f, 0, sizeof *f);
    f->fid = fid; f->px = px; f->used = fuse;
    const int (*meta)[6] = FONT_META[fid];
    float k = px / (float)FONT_BASE;
    for (int c = 0; c < 128; c++) f->adv[c] = meta[c][4] * k;
    return f;
}
static void glyph(SFont *f, int c) {
    if (f->done[c]) return;
    f->done[c] = 1;
    const int (*meta)[6] = FONT_META[f->fid];
    int w = meta[c][0], h = meta[c][1];
    if (!w) return;
    float k = f->px / (float)FONT_BASE;
    float fx = meta[c][2] * k, fy = meta[c][3] * k;
    int ox = ifloor(fx), oy = ifloor(fy);
    float frx = fx - ox, fry = fy - oy;
    int dw = iceil(frx + w * k) + 1, dh = iceil(fry + h * k) + 1;
    int mh = h > dh ? h : dh;
    float *tmp = malloc(sizeof(float) * dw * h), *col = malloc(sizeof(float) * mh * 2), *row = malloc(sizeof(float) * w);
    const u8 *g = FONT_BITS[f->fid] + meta[c][5];
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) row[x] = g[y * w + x];
        resample_axis(row, w, tmp + y * dw, dw, k, frx);
    }
    u8 *out = malloc(dw * dh);
    float *cin = col, *cout = col + mh;
    for (int x = 0; x < dw; x++) {
        for (int y = 0; y < h; y++) cin[y] = tmp[y * dw + x];
        resample_axis(cin, h, cout, dh, k, fry);
        for (int y = 0; y < dh; y++) { int v = (int)(cout[y] + .5f); out[y * dw + x] = v > 255 ? 255 : v < 0 ? 0 : v; }
    }
    free(tmp); free(col); free(row);
    f->bits[c] = out; f->w[c] = dw; f->h[c] = dh; f->xo[c] = ox; f->yo[c] = oy;
}
static float text_w(int fid, int px, const char *s) {
    SFont *f = getfont(fid, px); float w = 0; int n = 0;
    for (; *s; s++, n++) w += f->adv[(u8)*s & 127];
    return w + (n > 1 ? (n - 1) * g_track : 0);
}
/* glyph drawing core: color either flat or vertical gradient (ct->cb over cap height) */
static float draw_text_core(int fid, int px, float x, float y, const char *s, u32 ct, u32 cb, float alpha) {
    SFont *f = getfont(fid, px);
    float pen = x; int by = iround(y);
    float capTop = y - px * .72f, capH = px * .72f;
    int grad = ct != cb;
    for (; *s; s++) {
        int ch = (u8)*s & 127;
        glyph(f, ch);
        if (f->bits[ch]) {
            int gx = iround(pen) + f->xo[ch], gy = by + f->yo[ch], w = f->w[ch], h = f->h[ch];
            for (int j = imax(0, cly0 - gy); j < h && gy + j < cly1; j++) {
                u32 *row = fb + (size_t)(gy + j) * FW;
                const u8 *g = f->bits[ch] + j * w;
                u32 c = grad ? lerpc(ct, cb, (gy + j - capTop) / capH) : ct;
                for (int i = imax(0, clx0 - gx); i < w && gx + i < clx1; i++)
                    if (g[i]) blendpx(row + gx + i, c, (int)(g[i] * alpha));
            }
        }
        pen += f->adv[ch] + g_track;
    }
    return pen - x;
}
/* write glyph coverage (max) into an 8-bit mask whose top-left is pixel (bx, by) */
static void text_cov(int fid, int px, float x, float y, const char *s, u8 *buf, int bw, int bh, int bx, int by) {
    SFont *f = getfont(fid, px);
    float pen = x; int base = iround(y);
    for (; *s; s++) {
        int ch = (u8)*s & 127;
        glyph(f, ch);
        if (f->bits[ch]) {
            int gx = iround(pen) + f->xo[ch] - bx, gy = base + f->yo[ch] - by, w = f->w[ch], h = f->h[ch];
            for (int j = 0; j < h; j++) {
                int yy = gy + j; if (yy < 0 || yy >= bh) continue;
                const u8 *g = f->bits[ch] + j * w; u8 *row = buf + yy * bw;
                for (int i = 0; i < w; i++) { int xx = gx + i; if (xx >= 0 && xx < bw && g[i] > row[xx]) row[xx] = g[i]; }
            }
        }
        pen += f->adv[ch] + g_track;
    }
}
/* outlined, optionally gradient text composited in one pass (fades cleanly) */
static u8 *omA, *omB; static int omCap;
static void draw_text_outlined(int fid, int px, float x, float y, const char *s, u32 ct, u32 cb, u32 oc, float ow, float alpha) {
    float w = text_w(fid, px, s);
    int r = iceil(ow); if (r < 1) r = 1;
    int bx = ifloor(x) - r - 2, by = iround(y - px * 1.0f) - r - 2;
    int bw = iceil(w) + 2 * r + 6, bh = iceil(px * 1.4f) + 2 * r + 4;
    if (bw <= 0 || bh <= 0) return;
    if (bw * bh > omCap) { free(omA); free(omB); omCap = bw * bh * 2; omA = malloc(omCap); omB = malloc(omCap); }
    memset(omB, 0, bw * bh);
    text_cov(fid, px, x, y, s, omB, bw, bh, bx, by);
    /* outline = fill dilated by r (separable max) */
    u8 *tmp = omA;
    for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) { int m = 0; for (int k = -r; k <= r; k++) { int ii = i + k; if (ii >= 0 && ii < bw) { int v = omB[j * bw + ii]; if (v > m) m = v; } } tmp[j * bw + i] = m; }
    u8 *outl = malloc(bw * bh);
    for (int i = 0; i < bw; i++) for (int j = 0; j < bh; j++) { int m = 0; for (int k = -r; k <= r; k++) { int jj = j + k; if (jj >= 0 && jj < bh) { int v = tmp[jj * bw + i]; if (v > m) m = v; } } outl[j * bw + i] = m; }
    float capTop = y - px * .72f, capH = px * .72f;
    int ia = (int)(alpha * 256);
    for (int j = 0; j < bh; j++) {
        int yy = by + j; if (yy < cly0 || yy >= cly1) continue;
        u32 *row = fb + (size_t)yy * FW;
        u32 fc = ct == cb ? ct : lerpc(ct, cb, (yy - capTop) / capH);
        for (int i = 0; i < bw; i++) {
            int xx = bx + i; if (xx < clx0 || xx >= clx1) continue;
            int o = outl[j * bw + i], f = omB[j * bw + i];
            if (o) blendpx(row + xx, oc, o * ia >> 8);
            if (f) blendpx(row + xx, fc, f * ia >> 8);
        }
    }
    free(outl);
}
static float draw_text(int fid, int px, float x, float y, const char *s, u32 c, float alpha) { return draw_text_core(fid, px, x, y, s, c, c, alpha); }

/* ---------- strings ---------- */
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static char *scpy(char *d, const char *s) { while ((*d = *s)) { d++; s++; } return d; }
static char *sint(char *d, int v, int commas) {
    char t[16]; int n = 0, neg = v < 0; unsigned u = neg ? -v : v;
    do { if (commas && n % 4 == 3) t[n++] = ','; t[n++] = '0' + u % 10; u /= 10; } while (u);
    if (neg) *d++ = '-';
    while (n) *d++ = t[--n];
    *d = 0; return d;
}
static char *money(char *d, int v) { if (v < 0) { *d++ = '-'; v = -v; } *d++ = '$'; return sint(d, v, 1); }
static char *money_short(char *d, int v) { /* $150K style */
    if (v >= 1000000 && v % 100000 == 0) { *d++ = '$'; d = sint(d, v / 1000000, 0); if (v % 1000000) { *d++ = '.'; d = sint(d, v / 100000 % 10, 0); } *d++ = 'M'; *d = 0; return d; }
    if (v >= 10000 && v % 1000 == 0) { *d++ = '$'; d = sint(d, v / 1000, 0); *d++ = 'K'; *d = 0; return d; }
    return money(d, v);
}
static void upcase(char *d, const char *s) { while (*s) { char c = *s++; *d++ = (c >= 'a' && c <= 'z') ? c - 32 : c; } *d = 0; }
