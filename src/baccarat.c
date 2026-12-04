/* Baccarat (Punto Banco): bet Player 1:1, Banker 0.95:1, Tie 8:1. 8-deck shoe, standard third-card rules. Shared bankroll. */

static int bshoe[416], bshoePos = 416;
static int pc[3], bcards[3], pn, bnc; static i64 pT[3], bT[3];
enum { BA_BET, BA_DEAL, BA_DONE };
static int baPhase = BA_BET, baStep, baChip = 1;
static int baBet[3], baLast[3];          /* 0 player, 1 tie, 2 banker */
static int baResult = -1, baPaid;
static i64 baNext;
static char road[40]; static int roadN;  /* 'P', 'B', 'T' history */

enum { AB_DEAL = 1100, AB_CLEAR, AB_REBET, AB_SPOT0, AB_SPOT1, AB_SPOT2, AB_CHIP0, AB_CHIP1, AB_CHIP2, AB_CHIP3, AB_NEW };

static int ba_val(int c) { int r = c % 13; return r <= 7 ? r + 2 : r == 12 ? 1 : 0; }   /* 2-9 face, A=1, 10/J/Q/K=0 */
static int ba_total(const int *cs, int n) { int t = 0; for (int i = 0; i < n; i++) t += ba_val(cs[i]); return t % 10; }
static void ba_shuffle(void) {
    for (int i = 0; i < 416; i++) bshoe[i] = i % 52;
    for (int i = 415; i > 0; i--) { int j = rnd(i + 1), t = bshoe[i]; bshoe[i] = bshoe[j]; bshoe[j] = t; }
    bshoePos = 0;
}
static int ba_draw(void) { if (bshoePos >= 416) ba_shuffle(); return bshoe[bshoePos++]; }
static int ba_total_bet(void) { return baBet[0] + baBet[1] + baBet[2]; }

/* third-card rule: does the banker draw, given the player's third card (-1 if the player stood) */
static int banker_draws(int bt, int p3) {
    if (p3 < 0) return bt <= 5;
    int v = ba_val(p3);
    switch (bt) {
    case 0: case 1: case 2: return 1;
    case 3: return v != 8;
    case 4: return v >= 2 && v <= 7;
    case 5: return v >= 4 && v <= 7;
    case 6: return v == 6 || v == 7;
    default: return 0;
    }
}

/* layout */
static float baOvY, baSerifY, baCW, baCH, baPX, baBX, baCY, baBarY, baShoeX, baShoeY, spotY, spotH, spotX[3], spotW, chipY, roadY;
static void ba_layout(void) {
    if (land) {
        baBarY = H - 42; baCH = 70; baCW = baCH * .7f; baCY = 46;
        baPX = W * .34f; baBX = W * .66f;
        baOvY = baCY + baCH + 28; baSerifY = -100;
        roadY = baCY + baCH + 66;
        spotH = 46; spotY = baBarY - 10 - spotH; spotW = fminf_(150, (W - 260) / 3);
        float sx = (W - 230 - (3 * spotW + 16)) / 2 + 10;
        for (int k = 0; k < 3; k++) spotX[k] = sx + k * (spotW + 8);
        chipY = spotY + spotH / 2;
    } else {
        baBarY = H - 52; baCH = 92; baCW = baCH * .7f; baCY = 124;
        baPX = W * .27f; baBX = W * .73f;
        baOvY = baCY + baCH + 62; baSerifY = baOvY + 36;
        roadY = baSerifY + 24;
        spotH = 64; spotW = (W - 32) / 3;
        chipY = baBarY - 44; spotY = chipY - 36 - spotH;
        for (int k = 0; k < 3; k++) spotX[k] = 10 + k * (spotW + 6);
    }
    baShoeX = W - baCW - 14; baShoeY = land ? 10 : 18;
}
static void ba_hand_x(int side, int n, int i, float *x) {
    float st = land ? .62f : .46f, cx = side ? baBX : baPX, span = baCW + (n > 1 ? (n - 1) * baCW * st : 0);
    *x = cx - span / 2 + i * baCW * st;
}
static void ba_card(float tx, float ty, i64 t0, int card) {
    if (NOW < t0) return;
    float k = fclamp((NOW - t0) / 320.f, 0, 1), e = ease_out(k);
    float x = baShoeX + (tx - baShoeX) * e, y = baShoeY + (ty - baShoeY) * e;
    if (k > .6f) card_face(x, y, baCW, baCH, card, 1); else card_back(x, y, baCW, baCH, 1);
}

static void ba_resolve(void) {
    int pt = ba_total(pc, pn), bt = ba_total(bcards, bnc);
    baResult = pt > bt ? 0 : bt > pt ? 2 : 1;
    int pay = 0, staked = ba_total_bet();
    if (baResult == 0) pay = baBet[0] * 2;
    else if (baResult == 2) pay = baBet[2] + baBet[2] * 95 / 100;
    else pay = baBet[1] * 9 + baBet[0] + baBet[2];          /* tie: 8:1, player/banker bets push */
    bank_add(pay); baPaid = pay;
    if (baResult == 1 && baBet[1] > 0) SV.achFlags |= AF_BAC_TIE;
    int net = pay - staked;
    SV.bacHands++; SV.bacNet += net; if (net > SV.bacBiggest) SV.bacBiggest = net;
    if (baResult == 0) SV.bacPlayer++; else if (baResult == 2) SV.bacBanker++; else SV.bacTies++;
    if (roadN == 40) { memmove(road, road + 1, 39); roadN--; }
    road[roadN++] = "PTB"[baResult];
    char t[48], *d;
    static const char *WHO[3] = { "PLAYER WINS", "TIE", "BANKER WINS" };
    d = scpy(t, WHO[baResult]);
    if (baResult != 1) { d = scpy(d, "  "); d = sint(d, baResult == 0 ? pt : bt, 0); d = scpy(d, " TO "); sint(d, baResult == 0 ? bt : pt, 0); }
    else { d = scpy(d, "  "); sint(d, pt, 0); }
    overlay(t, W / 2, baOvY, land ? 28 : 30, baResult == 1 ? 1 : 0, 2600);
    if (net > 0) play(net >= 200 ? S_BIGWIN : S_CHIME); else if (net < 0) play(S_LOSE); else play(S_DING);
    baPhase = BA_DONE;
    save_game();
}
static void ba_update(void) {
    if (baPhase != BA_DEAL || NOW < baNext) return;
    switch (baStep) {
    case 0: pc[pn] = ba_draw(); pT[pn++] = NOW; play(S_CARD); baNext = NOW + 420; break;
    case 1: bcards[bnc] = ba_draw(); bT[bnc++] = NOW; play(S_CARD); baNext = NOW + 420; break;
    case 2: pc[pn] = ba_draw(); pT[pn++] = NOW; play(S_CARD); baNext = NOW + 420; break;
    case 3: bcards[bnc] = ba_draw(); bT[bnc++] = NOW; play(S_CARD); baNext = NOW + 900; break;
    case 4: {   /* naturals stop the deal; otherwise the player's third card */
        int pt = ba_total(pc, 2), bt = ba_total(bcards, 2);
        if (pt >= 8 || bt >= 8) { overlay("NATURAL", W / 2, baOvY, land ? 28 : 32, 1, 1200); baStep = 7; baNext = NOW + 1100; return; }
        if (pt <= 5) { pc[pn] = ba_draw(); pT[pn++] = NOW; play(S_CARD); baNext = NOW + 900; }
        else baNext = NOW + 200;
        break; }
    case 5: {
        int bt = ba_total(bcards, 2);
        if (banker_draws(bt, pn == 3 ? pc[2] : -1)) { bcards[bnc] = ba_draw(); bT[bnc++] = NOW; play(S_CARD); baNext = NOW + 900; }
        else baNext = NOW + 250;
        break; }
    default: ba_resolve(); return;
    }
    baStep++;
}
static void ba_start(void) {
    int tot = ba_total_bet();
    if (tot < 5 || tot > SV.bank) { play(S_NOPE); return; }
    if (bshoePos > 416 - 60) { ba_shuffle(); play(S_SHUFFLE); }
    SV.bank -= tot;
    for (int k = 0; k < 3; k++) baLast[k] = baBet[k];
    pn = bnc = 0; baStep = 0; baResult = -1; baPhase = BA_DEAL; baNext = NOW + 200;
    clear_overlays(); play(S_CHIP);
}
static void ba_click(int id) {
    static const int CV[4] = { 5, 25, 100, 500 };
    switch (id) {
    case BTN_MENU: play(S_BACK); screen = SC_BAMENU; return;
    case AB_CHIP0: case AB_CHIP1: case AB_CHIP2: case AB_CHIP3: baChip = id - AB_CHIP0; play(S_TICK); return;
    }
    if (baPhase == BA_DEAL) return;
    switch (id) {
    case AB_SPOT0: case AB_SPOT1: case AB_SPOT2: {
        if (baPhase == BA_DONE) { baPhase = BA_BET; memset(baBet, 0, sizeof baBet); pn = bnc = 0; clear_overlays(); }
        int v = CV[baChip];
        if (ba_total_bet() + v > SV.bank) { play(S_NOPE); return; }
        baBet[id - AB_SPOT0] += v; play(S_CHIP); return; }
    case AB_CLEAR: memset(baBet, 0, sizeof baBet); if (baPhase == BA_DONE) { baPhase = BA_BET; pn = bnc = 0; clear_overlays(); } play(S_CLICK); return;
    case AB_REBET: { int tot = baLast[0] + baLast[1] + baLast[2]; if (tot > SV.bank || tot == 0) { play(S_NOPE); return; } for (int k = 0; k < 3; k++) baBet[k] = baLast[k]; ba_start(); return; }
    case AB_DEAL: ba_start(); return;
    }
}
static void ba_total_pill(float cx, float y, int t, int hi, u32 col) {
    char s[8]; sint(s, t, 0);
    Ldisc(cx, y, 13, hi ? HEX(0xFFE68A) : col, hi ? HEX(0xD8A030) : scalec(col, .6f), 1);
    ring(LX(cx), LY(y), 13 * S, 11.5f * S, HEX(0xFFFFFF), HEX(0xFFFFFF), .6f);
    T(F_COND, 17, cx, y + 6, s, hi ? HEX(0x3A2410) : HEX(0xFFFFFF), 1, 1, 0);
}
static void draw_bac(void) {
    use_bg(BG_FELT);
    ba_layout();
    /* table printing */
    if (!land) Tg(F_SERIF, land ? 14 : 13, W / 2, baSerifY, "Banker pays 19 to 20  -  Tie pays 8 to 1", HEX(0xFFE9A8), HEX(0xD8B060), .5f, 1, .3f);
    T(F_COND, 20, baPX, baCY - 8, "PLAYER", HEX(0x9CC8FF), .9f, 1, 1.5f);
    T(F_COND, 20, baBX, baCY - 8, "BANKER", HEX(0xFFA8B4), .9f, 1, 1.5f);
    for (int i = 0; i < 4; i++) card_back(baShoeX - i * 1.2f, baShoeY + i * 1.2f, baCW * .8f, baCH * .8f, 1);
    /* cards */
    for (int i = 0; i < pn; i++) { float x; ba_hand_x(0, pn, i, &x); ba_card(x, baCY, pT[i], pc[i]); }
    for (int i = 0; i < bnc; i++) { float x; ba_hand_x(1, bnc, i, &x); ba_card(x, baCY, bT[i], bcards[i]); }
    float tpy = land ? baCY + baCH / 2 : baCY + baCH + 18, tdx = land ? baCW / 2 + baCW * .62f + 20 : 0;
    if (pn >= 2 && NOW > pT[1] + 300) ba_total_pill(baPX - tdx, tpy, ba_total(pc, pn), baResult == 0, HEX(0x2E64D8));
    if (bnc >= 2 && NOW > bT[1] + 300) ba_total_pill(baBX + tdx, tpy, ba_total(bcards, bnc), baResult == 2, HEX(0xC8344A));
    /* bead road */
    {
        int show = land ? 24 : 16, from = roadN > show ? roadN - show : 0;
        float bw = (W - 40) / show; if (bw > 16) bw = 16;
        float x0 = W / 2 - bw * show / 2;
        Lrr(x0 - 6, roadY - 11, x0 + bw * show + 6, roadY + 11, 11, HEX(0x0C2A18), HEX(0x0C2A18), .45f);
        for (int k = 0; k < show; k++) {
            float cx = x0 + bw * k + bw / 2;
            if (from + k >= roadN) { Ldisc(cx, roadY, 2, HEX(0xFFFFFF), HEX(0xFFFFFF), .15f); continue; }
            char c = road[from + k]; u32 col = c == 'P' ? HEX(0x3E7AE8) : c == 'B' ? HEX(0xE04A5E) : HEX(0x3EC06A);
            Ldisc(cx, roadY, bw * .38f, scalec(col, 1.15f), col, 1);
            char s[2] = { c, 0 }; T(F_BOLD, bw * .45f, cx, roadY + bw * .17f, s, HEX(0xFFFFFF), 1, 1, 0);
        }
    }
    /* bet spots */
    static const char *SN[3] = { "PLAYER", "TIE", "BANKER" }, *SP[3] = { "PAYS 1:1", "PAYS 8:1", "PAYS 0.95:1" };
    static const u32 SC[3] = { HEX(0x2E64D8), HEX(0x2E9E58), HEX(0xC8344A) };
    for (int k = 0; k < 3; k++) {
        float x0 = spotX[k], x1 = x0 + spotW, y0 = spotY, y1 = spotY + spotH;
        int win = baPhase == BA_DONE && (baResult == k || (baResult == 1 && k != 1 && baBet[k]));
        int pr = PRESSED(AB_SPOT0 + k);
        Lrr(x0, y0, x1, y1, 10, scalec(SC[k], pr ? .9f : .75f), scalec(SC[k], .45f), pr ? .7f : .5f);
        Lst(x0, y0, x1, y1, 10, 1.4f, win ? HEX(0xFFE68A) : HEX(0xFFF6DC), win ? 1 : .6f);
        T(F_COND, land ? 16 : 18, x0 + 10, y0 + (land ? 18 : 22), SN[k], HEX(0xFFFFFF), .95f, 0, 1.2f);
        T(F_BOLD, 8, x0 + 10, y0 + (land ? 30 : 36), SP[k], HEX(0xFFF6DC), .65f, 0, .6f);
        if (baBet[k]) {
            char b[16]; money(b, baBet[k]);
            chip_stack(x1 - 18, y1 - 14, 9, baBet[k] >= 500 ? HEX(0x8A4AD0) : baBet[k] >= 100 ? HEX(0x2A2A34) : baBet[k] >= 25 ? HEX(0x2E9E58) : HEX(0xD8384A), baBet[k] >= 100 ? 3 : 2, 1);
            if (land) T(F_BOLD, 11, x1 - 32, y0 + 18, b, HEX(0xFFFFFF), 1, 2, .3f);
            else T(F_BOLD, 11, x0 + 10, y1 - 8, b, HEX(0xFFFFFF), 1, 0, .3f);
        }
        btn(AB_SPOT0 + k, x0, y0, x1, y1);
    }
    /* chip selector */
    {
        static const int CV[4] = { 5, 25, 100, 500 };
        static const u32 CC[4] = { HEX(0xD8384A), HEX(0x2E9E58), HEX(0x2A2A34), HEX(0x8A4AD0) };
        float r = land ? 16 : 19, gap = land ? 40 : 52, x0 = land ? W - 4 * gap - 6 + gap / 2 : W / 2 - 1.5f * gap;
        for (int k = 0; k < 4; k++) {
            float cx = x0 + k * gap, cy = chipY - (baChip == k ? 5 : 0);
            if (baChip == k) Lell(cx, cy + r * .2f, r + 5, (r + 5) * .5f, HEX(0xFFE68A), HEX(0xFFE68A), .5f);
            chip(cx, cy, r, CC[k], CV[k] + ba_total_bet() <= SV.bank ? 1 : .4f);
            char v[8]; sint(v, CV[k], 0); T(F_BOLD, r * .55f, cx, cy + r * .2f, v, HEX(0xFFFFFF), 1, 1, 0);
            btn(AB_CHIP0 + k, cx - r - 4, cy - r - 4, cx + r + 4, cy + r + 4);
        }
        if (!land) T(F_BOLD, 9, W / 2, chipY + r + 14, "PICK A CHIP, THEN TAP A BET", HEX(0xFFFFFF), .45f, 1, 1);
    }
    draw_overlays();
    bank_strip(10, land ? 8 : 12, land ? 168 : 170);
    bar(baBarY, H);
    float m = 8, by0 = baBarY + 8, by1 = H - 8, mw = land ? 70 : 56;
    menu_button(m, by0, m + mw, by1);
    float ax = m + mw + 8, aw = W - ax - m;
    char lab[32], *d;
    if (baPhase == BA_DEAL) T(F_BOLD, 11.5f, ax + 4, (by0 + by1) / 2 + 4, "Dealing...", HEX(0xE6ECFF), .9f, 0, .3f);
    else if (baPhase == BA_DONE) {
        float cw = aw * .36f;
        pill(AB_CLEAR, ax, by0, ax + cw, by1, "NEW BETS", 0);
        int tot = baLast[0] + baLast[1] + baLast[2];
        d = scpy(lab, "REBET "); money(d, tot);
        pill(AB_REBET, ax + cw + 8, by0, ax + aw, by1, lab, tot && tot <= SV.bank ? 1 : 2);
    } else {
        float cw = aw * .36f;
        pill(AB_CLEAR, ax, by0, ax + cw, by1, "CLEAR", ba_total_bet() ? 0 : 2);
        d = scpy(lab, "DEAL "); money(d, ba_total_bet());
        pill(AB_DEAL, ax + cw + 8, by0, ax + aw, by1, lab, ba_total_bet() >= 5 ? 1 : 2);
    }
}
static int ba_animating(void) { return baPhase == BA_DEAL || overlays_active() || (pn && NOW - pT[pn - 1] < 400) || (bnc && NOW - bT[bnc - 1] < 400); }
