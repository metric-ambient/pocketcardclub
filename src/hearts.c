/* Hearts: the player + 3 computer players. Pass left/right/across/hold, 2 of clubs leads, hearts must be broken,
   no points on the first trick, shoot the moon, game ends at 100 (lowest score wins). */

#define QS 10            /* queen of spades: suit 0 (spades), rank 10 */
#define TWO_CLUBS 39     /* suit 3 (clubs), rank 0 */
static const char *HNAME[4] = { "You", "Mabel", "Otis", "Lucy" };
static int hHand[4][13], hN[4], hTrick[4], hTrickN, hLeader, hTurn, hTaken[4], hScore[4], hLast[4];
static int hBroken, hTrickNo, hPassDir, hPhase, hSel[13], hRecv[3], hLive, hMoon, hGameWinner;
static int hQSeen;       /* queen of spades already played this hand */
static i64 hNext, hTrickT, hPlayT[4], hRecvT;
static int hSweepTo = -1;
enum { HP_PASS, HP_PLAY, HP_TRICK, HP_HANDEND, HP_OVER };
enum { HR_CARD = 1200, HR_PASS = 1220, HR_CONT, HR_NEWGAME };

static int hsuit(int c) { return c / 13; }
static int hrank(int c) { return c % 13; }
static int hpoints(int c) { return hsuit(c) == 1 ? 1 : c == QS ? 13 : 0; }
static int hdelay(void) { return speedSet == 0 ? 1000 : speedSet == 1 ? 720 : 340; }
static void hsort(int p) {   /* order: clubs, diamonds, spades, hearts, low to high */
    static const int SO[4] = { 2, 3, 1, 0 };
    for (int i = 1; i < hN[p]; i++) for (int j = i; j > 0; j--) {
        int a = hHand[p][j - 1], b = hHand[p][j];
        int ka = SO[hsuit(a)] * 13 + hrank(a), kb = SO[hsuit(b)] * 13 + hrank(b);
        if (ka > kb) { hHand[p][j - 1] = b; hHand[p][j] = a; } else break;
    }
}
static int has_suit(int p, int s) { for (int i = 0; i < hN[p]; i++) if (hsuit(hHand[p][i]) == s) return 1; return 0; }
static int only_points(int p) { for (int i = 0; i < hN[p]; i++) if (!hpoints(hHand[p][i])) return 0; return 1; }
static int only_hearts(int p) { for (int i = 0; i < hN[p]; i++) if (hsuit(hHand[p][i]) != 1) return 0; return 1; }
static int legal(int p, int c) {
    if (hTrickN == 0) {
        if (hTrickNo == 0) return c == TWO_CLUBS;
        if (hsuit(c) == 1 && !hBroken && !only_hearts(p)) return 0;
        return 1;
    }
    int lead = hsuit(hTrick[hLeader]);
    if (has_suit(p, lead)) return hsuit(c) == lead;
    if (hTrickNo == 0 && hpoints(c) && !only_points(p)) return 0;
    return 1;
}
static void deal_hearts(void) {
    int d[52]; for (int i = 0; i < 52; i++) d[i] = i;
    for (int i = 51; i > 0; i--) { int j = rnd(i + 1), t = d[i]; d[i] = d[j]; d[j] = t; }
    for (int p = 0; p < 4; p++) { hN[p] = 13; for (int i = 0; i < 13; i++) hHand[p][i] = d[p * 13 + i]; hsort(p); hTaken[p] = 0; }
    memset(hSel, 0, sizeof hSel); hTrickN = 0; hTrickNo = 0; hBroken = 0; hQSeen = 0; hMoon = -1; hSweepTo = -1;
    for (int p = 0; p < 4; p++) hTrick[p] = -1;
    hPhase = hPassDir == 3 ? HP_PLAY : HP_PASS;
    play(S_SHUFFLE);
    if (hPhase == HP_PLAY) { for (int p = 0; p < 4; p++) for (int i = 0; i < 13; i++) if (hHand[p][i] == TWO_CLUBS) { hLeader = hTurn = p; } hNext = NOW + hdelay() + 500; }
}
static void hearts_new_game(void) {
    memset(hScore, 0, sizeof hScore); memset(hLast, 0, sizeof hLast);
    hPassDir = 0; hLive = 1; hGameWinner = -1;
    SV.hrtGames++; save_game();
    deal_hearts();
}
static void remove_card(int p, int c) { for (int i = 0; i < hN[p]; i++) if (hHand[p][i] == c) { for (int j = i; j < hN[p] - 1; j++) hHand[p][j] = hHand[p][j + 1]; hN[p]--; return; } }

/* ---------- computer players ---------- */
static void ai_pass(int p, int *out) {
    int spades = 0, hasQ = 0, cnt[4] = {0};
    for (int i = 0; i < 13; i++) { int c = hHand[p][i]; cnt[hsuit(c)]++; if (hsuit(c) == 0) spades++; if (c == QS) hasQ = 1; }
    int score[13];
    for (int i = 0; i < 13; i++) {
        int c = hHand[p][i], s = hsuit(c), r = hrank(c);
        int v = r * 2;
        if (c == QS) v = spades >= 5 ? 10 : 100;
        else if (s == 0 && r > 10) v = (!hasQ && spades < 4) ? 80 : 6;
        else if (s == 1) v = 20 + r * 3;
        else if (cnt[s] <= 2) v += 15;
        score[i] = v;
    }
    for (int k = 0; k < 3; k++) { int bi = -1; for (int i = 0; i < 13; i++) if (score[i] >= 0 && (bi < 0 || score[i] > score[bi])) bi = i; out[k] = hHand[p][bi]; score[bi] = -1; }
}
static int ai_play(int p) {
    int leg[13], n = 0;
    for (int i = 0; i < hN[p]; i++) if (legal(p, hHand[p][i])) leg[n++] = hHand[p][i];
    if (n == 1) return leg[0];
    int hasQ = 0; for (int i = 0; i < hN[p]; i++) if (hHand[p][i] == QS) hasQ = 1;
    if (hTrickN == 0) {
        /* lead: smoke out the queen with low spades if safe, otherwise lead the lowest non-heart */
        int best = -1;
        if (!hasQ && !hQSeen) for (int i = 0; i < n; i++) { int c = leg[i]; if (hsuit(c) == 0 && hrank(c) < 10 && (best < 0 || hrank(c) < hrank(best))) best = c; }
        if (best >= 0) return best;
        for (int i = 0; i < n; i++) { int c = leg[i]; if (c == QS) continue; int pen = (hsuit(c) == 1) * 20 + (hsuit(c) == 0 && hrank(c) > 10 && !hQSeen) * 15;
            if (best < 0 || hrank(c) + pen < hrank(best) + ((hsuit(best) == 1) * 20 + (hsuit(best) == 0 && hrank(best) > 10 && !hQSeen) * 15)) best = c; }
        return best >= 0 ? best : leg[0];
    }
    int lead = hsuit(hTrick[hLeader]), win = -1, pts = 0;
    for (int q = 0; q < 4; q++) if (hTrick[q] >= 0) { int c = hTrick[q]; pts += hpoints(c); if (hsuit(c) == lead && (win < 0 || hrank(c) > hrank(win))) win = c; }
    if (hsuit(leg[0]) == lead) {
        /* duck under the winning card if possible (dropping the queen when someone played K/A of spades) */
        int under = -1, high = -1;
        for (int i = 0; i < n; i++) { int c = leg[i]; if (hrank(c) < hrank(win) && (under < 0 || hrank(c) > hrank(under))) under = c; if (high < 0 || hrank(c) > hrank(high)) high = c; }
        if (under >= 0) return under;
        if (hTrickN == 3 && pts == 0) { if (high == QS && n > 1) { int alt = -1; for (int i = 0; i < n; i++) if (leg[i] != QS && (alt < 0 || hrank(leg[i]) > hrank(alt))) alt = leg[i]; if (alt >= 0) return alt; } return high; }
        int low = -1; for (int i = 0; i < n; i++) if (leg[i] != QS && (low < 0 || hrank(leg[i]) < hrank(low))) low = leg[i];
        return low >= 0 ? low : leg[0];
    }
    /* void in the led suit: dump the queen, then high spades, then the highest heart, then the highest card */
    for (int i = 0; i < n; i++) if (leg[i] == QS) return QS;
    int best = -1;
    for (int i = 0; i < n; i++) { int c = leg[i]; if (hsuit(c) == 0 && hrank(c) > 10 && !hQSeen) return c; }
    for (int i = 0; i < n; i++) { int c = leg[i]; if (hsuit(c) == 1 && (best < 0 || hrank(c) > hrank(best))) best = c; }
    if (best >= 0) return best;
    for (int i = 0; i < n; i++) if (best < 0 || hrank(leg[i]) > hrank(best)) best = leg[i];
    return best;
}

/* ---------- flow ---------- */
static void play_card(int p, int c) {
    remove_card(p, c);
    hTrick[p] = c; hTrickN++; hPlayT[p] = NOW;
    if (hsuit(c) == 1 && !hBroken) { hBroken = 1; if (hTrickNo > 0 || hTrickN > 1) overlay("HEARTS BROKEN", W / 2, H * .5f + 4, land ? 26 : 28, 3, 1400); }
    if (c == QS) { hQSeen = 1; play_snd(S_ALLIN, 120, .45f); }
    play(S_CARD);
    if (hTrickN == 4) { hPhase = HP_TRICK; hTrickT = NOW; hNext = NOW + 1000; }
    else { hTurn = (p + 1) % 4; hNext = NOW + hdelay(); }
}
static void finish_hand(void) {
    for (int p = 0; p < 4; p++) if (hTaken[p] == 26) hMoon = p;
    for (int p = 0; p < 4; p++) {
        int add = hMoon >= 0 ? (p == hMoon ? 0 : 26) : hTaken[p];
        hLast[p] = add; hScore[p] += add;
    }
    if (hMoon == 0) { SV.hrtMoons++; bank_add(25); SV.hrtEarned += 25; play(S_BIGWIN); overlay("YOU SHOT THE MOON!", W / 2, H * .3f, land ? 32 : 34, 2, 2600); }
    else if (hMoon > 0) { char t[40], *d = scpy(t, HNAME[hMoon]); scpy(d, " shot the moon"); overlay(t, W / 2, H * .3f, land ? 28 : 30, 3, 2600); play(S_LOSE); }
    int over = 0; for (int p = 0; p < 4; p++) if (hScore[p] >= 100) over = 1;
    if (over) {
        int w = 0; for (int p = 1; p < 4; p++) if (hScore[p] < hScore[w]) w = p;
        hGameWinner = w; hPhase = HP_OVER;
        if (w == 0) { SV.hrtWins++; bank_add(75); SV.hrtEarned += 75; play_snd(S_BIGWIN, 300, 1); } else play_snd(S_LOSE, 300, 1);
    } else { hPhase = HP_HANDEND; if (hMoon < 0) play(hLast[0] == 0 ? S_CHIME : S_DING); }
    save_game();
}
static void hearts_update(void) {
    if (!hLive) hearts_new_game();
    if (hPhase == HP_PLAY && hTurn != 0 && NOW >= hNext) play_card(hTurn, ai_play(hTurn));
    else if (hPhase == HP_TRICK && NOW >= hNext) {
        if (hSweepTo < 0) {
            int lead = hsuit(hTrick[hLeader]), w = hLeader;
            for (int p = 0; p < 4; p++) if (hsuit(hTrick[p]) == lead && hrank(hTrick[p]) > hrank(hTrick[w])) w = p;
            int pts = 0; for (int p = 0; p < 4; p++) pts += hpoints(hTrick[p]);
            hTaken[w] += pts; hSweepTo = w; hNext = NOW + 320; hTrickT = NOW;
            play(S_FLIP); play_snd(S_FLIP, 60, .7f);
            if (pts && w == 0) play_snd(S_NOPE, 150, .5f);
        } else {
            int w = hSweepTo; hSweepTo = -1;
            for (int p = 0; p < 4; p++) hTrick[p] = -1;
            hTrickN = 0; hTrickNo++; hLeader = hTurn = w;
            if (hTrickNo == 13) finish_hand();
            else { hPhase = HP_PLAY; hNext = NOW + hdelay(); }
        }
    }
}
static void do_pass(void) {
    int give[4][3], k = 0;
    for (int i = 0; i < 13 && k < 3; i++) if (hSel[i]) give[0][k++] = hHand[0][i];
    for (int p = 1; p < 4; p++) ai_pass(p, give[p]);
    int off = hPassDir == 0 ? 1 : hPassDir == 1 ? 3 : 2;
    for (int p = 0; p < 4; p++) for (int j = 0; j < 3; j++) remove_card(p, give[p][j]);
    for (int p = 0; p < 4; p++) { int to = (p + off) % 4; for (int j = 0; j < 3; j++) hHand[to][hN[to]++] = give[p][j]; hsort(to); }
    int from = (4 - off) % 4; for (int j = 0; j < 3; j++) hRecv[j] = give[from][j];
    hRecvT = NOW; memset(hSel, 0, sizeof hSel);
    for (int p = 0; p < 4; p++) for (int i = 0; i < 13; i++) if (hHand[p][i] == TWO_CLUBS) hLeader = hTurn = p;
    hPhase = HP_PLAY; hNext = NOW + hdelay() + 900;
    play(S_SHUFFLE);
}
static void hearts_click(int id) {
    if (id == BTN_MENU) { play(S_BACK); screen = SC_HTMENU; return; }
    if (id >= HR_CARD && id < HR_CARD + 13) {
        int i = id - HR_CARD; if (i >= hN[0]) return;
        if (hPhase == HP_PASS) {
            int n = 0; for (int k = 0; k < 13; k++) n += hSel[k];
            if (hSel[i]) hSel[i] = 0; else if (n < 3) hSel[i] = 1; else { play(S_NOPE); return; }
            play(S_TICK); return;
        }
        if (hPhase == HP_PLAY && hTurn == 0) { int c = hHand[0][i]; if (legal(0, c)) play_card(0, c); else play(S_NOPE); }
        return;
    }
    if (id == HR_PASS && hPhase == HP_PASS) { int n = 0; for (int k = 0; k < 13; k++) n += hSel[k]; if (n == 3) do_pass(); else play(S_NOPE); return; }
    if (id == HR_CONT && hPhase == HP_HANDEND) { hPassDir = (hPassDir + 1) % 4; clear_overlays(); deal_hearts(); return; }
    if (id == HR_NEWGAME) { clear_overlays(); hearts_new_game(); return; }
}

/* ---------- drawing ---------- */
static float hCW, hCH, hBarY, hHandY, hCx, hCy;
static void h_layout(void) {
    if (land) { hBarY = H - 42; hCH = 66; hCW = hCH * .7f; hHandY = hBarY - 8 - hCH; hCx = W / 2; hCy = 112; }
    else { hBarY = H - 52; hCW = 50; hCH = 70; hHandY = hBarY - 12 - hCH; hCx = W / 2; hCy = H * .44f; }
}
static void trick_pos(int p, float *x, float *y) {
    float dx = land ? hCW * 1.05f : hCW * .82f, dy = land ? hCH * .45f : hCH * .55f;
    float ox[4] = { 0, -dx, 0, dx }, oy[4] = { dy, 0, -dy, 0 };
    *x = hCx + ox[p] - hCW / 2; *y = hCy + oy[p] - hCH / 2;
}
static void seat_anchor(int p, float *x, float *y) {
    if (p == 0) { *x = W / 2; *y = hHandY + hCH / 2; }
    else if (p == 1) { *x = land ? 70 : 34; *y = hCy; }
    else if (p == 2) { *x = W / 2; *y = land ? 24 : 54; }
    else { *x = land ? W - 70 : W - 34; *y = hCy; }
}
static void name_plate(int p, float cx, float cy) {
    char nm[16], sc[24], *d; upcase(nm, HNAME[p]);
    d = sint(sc, hScore[p], 0);
    if (hTaken[p] && hPhase != HP_OVER && hPhase != HP_HANDEND) { d = scpy(d, "  +"); sint(d, hTaken[p], 0); }
    float w = fmaxf_(Tw(F_BOLD, 10, nm, .6f), Tw(F_BOLD, 10, sc, .2f)) + 22, h = 34;
    int turn = hPhase == HP_PLAY && hTurn == p;
    copper(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, 7, 1, HEX(0xFF9A3C), turn ? .55f + .4f * fsin(NOW * .008f) : 0);
    T(F_BOLD, 10, cx, cy - 3, nm, HEX(0x4A2E44), 1, 1, .6f);
    navy_box(cx - w / 2 + 4, cy + 1, cx + w / 2 - 4, cy + h / 2 - 3, 3, 1);
    T(F_BOLD, 9.5f, cx, cy + 12, sc, HEX(0xFFFFFF), 1, 1, .2f);
}
static void draw_hearts(void) {
    use_bg(BG_FELT);
    h_layout();
    /* opponents: fanned backs + plates */
    for (int p = 1; p < 4; p++) {
        float ax, ay; seat_anchor(p, &ax, &ay);
        float bw = land ? 26 : 22, bh = bw * 1.4f;
        int n = hN[p];
        for (int i = 0; i < n; i++) {
            float t = (i - (n - 1) / 2.f);
            if (p == 2) card_back_rot(ax + t * bw * .32f, ay - 6 + fabs_(t) * .4f, bw, bh, t * .05f, 1);
            else card_back_rot(ax + (p == 1 ? -1 : 1) * fabs_(t) * .4f, ay + t * bw * .32f, bw, bh, 1.5708f + t * .05f, 1);
        }
        float px = ax, py = ay;
        if (p == 2) { if (land) { px = ax + 96; py = ay; } else py = ay + bh / 2 + 20; } else { px = p == 1 ? ax + (land ? 4 : 6) : ax - (land ? 4 : 6); py = ay + (land ? 46 : 64); }
        if (land && p != 2) { px = p == 1 ? ax + 64 : ax - 64; py = ay; }
        name_plate(p, px, py);
    }
    /* trick */
    for (int k = 0; k < 4; k++) {
        int p = (hLeader + k) % 4;
        if (hTrick[p] < 0) continue;
        float tx, ty; trick_pos(p, &tx, &ty);
        float sx, sy; seat_anchor(p, &sx, &sy); sx -= hCW / 2; sy -= hCH / 2;
        float e = ease_out(fclamp((NOW - hPlayT[p]) / 260.f, 0, 1));
        float x = sx + (tx - sx) * e, y = sy + (ty - sy) * e, a = 1;
        if (hSweepTo >= 0) {
            float k2 = ease_out(fclamp((NOW - hTrickT) / 300.f, 0, 1)), wx, wy; seat_anchor(hSweepTo, &wx, &wy); wx -= hCW / 2; wy -= hCH / 2;
            x = tx + (wx - tx) * k2; y = ty + (wy - ty) * k2; a = 1 - k2 * .7f;
        }
        card_face(x, y, hCW, hCH, hTrick[p], a);
    }
    if (hPhase == HP_PLAY && hTrickN == 0 && hTrickNo == 0 && hTurn == 0) T(F_BOLD, 11, hCx, hCy + 4, "LEAD THE 2 OF CLUBS", HEX(0xFFE9A8), .8f, 1, 1);
    /* player's hand: one fanned row, or two staggered rows when a narrow screen would bury the indexes */
    int n = hN[0];
    int myTurn = hPhase == HP_PLAY && hTurn == 0;
    int rows = (!land && n > 8) ? 2 : 1, top = rows == 2 ? (n + 1) / 2 : n;
    float rowOff = hCH * .46f;
    for (int i = 0; i < n; i++) {
        int r = rows == 2 && i >= top, k = r ? i - top : i, cnt = r ? n - top : top;
        float avail = W - 16 - hCW, step = cnt > 1 ? fminf_(hCW * (rows == 2 ? .78f : .62f), avail / (cnt - 1)) : 0;
        float x0 = W / 2 - (hCW + step * (cnt - 1)) / 2 + (rows == 2 && !r && cnt > n - top ? 0 : 0);
        int c = hHand[0][i];
        float x = x0 + k * step, y = hHandY - (rows == 2 && !r ? rowOff : 0) - (hSel[i] ? 16 : 0);
        int recv = NOW - hRecvT < 2200 && (c == hRecv[0] || c == hRecv[1] || c == hRecv[2]);
        if (recv) y -= 10 * (1 - fclamp((NOW - hRecvT - 1400) / 800.f, 0, 1));
        int lg = !myTurn || legal(0, c);
        if (PRESSED(HR_CARD + i) && (hPhase == HP_PASS || lg)) y -= 4;
        card_face(x, y, hCW, hCH, c, 1);
        if (myTurn && !lg) Lrr(x, y, x + hCW, y + hCH, hCW * .12f, HEX(0x0E2A1C), HEX(0x0E2A1C), .45f);
        if (hSel[i] || recv) Lst(x - 1.5f, y - 1.5f, x + hCW + 1.5f, y + hCH + 1.5f, hCW * .14f, 2, recv ? HEX(0x8CF0FF) : HEX(0xFFD24A), 1);
        float bx1 = k == cnt - 1 ? x + hCW : x + step, by1 = rows == 2 && !r && !hSel[i] ? y + rowOff : y + hCH;
        /* in two rows, a bottom-row card's tap area starts at its own top edge so it can't steal
           taps from the strip of the top-row card showing above it */
        float bty = rows == 2 && r ? y : y - 18;
        btn(HR_CARD + i, x, bty, bx1, by1);
    }
    /* end-of-hand / game-over score card */
    if (hPhase == HP_HANDEND || hPhase == HP_OVER) {
        Lrr(0, 0, W, hBarY, 0, HEX(0x04140C), HEX(0x04140C), .5f);
        float bw = fminf_(W - 30, 330), bh = 168, bx = (W - bw) / 2, by = land ? (hBarY - bh) / 2 : hCy - bh / 2;
        copper(bx, by, bx + bw, by + bh, 12, 1, hPhase == HP_OVER && hGameWinner == 0 ? HEX(0x6CF08A) : 0, hPhase == HP_OVER && hGameWinner == 0 ? .8f : 0);
        navy_box(bx + 7, by + 34, bx + bw - 7, by + bh - 7, 8, 1);
        char t[48], *d;
        if (hPhase == HP_OVER) { if (hGameWinner == 0) scpy(t, "YOU WIN THE GAME  +$75"); else { upcase(t, HNAME[hGameWinner]); d = t + slen(t); scpy(d, " WINS THE GAME"); } }
        else scpy(t, "HAND COMPLETE");
        T(F_COND, Tfit(F_COND, 22, t, .8f, bw - 24), bx + bw / 2, by + 25, t, HEX(0x3A2A4E), 1, 1, .8f);
        float ry = by + 52, rh = 26;
        T(F_BOLD, 8.5f, bx + bw - 76, ry - 4, "HAND", HEX(0x9AA6D8), 1, 1, 1);
        T(F_BOLD, 8.5f, bx + bw - 30, ry - 4, "TOTAL", HEX(0x9AA6D8), 1, 1, 1);
        int lo = 0; for (int p = 1; p < 4; p++) if (hScore[p] < hScore[lo]) lo = p;
        for (int p = 0; p < 4; p++) {
            float y = ry + 6 + p * rh;
            char nm[16]; upcase(nm, HNAME[p]);
            T(F_BOLD, 12, bx + 20, y + 10, nm, p == lo ? HEX(0x8CF0A0) : HEX(0xFFFFFF), 1, 0, .6f);
            d = scpy(t, "+"); sint(d, hLast[p], 0); T(F_BOLD, 12, bx + bw - 76, y + 10, t, HEX(0xFFE9A8), 1, 1, .2f);
            sint(t, hScore[p], 0); T(F_BOLD, 13, bx + bw - 30, y + 10, t, HEX(0xFFFFFF), 1, 1, .2f);
        }
    }
    draw_overlays();
    bar(hBarY, H);
    float m = 8, by0 = hBarY + 8, by1 = H - 8, mw = land ? 70 : 56;
    menu_button(m, by0, m + mw, by1);
    float ax = m + mw + 8, aw = W - ax - m;
    char t[64];
    /* the player's score lives in the bar */
    float scoreW = 0;
    { char s[24], *d = scpy(s, "YOU "); d = sint(d, hScore[0], 0); if (hTaken[0] && hPhase < HP_HANDEND) { d = scpy(d, " +"); sint(d, hTaken[0], 0); }
      if (hPhase != HP_PASS && hPhase != HP_HANDEND && hPhase != HP_OVER) { T(F_BOLD, 11, W - m - 4, (by0 + by1) / 2 + 4, s, HEX(0xFFE9A8), .95f, 2, .5f); scoreW = Tw(F_BOLD, 11, s, .5f); } }
    if (hPhase == HP_PASS) {
        static const char *DIR[3] = { "LEFT", "RIGHT", "ACROSS" };
        int sel = 0; for (int k = 0; k < 13; k++) sel += hSel[k];
        char *d = scpy(t, "PASS 3 CARDS "); scpy(d, DIR[hPassDir]);
        float pw = land ? 120 : 92;
        T(F_BOLD, Tfit(F_BOLD, 11, t, .4f, aw - pw - 12), ax + 4, (by0 + by1) / 2 + 4, t, HEX(0xE6ECFF), .95f, 0, .4f);
        pill(HR_PASS, W - m - pw, by0, W - m, by1, "PASS", sel == 3 ? 1 : 2);
    } else if (hPhase == HP_HANDEND) pill(HR_CONT, W - m - (land ? 130 : 110), by0, W - m, by1, "NEXT HAND", 1);
    else if (hPhase == HP_OVER) pill(HR_NEWGAME, W - m - (land ? 130 : 110), by0, W - m, by1, "NEW GAME", 1);
    else {
        if (hTurn == 0 && hPhase == HP_PLAY) {
            if (hTrickN && !has_suit(0, hsuit(hTrick[hLeader]))) scpy(t, "No match - play any card");
            else if (hTrickN) { static const char *SN[4] = { "spades", "hearts", "diamonds", "clubs" }; char *d = scpy(t, "Your turn - play "); scpy(d, SN[hsuit(hTrick[hLeader])]); }
            else scpy(t, hBroken || hTrickNo == 0 ? "Your lead" : "Your lead - no hearts yet");
        } else if (hPhase == HP_PLAY) { char *d = scpy(t, HNAME[hTurn]); scpy(d, " is thinking..."); }
        else t[0] = 0;
        /* the status text is sized so it never runs into the score on the right */
        if (t[0]) T(F_BOLD, Tfit_strict(F_BOLD, 11, t, .3f, aw - scoreW - 18), ax + 4, (by0 + by1) / 2 + 4, t, HEX(0xE6ECFF), .9f, 0, .3f);
    }
}
static int hearts_animating(void) {
    if (overlays_active()) return 1;
    if (hPhase == HP_PLAY || hPhase == HP_TRICK) return 1;     /* turn glow pulses */
    if (NOW - hRecvT < 2300) return 1;
    return 0;
}
static int hearts_timer(void) {
    if ((hPhase == HP_PLAY && hTurn != 0) || hPhase == HP_TRICK) { i64 d = hNext - NOW; return d < 0 ? 0 : d > 1000 ? 1000 : (int)d; }
    return -1;
}
