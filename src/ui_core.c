/* Shared UI: orientation-aware logical canvas, touch buttons, backgrounds, widgets, overlays. */

enum { SC_TITLE, SC_MAIN, SC_HMENU, SC_VENUES, SC_INTRO, SC_HOLDEM, SC_RANK, SC_BJ, SC_SOL, SC_STATS, SC_OPTIONS, SC_RESET, SC_BAC, SC_HRT, SC_SMENU, SC_HELP, SC_BJMENU, SC_BAMENU, SC_HTMENU, SC_LEAVE, SC_ACH };
static int screen = SC_TITLE;
static i64 NOW;
static int quitRequested;

/* canvas: short side = 300 logical units */
static float S, OX, OY, W, H; static int land;
static int areaX, areaY, areaW, areaH;
#define LX(x) (OX + (x) * S)
#define LY(y) (OY + (y) * S)

/* ---------- palette ---------- */
#define C_NAVY HEX(0x1E2452)
#define C_INK HEX(0x1B2350)
#define C_TEAL HEX(0x1FB3D6)
#define C_CREAM HEX(0xFFF6E2)
#define C_RED HEX(0xD8203C)

/* ---------- logical drawing ---------- */
static void Lrr(float x0, float y0, float x1, float y1, float r, u32 ct, u32 cb, float a) { rrect(LX(x0), LY(y0), LX(x1), LY(y1), r * S, ct, cb, a); }
static void Lst(float x0, float y0, float x1, float y1, float r, float sw, u32 c, float a) { rrect_stroke(LX(x0), LY(y0), LX(x1), LY(y1), r * S, sw * S, c, a); }
static void Lrot(float cx, float cy, float hw, float hh, float r, float ang, u32 ct, u32 cb, float a) { rrect_rot(LX(cx), LY(cy), hw * S, hh * S, r * S, ang, ct, cb, a); }
static void Ldisc(float cx, float cy, float r, u32 ct, u32 cb, float a) { ring(LX(cx), LY(cy), r * S, 0, ct, cb, a); }
static void Lell(float cx, float cy, float rx, float ry, u32 ci, u32 co, float a) { ellipse(LX(cx), LY(cy), rx * S, ry * S, ci, co, a); }
static void Ltri(float ax, float ay, float bx, float by, float cx, float cy, u32 c, float a) { tri(LX(ax), LY(ay), LX(bx), LY(by), LX(cx), LY(cy), c, a); }
static void Ldiamond(float cx, float cy, float r, u32 c, float a) { Ltri(cx - r, cy, cx, cy - r * 1.25f, cx + r, cy, c, a); Ltri(cx - r, cy, cx + r, cy, cx, cy + r * 1.25f, c, a); }

static float Tw(int fid, float size, const char *s, float track) { g_track = track * S; float w = text_w(fid, iround(size * S), s) / S; g_track = 0; return w; }
static float Tfit(int fid, float size, const char *s, float track, float maxw) { float w = Tw(fid, size, s, track); return w > maxw ? size * maxw / w : size; }
/* like Tfit, but re-measures so font-size rounding can never push the text past maxw */
static float Tfit_strict(int fid, float size, const char *s, float track, float maxw) { float fs = Tfit(fid, size, s, track, maxw); for (int i = 0; i < 12 && Tw(fid, fs, s, track) > maxw; i++) fs *= .96f; return fs; }
static void Tg(int fid, float size, float x, float y, const char *s, u32 ct, u32 cb, float a, int align, float track) {
    int px = iround(size * S); g_track = track * S;
    float w = text_w(fid, px, s), X = LX(x);
    if (align == 1) X -= w / 2; else if (align == 2) X -= w;
    draw_text_core(fid, px, X, LY(y), s, ct, cb, a);
    g_track = 0;
}
static void T(int fid, float size, float x, float y, const char *s, u32 c, float a, int align, float track) { Tg(fid, size, x, y, s, c, c, a, align, track); }
/* word-wrapped paragraph; returns the y just below it. If draw is 0 it only measures. */
static float Twrap(int fid, float size, float x, float y, float maxw, float lh, const char *s, u32 c, float a, float track, int draw) {
    char line[160]; int ln = 0;
    const char *p = s;
    while (*p) {
        const char *w = p; while (*p && *p != ' ' && *p != '\n') p++;
        int wl = (int)(p - w);
        char trial[160]; int tl = 0;
        for (int i = 0; i < ln; i++) trial[tl++] = line[i];
        if (ln) trial[tl++] = ' ';
        for (int i = 0; i < wl && tl < 159; i++) trial[tl++] = w[i];
        trial[tl] = 0;
        if (ln && Tw(fid, size, trial, track) > maxw) {
            line[ln] = 0; if (draw) T(fid, size, x, y, line, c, a, 0, track); y += lh;
            ln = 0; for (int i = 0; i < wl && ln < 159; i++) line[ln++] = w[i];
        } else { for (int i = 0; i < tl; i++) line[i] = trial[i]; ln = tl; }
        if (*p == '\n') { line[ln] = 0; if (draw && ln) T(fid, size, x, y, line, c, a, 0, track); y += lh; ln = 0; p++; continue; }
        while (*p == ' ') p++;
    }
    if (ln) { line[ln] = 0; if (draw) T(fid, size, x, y, line, c, a, 0, track); y += lh; }
    return y;
}
/* outlined text, composited once so fades stay clean */
static void To(int fid, float size, float x, float y, const char *s, u32 ct, u32 cb, u32 oc, float ow, float a, int align, float track) {
    int px = iround(size * S); g_track = track * S;
    float w = text_w(fid, px, s), X = LX(x);
    if (align == 1) X -= w / 2; else if (align == 2) X -= w;
    draw_text_outlined(fid, px, X, LY(y), s, ct, cb, oc, ow * S, a);
    g_track = 0;
}
/* soft glow behind text */
static void Tglow(int fid, float size, float x, float y, const char *s, u32 gc, float rad, float a, int align, float track) {
    for (int k = 0; k < 12; k++) { float an = k * .5236f; Tg(fid, size, x + fcos(an) * rad, y + fsin(an) * rad, s, gc, gc, a * .09f, align, track); }
    for (int k = 0; k < 8; k++) { float an = k * .785f + .3f; Tg(fid, size, x + fcos(an) * rad * .5f, y + fsin(an) * rad * .5f, s, gc, gc, a * .12f, align, track); }
}

/* ---------- touch buttons (immediate mode) ---------- */
typedef struct { int id; float x0, y0, x1, y1; } Btn;
static Btn btns[96]; static int nbtn;
static int pressId = -1;
static float touchX0, touchY0, touchX, touchY; static int touching;
static void btn(int id, float x0, float y0, float x1, float y1) { if (nbtn < 96) { Btn *b = &btns[nbtn++]; b->id = id; b->x0 = x0; b->y0 = y0; b->x1 = x1; b->y1 = y1; } }
static int btn_hit(float x, float y) { for (int i = nbtn - 1; i >= 0; i--) { Btn *b = &btns[i]; if (x >= b->x0 && x < b->x1 && y >= b->y0 && y < b->y1) return b->id; } return -1; }
static Btn *btn_find(int id) { for (int i = 0; i < nbtn; i++) if (btns[i].id == id) return &btns[i]; return NULL; }
#define PRESSED(id) (pressId == (id))

/* ---------- static layer cache: reuse a fully drawn frame while its inputs are unchanged ---------- */
static u32 *lyr; static int lyrW, lyrH; static u32 lyrKey; static Btn lyrBtns[96]; static int lyrN;
static u32 hash_bytes(u32 h, const void *p, int n) { const u8 *b = p; for (int i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u; return h; }
#define HASHV(h, v) (h = hash_bytes(h, &(v), sizeof(v)))
static int layer_begin(u32 key) {
    if (lyr && lyrKey == key && lyrW == FW && lyrH == FH) { memcpy(fb, lyr, (size_t)FW * FH * 4); memcpy(btns, lyrBtns, sizeof(Btn) * lyrN); nbtn = lyrN; return 0; }
    return 1;
}
static void layer_end(u32 key, int cacheable) {
    if (!cacheable) { lyrKey = 0; return; }
    if (!lyr || lyrW != FW || lyrH != FH) { free(lyr); lyr = malloc((size_t)FW * FH * 4); lyrW = FW; lyrH = FH; }
    memcpy(lyr, fb, (size_t)FW * FH * 4); memcpy(lyrBtns, btns, sizeof(Btn) * nbtn); lyrN = nbtn; lyrKey = key;
}
static u32 base_key(int scr) { u32 h = 2166136261u; HASHV(h, scr); HASHV(h, FW); HASHV(h, FH); HASHV(h, areaX); HASHV(h, areaY); HASHV(h, areaW); HASHV(h, areaH); HASHV(h, pressId); HASHV(h, SV.bank); return h; }

/* ---------- overlays (short banners for actions and results) ---------- */
typedef struct { char t[40]; float x, y, size; int style; i64 t0; int dur; } Ovl;
static Ovl ovl[10];
static void overlay(const char *t, float x, float y, float size, int style, int dur) {
    int k = 0; i64 oldest = 0x7fffffffffffLL;
    for (int i = 0; i < 10; i++) { if (NOW - ovl[i].t0 > ovl[i].dur) { k = i; oldest = -1; break; } if (ovl[i].t0 < oldest) { oldest = ovl[i].t0; k = i; } }
    Ovl *o = &ovl[k]; upcase(o->t, t); o->x = x; o->y = y; o->size = size; o->style = style; o->t0 = NOW; o->dur = dur;
}
static void clear_overlays(void) { for (int i = 0; i < 10; i++) ovl[i].dur = 0; }
static int overlays_active(void) { for (int i = 0; i < 10; i++) if (NOW - ovl[i].t0 < ovl[i].dur) return 1; return 0; }
static void draw_overlays(void) {
    for (int i = 0; i < 10; i++) {
        Ovl *o = &ovl[i]; int age = (int)(NOW - o->t0);
        if (age < 0 || age >= o->dur) continue;
        float a = age < 140 ? age / 140.f : age > o->dur - 380 ? (o->dur - age) / 380.f : 1;
        float rise = 10 * ease_out(age / (float)o->dur);
        float sz = age < 90 ? o->size * 1.18f : o->size;
        float y = o->y - rise;
        switch (o->style) {
        case 1: /* street banner: gold */
            To(F_COND, sz, o->x, y, o->t, HEX(0xFFF4C2), HEX(0xE6A93A), HEX(0x3A2410), 1.6f, a, 1, 1.2f); break;
        case 2: /* win: mint */
            To(F_COND, sz, o->x, y, o->t, HEX(0xF2FFF0), HEX(0x7CE88E), HEX(0x0E3A1C), 1.6f, a, 1, .8f); break;
        case 3: /* bad: rose */
            To(F_COND, sz, o->x, y, o->t, HEX(0xFFE6EA), HEX(0xFF8A9C), HEX(0x4A0E18), 1.6f, a, 1, .8f); break;
        default: /* action: white with navy outline */
            To(F_COND, sz, o->x, y, o->t, HEX(0xFFFFFF), HEX(0xD9E4FF), HEX(0x101845), 1.5f, a * .95f, 1, .8f); break;
        }
    }
}

/* ---------- backgrounds (cached) ---------- */
enum { BG_NONE, BG_DIAMOND, BG_FELT, BG_TITLE };
static u32 *bgbuf; static int bgKind = -1, bgW, bgH;
static float hash2(int x, int y) { u32 h = (u32)x * 374761393u + (u32)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return (h & 0xFFFF) / 65535.f; }
static void render_bg(int kind) {
    u32 *save = fb; fb = bgbuf;
    float d = 64 * S;  /* diamond size */
    for (int y = 0; y < FH; y++) {
        u32 *row = fb + (size_t)y * FW;
        float vy = (y - FH * .5f) / (FH * .5f);
        for (int x = 0; x < FW; x++) {
            float vx = (x - FW * .5f) / (FW * .5f), vig = 1 - .28f * (vx * vx + vy * vy);
            u32 c;
            if (kind == BG_FELT) {
                float r = vx * vx * .6f + vy * vy * .8f;
                c = lerpc(HEX(0x34A56B), HEX(0x1B6640), r);
                float n = hash2(x, y) * .07f - .035f;
                c = scalec(c, (vig + n) * 1.0f);
            } else {
                float u = (x + y + d * .5f) / d, v = (x - y + 4000 * d + d * .5f) / d;
                int iu = ifloor(u), iv = ifloor(v);
                float fu = u - iu, fv = v - iv;
                float e = fminf_(fminf_(fu, 1 - fu), fminf_(fv, 1 - fv)) * d * .7071f;
                int par = (iu + iv) & 1;
                u32 a = kind == BG_TITLE ? HEX(0x15265F) : HEX(0x2B49C6);
                u32 b = kind == BG_TITLE ? HEX(0x1A2D6C) : HEX(0x5D63AA);
                c = lerpc(par ? b : a, par ? a : b, .5f + .5f * fclamp(e, 0, 1));
                float g = kind == BG_TITLE ? (1.25f - .55f * (vx * vx * .5f + vy * vy)) : vig * (1.02f - .1f * vy);
                c = scalec(c, g);
            }
            row[x] = c;
        }
    }
    fb = save;
}
static void use_bg(int kind) {
    if (!bgbuf || bgW != FW || bgH != FH) { free(bgbuf); bgbuf = malloc((size_t)FW * FH * 4); bgW = FW; bgH = FH; bgKind = -1; }
    if (bgKind != kind) { render_bg(kind); bgKind = kind; }
    memcpy(fb, bgbuf, (size_t)FW * FH * 4);
}

/* ---------- cards ---------- */
static const char *RANKSTR[13] = { "2","3","4","5","6","7","8","9","10","J","Q","K","A" };
static int g_noShadow;
static u32 suit_col(int s) { return (s == 1 || s == 2) ? C_RED : C_INK; }
static void card_face_vec(float x, float y, float w, float h, int c, float a) {
    float r = w * .12f;
    if (!g_noShadow) Lrr(x + w * .03f, y + h * .04f, x + w * 1.03f, y + h * 1.04f, r, HEX(0x000000), HEX(0x000000), a * .28f);
    Lrr(x, y, x + w, y + h, r, HEX(0xFFFFFF), HEX(0xE9EBF2), a);
    Lst(x, y, x + w, y + h, r, .5f, HEX(0x8A90A8), a);
    int rk = c % 13, s = c / 13;
    u32 col = suit_col(s);
    char st[2] = { (char)(s + 1), 0 };
    if (rk == 8) T(F_COND, h * .4f, x + w * .07f, y + h * .335f, RANKSTR[rk], col, a, 0, 0);
    else T(F_BOLD, h * .34f, x + w * .1f, y + h * .33f, RANKSTR[rk], col, a, 0, 0);
    T(F_BOLD, h * .26f, x + w * .1f, y + h * .6f, st, col, a, 0, 0);
    if (w > 18) T(F_BOLD, h * .5f, x + w * .94f, y + h * .95f, st, col, a, 2, 0);
}
static void card_back_vec(float x, float y, float w, float h, float a) {
    float r = w * .12f;
    if (!g_noShadow) Lrr(x + w * .03f, y + h * .04f, x + w * 1.03f, y + h * 1.04f, r, HEX(0x000000), HEX(0x000000), a * .25f);
    Lrr(x, y, x + w, y + h, r, HEX(0xFFFFFF), HEX(0xF2E6EE), a);
    float b = w * .08f;
    Lrr(x + b, y + b, x + w - b, y + h - b, r * .7f, HEX(0xF2639E), HEX(0xC22D6C), a);
    Ldiamond(x + w / 2, y + h / 2, w * .2f, HEX(0xFFFFFF), a * .9f);
    Ldiamond(x + w / 2, y + h / 2, w * .1f, HEX(0xE04A88), a);
}

/* ---------- card sprites: each card is rasterized once per size, then stamped ---------- */
typedef struct { int key, w, h, pad; u32 *px; u32 used; } Spr;   /* px: premultiplied, alpha in top byte */
#define NSPR 200
static Spr spr[NSPR]; static int nspr; static u32 sprUse; static size_t sprBytes;
static Spr *sprite_get(int id, float w, float h) {
    int shadow = !g_noShadow;
    int wpx = iround(w * S), hpx = iround(h * S);
    int key = id | shadow << 7 | wpx << 8 | hpx << 20;
    sprUse++;
    for (int i = 0; i < nspr; i++) if (spr[i].key == key && spr[i].px) { spr[i].used = sprUse; return &spr[i]; }
    Spr *sp = NULL;
    if (nspr < NSPR) sp = &spr[nspr++];
    while (!sp || sprBytes > (48u << 20)) {      /* evict least recently used */
        Spr *old = NULL;
        for (int i = 0; i < nspr; i++) if (spr[i].px && (!old || spr[i].used < old->used)) old = &spr[i];
        if (!old) break;
        sprBytes -= (size_t)old->w * old->h * 4; free(old->px); old->px = NULL;
        if (!sp) sp = old;
    }
    int pad = iceil(fmaxf_(w, h) * .07f * S) + 2;
    int sw = wpx + 2 * pad, sh = hpx + 2 * pad;
    u32 *blk = malloc((size_t)sw * sh * 4), *wht = malloc((size_t)sw * sh * 4);
    /* render on black and on white, then recover coverage */
    u32 *sfb = fb; int sFW = FW, sFH = FH, c0 = clx0, c1 = cly0, c2 = clx1, c3 = cly1; float sOX = OX, sOY = OY;
    for (int pass = 0; pass < 2; pass++) {
        fb = pass ? wht : blk; FW = sw; FH = sh;
        for (int i = 0; i < sw * sh; i++) fb[i] = pass ? 0xFFFFFFFFu : 0xFF000000u;
        set_clip(0, 0, sw, sh); OX = pad; OY = pad;
        if (id < 52) card_face_vec(0, 0, w, h, id, 1); else card_back_vec(0, 0, w, h, 1);
    }
    fb = sfb; FW = sFW; FH = sFH; clx0 = c0; cly0 = c1; clx1 = c2; cly1 = c3; OX = sOX; OY = sOY;
    for (int i = 0; i < sw * sh; i++) {
        u32 kb = blk[i], kw = wht[i];
        int a = 255 - ((int)((kw >> 8) & 255) - (int)((kb >> 8) & 255));
        if (a < 0) a = 0; if (a > 255) a = 255;
        blk[i] = (kb & 0xFFFFFF) | (u32)a << 24;
    }
    free(wht);
    sp->key = key; sp->w = sw; sp->h = sh; sp->pad = pad; sp->px = blk; sp->used = sprUse;
    sprBytes += (size_t)sw * sh * 4;
    return sp;
}
static void sprite_blit(Spr *sp, float x, float y, float alpha) {
    int X = iround(LX(x)) - sp->pad, Y = iround(LY(y)) - sp->pad;
    int ga = (int)(alpha * 256);
    int y0 = imax(Y, cly0), y1 = imin(Y + sp->h, cly1), x0 = imax(X, clx0), x1 = imin(X + sp->w, clx1);
    for (int yy = y0; yy < y1; yy++) {
        const u32 *s = sp->px + (size_t)(yy - Y) * sp->w + (x0 - X);
        u32 *d = fb + (size_t)yy * FW + x0;
        for (int xx = x0; xx < x1; xx++, s++, d++) {
            u32 p = *s, a = p >> 24;
            if (!a) continue;
            if (a == 255 && ga >= 256) { *d = p | 0xFF000000u; continue; }
            u32 sa = (a * ga) >> 8, inv = 255 - sa, q = *d;
            u32 r = (((p & 255) * ga >> 8) + (q & 255) * inv / 255), g = ((((p >> 8) & 255) * ga >> 8) + ((q >> 8) & 255) * inv / 255), bb = ((((p >> 16) & 255) * ga >> 8) + ((q >> 16) & 255) * inv / 255);
            *d = 0xFF000000u | (bb > 255 ? 255 : bb) << 16 | (g > 255 ? 255 : g) << 8 | (r > 255 ? 255 : r);
        }
    }
}
static void card_face(float x, float y, float w, float h, int c, float a) { sprite_blit(sprite_get(c, w, h), x, y, a); }
static void card_back(float x, float y, float w, float h, float a) { sprite_blit(sprite_get(52, w, h), x, y, a); }
static void card_back_rot(float cx, float cy, float w, float h, float ang, float a) {
    if (!g_noShadow) Lrot(cx + w * .05f, cy + w * .06f, w / 2, h / 2, w * .12f, ang, HEX(0x000000), HEX(0x000000), a * .25f);
    Lrot(cx, cy, w / 2, h / 2, w * .12f, ang, HEX(0xFFFFFF), HEX(0xF2E6EE), a);
    Lrot(cx, cy, w / 2 - w * .08f, h / 2 - w * .08f, w * .08f, ang, HEX(0xF2639E), HEX(0xC22D6C), a);
    Lrot(cx, cy, w * .13f, w * .13f, w * .03f, ang + .785f, HEX(0xFFFFFF), HEX(0xFFFFFF), a * .9f);
}
static void card_slot(float x, float y, float w, float h) { Lst(x, y, x + w, y + h, w * .12f, .8f, HEX(0xFFFFFF), .22f); }

/* poker chip seen at an angle */
static void chip(float cx, float cy, float r, u32 col, float a) {
    float ry = r * .42f, th = r * .22f;
    Lrr(cx - r, cy, cx + r, cy + th, ry, scalec(col, .55f), scalec(col, .45f), a);
    Lell(cx, cy + th, r, ry, scalec(col, .5f), scalec(col, .5f), a);
    Lell(cx, cy, r, ry, col, scalec(col, .85f), a);
    for (int k = 0; k < 6; k++) { float an = k * 1.0472f + .26f; Lell(cx + fcos(an) * r * .82f, cy + fsin(an) * ry * .82f, r * .13f, ry * .16f, HEX(0xFFFFFF), HEX(0xFFFFFF), a * .9f); }
    Lell(cx, cy, r * .55f, ry * .55f, scalec(col, 1.15f), col, a);
}
static void chip_stack(float cx, float by, float r, u32 col, int n, float a) { for (int i = 0; i < n; i++) chip(cx, by - i * r * .24f, r, col, a); }

/* ---------- widgets ---------- */
static u32 PILL_T = HEX(0x5B82F0), PILL_B = HEX(0x2440B4);
/* style: 0 blue, 1 silver primary, 2 disabled, 3 pink */
static void pill(int id, float x0, float y0, float x1, float y1, const char *label, int style) {
    int pr = PRESSED(id) && style != 2;
    float h = y1 - y0, r = h / 2;
    Lrr(x0, y0 + 1.2f, x1, y1 + 1.2f, r, HEX(0x0A1240), HEX(0x0A1240), .35f);
    u32 t, b, tc, ed;
    if (style == 1) { t = HEX(0xFAF2F5); b = HEX(0xC4AEBB); tc = HEX(0x1D2350); ed = HEX(0x7E6474); }
    else if (style == 3) { t = HEX(0xFF7EC0); b = HEX(0xD0347F); tc = HEX(0xFFFFFF); ed = HEX(0x7A1446); }
    else if (style == 2) { t = HEX(0x4A5A9A); b = HEX(0x34407A); tc = HEX(0x8A94C4); ed = HEX(0x202A5E); }
    else { t = PILL_T; b = PILL_B; tc = HEX(0xFFFFFF); ed = HEX(0x142378); }
    if (pr) { u32 s = t; t = scalec(b, .9f); b = scalec(s, .85f); }
    Lrr(x0, y0, x1, y1, r, t, b, 1);
    Lrr(x0 + r * .35f, y0 + 1, x1 - r * .35f, y0 + h * .48f, r * .7f, HEX(0xFFFFFF), HEX(0xFFFFFF), pr ? .08f : .22f);
    Lst(x0, y0, x1, y1, r, .8f, ed, .9f);
    float fs = Tfit(F_BOLD, h * .46f, label, .6f, (x1 - x0) - h * .5f);
    T(F_BOLD, fs, (x0 + x1) / 2, (y0 + y1) / 2 + fs * .36f, label, tc, style == 2 ? .8f : 1, 1, .6f);
    if (style != 2) btn(id, x0 - 3, y0 - 4, x1 + 3, y1 + 4);
}
static void bar(float y0, float y1) {
    Lrr(0, y0 - 2, W, y1, 0, HEX(0x0E1A5C), HEX(0x0E1A5C), .5f);
    Lrr(0, y0, W, y1, 0, HEX(0x3A5BDB), HEX(0x1A2F96), 1);
    Lrr(0, y0, W, y0 + 1, 0, HEX(0x8FA8FF), HEX(0x8FA8FF), .7f);
}
static void copper(float x0, float y0, float x1, float y1, float r, float dim, u32 glow, float glowA) {
    Lrr(x0 + 1.5f, y0 + 2.5f, x1 + 1.5f, y1 + 2.5f, r, HEX(0x000000), HEX(0x000000), .3f);
    if (glowA > 0) { Lrr(x0 - 2.5f, y0 - 2.5f, x1 + 2.5f, y1 + 2.5f, r + 2.5f, glow, glow, glowA * .55f); Lrr(x0 - 1.2f, y0 - 1.2f, x1 + 1.2f, y1 + 1.2f, r + 1.2f, glow, glow, glowA); }
    Lrr(x0, y0, x1, y1, r, scalec(HEX(0xF7E4DF), dim), scalec(HEX(0xC08C80), dim), 1);
    /* top shine: kept inside the straight part of the edge so it can't poke out past the rounded corners */
    Lrr(x0 + r * .8f, y0 + .8f, x1 - r * .8f, y0 + 2.2f, .7f, HEX(0xFFFFFF), HEX(0xFFFFFF), .45f * dim);
    Lst(x0, y0, x1, y1, r, .7f, scalec(HEX(0x8E5E57), dim), 1);
}
static void navy_box(float x0, float y0, float x1, float y1, float r, float dim) {
    Lrr(x0, y0, x1, y1, r, scalec(HEX(0x32429E), dim), scalec(HEX(0x1C2563), dim), 1);
    Lrr(x0 + r * .8f, y0, x1 - r * .8f, y0 + 1.6f, .8f, HEX(0x000000), HEX(0x000000), .25f);
    Lst(x0, y0, x1, y1, r, .5f, HEX(0x0E1440), .8f);
}
static void ribbon(float x0, float y0, float x1, float y1, const char *text) {
    float h = y1 - y0, n = h * .35f;
    Ltri(x0 - n, y0, x0, y0, x0, y1, HEX(0xF060B8), 1); Ltri(x0 - n, y0, x0, y1, x0 - n, y1, HEX(0xC03088), 1);
    Ltri(x0 - n, y0, x0 - n * .3f, (y0 + y1) / 2, x0 - n, y1, HEX(0x1D34A0), 1);
    Ltri(x1, y0, x1 + n, y0, x1, y1, HEX(0xF060B8), 1); Ltri(x1 + n, y0, x1 + n, y1, x1, y1, HEX(0xC03088), 1);
    Ltri(x1 + n, y0, x1 + n * .3f, (y0 + y1) / 2, x1 + n, y1, HEX(0x1D34A0), 1);
    Lrr(x0, y0, x1, y1, 2, HEX(0xFF79C6), HEX(0xD43A92), 1);
    Lst(x0 + 2, y0 + 2, x1 - 2, y1 - 2, 1.5f, .6f, HEX(0xFFFFFF), .5f);
    char u[64]; upcase(u, text);
    float fs = Tfit(F_BOLD, h * .46f, u, .7f, x1 - x0 - 10);
    To(F_BOLD, fs, (x0 + x1) / 2, (y0 + y1) / 2 + fs * .36f, u, HEX(0xFFFFFF), HEX(0xFFFFFF), HEX(0x8A1C5A), .6f, 1, 1, .7f);
}
static void menu_button(float x0, float y0, float x1, float y1);
/* bank strip: the pale pill that shows the bankroll */
static void bank_strip(float x0, float y0, float w) {
    float h = 22;
    Lrr(x0, y0, x0 + w, y0 + h, h / 2, HEX(0xF6EAF0), HEX(0xB8A3B4), 1);
    Lst(x0, y0, x0 + w, y0 + h, h / 2, .7f, HEX(0x6E5A6C), 1);
    char t[40], *d = scpy(t, "BANKROLL  "); money(d, SV.bank);
    T(F_BOLD, 11, x0 + 12, y0 + 15.3f, t, HEX(0x26306E), 1, 0, .6f);
}

/* tilted menu card. items get ids base+k. returns nothing; sel = highlighted row */
static void spade_pip(float cx, float cy, float s) {
    char sp[2] = { 1, 0 };
    T(F_BOLD, s * 1.08f, cx, cy + s * .42f, sp, HEX(0xFFFFFF), 1, 1, 0);
    Tg(F_BOLD, s, cx, cy + s * .38f, sp, HEX(0x7CF2FF), HEX(0x1C9EC8), 1, 1, 0);
    for (int i = 0; i < 9; i++) { float dx = (i % 3 - 1) * s * .14f, dy = (i / 3 - 1) * s * .13f - s * .05f; Ldisc(cx + dx, cy + dy, s * .045f, HEX(0xFFFFFF), HEX(0xD8FBFF), .75f); }
}
static void menu_card(const char *title, const char **items, int n, int base, int sel, const char *footer) {
    float cw, ch, ang;
    if (land) { ch = H - 26; cw = fminf_(W * .5f, 360); ang = -.05f; }
    else { cw = fminf_(W - 56, 250); ch = fminf_(H - 130, 380); ang = -.13f; }
    float cx = W / 2 + (land ? 60 : 0), cy = land ? H / 2 : H / 2 - 10;
    Lrot(cx + 4, cy + 6, cw / 2 + 3, ch / 2 + 3, 16, ang, HEX(0x000000), HEX(0x000000), .35f);
    Lrot(cx, cy, cw / 2 + 4, ch / 2 + 4, 17, ang, HEX(0xFFFFFF), HEX(0xE9E6F4), 1);
    Lrot(cx, cy, cw / 2, ch / 2, 14, ang, HEX(0xF1EEF8), HEX(0xD6D1E8), 1);
    /* corner pip on the card's top-right */
    float ca = fcos(ang), sa = fsin(ang);
    float px = cw / 2 - 30, py = -ch / 2 + 34;
    spade_pip(cx + px * ca - py * sa, cy + px * sa + py * ca, 34);
    float ty = cy - ch / 2 + (land ? 52 : 62);
    float fs = Tfit(F_COND, land ? 34 : 38, title, 1, cw - 90);
    T(F_COND, fs, cx - 6, ty, title, C_NAVY, 1, 1, 1);
    float resv = footer && footer[0] ? 40 : 16;   /* keep the rows clear of the footer line */
    float avail = (cy + ch / 2 - resv) - (ty + 14);   /* room between the title and the bottom (or footer) */
    float rowH = fminf_(avail / (n > 0 ? n : 1), land ? 30 : 38);
    float y0 = ty + 14 + (avail - rowH * n) * .32f;
    for (int k = 0; k < n; k++) {
        float y = y0 + k * rowH;
        int hi = k == sel || PRESSED(base + k);
        char u[48]; upcase(u, items[k]);
        float fs2 = Tfit(F_BOLD, land ? 14 : 15.5f, u, 1, cw - 70);
        float tw = Tw(F_BOLD, fs2, u, 1);
        float by = y + rowH * .5f + fs2 * .36f;
        if (hi) {
            T(F_BOLD, fs2, cx, by, u, C_TEAL, 1, 1, 1);
            Ldiamond(cx - tw / 2 - 12, by - fs2 * .36f, 4.2f, C_NAVY, 1);
            Ldiamond(cx + tw / 2 + 12, by - fs2 * .36f, 4.2f, C_NAVY, 1);
        } else T(F_BOLD, fs2, cx, by, u, HEX(0x161A3C), 1, 1, 1);
        btn(base + k, cx - cw / 2 + 6, y, cx + cw / 2 - 6, y + rowH);
    }
    if (footer) { float fs3 = Tfit(F_BOLD, 11, footer, .8f, cw - 70); T(F_BOLD, fs3, cx + (land ? 4 : 10), cy + ch / 2 - 30, footer, HEX(0x262C5E), .85f, 1, .8f); }
}

/* small MENU pill used in game bars */
#define BTN_MENU 900
static void menu_button(float x0, float y0, float x1, float y1) { pill(BTN_MENU, x0, y0, x1, y1, "MENU", 0); }
