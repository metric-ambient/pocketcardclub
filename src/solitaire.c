/* Klondike solitaire, draw one or draw three, unlimited passes. Tap a card and it goes to the best legal spot.
   Resting cards are drawn once into a cached layer; only moving cards are drawn per frame. */

typedef struct { int tab[7][20], tabN[7], tabDown[7], stock[24], stockN, waste[24], wasteN, fnd[4][13], fndN[4], moves; } SolState;
static SolState SS;
static SolState undoBuf[120]; static int undoN;
static int solLive, solWon, solAuto, solReward; static i64 solAutoNext, solWinT;
static int solSecs, solStarted; static i64 solTick;
static int solDraw = 3;   /* cards turned per tap of the deck: 1 or 3 */
static float solFeltY;    /* portrait: middle of the empty felt above the cards */   /* the clock waits for the first card move */
static float aX[52], aY[52]; static i64 aT[52];
#define SOL_ANIM 190

enum { SB_STOCK = 400, SB_WASTE, SB_FND0, SB_TAB = 420, SB_NEW = 700, SB_UNDO, SB_AUTO, SB_AGAIN };

static int srank(int c) { return (c % 13 + 1) % 13; }   /* A=0 ... K=12 */
static int sred(int c) { int s = c / 13; return s == 1 || s == 2; }

/* ---------- layout ---------- */
static float scw, sch, stx[7], sty, stockX, stockY, wasteX, wasteY, fX[4], fY[4], solBarY, tabBottom;
static void sol_layout(void) {
    if (land) {
        solBarY = H - 42;
        float gap = 7;
        scw = fminf_(54, (W - 100) / 10.f); sch = scw * 1.4f;
        if (sch > (solBarY - 30) / 2.5f) { sch = (solBarY - 30) / 2.5f; scw = sch / 1.4f; }
        stockX = 10; stockY = 12; wasteX = stockX; wasteY = stockY + sch + 12;
        float fx = W - 10 - (2 * scw + 6);
        for (int k = 0; k < 4; k++) { fX[k] = fx + (k % 2) * (scw + 6); fY[k] = 12 + (k / 2) * (sch + 10); }
        float l0 = stockX + scw + 16, l1 = fx - 16, tabW = 7 * scw + 6 * gap, x = l0 + (l1 - l0 - tabW) / 2;
        for (int c = 0; c < 7; c++) stx[c] = x + c * (scw + gap);
        sty = 12;
    } else {
        solBarY = H - 52;
        float gap = 5; scw = (W - 16 - 6 * gap) / 7; sch = scw * 1.4f;
        for (int c = 0; c < 7; c++) stx[c] = 8 + c * (scw + gap);
        /* sit the cards low: a full king-to-ace column (13 cards at normal spacing) ends right at the bar */
        float full = 12 * sch * .3f + sch;
        sty = solBarY - 8 - full;
        float topY = sty - sch - 16; if (topY < 16) { topY = 16; sty = topY + sch + 16; }
        stockX = stx[0]; stockY = topY; wasteX = stx[1]; wasteY = topY;
        for (int k = 0; k < 4; k++) { fX[k] = stx[3 + k]; fY[k] = topY; }
        solFeltY = topY / 2;
    }
    tabBottom = solBarY - 8;
}
static float fan_up(int c) {
    float up = sch * .3f, down = sch * .14f;
    int n = SS.tabN[c], dn = SS.tabDown[c];
    if (n <= 1) return up;
    float need = sty + dn * down + (n - dn - 1) * up + sch;
    if (need > tabBottom && n - dn - 1 > 0) up = fmaxf_(sch * .12f, (tabBottom - sch - sty - dn * down) / (n - dn - 1));
    return up;
}
static void tab_pos(int c, int i, float *x, float *y) {
    float down = sch * .14f, up = fan_up(c);
    int dn = SS.tabDown[c];
    *x = stx[c]; *y = sty + (i < dn ? i * down : dn * down + (i - dn) * up);
}
/* draw-three waste: the last three cards fan out, older ones sit underneath the first slot */
static void waste_pos(int i, float *x, float *y) {
    int fan = solDraw == 3 ? 3 : 1, vis = SS.wasteN < fan ? SS.wasteN : fan, slot = i - (SS.wasteN - vis);
    if (slot < 0) slot = 0;
    if (land) { *x = wasteX; *y = wasteY + slot * sch * .3f; }
    else { *x = wasteX + slot * scw * .42f; *y = wasteY; }
}
/* where a card rests in the current state; returns 1 = face up, 0 = face down, -1 = not found */
static int card_where(int card, float *x, float *y) {
    for (int c = 0; c < 7; c++) for (int i = 0; i < SS.tabN[c]; i++) if (SS.tab[c][i] == card) { tab_pos(c, i, x, y); return i >= SS.tabDown[c]; }
    for (int i = 0; i < SS.wasteN; i++) if (SS.waste[i] == card) { waste_pos(i, x, y); return 1; }
    for (int i = 0; i < SS.stockN; i++) if (SS.stock[i] == card) { *x = stockX; *y = stockY; return 0; }
    for (int f = 0; f < 4; f++) for (int i = 0; i < SS.fndN[f]; i++) if (SS.fnd[f][i] == card) { *x = fX[f]; *y = fY[f]; return 1; }
    return -1;
}
static void mark_anim(int card) { float x, y; if (card_where(card, &x, &y) >= 0) { aX[card] = x; aY[card] = y; aT[card] = NOW; } }
static int moving(int cd) { return aT[cd] && NOW < aT[cd] + SOL_ANIM; }
static void anim_xy(int card, float tx, float ty, float *x, float *y) {
    float k = fclamp((NOW - aT[card]) / (float)SOL_ANIM, 0, 1);
    if (!aT[card] || k >= 1) { *x = tx; *y = ty; return; }
    float e = ease_out(k); *x = aX[card] + (tx - aX[card]) * e; *y = aY[card] + (ty - aY[card]) * e;
}

/* ---------- rules ---------- */
static void sol_new(void) {
    if (solLive && SS.moves > 0 && !solWon) { SV.solStreak = 0; }
    int d[52]; for (int i = 0; i < 52; i++) d[i] = i;
    for (int i = 51; i > 0; i--) { int j = rnd(i + 1), t = d[i]; d[i] = d[j]; d[j] = t; }
    memset(&SS, 0, sizeof SS);
    int k = 0;
    for (int c = 0; c < 7; c++) { for (int i = 0; i <= c; i++) SS.tab[c][i] = d[k++]; SS.tabN[c] = c + 1; SS.tabDown[c] = c; }
    while (k < 52) SS.stock[SS.stockN++] = d[k++];
    undoN = 0; solLive = 1; solWon = 0; solAuto = 0; solSecs = 0; solTick = NOW; solReward = 0; solStarted = 0;
    for (int i = 0; i < 52; i++) aT[i] = 0;
    SV.solPlayed++; save_game();
    sol_layout();
    int n = 0;
    for (int r = 0; r < 7; r++) for (int c = r; c < 7; c++) { int cd = SS.tab[c][r]; aX[cd] = stockX; aY[cd] = stockY; aT[cd] = NOW + 120 + n++ * 28; }
    play(S_SHUFFLE);
}
static void push_undo(void) { if (!solStarted) { solStarted = 1; solTick = NOW; }
    if (undoN == 120) { memmove(undoBuf, undoBuf + 1, sizeof(SolState) * 119); undoN--; }
    undoBuf[undoN++] = SS;
}
static void flip_tops(void) {
    for (int c = 0; c < 7; c++) if (SS.tabN[c] && SS.tabDown[c] >= SS.tabN[c]) { SS.tabDown[c] = SS.tabN[c] - 1; play_snd(S_FLIP, 110, .8f); }
}
static int can_tab(int card, int c) {
    if (SS.tabN[c] == 0) return srank(card) == 12;
    int top = SS.tab[c][SS.tabN[c] - 1];
    return srank(top) == srank(card) + 1 && sred(top) != sred(card);
}
static int can_fnd(int card) { int s = card / 13; return SS.fndN[s] == srank(card); }
static void check_win(void) {
    int n = SS.fndN[0] + SS.fndN[1] + SS.fndN[2] + SS.fndN[3];
    if (n == 52 && !solWon) {
        solWon = 1; solWinT = NOW; solAuto = 0;
        solReward = solDraw == 1 ? 100 : 200;
        SV.achFlags |= solDraw == 1 ? AF_SOL_D1 : AF_SOL_D3;
        bank_add(solReward); SV.solEarned += solReward;
        SV.solWon++; SV.solStreak++; if (SV.solStreak > SV.solBestStreak) SV.solBestStreak = SV.solStreak;
        if (!SV.solBestTime || solSecs < SV.solBestTime) SV.solBestTime = solSecs;
        if (!SV.solBestMoves || SS.moves < SV.solBestMoves) SV.solBestMoves = SS.moves;
        save_game(); play(S_BIGWIN); play_snd(S_CHIP, 700, .9f);
        overlay("YOU WIN!", W / 2, H * .38f, land ? 48 : 52, 2, 3600);
    }
}
static int auto_ready(void) {
    if (SS.stockN || SS.wasteN) return 0;
    for (int c = 0; c < 7; c++) if (SS.tabDown[c]) return 0;
    return !solWon;
}
static void move_run(int c, int i, int dst) {
    int n = SS.tabN[c] - i;
    for (int k = 0; k < n; k++) mark_anim(SS.tab[c][i + k]);
    for (int k = 0; k < n; k++) SS.tab[dst][SS.tabN[dst]++] = SS.tab[c][i + k];
    SS.tabN[c] = i;
    if (SS.tabDown[dst] > SS.tabN[dst]) SS.tabDown[dst] = SS.tabN[dst];
}
static void to_fnd(int card) { int s = card / 13; mark_anim(card); SS.fnd[s][SS.fndN[s]++] = card; }
static int best_tab_target(int card, int from) {
    int empty = -1;
    for (int k = 1; k <= 7; k++) { int c = (from + k + 7) % 7; if (from >= 0 && c == from) continue; if (can_tab(card, c)) { if (SS.tabN[c]) return c; if (empty < 0) empty = c; } }
    return empty;
}
static void moved(void) { SS.moves++; flip_tops(); play(S_CARD); check_win(); }

static void sol_tap_tab(int c, int i) {
    if (i < SS.tabDown[c] || i >= SS.tabN[c]) return;
    int card = SS.tab[c][i];
    if (i == SS.tabN[c] - 1 && can_fnd(card)) { push_undo(); to_fnd(card); SS.tabN[c]--; moved(); return; }
    int dst = best_tab_target(card, c);
    if (dst >= 0 && !(i == 0 && SS.tabN[dst] == 0 && srank(card) == 12)) { push_undo(); move_run(c, i, dst); moved(); return; }
    play(S_NOPE);
}
static void sol_click(int id) {
    if (id == BTN_MENU) { play(S_BACK); screen = SC_SMENU; return; }
    if (id == SB_NEW || id == SB_AGAIN) { sol_new(); clear_overlays(); return; }
    if (id == SB_UNDO) { if (undoN && !solWon) { SS = undoBuf[--undoN]; for (int i = 0; i < 52; i++) aT[i] = 0; play(S_FLIP); } else play(S_NOPE); return; }
    if (id == SB_AUTO) { if (auto_ready()) { solAuto = 1; solAutoNext = NOW; } return; }
    if (solWon || solAuto) return;
    if (id == SB_STOCK) {
        if (SS.stockN) {
            push_undo();
            int n = SS.stockN < solDraw ? SS.stockN : solDraw;
            for (int k = 0; k < n; k++) {
                int cd = SS.stock[--SS.stockN];
                SS.waste[SS.wasteN++] = cd;
                aX[cd] = stockX; aY[cd] = stockY; aT[cd] = NOW + k * 55;
            }
            /* cards already showing slide to their new slots */
            for (int i = 0; i < SS.wasteN - n; i++) { int cd = SS.waste[i]; if (!moving(cd)) { float x, y; int keep = SS.wasteN; SS.wasteN -= n; waste_pos(i, &x, &y); SS.wasteN = keep; aX[cd] = x; aY[cd] = y; aT[cd] = NOW; } }
            play(S_FLIP); play_snd(S_FLIP, 55, .7f); if (n > 2) play_snd(S_FLIP, 110, .6f);
        } else if (SS.wasteN) {
            push_undo();
            while (SS.wasteN) { int cd = SS.waste[--SS.wasteN]; SS.stock[SS.stockN++] = cd; aT[cd] = 0; }
            play(S_SHUFFLE);
        } else play(S_NOPE);
        return;
    }
    if (id == SB_WASTE && SS.wasteN) {
        int card = SS.waste[SS.wasteN - 1];
        if (can_fnd(card)) { push_undo(); to_fnd(card); SS.wasteN--; moved(); return; }
        int dst = best_tab_target(card, -1);
        if (dst >= 0) { push_undo(); mark_anim(card); SS.tab[dst][SS.tabN[dst]++] = card; SS.wasteN--; moved(); return; }
        play(S_NOPE); return;
    }
    if (id >= SB_FND0 && id < SB_FND0 + 4) {
        int f = id - SB_FND0; if (!SS.fndN[f]) return;
        int card = SS.fnd[f][SS.fndN[f] - 1], dst = best_tab_target(card, -1);
        if (dst >= 0) { push_undo(); mark_anim(card); SS.tab[dst][SS.tabN[dst]++] = card; SS.fndN[f]--; moved(); } else play(S_NOPE);
        return;
    }
    if (id >= SB_TAB && id < SB_TAB + 7 * 32) { int c = (id - SB_TAB) / 32, i = (id - SB_TAB) % 32; sol_tap_tab(c, i); }
}
static void sol_update(void) {
    if (!solLive) sol_new();
    if (!solStarted) solTick = NOW;
    else if (!solWon && NOW - solTick >= 1000) { int n = (int)((NOW - solTick) / 1000); solSecs += n; solTick += n * 1000; }
    if (solAuto && NOW >= solAutoNext) {
        int best = -1, bc = -1;
        for (int c = 0; c < 7; c++) if (SS.tabN[c]) { int card = SS.tab[c][SS.tabN[c] - 1]; if (can_fnd(card) && (best < 0 || srank(card) < srank(best))) { best = card; bc = c; } }
        if (best >= 0) { to_fnd(best); SS.tabN[bc]--; SS.moves++; play(S_CARD); check_win(); solAutoNext = NOW + 95; }
        else solAuto = 0;
    }
}

/* ---------- drawing ---------- */
static void fmt_clock(char *d, int s) { d = sint(d, s / 60, 0); *d++ = ':'; if (s % 60 < 10) *d++ = '0'; sint(d, s % 60, 0); }
static void draw_sol_static(void) {
    use_bg(BG_FELT);
    if (!land && solFeltY > 50) {
        Tg(F_SERIF, 20, W / 2, solFeltY, "Klondike", HEX(0xFFE9A8), HEX(0xD8B060), .5f, 1, .4f);
        T(F_BOLD, 9, W / 2, solFeltY + 17, solDraw == 1 ? "DRAW ONE  -  WIN PAYS $100" : "DRAW THREE  -  WIN PAYS $200", HEX(0xFFE9A8), .4f, 1, 1.2f);
    }
    /* stock */
    if (SS.stockN) { int n = SS.stockN > 3 ? 3 : SS.stockN; for (int i = n - 1; i >= 0; i--) card_back(stockX - i * .8f, stockY - i * .8f, scw, sch, 1); }
    else { card_slot(stockX, stockY, scw, sch); ring(LX(stockX + scw / 2), LY(stockY + sch / 2), scw * .26f * S, scw * .18f * S, HEX(0xFFFFFF), HEX(0xFFFFFF), .3f); }
    btn(SB_STOCK, stockX - 4, stockY - 4, stockX + scw + 4, stockY + sch + 4);
    /* waste fan (top card is the playable one) */
    if (!SS.wasteN) card_slot(wasteX, wasteY, scw, sch);
    for (int i = SS.wasteN - 4 < 0 ? 0 : SS.wasteN - 4; i < SS.wasteN; i++) {
        int cd = SS.waste[i]; if (moving(cd)) continue;
        float x, y; waste_pos(i, &x, &y); card_face(x, y, scw, sch, cd, 1);
    }
    if (SS.wasteN) { float x, y; waste_pos(SS.wasteN - 1, &x, &y); btn(SB_WASTE, x - 4, y - 4, x + scw + 4, y + sch + 4); }
    /* foundations */
    for (int f = 0; f < 4; f++) {
        card_slot(fX[f], fY[f], scw, sch);
        char st[2] = { (char)(f + 1), 0 };
        T(F_BOLD, sch * .45f, fX[f] + scw / 2, fY[f] + sch * .66f, st, HEX(0xFFFFFF), .18f, 1, 0);
        for (int i = SS.fndN[f] - 2 < 0 ? 0 : SS.fndN[f] - 2; i < SS.fndN[f]; i++) { int cd = SS.fnd[f][i]; if (!moving(cd)) card_face(fX[f], fY[f], scw, sch, cd, 1); }
        btn(SB_FND0 + f, fX[f] - 3, fY[f] - 3, fX[f] + scw + 3, fY[f] + sch + 3);
    }
    /* tableau */
    for (int c = 0; c < 7; c++) {
        if (!SS.tabN[c]) { card_slot(stx[c], sty, scw, sch); continue; }
        for (int i = 0; i < SS.tabN[c]; i++) {
            float x, y; tab_pos(c, i, &x, &y);
            int cd = SS.tab[c][i];
            if (i >= SS.tabDown[c]) {
                float ny = y + sch;
                if (i + 1 < SS.tabN[c]) { float nx; tab_pos(c, i + 1, &nx, &ny); }
                btn(SB_TAB + c * 32 + i, x - 2, y, x + scw + 2, ny + 2);
            }
            if (moving(cd)) continue;
            if (i < SS.tabDown[c]) card_back(x, y, scw, sch, 1); else card_face(x, y, scw, sch, cd, 1);
        }
    }
    if (solWon) {
        float bw = fminf_(W - 40, 300), x0 = (W - bw) / 2, y0 = H * .45f - 10;
        copper(x0, y0, x0 + bw, y0 + 84, 10, 1, HEX(0x6CF08A), .8f);
        navy_box(x0 + 6, y0 + 6, x0 + bw - 6, y0 + 78, 7, 1);
        char t[64], *d = scpy(t, "TIME "); fmt_clock(d, solSecs); d = t + slen(t); d = scpy(d, "    MOVES "); sint(d, SS.moves, 0);
        T(F_BOLD, 12.5f, W / 2, y0 + 28, t, HEX(0xFFFFFF), 1, 1, .8f);
        d = scpy(t, "+"); d = money(d, solReward); scpy(d, " CHIPS");
        To(F_COND, 26, W / 2, y0 + 62, t, HEX(0xF2FFF0), HEX(0x8CF09C), HEX(0x0A2414), 1, 1, 1, .8f);
    }
    bar(solBarY, H);
    float m = 8, by0 = solBarY + 8, by1 = H - 8, mw = land ? 70 : 56;
    menu_button(m, by0, m + mw, by1);
    float ax = m + mw + 10;
    char t[40], *d = t; fmt_clock(d, solSecs); d = t + slen(t); d = scpy(d, "   MOVES "); sint(d, SS.moves, 0);
    float pw = land ? 84 : 58;
    if (solWon) pill(SB_AGAIN, W - m - 120, by0, W - m, by1, "NEW DEAL", 1);
    else {
        float x = W - m - pw;
        if (auto_ready() || solAuto) { pill(SB_AUTO, x, by0, x + pw, by1, "AUTO", 3); x -= pw + 6; }
        pill(SB_UNDO, x, by0, x + pw, by1, "UNDO", undoN ? 0 : 2); x -= pw + 6;
        pill(SB_NEW, x, by0, x + pw, by1, "NEW", 0); x -= 8;
        if (x - ax > 50) T(F_BOLD, Tfit(F_BOLD, 11, t, .5f, x - ax), ax, (by0 + by1) / 2 + 4, t, HEX(0xE6ECFF), .9f, 0, .5f);
    }
}
static void draw_sol(void) {
    sol_layout();
    u32 key = base_key(SC_SOL);
    key = hash_bytes(key, &SS, sizeof SS);
    HASHV(key, solSecs); HASHV(key, solWon); HASHV(key, solDraw); HASHV(key, undoN); HASHV(key, solAuto);
    u32 mv[2] = { 0, 0 };
    for (int i = 0; i < 52; i++) if (moving(i)) mv[i >> 5] |= 1u << (i & 31);
    key = hash_bytes(key, mv, sizeof mv);
    if (layer_begin(key)) { draw_sol_static(); layer_end(key, 1); }
    /* moving cards on top, in table order so runs stack correctly: only these are drawn each frame */
    int order[52], n = 0;
    for (int i = 0; i < SS.wasteN; i++) order[n++] = SS.waste[i];
    for (int f = 0; f < 4; f++) for (int i = 0; i < SS.fndN[f]; i++) order[n++] = SS.fnd[f][i];
    for (int c = 0; c < 7; c++) for (int i = 0; i < SS.tabN[c]; i++) order[n++] = SS.tab[c][i];
    for (int k = 0; k < n; k++) {
        int cd = order[k];
        if (!moving(cd) || NOW < aT[cd]) continue;
        float tx, ty; int up = card_where(cd, &tx, &ty);
        float x, y; anim_xy(cd, tx, ty, &x, &y);
        if (up) card_face(x, y, scw, sch, cd, 1); else card_back(x, y, scw, sch, 1);
    }
    draw_overlays();
}
static int sol_animating(void) {
    if (solAuto || overlays_active()) return 1;
    for (int i = 0; i < 52; i++) if (aT[i] && NOW < aT[i] + SOL_ANIM + 20) return 1;
    return 0;
}
