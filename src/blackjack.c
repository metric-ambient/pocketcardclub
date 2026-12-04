/* Blackjack: 6-deck shoe, dealer stands on soft 17, blackjack pays 3:2, double, one split. Shared bankroll. */

typedef struct { int c[12], n, bet, done, doubled, splitAces; i64 t[12]; } BJHand;
static int shoe[312], shoePos = 312;
static BJHand bh[2]; static int nbh, bact;
static int dcards[12], dn; static i64 dtime[12]; static int holeUp; static i64 holeT;
enum { BJ_BET, BJ_DEAL, BJ_PLAY, BJ_DEALER, BJ_DONE };
static int bjPhase = BJ_BET, bjBet = 10, dealStep;
static i64 bjNext;
static int bjResult[2], bjWon[2], bjStreak;   /* streak: hands won in a row (this session) */ /* result 0 lose 1 push 2 win 3 blackjack 4 dealer blackjack; won = profit shown */

enum { BB_DEAL = 300, BB_HIT, BB_STAND, BB_DOUBLE, BB_SPLIT, BB_CHIP0, BB_CHIP1, BB_CHIP2, BB_CHIP3, BB_CLEAR, BB_NEWBET, BB_AGAIN };
static const int CHIPV[4] = { 5, 25, 100, 500 };
static const u32 CHIPC[4] = { HEX(0xD8384A), HEX(0x2E9E58), HEX(0x2A2A34), HEX(0x8A4AD0) };

static int bj_val(int c) { int r = c % 13; return r <= 8 ? r + 2 : r <= 11 ? 10 : 11; }
static int bj_total(const int *cs, int n, int *soft) {
    int t = 0, aces = 0;
    for (int i = 0; i < n; i++) { int v = bj_val(cs[i]); t += v; if (v == 11) aces++; }
    while (t > 21 && aces) { t -= 10; aces--; }
    if (soft) *soft = aces > 0;
    return t;
}
static void bj_shuffle(void) {
    for (int i = 0; i < 312; i++) shoe[i] = i % 52;
    for (int i = 311; i > 0; i--) { int j = rnd(i + 1), t = shoe[i]; shoe[i] = shoe[j]; shoe[j] = t; }
    shoePos = 0;
}
static int bj_draw(void) { if (shoePos >= 312) bj_shuffle(); return shoe[shoePos++]; }

/* layout */
static float bjCW, bjCH, bjDY, bjPY, bjBarY, shoeX, shoeY;
static void bj_layout(void) {
    if (land) { bjCH = 76; bjBarY = H - 42; bjDY = 30; bjPY = 150; }
    else { bjCH = nbh > 1 ? 74 : 88; bjBarY = H - 52; bjDY = 74; bjPY = H * .47f; }
    bjCW = bjCH * .7f;
    shoeX = W - bjCW - 18; shoeY = land ? 14 : 22;
}
static float hand_x0(int h, int n) {
    float span = bjCW + (n - 1) * bjCW * .42f;
    if (nbh == 1) return W / 2 - span / 2;
    float cx = W / 2 + (h == 0 ? -1 : 1) * (land ? 120 : W * .24f);
    return cx - span / 2;
}
static void deal_anim_card(float tx, float ty, i64 t0, int card, int up) {
    float k = fclamp((NOW - t0) / 300.f, 0, 1);
    if (NOW < t0) return;
    float e = ease_out(k);
    float x = shoeX + (tx - shoeX) * e, y = shoeY + (ty - shoeY) * e;
    if (up && k > .55f) card_face(x, y, bjCW, bjCH, card, 1); else card_back(x, y, bjCW, bjCH, 1);
}

static void bj_overlay_hand(int h, const char *t, int style) {
    float x = hand_x0(h, bh[h].n) + (bjCW + (bh[h].n - 1) * bjCW * .42f) / 2;
    overlay(t, x, bjPY + bjCH / 2 + 10, land ? 30 : 34, style, 1900);
}
static void bj_resolve(void) {
    int soft, dt = bj_total(dcards, dn, &soft);
    int dBJ = dn == 2 && dt == 21;
    int paidTotal = 0, betTotal = 0, anyWin = 0, anyLose = 0;
    for (int h = 0; h < nbh; h++) {
        BJHand *p = &bh[h];
        int pt = bj_total(p->c, p->n, &soft);
        int pBJ = nbh == 1 && p->n == 2 && pt == 21;
        int pay = 0; char t[32], *d;
        betTotal += p->bet;
        (void)t; (void)d;
        if (pt > 21) bjResult[h] = 0;
        else if (pBJ && !dBJ) { pay = p->bet + p->bet * 3 / 2; bjResult[h] = 3; SV.bjBlackjacks++; }
        else if (dBJ && !pBJ) bjResult[h] = 4;
        else if (dt > 21 || pt > dt) { pay = p->bet * 2; bjResult[h] = 2; }
        else if (pt == dt) { pay = p->bet; bjResult[h] = 1; SV.bjPushes++; }
        else bjResult[h] = 0;
        bjWon[h] = pay - p->bet;
        if (bjResult[h] == 2 || bjResult[h] == 3) { anyWin = 1; SV.bjWins++; } else if (bjResult[h] == 0 || bjResult[h] == 4) anyLose = 1;
        paidTotal += pay; SV.bjHands++;
    }
    bank_add(paidTotal);
    int net = paidTotal - betTotal;
    for (int h = 0; h < nbh; h++) if (bh[h].doubled && (bjResult[h] == 2 || bjResult[h] == 3)) SV.achFlags |= AF_BJ_DOUBLE;
    if (nbh == 2 && bjResult[0] >= 2 && bjResult[0] <= 3 && bjResult[1] >= 2 && bjResult[1] <= 3) SV.achFlags |= AF_BJ_SPLIT;
    if (net > 0) { if (++bjStreak >= 5) SV.achFlags |= AF_BJ_STREAK; } else if (net < 0) bjStreak = 0;
    SV.bjNet += net;
    if (net > SV.bjBiggestWin) SV.bjBiggestWin = net;
    if (anyWin) play(net >= 200 ? S_BIGWIN : S_CHIME); else if (anyLose) play(S_LOSE); else play(S_DING);
    bjPhase = BJ_DONE;
    save_game();
}
static void bj_dealer_turn(void) { holeUp = 1; holeT = NOW; play(S_FLIP); bjPhase = BJ_DEALER; bjNext = NOW + 700; }
static void bj_advance(void) {
    while (bact < nbh && bh[bact].done) bact++;
    if (bact < nbh) return;
    int allBust = 1, soft;
    for (int h = 0; h < nbh; h++) if (bj_total(bh[h].c, bh[h].n, &soft) <= 21) allBust = 0;
    if (allBust) { holeUp = 1; holeT = NOW; bj_resolve(); return; }
    bj_dealer_turn();
}
static void bj_hit_hand(int h) {
    BJHand *p = &bh[h];
    p->c[p->n] = bj_draw(); p->t[p->n] = NOW; p->n++;
    play(S_CARD);
    int soft, t = bj_total(p->c, p->n, &soft);
    if (t > 21) { p->done = 1; play_snd(S_NOPE, 250, .6f); }
    else if (t == 21) p->done = 1;
}
static void bj_start_deal(void) {
    if (bjBet < 5 || bjBet > SV.bank) { play(S_NOPE); return; }
    if (shoePos > 312 - 60) { bj_shuffle(); play(S_SHUFFLE); }
    SV.bank -= bjBet; SV.bjLastBet = bjBet;
    memset(bh, 0, sizeof bh); nbh = 1; bact = 0; bh[0].bet = bjBet;
    dn = 0; holeUp = 0; dealStep = 0; bjPhase = BJ_DEAL; bjNext = NOW + 150;
    clear_overlays();
    play(S_CHIP);
}
static int can_double(void) { BJHand *p = &bh[bact]; return bjPhase == BJ_PLAY && p->n == 2 && SV.bank >= p->bet && !p->splitAces; }
static int can_split(void) { BJHand *p = &bh[bact]; return bjPhase == BJ_PLAY && nbh == 1 && p->n == 2 && bj_val(p->c[0]) == bj_val(p->c[1]) && SV.bank >= p->bet; }

static void bj_update(void) {
    if (bjPhase == BJ_DEAL && NOW >= bjNext) {
        if (dealStep == 0 || dealStep == 2) { BJHand *p = &bh[0]; p->c[p->n] = bj_draw(); p->t[p->n] = NOW; p->n++; }
        else { dcards[dn] = bj_draw(); dtime[dn] = NOW; dn++; }
        play(S_CARD);
        dealStep++; bjNext = NOW + 420;
        if (dealStep == 4) {
            int soft, pt = bj_total(bh[0].c, 2, &soft), dt = bj_total(dcards, 2, &soft);
            bjPhase = BJ_PLAY;
            if (dt == 21 || pt == 21) { bh[0].done = 1; holeUp = 1; holeT = NOW + 400; bjPhase = BJ_DEALER; bjNext = NOW + 900; if (dt == 21) dn = 2; }
        }
    } else if (bjPhase == BJ_DEALER && NOW >= bjNext) {
        int soft, dt = bj_total(dcards, dn, &soft), pt = bj_total(bh[0].c, bh[0].n, &soft);
        int naturalEnd = nbh == 1 && bh[0].n == 2 && (pt == 21 || dt == 21) && dn == 2;
        if (!naturalEnd && dt < 17 && dn < 12) { dcards[dn] = bj_draw(); dtime[dn] = NOW; dn++; play(S_CARD); bjNext = NOW + 700; }
        else bj_resolve();
    }
}
static void bj_click(int id) {
    switch (id) {
    case BTN_MENU: play(S_BACK); screen = SC_BJMENU; return;
    case BB_DEAL: case BB_AGAIN: if (bjPhase == BJ_BET || bjPhase == BJ_DONE) { if (bjBet > SV.bank) bjBet = SV.bank / 5 * 5; bj_start_deal(); } return;
    case BB_NEWBET: play(S_CLICK); bjPhase = BJ_BET; nbh = 0; dn = 0; clear_overlays(); return;
    case BB_CLEAR: bjBet = 0; play(S_CLICK); return;
    }
    if (id >= BB_CHIP0 && id <= BB_CHIP3 && bjPhase == BJ_BET) {
        int v = CHIPV[id - BB_CHIP0];
        if (bjBet + v > SV.bank || bjBet + v > 10000) { play(S_NOPE); return; }
        bjBet += v; play(S_CHIP); return;
    }
    if (bjPhase != BJ_PLAY) return;
    BJHand *p = &bh[bact];
    switch (id) {
    case BB_HIT: bj_hit_hand(bact); bj_advance(); break;
    case BB_STAND: p->done = 1; play(S_CHECK); bj_advance(); break;
    case BB_DOUBLE: if (can_double()) { SV.bank -= p->bet; p->bet *= 2; p->doubled = 1; play(S_CHIP); bj_hit_hand(bact); p->done = 1; bj_advance(); } break;
    case BB_SPLIT:
        if (can_split()) {
            SV.bank -= p->bet;
            bh[1] = bh[0]; bh[1].n = 1; bh[1].c[0] = bh[0].c[1]; bh[1].t[0] = NOW; bh[0].n = 1; nbh = 2;
            int aces = bj_val(bh[0].c[0]) == 11;
            play(S_CHIP);
            bj_hit_hand(0); bj_hit_hand(1);
            bh[1].t[1] = NOW + 250;
            if (aces) { bh[0].done = bh[1].done = 1; bh[0].splitAces = bh[1].splitAces = 1; }
            bact = 0; bj_advance();
        }
        break;
    }
}
static void total_pill(float cx, float y, const char *t, int hi) {
    float tw = Tw(F_BOLD, 11, t, .5f);
    Lrr(cx - tw / 2 - 9, y, cx + tw / 2 + 9, y + 18, 9, hi ? HEX(0xFFE6A0) : HEX(0x1E2A70), hi ? HEX(0xE0B050) : HEX(0x101850), .92f);
    T(F_BOLD, 11, cx, y + 13, t, hi ? HEX(0x3A2410) : HEX(0xFFFFFF), 1, 1, .5f);
}
static void draw_bj(void) {
    use_bg(BG_FELT);
    bj_layout();
    int soft;
    /* felt printing */
    float my = land ? H * .5f - 6 : (bjDY + bjCH + bjPY) / 2 + 6, mx = land ? W * .2f : W / 2;
    Tg(F_SERIF, land ? 15 : 17, mx, my, "Blackjack pays 3 to 2", HEX(0xFFE9A8), HEX(0xD8B060), .55f, 1, .4f);
    T(F_BOLD, land ? 8 : 9, mx, my + 15, "DEALER STANDS ON ALL 17s", HEX(0xFFE9A8), .4f, 1, 1.2f);
    /* shoe */
    for (int i = 0; i < 4; i++) card_back(shoeX - i * 1.2f, shoeY + i * 1.2f, bjCW, bjCH, 1);
    /* dealer */
    float dspan = bjCW + (dn > 0 ? dn - 1 : 0) * bjCW * .42f, dx0 = W / 2 - dspan / 2;
    for (int i = 0; i < dn; i++) {
        int up = i != 1 || holeUp;
        if (i == 1 && holeUp && NOW >= holeT) {
            float k = fclamp((NOW - holeT) / 220.f, 0, 1);
            if (k < .5f) card_back(dx0 + i * bjCW * .42f, bjDY, bjCW, bjCH, 1); else card_face(dx0 + i * bjCW * .42f, bjDY, bjCW, bjCH, dcards[i], 1);
        } else deal_anim_card(dx0 + i * bjCW * .42f, bjDY, dtime[i], dcards[i], up && !(i == 1 && NOW < holeT));
    }
    if (dn) {
        char t[24];
        if (holeUp && NOW >= holeT) { int dt = bj_total(dcards, dn, &soft); char *e = sint(t, dt, 0); if (dt > 21) scpy(e, "  BUST"); }
        else { int v = bj_val(dcards[0]); sint(t, v, 0); }
        T(F_BOLD, 10, W / 2, bjDY - 8, "DEALER", HEX(0xFFFFFF), .7f, 1, 1.2f);
        total_pill(W / 2, bjDY + bjCH + 8, t, 0);   /* under the cards, matching the player's hands */
    } else T(F_BOLD, 10, W / 2, bjDY + bjCH / 2, "DEALER", HEX(0xFFFFFF), .5f, 1, 1.2f);
    /* player hands */
    for (int h = 0; h < nbh; h++) {
        BJHand *p = &bh[h];
        float x0 = hand_x0(h, p->n);
        if (nbh > 1 && h == bact && bjPhase == BJ_PLAY) Lrr(x0 - 6, bjPY - 6, x0 + bjCW + (p->n - 1) * bjCW * .42f + 6, bjPY + bjCH + 6, 8, HEX(0xFFD34D), HEX(0xFFB030), .35f + .2f * fsin(NOW * .008f));
        for (int i = 0; i < p->n; i++) deal_anim_card(x0 + i * bjCW * .42f, bjPY, p->t[i], p->c[i], 1);
        if (p->n) {
            int t = bj_total(p->c, p->n, &soft); char s[24], *d = s;
            if (soft && t < 21 && !p->done) d = scpy(d, "SOFT ");
            sint(d, t, 0);
            float span = bjCW + (p->n - 1) * bjCW * .42f;
            total_pill(x0 + span / 2, bjPY + bjCH + 8, s, bjPhase == BJ_DONE && (bjResult[h] == 2 || bjResult[h] == 3));
            int busted = bj_total(p->c, p->n, &soft) > 21;
            if (bjPhase == BJ_DONE || busted) {   /* the result stays printed under the hand until the next deal */
                static const char *R[5] = { "LOSE", "PUSH", "WIN +", "BLACKJACK! +", "DEALER BLACKJACK" };
                static const u32 RC[5] = { HEX(0xFFB0BC), HEX(0xE6ECFF), HEX(0xA8FFB8), HEX(0xFFE68A), HEX(0xFFB0BC) };
                char r[40]; int k = bjPhase == BJ_DONE ? bjResult[h] : 0;
                if (busted) scpy(r, "BUST"); else { char *e = scpy(r, R[k]); if (k == 2 || k == 3) money(e, bjWon[h]); }
                if (land) {   /* not enough room below in landscape: print it beside the hand */
                    float rx = x0 + span + 14, room = nbh > 1 && h == 0 ? hand_x0(1, bh[1].n) - rx - 10 : W - rx - 14;
                    T(F_COND, Tfit(F_COND, 22, r, 1, room), rx, bjPY + bjCH / 2 + 8, r, busted ? RC[0] : RC[k], 1, 0, 1);
                } else T(F_COND, Tfit(F_COND, 22, r, 1, nbh > 1 ? W / 2 - 16 : W - 40), x0 + span / 2, bjPY + bjCH + 52, r, busted ? RC[0] : RC[k], 1, 1, 1);
            }
            /* bet chips */
            float cx = land ? x0 - 40 : x0 + span / 2, cy = land ? bjPY + bjCH / 2 : bjPY - 14;
            int n = p->bet >= 500 ? 4 : p->bet >= 100 ? 3 : p->bet >= 25 ? 2 : 1;
            chip_stack(cx - 18, cy, 8, p->bet >= 100 ? CHIPC[2] : CHIPC[1], n, 1);
            char b[24]; money(b, p->bet); T(F_BOLD, 10.5f, cx - 4, cy + 4, b, HEX(0xFFFFFF), 1, 0, .3f);
        }
    }
    /* betting area */
    if (bjPhase == BJ_BET) {
        float cy = bjPY + bjCH * .45f;
        Ldisc(W / 2, cy, 34, HEX(0xFFFFFF), HEX(0xFFFFFF), .12f);
        ring(LX(W / 2), LY(cy), 34 * S, 32 * S, HEX(0xFFE9A8), HEX(0xFFE9A8), .5f);
        char b[24]; money(b, bjBet);
        if (bjBet > 0) chip_stack(W / 2, cy + 4, 12, bjBet >= 500 ? CHIPC[3] : bjBet >= 100 ? CHIPC[2] : bjBet >= 25 ? CHIPC[1] : CHIPC[0], bjBet >= 100 ? 4 : 2, 1);
        To(F_COND, 24, W / 2, cy + 46, b, HEX(0xFFFFFF), HEX(0xFFF2C8), HEX(0x0A2A18), 1, 1, 1, .5f);
        if (SV.bank < 5) T(F_BOLD, Tfit(F_BOLD, 11, "WIN SOME CHIPS AT THE BACK ROOM TO PLAY", .5f, W - 20), W / 2, cy - 46, "WIN SOME CHIPS AT THE BACK ROOM TO PLAY", HEX(0xFFE9A8), 1, 1, .5f);
        /* chip tray */
        float ty = bjBarY - (land ? 36 : 62), tx = land ? W - 4 * 50 - 14 : W / 2 - 1.5f * 64;
        for (int k = 0; k < 4; k++) {
            float cx = land ? tx + k * 50 + 22 : tx + k * 64, r = land ? 19 : 27;
            int ok = bjBet + CHIPV[k] <= SV.bank;
            float lift = PRESSED(BB_CHIP0 + k) ? 3 : 0;
            chip(cx, ty - lift, r, CHIPC[k], ok ? 1 : .35f);
            char v[8]; sint(v, CHIPV[k], 0);
            T(F_BOLD, r * .55f, cx, ty - lift + r * .2f, v, HEX(0xFFFFFF), ok ? 1 : .4f, 1, 0);
            btn(BB_CHIP0 + k, cx - r - 4, ty - r - 6, cx + r + 4, ty + r + 4);
        }
    }
    draw_overlays();
    /* bank */
    bank_strip(10, land ? 10 : 12, land ? 200 : 190);
    /* bar */
    bar(bjBarY, H);
    float m = 8, by0 = bjBarY + 8, by1 = H - 8, mw = land ? 70 : 62;
    menu_button(m, by0, m + mw, by1);
    float ax = m + mw + 10, aw = W - ax - m;
    char lab[32], *d;
    if (bjPhase == BJ_BET) {
        float cw = aw * .38f;
        pill(BB_CLEAR, ax, by0, ax + cw, by1, "CLEAR", bjBet ? 0 : 2);
        d = scpy(lab, "DEAL "); money(d, bjBet);
        pill(BB_DEAL, ax + cw + 8, by0, ax + aw, by1, lab, bjBet >= 5 && bjBet <= SV.bank ? 1 : 2);
    } else if (bjPhase == BJ_PLAY) {
        int nb = 2 + can_double() + can_split();
        float pw = (aw - (nb - 1) * 7) / nb, x = ax;
        pill(BB_HIT, x, by0, x + pw, by1, "HIT", 1); x += pw + 7;
        pill(BB_STAND, x, by0, x + pw, by1, "STAND", 0); x += pw + 7;
        if (can_double()) { pill(BB_DOUBLE, x, by0, x + pw, by1, "DOUBLE", 0); x += pw + 7; }
        if (can_split()) pill(BB_SPLIT, x, by0, x + pw, by1, "SPLIT", 3);
    } else if (bjPhase == BJ_DONE) {
        float cw = aw * .44f;
        pill(BB_NEWBET, ax, by0, ax + cw, by1, "CHANGE BET", 0);
        int againBet = bjBet <= SV.bank ? bjBet : SV.bank / 5 * 5;
        d = scpy(lab, "DEAL "); money(d, againBet);
        pill(BB_AGAIN, ax + cw + 8, by0, ax + aw, by1, lab, againBet >= 5 ? 1 : 2);
    } else T(F_BOLD, 11.5f, ax + 4, (by0 + by1) / 2 + 4, bjPhase == BJ_DEAL ? "Dealing..." : "Dealer's turn...", HEX(0xE6ECFF), .9f, 0, .3f);
}
static int bj_animating(void) {
    if (bjPhase == BJ_DEAL || bjPhase == BJ_DEALER || overlays_active() || (NOW - holeT) < 400) return 1;
    /* a hit / double / split card is still sliding out of the shoe and turning face up */
    for (int h = 0; h < nbh; h++) for (int i = 0; i < bh[h].n; i++) if (NOW - bh[h].t[i] < 360) return 1;
    for (int i = 0; i < dn; i++) if (NOW - dtime[i] < 360) return 1;
    return 0;
}
