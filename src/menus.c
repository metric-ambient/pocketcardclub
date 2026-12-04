/* Title splash, main menu, Hold'em menu, options, stats and hand rankings. */
#define APP_NAME1 "Pocket"
#define APP_NAME2 "Card Club"

/* MB_* button ids live in help.c, which is included first */
static int selMain, selH, selOpt, statTab;

/* ---------- title ---------- */
static i64 titleT0;
static void draw_title_static(i64 t);
static void draw_title(void) {
    if (!titleT0) titleT0 = NOW;
    i64 t = NOW - titleT0;
    u32 key = base_key(SC_TITLE);
    int anim = t < 1300;
    if (anim || layer_begin(key)) { draw_title_static(t); layer_end(key, !anim); }
    float a = fclamp(t / 600.f, 0, 1), pa = .45f + .45f * fsin(NOW * .004f);
    T(F_BOLD, 12, land ? W * .63f : W / 2, land ? H * .4f + 112 : H - 58, "TAP TO START", HEX(0xFFFFFF), pa * a, 1, 2.2f);
}
static void draw_title_static(i64 t) {
    use_bg(BG_TITLE);
    float a = fclamp(t / 600.f, 0, 1);
    /* logo */
    float lx = land ? W * .63f : W / 2, ly = land ? H * .4f : H * .24f;
    float s1 = land ? 34 : 34, s2 = land ? 60 : 56;
    Tglow(F_SERIF, s1, lx - s2 * .9f, ly, APP_NAME1, HEX(0x6FB0FF), 6, a, 1, .5f);
    To(F_SERIF, s1, lx - s2 * .9f, ly, APP_NAME1, HEX(0xFFFFFF), HEX(0xF3DCC6), HEX(0x1A2A6A), .8f, a, 1, .5f);
    Tglow(F_SERIF, s2, lx + 4, ly + s2 * .95f, APP_NAME2, HEX(0x6FB0FF), 9, a, 1, .5f);
    To(F_SERIF, s2, lx + 4, ly + s2 * .95f, APP_NAME2, HEX(0xFFFFFF), HEX(0xF3DCC6), HEX(0x1A2A6A), 1, a, 1, .5f);
    /* fanned royal flush with chips in front, mirrored on a glossy floor */
    float cw = land ? 58 : 64, ch = cw * 1.42f;
    float gx = land ? W * .24f : W / 2, gy = land ? H * .5f - 10 : ly + s2 * 1.5f + 40;
    float fx = gx - (cw + 4 * cw * .5f) / 2 - (land ? 10 : 18), fy = gy - ch / 2;
    static const int royal[5] = { 8, 9, 10, 11, 12 };   /* 10 to ace, left to right: the ace lands last, in front */
    for (int k = 0; k < 5; k++) { float tt = fclamp((t - 250 - k * 110) / 350.f, 0, 1); if (tt > 0) card_face(fx + k * cw * .5f, fy + (4 - k) * 3.5f - 14 * (1 - ease_out(tt)), cw, ch, royal[k], tt); }
    float floorY = fy + ch + 14;
    static const u32 cc[5] = { HEX(0x2E9E58), HEX(0xD8384A), HEX(0x2A2A34), HEX(0x3E6AD8), HEX(0x30C0C8) };
    static const float ox[5] = { -1.55f, -.6f, .35f, 1.3f, 2.1f };
    static const int stk[5] = { 2, 3, 1, 2, 1 };
    float r = land ? 19 : 21;
    /* real chip stacks */
    for (int k = 0; k < 5; k++) {
        float x = gx + ox[k] * r * 1.85f, ta = fclamp((t - 700 - k * 80) / 300.f, 0, 1);
        if (ta <= 0) continue;
        chip_stack(x, floorY + r * .1f - 4 * (1 - ta), r, cc[k], stk[k], ta);
    }
    /* reflection: the chip stacks are drawn on their own (once over black, once over white, which
       recovers their color and coverage), then flipped upside down below the floor line and faded
       in. Being an exact mirror of what is drawn above, it only ever shows what the real chips show. */
    {
        float top = floorY + r * .1f - 3 * r * .24f - r * .42f - 6, bottom = floorY + r * .1f + r * .64f;
        int px0 = (int)LX(gx - 2.4f * r * 1.85f - r - 2), px1 = (int)LX(gx + 2.4f * r * 1.85f + r + 2);
        int sy0 = (int)LY(top), axis = (int)LY(bottom) + 1;   /* chips occupy rows sy0..axis-1 */
        if (px0 < 0) px0 = 0; if (px1 > FW) px1 = FW; if (sy0 < 0) sy0 = 0;
        int rw = px1 - px0, rh = axis - sy0;
        size_t n = (size_t)FW * FH;
        u32 *blk = rw > 0 && rh > 0 ? (u32 *)malloc(n * 4) : NULL, *wht = blk ? (u32 *)malloc(n * 4) : NULL;
        if (wht) {
            u32 *real = fb;
            for (int pass = 0; pass < 2; pass++) {
                u32 *buf = pass ? wht : blk, fill = pass ? 0xFFFFFFFFu : 0xFF000000u;
                for (int y = sy0; y < axis; y++) for (int x = px0; x < px1; x++) buf[(size_t)y * FW + x] = fill;
                fb = buf;
                for (int k = 0; k < 5; k++) {
                    float x = gx + ox[k] * r * 1.85f, ta = fclamp((t - 700 - k * 80) / 300.f, 0, 1);
                    if (ta <= 0) continue;
                    chip_stack(x, floorY + r * .1f - 4 * (1 - ta), r, cc[k], stk[k], ta);
                }
            }
            fb = real;
            for (int dy = 0; dy < rh; dy++) {
                int dst = axis + dy, src = axis - 1 - dy;
                if (dst >= FH || src < sy0) break;
                u32 *d = fb + (size_t)dst * FW, *b = blk + (size_t)src * FW, *w = wht + (size_t)src * FW;
                for (int x = px0; x < px1; x++) {
                    u32 cb = b[x], cw = w[x];
                    /* coverage from how much the white and black versions differ */
                    int cov = 255 - (((int)(cw >> 16 & 255) - (int)(cb >> 16 & 255)) + ((int)(cw >> 8 & 255) - (int)(cb >> 8 & 255)) + ((int)(cw & 255) - (int)(cb & 255))) / 3;
                    if (cov <= 0) continue;
                    int k = cov * 36 / 255;   /* 14% strength at full coverage */
                    u32 o = d[x];
                    int rr = (int)(o >> 16 & 255), gg = (int)(o >> 8 & 255), bb = (int)(o & 255);
                    /* the black-backed pixel is the chip color already multiplied by its coverage */
                    rr = rr + ((((int)(cb >> 16 & 255)) * 255 / cov - rr) * k >> 8);
                    gg = gg + ((((int)(cb >> 8 & 255)) * 255 / cov - gg) * k >> 8);
                    bb = bb + ((((int)(cb & 255)) * 255 / cov - bb) * k >> 8);
                    if (rr > 255) rr = 255; if (gg > 255) gg = 255; if (bb > 255) bb = 255;
                    d[x] = (o & 0xFF000000u) | (u32)rr << 16 | (u32)gg << 8 | (u32)bb;
                }
            }
        }
        free(blk); free(wht);
    }
    Lrr(gx - 130, floorY + r * .7f, gx + 130, floorY + r * .7f + 1, 0, HEX(0xFFFFFF), HEX(0xFFFFFF), .06f);
    if (land) { const char *g = "TEXAS HOLD'EM  -  BLACKJACK  -  BACCARAT  -  HEARTS  -  SOLITAIRE"; T(F_MED, Tfit_strict(F_MED, 8.5f, g, 1.2f, fminf_(W - 20, (lx > W / 2 ? W - lx : lx) * 2 - 16)), lx, H - 10, g, HEX(0x9FB4F0), .6f * a, 1, 1.2f); }
    else {   /* two lines so every game name fits on a narrow screen */
        const char *g1 = "TEXAS HOLD'EM  -  BLACKJACK", *g2 = "BACCARAT  -  HEARTS  -  SOLITAIRE";
        float fs = fminf_(Tfit_strict(F_MED, 8.5f, g1, 1.2f, W - 24), Tfit_strict(F_MED, 8.5f, g2, 1.2f, W - 24));
        T(F_MED, fs, W / 2, H - 38, g1, HEX(0x9FB4F0), .6f * a, 1, 1.2f);
        T(F_MED, fs, W / 2, H - 24, g2, HEX(0x9FB4F0), .6f * a, 1, 1.2f);
    }
    btn(MB_TITLE, 0, 0, W, H);
}

static int selS, selG, selLeave;   /* solitaire / game submenu / leave-table highlights */
/* ---------- main menu ---------- */
static void draw_main(void) {
    use_bg(BG_DIAMOND);
    char ach[40], *d = scpy(ach, "Achievements  "); d = sint(d, ach_percent(), 0); scpy(d, "%");
    const char *items[8] = { "Texas Hold'Em", "Blackjack", "Baccarat", "Hearts", "Solitaire", ach, "Stats", "Options" };
    menu_card("MAIN MENU", items, 8, MB_ITEM, selMain, NULL);
    bank_strip(10, land ? 10 : H - 34, land ? 190 : fminf_(W - 20, 240));
}
static void main_click(int k) {
    selMain = k; play(S_SELECT);
    switch (k) {
    case 0: screen = SC_HMENU; selH = 0; break;
    case 1: screen = SC_BJMENU; selG = 0; break;
    case 2: screen = SC_BAMENU; selG = 0; break;
    case 3: screen = SC_HTMENU; selG = 0; break;
    case 4: screen = SC_SMENU; selS = 0; break;
    case 5: screen = SC_ACH; achScroll = 0; break;
    case 6: screen = SC_STATS; break;
    case 7: screen = SC_OPTIONS; selOpt = 0; break;
    }
}

/* ---------- hold'em menu ---------- */
static int hmenu_items(const char **it, int *ids, char *buf) {
    int n = 0;
    if (inGame && phase != PH_GAMEOVER) {
        it[n] = "Continue Game"; ids[n++] = 0;
        if (venue == 0) scpy(buf, "Walk Away  (No Payout)");
        else { char *d = scpy(buf, "Leave Table  +"); money(d, cashout_value()); }
        it[n] = buf; ids[n++] = 1;
    } else { it[n] = "Choose Table"; ids[n++] = 2; }
    it[n] = "Hand Rankings"; ids[n++] = 3;
    it[n] = "How to Play"; ids[n++] = 5;
    it[n] = "Back"; ids[n++] = 4;
    return n;
}
static void draw_hmenu(void) {
    use_bg(BG_DIAMOND);
    const char *it[6]; int ids[6]; char buf[40];
    int n = hmenu_items(it, ids, buf);
    char foot[64], *d;
    if (inGame && phase != PH_GAMEOVER) { upcase(foot, VENUES[venue].name); d = foot + slen(foot); d = scpy(d, "  -  HAND "); sint(d, handNo, 0); }
    else { int cl = 0; for (int v = 0; v < NVENUE; v++) if (SV.roundsWon[v] >= VENUES[v].rounds) cl++; d = scpy(foot, "LOCATIONS CLEARED: "); d = sint(d, cl, 0); d = scpy(d, " OF "); sint(d, NVENUE, 0); }
    menu_card("TEXAS HOLD'EM", it, n, MB_ITEM, selH, foot);
    bank_strip(10, land ? 10 : H - 34, land ? 190 : fminf_(W - 20, 240));
}
static void hmenu_click(int k) {
    const char *it[6]; int ids[6]; char buf[40];
    int n = hmenu_items(it, ids, buf);
    if (k < 0 || k >= n) return;
    selH = k; play(ids[k] == 4 ? S_BACK : ids[k] == 1 ? (venue == 0 ? S_BACK : S_CHIP) : S_SELECT);
    switch (ids[k]) {
    case 0: screen = SC_HOLDEM; humanTurnSeen = 0; break;
    case 1: screen = SC_LEAVE; selLeave = 1; break;   /* confirm before leaving */
    case 2: screen = SC_VENUES; carousel = SV.unlocked; while (carousel > 0 && !can_afford(carousel)) carousel--; break;
    case 3: screen = SC_RANK; break;
    case 4: screen = SC_MAIN; break;
    case 5: open_help(HP_HOLDEM, SC_HMENU); break;
    }
}

/* ---------- leave table? ---------- */
static void draw_leave(void) {
    use_bg(BG_DIAMOND);
    char yes[48], foot[64], *d;
    if (venue == 0) { scpy(yes, "Yes, Walk Away"); scpy(foot, "THE BACK ROOM PAYS NOTHING UNLESS YOU WIN"); }
    else { d = scpy(yes, "Yes, Cash Out  +"); money(d, cashout_value()); d = scpy(foot, "YOU PAID "); d = money(d, tableBuyin); scpy(d, " TO SIT DOWN"); }
    const char *items[2] = { yes, "No, Keep Playing" };
    menu_card("LEAVE TABLE?", items, 2, MB_ITEM, selLeave, foot);
    bank_strip(10, land ? 10 : H - 34, land ? 190 : fminf_(W - 20, 240));
}
static void leave_click(int k) {
    if (k == 0) { play(venue == 0 ? S_BACK : S_CHIP); cash_out(); selH = 0; screen = SC_HMENU; }
    else if (k == 1) { play(S_BACK); screen = SC_HMENU; }
}

/* ---------- blackjack / baccarat / hearts menus ---------- */
static int bj_mid_hand(void) { return bjPhase == BJ_DEAL || bjPhase == BJ_PLAY || bjPhase == BJ_DEALER; }
static int game_menu_items(int scr, const char **it, int *ids) {
    int n = 0;
    if (scr == SC_BJMENU) {
        if (bj_mid_hand()) { it[n] = "Continue Hand"; ids[n++] = 0; } else { it[n] = "New Hand"; ids[n++] = 1; }
    } else if (scr == SC_BAMENU) {
        if (baPhase == BA_DEAL) { it[n] = "Continue Hand"; ids[n++] = 0; } else { it[n] = "New Hand"; ids[n++] = 1; }
    } else {
        if (hLive && hPhase != HP_OVER) { it[n] = "Continue Game"; ids[n++] = 0; }
        it[n] = "New Game"; ids[n++] = 1;
    }
    it[n] = "How to Play"; ids[n++] = 2;
    it[n] = "Back"; ids[n++] = 3;
    return n;
}
static void draw_game_menu(int scr) {
    use_bg(BG_DIAMOND);
    const char *it[5]; int ids[5]; int n = game_menu_items(scr, it, ids);
    char foot[64], *d = foot;
    const char *title = scr == SC_BJMENU ? "BLACKJACK" : scr == SC_BAMENU ? "BACCARAT" : "HEARTS";
    if (scr == SC_BJMENU) scpy(foot, "BLACKJACK PAYS 3 TO 2");
    else if (scr == SC_BAMENU) scpy(foot, "PLAYER 1:1  -  BANKER 19:20  -  TIE 8:1");
    else if (hLive && hPhase != HP_OVER) { d = scpy(d, "SCORE: YOU "); d = sint(d, hScore[0], 0); d = scpy(d, "  -  LOW SCORE WINS"); }
    else scpy(foot, "WIN A GAME: $75  -  SHOOT THE MOON: +$25");
    if (selG >= n) selG = 0;
    menu_card(title, it, n, MB_ITEM, selG, foot);
    bank_strip(10, land ? 10 : H - 34, land ? 190 : fminf_(W - 20, 240));
}
static void game_menu_click(int scr, int k) {
    const char *it[5]; int ids[5]; int n = game_menu_items(scr, it, ids);
    if (k < 0 || k >= n) return;
    selG = k;
    int game = scr == SC_BJMENU ? SC_BJ : scr == SC_BAMENU ? SC_BAC : SC_HRT;
    switch (ids[k]) {
    case 0: play(S_SELECT); screen = game; break;
    case 1:
        play(S_SELECT);
        if (scr == SC_BJMENU) {   /* a fresh betting screen with the last bet ready */
            bjPhase = BJ_BET; nbh = 0; dn = 0; clear_overlays();
            bjBet = SV.bjLastBet; if (bjBet > SV.bank) bjBet = SV.bank / 5 * 5;
        } else if (scr == SC_BAMENU) { clear_overlays(); }   /* the table keeps the last bet ready to rebet */
        else { clear_overlays(); hearts_new_game(); }
        screen = game; break;
    case 2: open_help(scr == SC_BJMENU ? HP_BJ : scr == SC_BAMENU ? HP_BAC : HP_HRT, scr); break;
    case 3: play(S_BACK); screen = SC_MAIN; break;
    }
}

/* ---------- solitaire menu ---------- */
static int smenu_items(const char **it, int *ids) {
    int n = 0;
    if (solLive && !solWon && SS.moves > 0) { it[n] = "Continue Game"; ids[n++] = 0; }
    it[n] = "Draw 1  -  Win $100"; ids[n++] = 1;
    it[n] = "Draw 3  -  Win $200"; ids[n++] = 3;
    it[n] = "How to Play"; ids[n++] = 4;
    it[n] = "Back"; ids[n++] = 5;
    return n;
}
static void draw_smenu(void) {
    use_bg(BG_DIAMOND);
    const char *it[6]; int ids[6]; int n = smenu_items(it, ids);
    char foot[64], *d = foot;
    if (solLive && !solWon && SS.moves > 0) { d = scpy(d, "IN PROGRESS: DRAW "); sint(d, solDraw, 0); }
    else { d = scpy(d, "GAMES WON: "); d = sint(d, SV.solWon, 1); }
    menu_card("SOLITAIRE", it, n, MB_ITEM, selS, foot);
    bank_strip(10, land ? 10 : H - 34, land ? 190 : fminf_(W - 20, 240));
}
static void smenu_click(int k) {
    const char *it[6]; int ids[6]; int n = smenu_items(it, ids);
    if (k < 0 || k >= n) return;
    selS = k;
    switch (ids[k]) {
    case 0: play(S_SELECT); screen = SC_SOL; solTick = NOW; break;
    case 1: case 3: play(S_SELECT); solDraw = ids[k]; SV.solDraw = solDraw; sol_new(); clear_overlays(); screen = SC_SOL; break;
    case 4: open_help(HP_SOL, SC_SMENU); break;
    case 5: play(S_BACK); screen = SC_MAIN; break;
    }
}

/* ---------- options ---------- */
static void draw_options(void) {
    use_bg(BG_DIAMOND);
    static const char *SP[3] = { "Speed: Relaxed", "Speed: Normal", "Speed: Fast" };
    const char *items[4] = { soundOn ? "Sound: On" : "Sound: Off", SP[speedSet], "Reset Progress", "Back" };
    menu_card("OPTIONS", items, 4, MB_ITEM, selOpt, "SPEED SETS HOW FAST OPPONENTS ACT");
}
static void options_click(int k) {
    selOpt = k;
    switch (k) {
    case 0: soundOn = !soundOn; save_game(); play(S_CLICK); break;
    case 1: speedSet = (speedSet + 1) % 3; save_game(); play(S_CLICK); break;
    case 2: screen = SC_RESET; play(S_SELECT); break;
    case 3: screen = SC_MAIN; play(S_BACK); break;
    }
}
static void draw_reset(void) {
    use_bg(BG_DIAMOND);
    const char *items[2] = { "Yes, Erase Everything", "Cancel" };
    menu_card("RESET?", items, 2, MB_ITEM, 1, "BANKROLL, PROGRESS AND STATS");
}
static void reset_click(int k) {
    if (k == 0) { reset_progress(); ach_baseline(); clear_overlays(); bjPhase = BJ_BET; bjBet = 10; solLive = 0; hLive = 0; baPhase = BA_BET; memset(baBet, 0, sizeof baBet); play(S_LOSE); }
    else play(S_BACK);
    screen = SC_OPTIONS;
}

/* ---------- panel helper for stats / rankings ---------- */
static void big_panel(float *x0, float *y0, float *x1, float *y1, const char *title) {
    float pw = fminf_(W - 20, land ? 560 : 400);
    *x0 = (W - pw) / 2; *x1 = *x0 + pw; *y0 = land ? 10 : 18; *y1 = H - (land ? 46 : 60);
    copper(*x0, *y0, *x1, *y1, 12, 1, 0, 0);
    navy_box(*x0 + 7, *y0 + 34, *x1 - 7, *y1 - 7, 8, 1);
    T(F_COND, 26, (*x0 + *x1) / 2, *y0 + 27, title, HEX(0x3A2A4E), 1, 1, 1);
}
static void stat_row(float x0, float x1, float y, float h, const char *l, const char *v, int odd) {
    if (odd) Lrr(x0, y, x1, y + h, 3, HEX(0xFFFFFF), HEX(0xFFFFFF), .05f);
    float fs = fminf_(12.5f, h * .48f);
    T(F_BOLD, fs, x0 + 10, y + h / 2 + fs * .36f, l, HEX(0xC9D2F6), 1, 0, .6f);
    T(F_BOLD, Tfit(F_BOLD, fs, v, .3f, (x1 - x0) * .45f), x1 - 10, y + h / 2 + fs * .36f, v, HEX(0xFFFFFF), 1, 2, .3f);
}
/* "+$1,200" / "-$350" / "$0" */
static void net_money(char *d, int v) { if (v > 0) *d++ = '+'; else if (v < 0) { *d++ = '-'; v = -v; } money(d, v); }
static void fmt_time(char *d, int s) { d = sint(d, s / 60, 0); *d++ = ':'; if (s % 60 < 10) *d++ = '0'; sint(d, s % 60, 0); }
static void draw_stats(void) {
    use_bg(BG_DIAMOND);
    float x0, y0, x1, y1; big_panel(&x0, &y0, &x1, &y1, "STATS");
    static const char *TABS[5] = { "POKER", "BLACKJACK", "BACCARAT", "HEARTS", "SOLITAIRE" };
    float tabBot;
    if (land) {
        float tw = (x1 - x0 - 28) / 5;
        for (int k = 0; k < 5; k++) pill(MB_STATTAB + k, x0 + 14 + k * tw + 2, y0 + 42, x0 + 14 + (k + 1) * tw - 2, y0 + 64, TABS[k], k == statTab ? 1 : 0);
        tabBot = y0 + 64;
    } else {   /* two rows: 3 + 2 */
        float tw = (x1 - x0 - 28) / 3;
        for (int k = 0; k < 5; k++) { int r = k / 3, c = k % 3; float off = r ? tw / 2 : 0;
            pill(MB_STATTAB + k, x0 + 14 + off + c * tw + 2, y0 + 42 + r * 26, x0 + 14 + off + (c + 1) * tw - 2, y0 + 64 + r * 26, TABS[k], k == statTab ? 1 : 0); }
        tabBot = y0 + 90;
    }
    const char *L[12]; char V[12][40]; int n = 0;
#define ROW(l) (L[n] = l, V[n++])
    if (statTab == 0) {
        int cl = 0; for (int v = 0; v < NVENUE; v++) if (SV.roundsWon[v] >= VENUES[v].rounds) cl++;
        net_money(ROW("NET WON / LOST"), SV.pokerNet);
        { char *d = sint(ROW("TABLES WON"), SV.tablesWon, 1); d = scpy(d, " OF "); sint(d, SV.tablesPlayed, 1); }
        { char *d = sint(ROW("LOCATIONS CLEARED"), cl, 0); d = scpy(d, " OF "); sint(d, NVENUE, 0); }
        { char *d = sint(ROW("HANDS WON"), SV.handsWon, 1); d = scpy(d, " OF "); d = sint(d, SV.handsPlayed, 1); if (SV.handsPlayed) { d = scpy(d, " ("); d = sint(d, SV.handsWon * 100 / SV.handsPlayed, 0); scpy(d, "%)"); } }
        sint(ROW("SHOWDOWNS WON"), SV.showdownsWon, 1);
        money(ROW("BIGGEST POT"), SV.biggestPot);
        money(ROW("BIGGEST CASH-OUT"), SV.biggestCashout);
        if (SV.bestHand >= 0 && !SV.bestCards) upcase(ROW("BEST HAND"), hand_cat(SV.bestHand));   /* recorded before cards were kept */
    } else if (statTab == 1) {
        sint(ROW("HANDS PLAYED"), SV.bjHands, 1);
        { char *d = sint(ROW("HANDS WON"), SV.bjWins, 1); if (SV.bjHands) { d = scpy(d, " ("); d = sint(d, SV.bjWins * 100 / SV.bjHands, 0); scpy(d, "%)"); } }
        sint(ROW("PUSHES"), SV.bjPushes, 1);
        sint(ROW("BLACKJACKS"), SV.bjBlackjacks, 1);
        money(ROW("BIGGEST WIN"), SV.bjBiggestWin);
        net_money(ROW("NET WON / LOST"), SV.bjNet);
    } else if (statTab == 2) {
        sint(ROW("HANDS PLAYED"), SV.bacHands, 1);
        sint(ROW("PLAYER WINS"), SV.bacPlayer, 1);
        sint(ROW("BANKER WINS"), SV.bacBanker, 1);
        sint(ROW("TIES"), SV.bacTies, 1);
        money(ROW("BIGGEST WIN"), SV.bacBiggest);
        net_money(ROW("NET WON / LOST"), SV.bacNet);
    } else if (statTab == 3) {
        sint(ROW("GAMES PLAYED"), SV.hrtGames, 1);
        { char *d = sint(ROW("GAMES WON"), SV.hrtWins, 1); if (SV.hrtGames) { d = scpy(d, " ("); d = sint(d, SV.hrtWins * 100 / SV.hrtGames, 0); scpy(d, "%)"); } }
        sint(ROW("MOONS SHOT"), SV.hrtMoons, 1);
        net_money(ROW("NET WON / LOST"), SV.hrtEarned);
    } else {
        sint(ROW("GAMES PLAYED"), SV.solPlayed, 1);
        { char *d = sint(ROW("GAMES WON"), SV.solWon, 1); if (SV.solPlayed) { d = scpy(d, " ("); d = sint(d, SV.solWon * 100 / SV.solPlayed, 0); scpy(d, "%)"); } }
        if (SV.solBestTime) fmt_time(ROW("FASTEST WIN"), SV.solBestTime); else scpy(ROW("FASTEST WIN"), "-");
        if (SV.solBestMoves) sint(ROW("FEWEST MOVES"), SV.solBestMoves, 0); else scpy(ROW("FEWEST MOVES"), "-");
        sint(ROW("CURRENT STREAK"), SV.solStreak, 0);
        sint(ROW("BEST STREAK"), SV.solBestStreak, 0);
        net_money(ROW("NET WON / LOST"), SV.solEarned);
    }
#undef ROW
    float ry0 = tabBot + 8, ry1 = y1 - 10;
    int showCards = statTab == 0 && SV.bestCards;
    if (showCards) {   /* best hand as the actual five cards, under the other rows */
        float bh = land ? 56 : 104, by = ry1 - bh;
        ry1 = by - 6;
        Lrr(x0 + 12, by, x1 - 12, by + bh, 5, HEX(0xFFFFFF), HEX(0xFFFFFF), .06f);
        char hn[40]; upcase(hn, hand_cat(SV.bestHand));
        float ch, cw, cx, cy;
        if (land) {   /* label on the left, cards on the right */
            ch = bh - 10; cw = ch * .7f; cx = x1 - 20 - cw - 4 * cw * .86f; cy = by + 5;
            T(F_BOLD, 12, x0 + 22, by + bh * .42f, "BEST HAND", HEX(0xC9D2F6), 1, 0, .6f);
            T(F_BOLD, Tfit(F_BOLD, 11, hn, .4f, cx - x0 - 34), x0 + 22, by + bh * .42f + 15, hn, HEX(0xFFFFFF), 1, 0, .4f);
        } else {      /* label row on top, cards centered underneath */
            T(F_BOLD, 12, x0 + 22, by + 18, "BEST HAND", HEX(0xC9D2F6), 1, 0, .6f);
            T(F_BOLD, Tfit(F_BOLD, 12, hn, .4f, (x1 - x0) * .5f), x1 - 22, by + 18, hn, HEX(0xFFFFFF), 1, 2, .4f);
            ch = bh - 34; cw = ch * .7f; float tw = cw + 4 * cw * .86f; cx = (x0 + x1) / 2 - tw / 2; cy = by + 27;
        }
        int hc[5], cnt[13] = {0};
        for (int i = 0; i < 5; i++) { hc[i] = (SV.bestCards >> (6 * i) & 63) - 1; if (hc[i] >= 0) cnt[hc[i] % 13]++; }
        /* order it the way a hand is usually shown: biggest group first, then by rank (nines full of fives = 9 9 9 5 5) */
        for (int i = 1; i < 5; i++) for (int j = i; j > 0; j--) {
            int a2 = hc[j - 1], b2 = hc[j], ka = cnt[a2 % 13] * 16 + a2 % 13, kb = cnt[b2 % 13] * 16 + b2 % 13;
            if (kb > ka) { hc[j - 1] = b2; hc[j] = a2; } else break;
        }
        for (int i = 0; i < 5; i++) if (hc[i] >= 0) card_face(cx + i * cw * .86f, cy, cw, ch, hc[i], 1);
    }
    int cols = land && n > 6 ? 2 : 1, per = (n + cols - 1) / cols;
    float rh = fminf_(34, (ry1 - ry0) / per), cwid = (x1 - x0 - 24) / cols;
    for (int k = 0; k < n; k++) { int c = k / per, r = k % per; stat_row(x0 + 12 + c * cwid + (c ? 6 : 0), x0 + 12 + (c + 1) * cwid - (c ? 0 : 6), ry0 + r * rh, rh, L[k], V[k], r & 1); }
    pill(MB_BACK, W / 2 - 60, H - (land ? 38 : 50), W / 2 + 60, H - (land ? 12 : 22), "BACK", 0);
}

/* ---------- rankings ---------- */
static void draw_rank(void) {
    use_bg(BG_DIAMOND);
    float x0, y0, x1, y1; big_panel(&x0, &y0, &x1, &y1, "HAND RANKINGS");
    static const char *N[10] = { "ROYAL FLUSH","STRAIGHT FLUSH","FOUR OF A KIND","FULL HOUSE","FLUSH","STRAIGHT","THREE OF A KIND","TWO PAIR","ONE PAIR","HIGH CARD" };
    /* example hands as card ids: suit*13 + rank(0=2..12=A) */
    static const int EX[10][5] = {
        {12,11,10,9,8}, {13+7,13+6,13+5,13+4,13+3}, {10,23,36,49,5}, {11,24,37,2,41}, {26+12,26+9,26+6,26+4,26},
        {6,13+5,26+4,39+3,2}, {5,18,44,13+11,3}, {9,22,3,42,26+12}, {13+8,26+8,12,13+6,41}, {13+12,9,26+7,39+4,1} };
    float ry0 = y0 + 42, ry1 = y1 - 8;
    int cols = land ? 2 : 1, per = 10 / cols;
    float rh = (ry1 - ry0) / per, cwid = (x1 - x0 - 20) / cols;
    for (int k = 0; k < 10; k++) {
        int c = k / per, r = k % per;
        float rx0 = x0 + 10 + c * cwid, rx1 = rx0 + cwid - 6, ry = ry0 + r * rh;
        if (r & 1) Lrr(rx0, ry, rx1, ry + rh, 3, HEX(0xFFFFFF), HEX(0xFFFFFF), .05f);
        char num[4]; sint(num, k + 1, 0);
        float fs = fminf_(12, rh * .36f);
        T(F_BOLD, fs * .9f, rx0 + 8, ry + rh / 2 + fs * .33f, num, HEX(0x8A96D0), 1, 0, 0);
        float ch = fminf_(rh * .78f, land ? 40 : 46), cw = ch * .7f, cx = rx1 - 5 * cw * .78f - cw * .3f - 6;
        T(F_BOLD, Tfit(F_BOLD, fs, N[k], .5f, cx - rx0 - 32), rx0 + 26, ry + rh / 2 + fs * .36f, N[k], HEX(0xFFFFFF), 1, 0, .5f);
        for (int i = 0; i < 5; i++) card_face(cx + i * cw * .78f, ry + (rh - ch) / 2, cw, ch, EX[k][i], 1);
    }
    pill(MB_BACK, W / 2 - 60, H - (land ? 38 : 50), W / 2 + 60, H - (land ? 12 : 22), "BACK", 0);
}
