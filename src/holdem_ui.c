/* Texas Hold'em screens: venue carousel, intro splash, table. */

static struct { float x0[NP], y0[NP], x1[NP], y1[NP]; float pot[4]; float bx, by, cw, ch, gap; float barY, m; } HL;
static int raiseMode, raiseAmt, humanTurnSeen;
static int holeHidden;          /* player turned their hole cards face down (reset each hand) */
static i64 flipT, ffwdAt, handEndT;
#define STREET_PAUSE 850
static i64 boardT[5], holeT;
static int carousel, carDir; static i64 carT0;
static i64 introT0;

enum { HB_RAISE = 100, HB_CALL, HB_FOLD, HB_CONT, HB_SLIDER, HB_MINUS, HB_PLUS, HB_ALLIN, HB_RCONF, HB_RCANCEL, HB_TABLE, HB_HOLE,
       VB_LEFT = 140, VB_RIGHT, VB_PLAY, VB_BACK };

static void holdem_layout(void) {
    float m = 8; HL.m = m;
    if (land) {
        float barH = 42; HL.barY = H - barH;
        float pw = fminf_(150, (W - 2 * m - 24) / 4.45f), ph = 66;
        float tx = (W - (4 * pw + 24)) / 2;
        static const int top[4] = { 4, 5, 6, 7 };
        for (int k = 0; k < 4; k++) { int s = top[k]; HL.x0[s] = tx + k * (pw + 8); HL.y0[s] = 10; HL.x1[s] = HL.x0[s] + pw; HL.y1[s] = 10 + ph; }
        float by = HL.barY - 10 - ph, youW = pw * 1.45f;
        float bx = (W - (3 * pw + 24 + youW)) / 2;
        static const int bot[3] = { 3, 2, 1 };
        for (int k = 0; k < 3; k++) { int s = bot[k]; HL.x0[s] = bx + k * (pw + 8); HL.y0[s] = by; HL.x1[s] = HL.x0[s] + pw; HL.y1[s] = by + ph; }
        HL.x0[0] = bx + 3 * (pw + 8); HL.y0[0] = by; HL.x1[0] = HL.x0[0] + youW; HL.y1[0] = by + ph;
        float b0 = 10 + ph + 8, b1 = by - 8;
        HL.ch = fminf_(60, b1 - b0 - 10); HL.cw = HL.ch * .7f; HL.gap = 5;
        float pw2 = 128, ph2 = 62;
        HL.pot[2] = HL.x1[0]; HL.pot[0] = HL.pot[2] - pw2; HL.pot[1] = (b0 + b1) / 2 - ph2 / 2 + 2; HL.pot[3] = HL.pot[1] + ph2;
        float bw = 5 * HL.cw + 4 * HL.gap;
        HL.bx = (HL.x0[3] + HL.pot[0] - 12) / 2 - bw / 2; HL.by = (b0 + b1) / 2 - HL.ch / 2;
    } else {
        float barH = 52; HL.barY = H - barH;
        float youH = 92;
        HL.x0[0] = m; HL.x1[0] = W - m; HL.y1[0] = HL.barY - 10; HL.y0[0] = HL.y1[0] - youH;
        HL.gap = 5; HL.cw = fminf_(52, (W - 16 - 4 * HL.gap) / 5); HL.ch = HL.cw * 1.4f;
        HL.by = HL.y0[0] - 34 - HL.ch;
        float bw = 5 * HL.cw + 4 * HL.gap; HL.bx = (W - bw) / 2;
        float a0 = 12, a1 = HL.by - 16;
        float ph = fminf_(80, (a1 - a0 - 18) / 4), gap = fminf_(24, (a1 - a0 - 4 * ph) / 3);
        float gy = a0 + ((a1 - a0) - (4 * ph + 3 * gap)) / 2;
        float pw = (W - 2 * m - 8) / 2;
        static const int left[4] = { 4, 3, 2, 1 }, right[3] = { 5, 6, 7 };
        for (int r = 0; r < 4; r++) { int s = left[r]; HL.x0[s] = m; HL.x1[s] = m + pw; HL.y0[s] = gy + r * (ph + gap); HL.y1[s] = HL.y0[s] + ph; }
        for (int r = 0; r < 3; r++) { int s = right[r]; HL.x0[s] = m + pw + 8; HL.x1[s] = W - m; HL.y0[s] = gy + r * (ph + gap); HL.y1[s] = HL.y0[s] + ph; }
        HL.pot[0] = m + pw + 8; HL.pot[2] = W - m; HL.pot[1] = gy + 3 * (ph + gap); HL.pot[3] = HL.pot[1] + ph;
    }
}
static float seat_cx(int i) { return (HL.x0[i] + HL.x1[i]) / 2; }
static float seat_cy(int i) { return (HL.y0[i] + HL.y1[i]) / 2; }

/* ---------- animation state ---------- */
static i64 foldT[NP];          /* when a player's cards started flying to the muck */
static i64 potT0;              /* when the pot starts sliding to the winner(s) */
static int potAmt;             /* pot size shown until it slides away */
#define POT_SLIDE 750

/* ---------- engine hooks ---------- */
static float board_cx(void) { return HL.bx + (5 * HL.cw + 4 * HL.gap) / 2; }
static float board_cy(void) { return HL.by + HL.ch / 2; }
static void hk_action(int i) {
    Player *p = &P[i];
    if (g_quiet) return;
    int style = p->actKind == 1 ? 3 : 0;
    overlay(p->act, seat_cx(i), seat_cy(i) + 11, land ? 32 : 31, style, 1300);
    switch (p->actKind) {
    case 1: play(S_FOLD); foldT[i] = NOW; break;
    case 2: if (p->act[0] == 'C' && p->act[1] == 'h') play(S_CHECK); else play(S_CHIP); break;
    case 3: play(S_CHIP); play_snd(S_CHIP, 110, .7f); break;
    case 4: play(S_ALLIN); break;
    }
}
static void hk_street(void) {
    static const char *NM[4] = { "", "FLOP", "TURN", "RIVER" };
    int first = street == 1 ? 0 : nboard - 1;
    if (g_quiet) {   /* fast-forward: the rest of the board just flips in */
        for (int k = first; k < nboard; k++) boardT[k] = NOW + (k - first) * 130;
    } else {
        /* announce the street first; its cards land once the banner has cleared */
        for (int k = first; k < nboard; k++) { boardT[k] = NOW + STREET_PAUSE + (k - first) * 170; play_snd(S_CARD, STREET_PAUSE + (k - first) * 170, .9f); }
        overlay(NM[street], board_cx(), board_cy() + 12, land ? 40 : 46, 1, STREET_PAUSE - 50);
    }
    for (int i = 0; i < NP; i++) if (P[i].actKind == 6) { P[i].act[0] = 0; P[i].actKind = 0; }
}
static void hk_deal(void) {
    clear_overlays();
    for (int k = 0; k < 5; k++) boardT[k] = 0;
    for (int i = 0; i < NP; i++) foldT[i] = 0;
    potT0 = 0; potAmt = 0; ffwdAt = 0; g_streetPause = STREET_PAUSE;
    holeHidden = 0; flipT = 0;   /* every new hand is dealt face up */
    holeT = NOW + 300;
    play(S_SHUFFLE); play_snd(S_CARD, 430, .8f); play_snd(S_CARD, 610, .8f);
}
static void hk_win(int w, int amt, int sd) {
    int tot = 0; for (int i = 0; i < NP; i++) tot += P[i].won;
    potAmt = tot; handEndT = NOW;
    potT0 = NOW + (sd ? 900 : 350);           /* let a showdown sink in before the pot moves */
    int delay = (int)(potT0 - NOW);
    play_snd(S_CHIP, delay, .9f); play_snd(S_CHIP, delay + 140, .7f);
    int arrive = delay + POT_SLIDE;
    if (w == 0) play_snd(amt >= tableBuyin * 2 ? S_BIGWIN : S_CHIME, arrive - 100, 1);
    else if (P[0].inhand && !P[0].folded) play_snd(S_LOSE, arrive - 100, 1);
    else play_snd(S_DING, arrive - 100, .8f);
    clear_overlays();
}

/* ---------- table drawing ---------- */
static void act_split(const char *act, char *w1, char *w2) {
    char u[32]; upcase(u, act);
    const char *sp = u; while (*sp && *sp != '$') sp++;
    if (*sp == '$') { int n = (int)(sp - u); while (n > 0 && u[n - 1] == ' ') n--; memcpy(w1, u, n); w1[n] = 0; scpy(w2, sp); }
    else { scpy(w1, u); w2[0] = 0; }
}
static int showdown_marks(void) { /* highlighting is active when a hand ended at showdown with a winner */
    if (phase != PH_HANDEND) return 0;
    for (int i = 0; i < NP; i++) if (P[i].won && P[i].shown) return 1;
    return 0;
}
static int win_board_mask(void) { int m = 0; for (int i = 0; i < NP; i++) if (P[i].won && P[i].shown) m |= P[i].used >> 2; return m; }
/* draws a highlight or grey-out over a card that was just drawn */
static void card_mark(float x, float y, float w, float h, int good) {
    if (good) { Lst(x - 2.2f, y - 2.2f, x + w + 2.2f, y + h + 2.2f, w * .16f, 2.2f, HEX(0xFFD24A), 1); Lst(x - 4, y - 4, x + w + 4, y + h + 4, w * .2f, 2, HEX(0xFFE89A), .35f); }
    else Lrr(x, y, x + w, y + h, w * .12f, HEX(0x0E2A1C), HEX(0x0E2A1C), .55f);
}
static int board_dealing(void) { for (int k = 0; k < nboard; k++) if (boardT[k] && NOW < boardT[k] + 280) return 1; return 0; }
static int pot_slide_done(void) { return potT0 && NOW >= potT0 + POT_SLIDE; }

/* dealer / blind markers drawn inline, left of the name */
static float draw_pips(int i, float x, float cy, float hgt) {
    if (!inGame || phase == PH_IDLE || phase == PH_GAMEOVER) return 0;
    float x0 = x;
    const char *lab[3]; u32 ct[3], cb[3], tc[3]; int n = 0;
    if (dealer == i) { lab[n] = "D"; ct[n] = HEX(0xFFFFFF); cb[n] = HEX(0xD8D8E2); tc[n] = HEX(0x1E2452); n++; }
    if (sbSeat == i) { lab[n] = "SB"; ct[n] = HEX(0x8EC8FF); cb[n] = HEX(0x3E7AD8); tc[n] = HEX(0xFFFFFF); n++; }
    if (bbSeat == i) { lab[n] = "BB"; ct[n] = HEX(0xFFE08A); cb[n] = HEX(0xD8A030); tc[n] = HEX(0x3A2410); n++; }
    for (int k = 0; k < n; k++) {
        float tw = Tw(F_BOLD, hgt * .62f, lab[k], .2f), pw = lab[k][1] ? tw + hgt * .7f : hgt;
        Lrr(x, cy - hgt / 2 + .8f, x + pw, cy + hgt / 2 + .8f, hgt / 2, HEX(0x000000), HEX(0x000000), .25f);
        Lrr(x, cy - hgt / 2, x + pw, cy + hgt / 2, hgt / 2, ct[k], cb[k], 1);
        Lst(x, cy - hgt / 2, x + pw, cy + hgt / 2, hgt / 2, .5f, HEX(0x1E2452), .5f);
        T(F_BOLD, hgt * .62f, x + pw / 2, cy + hgt * .23f, lab[k], tc[k], 1, 1, .2f);
        x += pw + 3;
    }
    return x - x0;
}
/* NPC hole-card geometry */
static void npc_back_pos(int i, int k, float *cx, float *cy, float *cw, float *ch, float *ang) {
    float h = HL.y1[i] - HL.y0[i];
    *cw = h * .38f; *ch = *cw * 1.4f;
    *cx = HL.x0[i] + *cw * (k ? 1.05f : .55f); *cy = HL.y0[i] + *ch * (k ? .36f : .32f); *ang = k ? -.06f : -.24f;
}
static void draw_npc_cards(int i) {
    Player *p = &P[i];
    float x0 = HL.x0[i], y0 = HL.y0[i], h = HL.y1[i] - HL.y0[i];
    if (p->shown) {
        float cw = h * .44f, chh = cw * 1.42f;
        int marks = showdown_marks();
        for (int k = 0; k < 2; k++) {
            float x = x0 + 2 + k * cw * .78f, y = y0 - 7 + k;
            card_face(x, y, cw, chh, p->c[k], 1);
            if (marks) card_mark(x, y, cw, chh, p->won && (p->used >> k & 1));
        }
    } else if (p->inhand && !p->folded) {
        for (int k = 0; k < 2; k++) { float cx, cy, cw, ch, an; npc_back_pos(i, k, &cx, &cy, &cw, &ch, &an); card_back_rot(cx, cy, cw, ch, an, 1); }
    }
}
static void draw_npc_panel(int i) {
    Player *p = &P[i];
    float x0 = HL.x0[i], y0 = HL.y0[i], x1 = HL.x1[i], y1 = HL.y1[i], w = x1 - x0, h = y1 - y0;
    int folded = p->inhand && p->folded, out = p->out;
    int winShown = p->won && pot_slide_done();
    float dim = out ? .55f : folded ? .7f : 1;
    copper(x0, y0, x1, y1, 6, dim, HEX(0x6CF08A), winShown ? .9f : 0);
    navy_box(x0 + 4, y0 + 4, x1 - 4, y0 + h * .5f, 4, dim);
    navy_box(x0 + 4 + w * .1f, y0 + h * .55f, x1 - 4, y0 + h * .76f, 3, dim);
    float ny = y1 - 4.5f, pipH = h * .17f;
    float pw = draw_pips(i, x0 + 6, ny - h * .055f, pipH);
    char nm[24]; upcase(nm, p->name);
    float fs = Tfit(F_BOLD, h * .155f, nm, .5f, w - 14 - pw);
    T(F_BOLD, fs, x1 - 7, ny, nm, scalec(HEX(0x4A2E44), dim), 1, 2, .5f);
    char t[24];
    if (out) scpy(t, "OUT"); else money(t, p->chips);
    T(F_BOLD, h * .17f, x1 - 8, y0 + h * .725f, t, out ? HEX(0x9AA0C8) : HEX(0xFFFFFF), dim, 2, .2f);
    if (p->act[0] && !out && (p->actKind != 5 || winShown)) {
        char w1[24], w2[24]; act_split(p->act, w1, w2);
        u32 c = p->actKind == 5 ? HEX(0x8CFFA0) : p->actKind == 1 ? HEX(0xC8CCE8) : HEX(0xFFF4DC);
        if (p->actKind == 5) { scpy(w1, "WINS"); w2[0] = '+'; money(w2 + 1, p->won); }
        if (w2[0]) { T(F_BOLD, h * .155f, x1 - 8, y0 + h * .25f, w1, c, 1, 2, .3f); T(F_BOLD, h * .155f, x1 - 8, y0 + h * .44f, w2, c, 1, 2, .2f); }
        else T(F_BOLD, h * .17f, x1 - 8, y0 + h * .34f, w1, c, 1, 2, .3f);
    }
}
static void you_card_geom(float *cardsX, float *cy, float *cw, float *chh) {
    float y1 = HL.y1[0], x1 = HL.x1[0];
    *cw = land ? 40 : 50; *chh = *cw * 1.42f; *cardsX = x1 - *cw * 1.75f - 4; *cy = y1 - *chh + 2;
}
/* face-down by choice, except when the hand is shown down */
static int hole_hidden(void) { return holeHidden && !(P[0].shown && phase == PH_HANDEND); }
static void draw_you_cards(void) {
    Player *p = &P[0];
    if (!p->inhand) return;
    float cardsX, cy, cw, chh; you_card_geom(&cardsX, &cy, &cw, &chh);
    float a = p->folded ? .45f : 1;
    float t0 = fclamp((NOW - holeT) / 260.f, 0, 1), t1 = fclamp((NOW - holeT - 180) / 260.f, 0, 1);
    int marks = showdown_marks() && p->shown;
    float xs[2] = { cardsX, cardsX + cw * .72f }, ys[2] = { cy - 6 + 30 * (1 - ease_out(t0)), cy - 2 + 30 * (1 - ease_out(t1)) }, ts[2] = { t0, t1 };
    int hidden = hole_hidden();
    float f = fclamp((NOW - flipT) / 240.f, 0, 1);
    for (int k = 0; k < 2; k++) {
        if (ts[k] <= 0) continue;
        if (f < 1) {   /* mid-flip: squash to the edge, swap faces, open back up */
            float sq = f < .5f ? 1 - f * 2 : f * 2 - 1, w2 = cw * fmaxf_(sq, .04f), x2 = xs[k] + (cw - w2) / 2;
            int showBack = f < .5f ? !hidden : hidden;
            if (showBack) card_back_vec(x2, ys[k], w2, chh, a * ts[k]); else card_face_vec(x2, ys[k], w2, chh, p->c[k], a * ts[k]);
            continue;
        }
        if (hidden) card_back(xs[k], ys[k], cw, chh, a * ts[k]);
        else card_face(xs[k], ys[k], cw, chh, p->c[k], a * ts[k]);
        if (marks) card_mark(xs[k], ys[k], cw, chh, p->won && (p->used >> k & 1));
    }
}
static void draw_you_panel(void) {
    Player *p = &P[0];
    float x0 = HL.x0[0], y0 = HL.y0[0], x1 = HL.x1[0], y1 = HL.y1[0], h = y1 - y0;
    float cardsX, cy, cw, chh; you_card_geom(&cardsX, &cy, &cw, &chh);
    int winShown = p->won && pot_slide_done();
    copper(x0, y0, x1, y1, 7, p->folded && p->inhand ? .75f : 1, HEX(0x6CF08A), winShown ? .9f : 0);
    float bx1 = cardsX - 4;
    navy_box(x0 + 5, y0 + 5, bx1, y0 + h * .48f, 4, 1);
    navy_box(x0 + 5, y0 + h * .54f, bx1, y0 + h * .76f, 3, 1);
    char t[48];
    money(t, p->chips);
    T(F_BOLD, h * .17f, x0 + 12, y0 + h * .715f, t, HEX(0xFFFFFF), 1, 0, .2f);
    float ny = y1 - 5;
    float nw = Tw(F_BOLD, h * .15f, "YOU", .8f);
    T(F_BOLD, h * .15f, x0 + 10, ny, "YOU", HEX(0x4A2E44), 1, 0, .8f);
    draw_pips(0, x0 + 16 + nw, ny - h * .055f, h * .17f);
    char line[48], line2[48]; line[0] = line2[0] = 0;
    int hidden = hole_hidden() && p->inhand && !p->folded;
    float bnd = bx1 - x0 - 16, base = h * .16f;
    if (p->actKind == 5 && winShown) { char *d = scpy(line, "YOU WIN +"); money(d, p->won); }
    else if (hidden && (phase == PH_BET || phase == PH_DEAL)) scpy(line, "TAP CARDS TO PEEK");
    else if (hidden) line[0] = 0;
    else if (p->inhand && !p->folded && nboard >= 3) {
        int cs[7] = { p->c[0], p->c[1] }; for (int k = 0; k < nboard; k++) cs[2 + k] = board[k];
        int v = eval_n(cs, 2 + nboard); char hn[48]; hand_name(v, hn); upcase(line, hn);
        if (Tw(F_BOLD, base, line, .4f) > bnd) {   /* too long for one line: category on top, detail below */
            upcase(line, hand_cat(v));
            char det[40]; hand_detail(v, det); if ((v >> 20) == 1) scpy(det, RANKNAME_PL[(v >> 16) & 15]);
            upcase(line2, det);
        }
    }
    else if (p->act[0] && p->actKind != 5) upcase(line, p->act);
    else if (p->inhand && !p->folded) { int a = p->c[0] % 13, b = p->c[1] % 13; if (a == b) { scpy(line, "POCKET "); upcase(line + 7, RANKNAME_PL[a]); } }
    u32 lc = p->actKind == 5 ? HEX(0xFFFFFF) : HEX(0xFFF4DC);
    if (p->actKind == 5 && winShown) lc = HEX(0x8CFFA0);
    if (hidden && line[0]) lc = HEX(0x9AA6D8);
    if (line2[0]) {
        float f1 = Tfit_strict(F_BOLD, base * .9f, line, .4f, bnd), f2 = Tfit_strict(F_BOLD, base * .8f, line2, .3f, bnd);
        T(F_BOLD, f1, x0 + 12, y0 + h * .235f, line, lc, 1, 0, .4f);
        T(F_BOLD, f2, x0 + 12, y0 + h * .41f, line2, HEX(0xC9D2F6), 1, 0, .3f);
    } else if (line[0]) { float fs = Tfit_strict(F_BOLD, base, line, .4f, bnd); T(F_BOLD, fs, x0 + 12, y0 + h * .33f, line, lc, 1, 0, .4f); }
    draw_you_cards();
    if (p->inhand && !p->folded && (phase == PH_BET || phase == PH_DEAL || phase == PH_HANDEND) && !(P[0].shown && phase == PH_HANDEND))
        btn(HB_HOLE, cardsX - 4, cy - 10, cardsX + cw * 1.72f + 4, y1);
}
/* the pot's chip pile grows with the pot: a couple of red chips at first, more stacks and
   higher-value colors as it climbs (measured in big blinds so it reads the same at every table) */
static void pot_pile(int amt, float rx, float by, float lx, float maxH, float r) {
    static const u32 COL[5] = { HEX(0xD84A5A), HEX(0x3EA860), HEX(0x2A2A34), HEX(0x8A4AD0), HEX(0xE8B04A) };   /* 5, 25, 100, 500, 1000 */
    static const float TIER[5] = { 0, 6, 20, 60, 160 };
    float bb = amt / (float)(bbAmt > 0 ? bbAmt : 1);
    int tiers = 0; for (int t = 0; t < 5; t++) if (bb >= TIER[t]) tiers = t + 1;
    /* total chips grow with the log of the pot: 2 chips at a big blind, ~40 at a few hundred */
    float lg = 0, x = bb < 1 ? 1 : bb; while (x >= 2) { x *= .5f; lg += 1; } lg += x - 1;
    int total = 2 + (int)(lg * 6.5f); if (total > 64) total = 64;
    float step = r * .24f, sp = r * 1.8f;
    int maxPer = (int)((maxH - r * .9f) / step); if (maxPer < 3) maxPer = 3; if (maxPer > 12) maxPer = 12;
    int rowMax = (int)((rx - lx) / sp) + 1; if (rowMax < 1) rowMax = 1;
    int nStacks = (total + maxPer - 1) / maxPer; if (nStacks < tiers) nStacks = tiers;
    if (nStacks > rowMax * 2 - 1) nStacks = rowMax * 2 - 1;
    int front = nStacks < rowMax ? nStacks : rowMax, back = nStacks - front;
    /* back row first (sits higher and between the front stacks), then the front row */
    for (int pass = 0; pass < 2; pass++) {
        int cnt = pass ? front : back;
        for (int k = cnt - 1; k >= 0; k--) {
            int idx = pass ? k : front + k;   /* overall stack number: 0 = front right */
            int tier = tiers - 1 - (idx * tiers) / nStacks; if (tier < 0) tier = 0;   /* richest chips up front */
            int n = total / nStacks + (idx < total % nStacks) - (nStacks > 2 && idx % 3 == 1); if (n > maxPer) n = maxPer; if (n < 1) n = 1;
            float cx = pass ? rx - k * sp : rx - sp * .5f - k * sp, cy = pass ? by : by - r * .62f;
            if (!pass && n > maxPer - 2) n = maxPer - 2 > 1 ? maxPer - 2 : 1;
            chip_stack(cx, cy, r, COL[tier], n, 1);
        }
    }
}
/* $1K, $2.5K, $40K */
static char *blind_short(char *d, int v) {
    if (v < 1000 || v % 100) return money(d, v);
    *d++ = '$'; d = sint(d, v / 1000, 0); if (v % 1000) { *d++ = '.'; d = sint(d, v / 100 % 10, 0); } *d++ = 'K'; *d = 0; return d;
}
static void draw_pot(void) {
    float x0 = HL.pot[0], y0 = HL.pot[1], x1 = HL.pot[2], y1 = HL.pot[3], h = y1 - y0;
    Lrr(x0 + 1.5f, y0 + 2.5f, x1 + 1.5f, y1 + 2.5f, 8, HEX(0x000000), HEX(0x000000), .28f);
    Lrr(x0, y0, x1, y1, 8, HEX(0xFBE1E6), HEX(0xD9A9B4), 1);
    Lst(x0, y0, x1, y1, 8, .7f, HEX(0x9C6878), 1);
    T(F_COND, h * .34f, x0 + 9, y0 + h * .4f, "POT", HEX(0x4A4FA8), 1, 0, .6f);
    int amt = phase == PH_HANDEND ? (potT0 && NOW < potT0 ? potAmt : 0) : pot_total();
    if (amt > 0) pot_pile(amt, x1 - 13, y0 + h * .44f, x0 + Tw(F_COND, h * .34f, "POT", .6f) + 20, h * .44f + (land ? 16 : 7), land ? 6.5f : 7);
    Lrr(x0 + 4, y0 + h * .5f, x1 - 4, y1 - 4, 5, HEX(0xBDF2FF), HEX(0x5BB8F0), 1);
    Lrr(x0 + 8, y0 + h * .52f, x1 - 8, y0 + h * .63f, 4, HEX(0xFFFFFF), HEX(0xFFFFFF), .35f);
    char t[32]; money(t, amt);
    float afs = Tfit_strict(F_BOLD, h * .22f, t, .2f, x1 - x0 - 20), aw = Tw(F_BOLD, afs, t, .2f);
    T(F_BOLD, afs, x1 - 10, y1 - h * .12f, t, HEX(0x1A2A6E), 1, 2, .2f);
    /* blinds go in whatever room the amount leaves: full ($1,000/$2,000), then short ($1K/$2K), else hidden */
    float room = (x1 - 10 - aw - 8) - (x0 + 9);
    char b[40], *d = money(b, sbAmt); *d++ = '/'; money(d, bbAmt);
    float bfs = h * .13f;
    if (Tw(F_BOLD, bfs, b, .2f) > room) { d = blind_short(b, sbAmt); *d++ = '/'; blind_short(d, bbAmt); }
    if (Tw(F_BOLD, bfs, b, .2f) > room) bfs = Tfit_strict(F_BOLD, bfs, b, .2f, room);
    if (bfs >= h * .09f) T(F_BOLD, bfs, x0 + 9, y1 - h * .14f, b, HEX(0x2A4A8A), .75f, 0, .2f);
}
static void draw_board(void) {
    int marks = showdown_marks(), wm = win_board_mask();
    for (int k = 0; k < 5; k++) {
        float x = HL.bx + k * (HL.cw + HL.gap), y = HL.by;
        if (k < nboard) {
            float t = boardT[k] ? fclamp((NOW - boardT[k]) / 280.f, 0, 1) : 1;
            if (t <= 0) { card_slot(x, y, HL.cw, HL.ch); continue; }
            float lift = marks && (wm >> k & 1) ? 3 : 0;
            card_face(x, y - lift - 26 * (1 - ease_out(t)), HL.cw, HL.ch, board[k], t);
            if (marks && t >= 1) card_mark(x, y - lift, HL.cw, HL.ch, wm >> k & 1);
        } else card_slot(x, y, HL.cw, HL.ch);
    }
}
/* persistent result line above the board until CONTINUE */
static void draw_win_banner(void) {
    if (phase != PH_HANDEND) return;
    char t[64], *d; int nw = 0, w = -1;
    for (int i = 0; i < NP; i++) if (P[i].won) { nw++; if (w < 0 || P[i].won > P[w].won) w = i; }
    if (w < 0) return;
    char t2[64]; t2[0] = 0;
    if (sdValid && sdSide != -1) {
        /* a side pot went to someone else: name the main pot winner, then the side pot */
        if (sdMain < 0) scpy(t, "MAIN POT SPLIT");
        else if (sdMain == 0) scpy(t, "YOU WIN THE MAIN POT");
        else { upcase(t, P[sdMain].name); d = t + slen(t); scpy(d, " WINS THE MAIN POT"); }
        if (sdSide == -2) { d = scpy(t2, "SIDE POTS +"); money(d, sdSideAmt); }
        else { d = scpy(t2, "SIDE POT: "); if (sdSide == 0) d = scpy(d, "YOU"); else { upcase(d, P[sdSide].name); d += slen(d); } d = scpy(d, " +"); money(d, sdSideAmt); }
    }
    else if (nw > 1) { d = scpy(t, "SPLIT POT"); }
    else if (w == 0) { d = scpy(t, "YOU WIN "); money(d, P[0].won); }
    else { upcase(t, P[w].name); d = t + slen(t); d = scpy(d, " WINS "); money(d, P[w].won); }
    float room = land ? HL.by - HL.y1[4] - 4 : 20;
    float fs = fminf_(22, room * .95f);
    fs = Tfit(F_COND, fs, t, .8f, W - 40);
    float by = land ? HL.by - 6 : HL.by + HL.ch + 23;
    int youMain = t2[0] ? sdMain == 0 : w == 0;
    if (t2[0]) {   /* two lines: main pot big, side pot small underneath (above it in landscape) */
        fs = Tfit(F_COND, fminf_(fs, land ? 18 : 19), t, .8f, W - 40);
        float fs2 = Tfit(F_BOLD, 11, t2, .4f, W - 40);
        float y1 = land ? by - fs2 - 3 : by - 4, y2 = land ? by : by + fs2 + 2;
        To(F_COND, fs, board_cx(), y1, t, HEX(0xF4FFF2), youMain ? HEX(0x8CF09C) : HEX(0xFFE9A8), HEX(0x0A2414), 1.2f, 1, 1, .8f);
        To(F_BOLD, fs2, board_cx(), y2, t2, HEX(0xFFFFFF), HEX(0xE8FFE8), HEX(0x0A2414), 1, 1, 1, .4f);
    } else
    To(F_COND, fs, board_cx(), by, t, HEX(0xF4FFF2), w == 0 ? HEX(0x8CF09C) : HEX(0xFFE9A8), HEX(0x0A2414), 1.2f, 1, 1, .8f);
}
static int option_enabled(int k) {
    if (k == 0) return human_can_raise() && human_min_to() < human_max_to();
    return 1;
}
static int raise_step(void) {
    int range = human_max_to() - human_min_to(), st = bbAmt;
    if (range / st > 40) st = (range / 40 + bbAmt - 1) / bbAmt * bbAmt;
    return st;
}
static float SLX0, SLX1;
static void raise_sheet(void) {
    float sw = fminf_(W - 16, 440), x0 = (W - sw) / 2, x1 = x0 + sw, y1 = HL.barY - 6, y0 = y1 - 124;
    Lrr(x0 + 2, y0 + 3, x1 + 2, y1 + 3, 10, HEX(0x000000), HEX(0x000000), .35f);
    copper(x0, y0, x1, y1, 10, 1, 0, 0);
    navy_box(x0 + 6, y0 + 6, x1 - 6, y1 - 6, 7, 1);
    int mn = human_min_to(), mx = human_max_to();
    char t[32];
    T(F_BOLD, 12, x0 + 20, y0 + 36, curBet > 0 ? "RAISE TO" : "BET", HEX(0xB8C4F0), 1, 0, 1.2f);
    if (raiseAmt >= mx) scpy(t, "ALL IN"); else money(t, raiseAmt);
    To(F_COND, 32, x1 - 20, y0 + 40, t, HEX(0xFFFFFF), HEX(0xD9E4FF), HEX(0x0A1040), 1.2f, 1, 2, .8f);
    float sy = y0 + 66; SLX0 = x0 + 50; SLX1 = x1 - 50;
    float f = mx > mn ? (float)(raiseAmt - mn) / (mx - mn) : 1;
    Lrr(SLX0, sy - 3.5f, SLX1, sy + 3.5f, 3.5f, HEX(0x0E1440), HEX(0x2A3478), 1);
    Lrr(SLX0, sy - 3.5f, SLX0 + (SLX1 - SLX0) * f + .01f, sy + 3.5f, 3.5f, HEX(0xFF8ACB), HEX(0xD8408E), 1);
    float kx = SLX0 + (SLX1 - SLX0) * f;
    Ldisc(kx, sy + 1, 10, HEX(0x000000), HEX(0x000000), .3f);
    Ldisc(kx, sy, 9.5f, HEX(0xFFF6FA), HEX(0xC8B4C2), 1);
    btn(HB_SLIDER, SLX0 - 12, sy - 18, SLX1 + 12, sy + 18);
    for (int b = 0; b < 2; b++) {
        float bx = b ? x1 - 28 : x0 + 28; int id = b ? HB_PLUS : HB_MINUS;
        Ldisc(bx, sy, 13, PRESSED(id) ? HEX(0x2440B4) : HEX(0x6A8CF4), PRESSED(id) ? HEX(0x5B82F0) : HEX(0x2440B4), 1);
        Lrr(bx - 5.5f, sy - 1.2f, bx + 5.5f, sy + 1.2f, 1, HEX(0xFFFFFF), HEX(0xFFFFFF), 1);
        if (b) Lrr(bx - 1.2f, sy - 5.5f, bx + 1.2f, sy + 5.5f, 1, HEX(0xFFFFFF), HEX(0xFFFFFF), 1);
        btn(id, bx - 18, sy - 18, bx + 18, sy + 18);
    }
    float py0 = y1 - 38, py1 = y1 - 14, pw = (sw - 36 - 16) / 3;
    pill(HB_RCANCEL, x0 + 18, py0, x0 + 18 + pw, py1, "CANCEL", 0);
    pill(HB_ALLIN, x0 + 26 + pw, py0, x0 + 26 + 2 * pw, py1, "ALL IN", 3);
    pill(HB_RCONF, x0 + 34 + 2 * pw, py0, x1 - 18, py1, curBet > 0 ? "RAISE" : "BET", 1);
}
static void draw_game_over_box(void) {
    float bw = fminf_(W - 30, 360), bh = 112, x0 = (W - bw) / 2, y0 = (land ? H * .5f : HL.by + HL.ch * .5f) - bh / 2 - (land ? 10 : 30);
    copper(x0, y0, x0 + bw, y0 + bh, 12, 1, lastTableWon ? HEX(0x6CF08A) : HEX(0xFF6A7A), .8f);
    navy_box(x0 + 7, y0 + 7, x0 + bw - 7, y0 + bh - 7, 8, 1);
    To(F_COND, Tfit(F_COND, 30, overMsg, .8f, bw - 30), x0 + bw / 2, y0 + 50, overMsg, HEX(0xFFFFFF), lastTableWon ? HEX(0x9CF0AA) : HEX(0xFFB8C2), HEX(0x0A1040), 1.2f, 1, 1, .8f);
    if (overSub[0]) T(F_BOLD, Tfit(F_BOLD, 12, overSub, .4f, bw - 30), x0 + bw / 2, y0 + 82, overSub, HEX(0xFFE9A8), 1, 1, .4f);
}
static void draw_holdem_static(void);
static void turn_glow(void) {
    if (phase != PH_BET || toAct < 0 || (toAct == 0 && raiseMode)) return;
    float x0 = HL.x0[toAct], y0 = HL.y0[toAct], x1 = HL.x1[toAct], y1 = HL.y1[toAct];
    float a = .55f + .45f * fsin(NOW * .008f);
    Lst(x0 - 4.5f, y0 - 4.5f, x1 + 4.5f, y1 + 4.5f, 10, 3, HEX(0xFF9A3C), a * .45f);
    Lst(x0 - 2.2f, y0 - 2.2f, x1 + 2.2f, y1 + 2.2f, 8, 2, HEX(0xFFC060), a);
    /* the glow sits underneath the player's cards */
    g_noShadow = 1;
    for (int i = 1; i < NP; i++) draw_npc_cards(i);   /* the glow ring must not cover anyone's cards */
    draw_you_cards();
    g_noShadow = 0;
}
static void fold_flights(void) {
    float tx = board_cx(), ty = board_cy();
    for (int i = 0; i < NP; i++) {
        if (!foldT[i]) continue;
        float t = (NOW - foldT[i]) / 480.f;
        if (t < 0 || t >= 1) continue;
        float e = ease_out(t), a = 1 - t * t;
        for (int k = 0; k < 2; k++) {
            float cx, cy, cw, ch, an;
            if (i == 0) { float x, y, w2, h2; you_card_geom(&x, &y, &w2, &h2); cx = x + k * w2 * .72f + w2 / 2; cy = y + h2 / 2; cw = w2; ch = h2; an = 0; }
            else npc_back_pos(i, k, &cx, &cy, &cw, &ch, &an);
            float s = 1 - .35f * e, ox = (k - .5f) * 6 * e;
            card_back_rot(cx + (tx - cx) * e + ox, cy + (ty - cy) * e, cw * s, ch * s, an * (1 - e) + (k ? .2f : -.2f) * e, a);
        }
    }
}
static void pot_slide(void) {
    if (!potT0 || phase != PH_HANDEND) return;
    float t = (NOW - potT0) / (float)POT_SLIDE;
    if (t < 0 || t >= 1) return;
    float e = ease_out(t);
    float sx = (HL.pot[0] + HL.pot[2]) / 2, sy = (HL.pot[1] + HL.pot[3]) / 2;
    for (int i = 0; i < NP; i++) if (P[i].won) {
        float x = sx + (seat_cx(i) - sx) * e, y = sy + (seat_cy(i) - sy) * e;
        pot_pile(P[i].won, x + 16, y + 8, x - 20, 26, 7);
        char t2[24]; t2[0] = '+'; money(t2 + 1, P[i].won);
        To(F_BOLD, 12, x, y - 10, t2, HEX(0xFFFFFF), HEX(0xE8FFE8), HEX(0x0A2414), .9f, 1, 1, .3f);
    }
}
static int holdem_anim(void) {
    for (int k = 0; k < nboard; k++) if (boardT[k] && NOW - boardT[k] < 320) return 1;
    if (potT0 && phase == PH_HANDEND && NOW < potT0 + POT_SLIDE + 50) return 1;
    if (NOW - flipT < 260) return 1;
    return NOW - holeT < 720 && NOW >= holeT - 400;
}
static void draw_holdem(void) {
    holdem_layout();
    u32 key = base_key(SC_HOLDEM);
    {
        key = hash_bytes(key, P, sizeof P); key = hash_bytes(key, board, sizeof board);
        HASHV(key, nboard); HASHV(key, phase); HASHV(key, toAct); HASHV(key, dealer); HASHV(key, street); HASHV(key, curBet);
        HASHV(key, raiseMode); HASHV(key, raiseAmt); HASHV(key, handNo); HASHV(key, inGame); HASHV(key, lastTableWon); HASHV(key, potT0); HASHV(key, holeHidden);
    }
    int anim = holdem_anim();
    if (anim || layer_begin(key)) {
        draw_holdem_static();
        layer_end(key, !anim);
    }
    turn_glow();
    fold_flights();
    pot_slide();
    draw_overlays();
}
static void draw_holdem_static(void) {
    use_bg(BG_FELT);
    draw_board();
    draw_pot();
    for (int i = 1; i < NP; i++) draw_npc_panel(i);
    draw_you_panel();
    /* cards poke out past their plates, so they go on after every plate is down */
    for (int i = 1; i < NP; i++) draw_npc_cards(i);
    draw_win_banner();
    if (phase == PH_GAMEOVER) draw_game_over_box();
    /* bottom bar */
    bar(HL.barY, H);
    float m = HL.m, by0 = HL.barY + 8, by1 = H - 8;
    float mw = land ? 70 : 56;
    menu_button(m, by0, m + mw, by1);
    float ax = m + mw + 8, aw = W - ax - m;
    int human = phase == PH_BET && toAct == 0 && !board_dealing();
    if (human && raiseMode) raise_sheet();
    if (human && !raiseMode) {
        int call = human_call();
        char lab[32];
        float pw = (aw - 16) / 3.4f, pc = aw - 16 - 2 * pw;
        if (call >= P[0].chips) { char *d = scpy(lab, "ALL IN "); money(d, P[0].chips); }
        else if (call == 0) scpy(lab, "CHECK");
        else { char *d = scpy(lab, "CALL "); money(d, call); }
        pill(HB_RAISE, ax, by0, ax + pw, by1, curBet > 0 ? "RAISE" : "BET", option_enabled(0) ? 0 : 2);
        pill(HB_CALL, ax + pw + 8, by0, ax + pw + 8 + pc, by1, lab, 1);
        pill(HB_FOLD, ax + pw + pc + 16, by0, ax + aw, by1, "FOLD", 0);
    } else if (phase == PH_HANDEND || phase == PH_GAMEOVER) {
        float cw = land ? 130 : 96;
        pill(HB_CONT, W - m - cw, by0, W - m, by1, "CONTINUE", 1);
        char rib[64];
        if (phase == PH_GAMEOVER) scpy(rib, lastTableWon ? "TABLE WON" : "BUSTED");
        else {
            int w = -1; for (int i = 0; i < NP; i++) if (P[i].won) { if (w < 0 || P[i].won > P[w].won) w = i; }
            if (sdValid) { if (land) hand_name(sdMainBest, rib); else scpy(rib, hand_cat(sdMainBest)); }   /* the hand that took the main pot */
            else if (w >= 0 && P[w].shown) { if (land) hand_name(P[w].best, rib); else scpy(rib, hand_cat(P[w].best)); }
            else if (w >= 0) scpy(rib, "Everyone folded");
            else scpy(rib, "Split pot");
        }
        float rx0 = ax + 10, rx1 = W - m - cw - 16;
        if (rx1 - rx0 > 60) ribbon(rx0, by0 + 1, rx1, by1 - 1, rib);
    } else {
        char t[48];
        static const char *ST[4] = { "", "flop", "turn", "river" };
        if (P[0].inhand && P[0].folded) scpy(t, "You folded - skipping to the result");
        else if (board_dealing() && street >= 1 && street <= 3) { char *d = scpy(t, "Dealing the "); scpy(d, ST[street]); }
        else if (phase == PH_BET && toAct > 0) { char *d = scpy(t, P[toAct].name); scpy(d, " is thinking..."); }
        else t[0] = 0;
        if (t[0]) T(F_BOLD, Tfit(F_BOLD, 11.5f, t, .3f, aw - 8), ax + 4, (by0 + by1) / 2 + 4, t, HEX(0xE6ECFF), .9f, 0, .3f);
    }
    btn(HB_TABLE, 0, 0, W, HL.barY);   /* lowest priority: taps on the felt */
    /* keep the table button underneath everything else */
    if (nbtn > 1) { Btn tb = btns[nbtn - 1]; for (int i = nbtn - 1; i > 0; i--) btns[i] = btns[i - 1]; btns[0] = tb; }
}
static void holdem_click(int id) {
    if (id == HB_TABLE) {   /* felt taps only hurry the computer players; a finished hand waits for CONTINUE */
        if (phase == PH_BET && toAct > 0 && !board_dealing()) tNext = NOW;
        else if (phase == PH_DEAL && !board_dealing()) tNext = NOW;
        return;
    }
    if (id == HB_HOLE) { holeHidden = !holeHidden; flipT = NOW; play(S_FLIP); return; }
    int human = phase == PH_BET && toAct == 0 && !board_dealing();
    switch (id) {
    case HB_RAISE: if (human && option_enabled(0)) { raiseMode = 1; raiseAmt = human_min_to(); play(S_CLICK); } break;
    case HB_CALL: if (human) do_action(0, 1, 0, NOW); break;
    case HB_FOLD: if (human) { do_action(0, 0, 0, NOW); if (phase == PH_BET || phase == PH_DEAL) ffwdAt = NOW + 650; } break;
    case HB_CONT:
        if (phase == PH_HANDEND && NOW - handEndT < 700) break;   /* a stray second tap can't skip the result */
        play(S_CLICK);
        if (phase == PH_HANDEND) start_hand(NOW);
        else if (phase == PH_GAMEOVER) { inGame = 0; screen = SC_VENUES; }
        break;
    case HB_MINUS: case HB_PLUS: {
        int mn = human_min_to(), mx = human_max_to(), st = raise_step();
        if (id == HB_PLUS) { raiseAmt += st; if (raiseAmt > mx) raiseAmt = mx; }
        else { if (raiseAmt >= mx && (mx - mn) % st) raiseAmt = mn + (mx - mn) / st * st; else raiseAmt -= st; if (raiseAmt < mn) raiseAmt = mn; }
        play(S_CLICK); break; }
    case HB_ALLIN: if (human) { raiseMode = 0; do_action(0, 2, human_max_to(), NOW); } break;
    case HB_RCONF: if (human) { raiseMode = 0; do_action(0, 2, raiseAmt, NOW); } break;
    case HB_RCANCEL: raiseMode = 0; play(S_CLICK); break;
    case BTN_MENU: raiseMode = 0; play(S_BACK); screen = SC_HMENU; break;
    }
}
static void holdem_slider(float lx) {
    int mn = human_min_to(), mx = human_max_to(), st = raise_step();
    float f = fclamp((lx - SLX0) / (SLX1 - SLX0), 0, 1);
    if (f >= .99f) { raiseAmt = mx; return; }
    int v = mn + (int)((mx - mn) * f / st + .5f) * st;
    raiseAmt = v > mx ? mx : v < mn ? mn : v;
}
static void holdem_update(void) {
    if (!inGame) return;
    if (phase == PH_IDLE) start_hand(NOW);
    /* player folded: skip the betting, but deal the rest of the board street by street so every
       card is on the table before any hand is turned over */
    if (ffwdAt && NOW >= ffwdAt) {
        if (P[0].folded && (phase == PH_BET || phase == PH_DEAL)) {
            g_quiet = 1; clear_overlays();
            int st = street, guard = 0; i64 t = NOW;
            while ((phase == PH_BET || phase == PH_DEAL) && street == st && guard++ < 1000) { if (tNext > t) t = tNext; game_update(t); }
            g_quiet = 0;
            if (phase == PH_BET || phase == PH_DEAL) {
                i64 last = NOW; for (int k = 0; k < nboard; k++) if (boardT[k] > last) last = boardT[k];
                ffwdAt = last + 280 + 220;   /* wait for the new cards to land */
            } else { ffwdAt = 0; if (phase == PH_HANDEND) tNext = NOW + 3600000; }
        } else ffwdAt = 0;
    }
    if (!ffwdAt) game_update(NOW);
    int human = phase == PH_BET && toAct == 0 && !board_dealing();
    if (human && !humanTurnSeen) { humanTurnSeen = 1; raiseMode = 0; play_snd(S_DING, 0, .35f); }
    if (!human) { humanTurnSeen = 0; raiseMode = 0; }
}

/* ---------- venue carousel ---------- */
static void venue_preview(int v, float x0, float y0, float w, float h, float a, int focus) {
    int locked = v > SV.unlocked, afford = can_afford(v);
    float b = focus ? 5 : 3;
    u32 frame = focus && !locked && afford ? HEX(0xFF4FA8) : HEX(0x9AF2F6);
    Lrr(x0 - b + 2, y0 - b + 3, x0 + w + b + 2, y0 + h + b + 3, 4, HEX(0x000000), HEX(0x000000), .35f * a);
    Lrr(x0 - b, y0 - b, x0 + w + b, y0 + h + b, 3, frame, scalec(frame, .85f), a);
    blit565(VEN_IMG[v], VEN_W, VEN_H, LX(x0), LY(y0), LX(x0 + w), LY(y0 + h), a, locked ? .28f : afford ? 1 : .7f);
    if (locked) {
        float cx = x0 + w / 2, cy = y0 + h / 2, s = h * .2f;
        ring(LX(cx), LY(cy - s * .55f), s * .62f * S, s * .38f * S, HEX(0xF0E2E8), HEX(0xB8A2B0), a);
        Lrr(cx - s * .85f, cy - s * .5f, cx + s * .85f, cy + s * .75f, s * .15f, HEX(0xF6EAF0), HEX(0xB59CAE), a);
        char sp[2] = { 1, 0 }; T(F_BOLD, s * .8f, cx, cy + s * .42f, sp, HEX(0x3A6AD0), a, 1, 0);
    }
    char nm[32]; upcase(nm, VENUES[v].name);
    float fs = Tfit(F_COND, h * .2f, nm, .6f, w - 16);
    if (!locked) To(F_COND, fs, x0 + 8, y0 + h - 9, nm, HEX(0xFFFFFF), HEX(0xC8FAFF), HEX(0x0A1236), 1.2f, a, 0, .6f);
}
static float venTapX, venTapY; static int venTap;
static void draw_venues_static(void);
static void draw_venues(void) {
    u32 key = base_key(SC_VENUES); HASHV(key, carousel);
    int anim = carT0 != 0;
    if (anim || layer_begin(key)) { venTap = 0; draw_venues_static(); layer_end(key, !anim); }
    if (venTap && !carT0) { float pa = .55f + .45f * fsin(NOW * .005f); T(F_BOLD, 11, venTapX, venTapY, "TAP TO PLAY", HEX(0xFFFFFF), pa, 1, 1.4f); }
}
static void draw_venues_static(void) {
    use_bg(BG_DIAMOND);
    int v = carousel;
    const Venue *V = &VENUES[v];
    int locked = v > SV.unlocked, afford = can_afford(v);
    /* info banner */
    float bx0 = land ? 60 : 30, bx1 = W - 12, by0 = land ? 8 : 16, bh = land ? 60 : 84;
    Lrr(bx0 + 2, by0 + 3, bx1 + 2, by0 + bh + 3, bh / 2, HEX(0x000000), HEX(0x000000), .3f);
    Lrr(bx0, by0, bx1, by0 + bh, bh / 2, HEX(0xF8ECF1), HEX(0xC9B2C1), 1);
    Lst(bx0, by0, bx1, by0 + bh, bh / 2, .8f, HEX(0x7A6276), 1);
    float bcx = bx0 + (land ? 24 : 34), bcy = by0 + bh / 2, br = land ? 30 : 38;
    Ldisc(bcx + 1.5f, bcy + 2.5f, br, HEX(0x000000), HEX(0x000000), .3f);
    Ldisc(bcx, bcy, br, HEX(0xF6EAF0), HEX(0xA890A4), 1);
    Ldisc(bcx, bcy, br - 4, HEX(0x3F5FC8), HEX(0x16245E), 1);
    Lell(bcx, bcy - br * .42f, br * .62f, br * .3f, HEX(0x8FB0FF), HEX(0x3F5FC8), .6f);
    char num[4]; sint(num, v + 1, 0);
    To(F_COND, br * 1.25f, bcx, bcy + br * .42f, num, HEX(0xFFFFFF), HEX(0xD8E4FF), HEX(0x0A1040), 1, 1, 1, 0);
    char t[48], val[32]; float lx = bx1 - 20, ly = by0 + (land ? 17 : 20), ls = land ? 13.5f : 16;
    float fs = land ? 10.5f : 11.5f;
#define INFO(label, value, col) do { float vw = Tw(F_BOLD, fs, value, .4f); T(F_BOLD, fs, lx, ly, value, col, 1, 2, .4f); T(F_MED, fs, lx - vw - 5, ly, label, HEX(0x5A4A62), 1, 2, .4f); ly += ls; } while (0)
    money(val, first_prize(v)); INFO("FIRST PRIZE:", val, HEX(0x1E9AC0));
    if (locked) { INFO("", "LOCKED", HEX(0x5A4A62)); char *d = scpy(t, "CLEAR "); upcase(d, VENUES[v - 1].name); INFO("", t, HEX(0x8A5A7A)); }
    else {
        if (v == 0) scpy(val, "FREE"); else money(val, V->buyin);
        INFO("BUY IN:", val, afford ? HEX(0x1E9AC0) : HEX(0xD8203C));
        sint(val, V->rounds, 0); INFO("ROUNDS:", val, HEX(0x1E9AC0));
        if (!land) { if (SV.roundsWon[v] >= V->rounds) scpy(val, "CLEARED"); else { char *d = sint(val, SV.roundsWon[v], 0); *d++ = '/'; sint(d, V->rounds, 0); } INFO("PROGRESS:", val, SV.roundsWon[v] >= V->rounds ? HEX(0x2EA84A) : HEX(0x1E9AC0)); }
    }
#undef INFO
    /* previews */
    float top = by0 + bh + (land ? 12 : 26), bottom = H - (land ? 40 : 56);
    float ph = bottom - top, pw = ph * 1.6f;
    if (pw > W - (land ? 90 : 64)) { pw = W - (land ? 90 : 64); ph = pw / 1.6f; }
    float px = (W - pw) / 2, py = land ? top + (bottom - top - ph) / 2 : top + 10;
    if (!land && bottom - (py + ph) > 150) {
        float cy0 = py + ph + 44, cy1 = fminf_(cy0 + 150, bottom - 10);
        copper(px - 4, cy0, px + pw + 4, cy1, 10, 1, 0, 0);
        navy_box(px + 2, cy0 + 24, px + pw - 2, cy1 - 6, 7, 1);
        T(F_BOLD, 10.5f, px + pw / 2, cy0 + 16, locked ? "OPPONENTS UNKNOWN" : "AT THE TABLE", HEX(0x4A2E44), 1, 1, 1.4f);
        if (!locked) for (int k = 0; k < 7; k++) { char nm2[24]; upcase(nm2, V->npc[k]); float rowh = (cy1 - cy0 - 34) / 4; T(F_BOLD, Tfit(F_BOLD, 11, nm2, .6f, pw / 2 - 20), px + 14 + (k % 2) * pw / 2, cy0 + 30 + rowh * (k / 2) + rowh * .6f, nm2, HEX(0xFFF4DC), 1, 0, .6f); }
        else { char sp[2] = { 1, 0 }; T(F_BOLD, 34, px + pw / 2, (cy0 + cy1) / 2 + 26, sp, HEX(0x6A80D8), .6f, 1, 0); }
    }
    float slide = 0;
    if (carT0) { float k = fclamp((NOW - carT0) / 260.f, 0, 1); slide = (1 - ease_out(k)) * carDir * (pw + 30); if (k >= 1) carT0 = 0; }
    float sw = pw * .62f, sh = ph * .62f;
    if (v > 0) venue_preview(v - 1, px - sw - 34 + slide, py + (ph - sh) / 2, sw, sh, .45f, 0);
    if (v < NVENUE - 1) venue_preview(v + 1, px + pw + 34 + slide, py + (ph - sh) / 2, sw, sh, .45f, 0);
    venue_preview(v, px + slide, py, pw, ph, 1, 1);
    btn(VB_PLAY, px, py, px + pw, py + ph);
    if (!locked && !afford) {
        char *d = scpy(t, "NEED "); d = money(d, V->buyin - SV.bank); scpy(d, " MORE");
        float tw = Tw(F_BOLD, 12, t, .6f);
        Lrr(px + pw / 2 - tw / 2 - 12, py + ph / 2 - 14, px + pw / 2 + tw / 2 + 12, py + ph / 2 + 12, 13, HEX(0x1A1E44), HEX(0x0E1030), .85f);
        T(F_BOLD, 12, px + pw / 2, py + ph / 2 + 3, t, HEX(0xFFB8C6), 1, 1, .6f);
    } else if (!locked) {
        if (SV.roundsWon[v] >= V->rounds) { Lrr(px + pw - 82, py + 8, px + pw - 8, py + 26, 9, HEX(0x5EE07A), HEX(0x2A9E48), 1); T(F_BOLD, 10, px + pw - 45, py + 21, "CLEARED", HEX(0xFFFFFF), 1, 1, .6f); }
        venTapX = px + pw / 2; venTapY = py + ph + (land ? 16 : 22); venTap = 1;
    }
    /* arrows */
    float ay = py + ph / 2, as = 13;
    if (v > 0) { float ax = px - 16; Ltri(ax + 1, ay - as + 2, ax + 1, ay + as + 2, ax - as * .9f + 1, ay + 2, HEX(0x000000), .3f); Ltri(ax, ay - as, ax, ay + as, ax - as * .9f, ay, PRESSED(VB_LEFT) ? HEX(0xB8F6FA) : HEX(0xFFFFFF), 1); btn(VB_LEFT, ax - 30, ay - 40, ax + 12, ay + 40); }
    if (v < NVENUE - 1) { float ax = px + pw + 16; Ltri(ax + 1, ay - as + 2, ax + 1, ay + as + 2, ax + as * .9f + 1, ay + 2, HEX(0x000000), .3f); Ltri(ax, ay - as, ax, ay + as, ax + as * .9f, ay, PRESSED(VB_RIGHT) ? HEX(0xB8F6FA) : HEX(0xFFFFFF), 1); btn(VB_RIGHT, ax - 12, ay - 40, ax + 30, ay + 40); }
    bank_strip(10, H - (land ? 30 : 34), fminf_(W * .62f, 260));
    pill(VB_BACK, W - (land ? 92 : 86), H - (land ? 31 : 35), W - 10, H - (land ? 7 : 11), "BACK", 0);
}
static void venue_go(int d) {
    int n = carousel + d;
    if (n < 0 || n >= NVENUE) { play(S_NOPE); return; }
    carousel = n; carDir = d; carT0 = NOW; play(S_TICK);
}
static void venues_click(int id) {
    switch (id) {
    case VB_LEFT: venue_go(-1); break;
    case VB_RIGHT: venue_go(1); break;
    case VB_BACK: play(S_BACK); screen = SC_HMENU; break;
    case VB_PLAY:
        if (carousel > SV.unlocked || !can_afford(carousel)) { play(S_NOPE); break; }
        sit_down(carousel, NOW);
        screen = SC_INTRO; introT0 = NOW; play(S_WHOOSH); play_snd(S_CHIP, 500, .6f);
        break;
    }
}

/* ---------- intro splash ---------- */
static void draw_intro(void) {
    float k = fclamp((NOW - introT0) / 3000.f, 0, 1), z = 1.04f + .06f * k;
    float iw = W, ih = W / 1.6f; if (ih < H) { ih = H; iw = H * 1.6f; }
    iw *= z; ih *= z;
    fill_rect(0, 0, FW, FH, HEX(0x000000));
    float a = fclamp((NOW - introT0) / 400.f, 0, 1);
    blit565(VEN_IMG[venue], VEN_W, VEN_H, LX((W - iw) / 2), LY((H - ih) / 2), LX((W + iw) / 2), LY((H + ih) / 2), a, 1);
    Lrr(0, 0, W, H * .3f, 0, HEX(0x000000), HEX(0x000000), .0f);
    for (int i = 0; i < 12; i++) { Lrr(0, H - H * .32f * (i + 1) / 12, W, H, 0, HEX(0x000818), HEX(0x000818), .045f); Lrr(0, 0, W, H * .22f * (i + 1) / 12, 0, HEX(0x000818), HEX(0x000818), .04f); }
    char t[48], *d = scpy(t, "ROUND "); d = sint(d, SV.roundsWon[venue] >= VENUES[venue].rounds ? VENUES[venue].rounds : SV.roundsWon[venue] + 1, 0);
    d = scpy(d, " OF "); sint(d, VENUES[venue].rounds, 0);
    float ta = fclamp((NOW - introT0 - 250) / 400.f, 0, 1);
    To(F_COND, land ? 36 : 40, 18, land ? 44 : 56, t, HEX(0xBFFBFF), HEX(0x7FE6F2), HEX(0x061030), 1.4f, ta, 0, 1);
    char nm[32]; upcase(nm, VENUES[venue].name);
    float tb = fclamp((NOW - introT0 - 600) / 500.f, 0, 1);
    float fs = Tfit(F_COND, land ? 64 : 58, nm, 1, W - 36);
    To(F_COND, fs, 18 + 20 * (1 - ease_out(tb)), H - (land ? 50 : 76), nm, HEX(0xFFFFFF), HEX(0xCFF6FF), HEX(0x061030), 1.8f, tb, 0, 1);
    if (venue == 0) scpy(t, "THE HOUSE SPOTS YOU $500 IN CHIPS"); else { d = scpy(t, "BUY-IN "); d = money(d, tableBuyin); scpy(d, " PAID  -  GOOD LUCK"); }
    float tc = fclamp((NOW - introT0 - 1100) / 400.f, 0, 1);
    T(F_BOLD, Tfit(F_BOLD, 13, t, 1, W - 36), W - 18, H - (land ? 20 : 40), t, HEX(0xBFFBFF), tc, 2, 1);
}
static void intro_done(void) { screen = SC_HOLDEM; humanTurnSeen = 0; start_hand(NOW); }
