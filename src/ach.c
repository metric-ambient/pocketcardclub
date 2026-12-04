/* Achievements: derived from the saved stats (plus a few event flags in SV.achFlags), so nothing extra
   needs saving and saves created before achievements existed are credited for their recorded stats. */

static void big_panel(float *x0, float *y0, float *x1, float *y1, const char *title);
typedef struct { const char *group, *name, *desc; int bonus; } AchDef;
static const AchDef ACH[] = {
    { "BANKROLL", "Pocket Change", "Reach a $1,000 bankroll", 0 },
    { "BANKROLL", "High Roller", "Reach a $10,000 bankroll", 0 },
    { "BANKROLL", "Big Shot", "Reach a $100,000 bankroll", 0 },
    { "BANKROLL", "Millionaire", "Reach a $1,000,000 bankroll", 0 },
    { "TEXAS HOLD'EM", "First Table", "Win a Hold'em table", 0 },
    { "TEXAS HOLD'EM", "Moving Up", "Clear 4 locations", 0 },
    { "TEXAS HOLD'EM", "World Champion", "Clear all 8 locations", 0 },
    { "TEXAS HOLD'EM", "Regular", "Play 100 hands", 0 },
    { "TEXAS HOLD'EM", "Grinder", "Play 1,000 hands", 0 },
    { "TEXAS HOLD'EM", "Showdown", "Win 50 showdowns", 0 },
    { "TEXAS HOLD'EM", "Big Pot", "Win a pot of $10,000 or more", 0 },
    { "TEXAS HOLD'EM", "Straight", "Make a straight", 0 },
    { "TEXAS HOLD'EM", "Flush", "Make a flush", 0 },
    { "TEXAS HOLD'EM", "Full House", "Make a full house", 0 },
    { "TEXAS HOLD'EM", "Four of a Kind", "Make four of a kind", 0 },
    { "TEXAS HOLD'EM", "All In", "Win a hand after going all in", 0 },
    { "TEXAS HOLD'EM", "The Worst Hand", "Win a hand holding a 7 and a 2", 0 },
    { "BLACKJACK", "Twenty-One", "Get a blackjack", 0 },
    { "BLACKJACK", "Natural Talent", "Get 50 blackjacks", 0 },
    { "BLACKJACK", "Regular at the Table", "Play 500 hands", 0 },
    { "BLACKJACK", "Double Trouble", "Win a hand you doubled down on", 0 },
    { "BLACKJACK", "Split Decision", "Win both hands of a split", 0 },
    { "BLACKJACK", "Hot Streak", "Win 5 hands in a row", 0 },
    { "BACCARAT", "Punto Banco", "Play 100 hands", 0 },
    { "BACCARAT", "Long Shot", "Win a tie bet", 0 },
    { "BACCARAT", "Bank Run", "Win $1,000 on one hand", 0 },
    { "HEARTS", "Hearts Winner", "Win a game", 0 },
    { "HEARTS", "Heartbreaker", "Win 5 games", 0 },
    { "HEARTS", "Shoot the Moon", "Take every heart and the queen of spades", 0 },
    { "SOLITAIRE", "Patience", "Win a Draw 1 game", 0 },
    { "SOLITAIRE", "Three's Company", "Win a Draw 3 game", 0 },
    { "SOLITAIRE", "Speed Run", "Win a game in under 3 minutes", 0 },
    { "SOLITAIRE", "On a Roll", "Win 3 games in a row", 0 },
    { "SOLITAIRE", "Card Shark", "Win 10 games", 0 },
    { "BONUS  -  PURE LUCK, NOT NEEDED FOR 100%", "Straight Flush", "Make a straight flush", 1 },
    { "BONUS  -  PURE LUCK, NOT NEEDED FOR 100%", "Royal Flush", "Make a royal flush", 1 },
};
#define NACH (int)(sizeof ACH / sizeof *ACH)

/* progress toward achievement k: *cur of *goal (goal 1 = a yes/no one) */
static void ach_progress(int k, i64 *cur, i64 *goal) {
    int cl = 0; for (int v = 0; v < NVENUE; v++) if (SV.roundsWon[v] >= VENUES[v].rounds) cl++;
    int f = SV.achFlags;
    i64 c = 0, g = 1;
    switch (k) {
    case 0: c = SV.peakBank; g = 1000; break;
    case 1: c = SV.peakBank; g = 10000; break;
    case 2: c = SV.peakBank; g = 100000; break;
    case 3: c = SV.peakBank; g = 1000000; break;
    case 4: c = SV.tablesWon; g = 1; break;
    case 5: c = cl; g = 4; break;
    case 6: c = cl; g = NVENUE; break;
    case 7: c = SV.handsPlayed; g = 100; break;
    case 8: c = SV.handsPlayed; g = 1000; break;
    case 9: c = SV.showdownsWon; g = 50; break;
    case 10: c = SV.biggestPot; g = 10000; break;
    /* hands made: the flag, or (for saves created before the flags existed) a best hand of exactly that kind */
    case 11: c = (f >> 4 & 1) || (SV.bestHand >= 0 && SV.bestHand >> 20 == 4); break;
    case 12: c = (f >> 5 & 1) || (SV.bestHand >= 0 && SV.bestHand >> 20 == 5); break;
    case 13: c = (f >> 6 & 1) || (SV.bestHand >= 0 && SV.bestHand >> 20 == 6); break;
    case 14: c = (f >> 7 & 1) || (SV.bestHand >= 0 && SV.bestHand >> 20 == 7); break;
    case 15: c = !!(f & AF_ALLIN_WIN); break;
    case 16: c = !!(f & AF_SEVEN_DEUCE); break;
    case 17: c = SV.bjBlackjacks; g = 1; break;
    case 18: c = SV.bjBlackjacks; g = 50; break;
    case 19: c = SV.bjHands; g = 500; break;
    case 20: c = !!(f & AF_BJ_DOUBLE); break;
    case 21: c = !!(f & AF_BJ_SPLIT); break;
    case 22: c = !!(f & AF_BJ_STREAK); break;
    case 23: c = SV.bacHands; g = 100; break;
    case 24: c = !!(f & AF_BAC_TIE); break;
    case 25: c = SV.bacBiggest; g = 1000; break;
    case 26: c = SV.hrtWins; g = 1; break;
    case 27: c = SV.hrtWins; g = 5; break;
    case 28: c = SV.hrtMoons; g = 1; break;
    case 29: c = !!(f & AF_SOL_D1); break;
    /* saves from before the draw mode was recorded only had Draw 3, so wins with no mode flag count here */
    case 30: c = !!(f & AF_SOL_D3) || (SV.solWon > 0 && !(f & (AF_SOL_D1 | AF_SOL_D3))); break;
    case 31: c = SV.solBestTime && SV.solBestTime < 180; break;
    case 32: c = SV.solBestStreak; g = 3; break;
    case 33: c = SV.solWon; g = 10; break;
    case 34: { int hc = SV.bestHand >= 0 ? SV.bestHand >> 20 : -1; c = (f >> 8 & 1) || (f >> 9 & 1) || hc == 8; } break;
    case 35: { int roy = SV.bestHand >= 0 && SV.bestHand >> 20 == 8 && ((SV.bestHand >> 16) & 15) == 12; c = (f >> 9 & 1) || roy; } break;
    }
    if (c > g) c = g;
    *cur = c; *goal = g;
}
static int ach_done(int k) { i64 c, g; ach_progress(k, &c, &g); return c >= g; }
static void ach_count(int *done, int *total) {
    int d = 0, t = 0;
    for (int k = 0; k < NACH; k++) if (!ACH[k].bonus) { t++; d += ach_done(k); }
    *done = d; *total = t;
}
static int ach_percent(void) { int d, t; ach_count(&d, &t); return t ? d * 100 / t : 0; }

/* a little tick mark */
static void draw_tick(float cx, float cy, float s, u32 col, float a) {
    /* short stroke down-right, long stroke up-right, as two rounded bars */
    float ax = cx - s * .42f, ay = cy + s * .02f, bx = cx - s * .1f, by = cy + s * .34f, ex = cx + s * .48f, ey = cy - s * .36f;
    float l1 = fsqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay)), l2 = fsqrt((ex - bx) * (ex - bx) + (ey - by) * (ey - by));
    float t = s * .11f;
    Lrot((ax + bx) / 2, (ay + by) / 2, l1 / 2 + t * .5f, t, t, fatan2(by - ay, bx - ax), col, col, a);
    Lrot((bx + ex) / 2, (by + ey) / 2, l2 / 2 + t * .5f, t, t, fatan2(ey - by, ex - bx), col, col, a);
}
/* ---------- unlock toasts ---------- */
static u64 achKnown; static int achKnownSet;
static int achToast[8], achToastN; static i64 achToastT;
static u64 ach_mask(void) { u64 m = 0; for (int k = 0; k < NACH; k++) if (ach_done(k)) m |= 1ULL << k; return m; }
/* call after loading or resetting: what's already unlocked doesn't pop up again */
static void ach_baseline(void) { achKnown = ach_mask(); achKnownSet = 1; achToastN = 0; }
static void ach_check(void) {
    if (!achKnownSet) { ach_baseline(); return; }
    u64 m = ach_mask(), fresh = m & ~achKnown;
    if (!fresh) return;
    achKnown = m;
    for (int k = 0; k < NACH; k++) if (fresh >> k & 1 && achToastN < 8) achToast[achToastN++] = k;
    if (achToastT == 0 || NOW - achToastT > 3200) achToastT = NOW;
    play_snd(S_DING, 150, 1);
}
#define TOAST_MS 3000
static int ach_toast_active(void) { return achToastN > 0; }
static void draw_ach_toast(void) {
    if (!achToastN) return;
    int age = (int)(NOW - achToastT);
    if (age >= TOAST_MS) {   /* next one in the queue */
        for (int i = 1; i < achToastN; i++) achToast[i - 1] = achToast[i];
        achToastN--; achToastT = NOW; age = 0;
        if (!achToastN) return;
        play_snd(S_DING, 0, .8f);
    }
    float in = ease_out(fclamp(age / 260.f, 0, 1)), out = fclamp((TOAST_MS - age) / 300.f, 0, 1);
    float k = in * out, w = fminf_(W - 24, 300), h = 44, x0 = (W - w) / 2, y0 = 8 - (1 - k) * (h + 12);
    const AchDef *a = &ACH[achToast[0]];
    Lrr(x0 + 1.5f, y0 + 2.5f, x0 + w + 1.5f, y0 + h + 2.5f, 12, HEX(0x000000), HEX(0x000000), .3f * k);
    Lrr(x0, y0, x0 + w, y0 + h, 12, HEX(0xFFF3C4), HEX(0xE8B850), k);
    Lst(x0, y0, x0 + w, y0 + h, 12, .8f, HEX(0x9A6A1C), k);
    Ldisc(x0 + 24, y0 + h / 2, 14, HEX(0xFFFFFF), HEX(0xF2D27A), k);
    draw_tick(x0 + 24, y0 + h / 2, 16, HEX(0x9A6A1C), k);
    T(F_BOLD, 8.5f, x0 + 46, y0 + 17, a->bonus ? "BONUS ACHIEVEMENT!" : "ACHIEVEMENT UNLOCKED", HEX(0x7A5410), k, 0, 1);
    char u[48]; upcase(u, a->name);
    T(F_BOLD, Tfit(F_BOLD, 13, u, .5f, w - 56), x0 + 46, y0 + 34, u, HEX(0x2A1C08), k, 0, .5f);
}

/* ---------- achievements screen ---------- */
static float achScroll, achScroll0, achMax; static int achDragging;
enum { ACH_BACK = 1320 };
static void fmt_prog(char *d, i64 c, i64 g, int dollars) {
    if (dollars) { d = money_short(d, (int)c); d = scpy(d, " / "); money_short(d, (int)g); }
    else { d = sint(d, (int)c, 1); d = scpy(d, " / "); sint(d, (int)g, 1); }
}
static void draw_ach(void) {
    use_bg(BG_DIAMOND);
    float x0, y0, x1, y1; big_panel(&x0, &y0, &x1, &y1, "ACHIEVEMENTS");
    int done, total; ach_count(&done, &total);
    /* header: big percentage + count and a progress bar */
    float hy = y0 + 40, hh = land ? 38 : 46;
    char pct[16], *d = sint(pct, done * 100 / (total ? total : 1), 0); scpy(d, "%");
    To(F_COND, land ? 30 : 36, x0 + 22, hy + hh * .78f, pct, HEX(0xFFFFFF), HEX(0xFFE9A8), HEX(0x101850), 1, 1, 0, .6f);
    float pw = Tw(F_COND, land ? 30 : 36, pct, .6f);
    char cnt[40]; d = sint(cnt, done, 0); d = scpy(d, " OF "); d = sint(d, total, 0); scpy(d, " UNLOCKED");
    float bx0 = x0 + 30 + pw, bx1 = x1 - 20;
    T(F_BOLD, 10, bx0, hy + hh * .38f, cnt, HEX(0xC9D2F6), 1, 0, .8f);
    Lrr(bx0, hy + hh * .52f, bx1, hy + hh * .52f + 9, 4.5f, HEX(0x101850), HEX(0x101850), 1);
    if (done) Lrr(bx0, hy + hh * .52f, bx0 + (bx1 - bx0) * done / (float)total, hy + hh * .52f + 9, 4.5f, HEX(0xFFE68A), HEX(0xE0A830), 1);
    /* list */
    float top = hy + hh + 6, bot = y1 - 8, lx = x0 + 16, rx = x1 - 18;
    float rowH = land ? 34 : 40, headH = 26;
    float total_h = 0; const char *g = NULL;
    for (int k = 0; k < NACH; k++) { if (!g || ACH[k].group != g) { total_h += headH; g = ACH[k].group; } total_h += rowH; }
    achMax = total_h - (bot - top) + 6; if (achMax < 0) achMax = 0;
    if (achScroll < 0) achScroll = 0; if (achScroll > achMax) achScroll = achMax;
    set_clip((int)LX(x0 + 8), (int)LY(top), (int)LX(x1 - 8), (int)LY(bot));
    float y = top - achScroll; g = NULL;
    for (int k = 0; k < NACH; k++) {
        if (!g || ACH[k].group != g) {
            g = ACH[k].group;
            if (y + headH > top - 30 && y < bot) T(F_BOLD, Tfit_strict(F_BOLD, 9.5f, g, 1.1f, rx - lx - 4), lx + 2, y + 18, g, HEX(0x8CCBFF), 1, 0, 1.1f);
            y += headH;
        }
        if (y + rowH > top && y < bot) {
            i64 c, gl; ach_progress(k, &c, &gl);
            int ok = c >= gl;
            if (ok) Lrr(lx, y + 2, rx, y + rowH - 2, 6, HEX(0xFFE68A), HEX(0xE0A830), .16f);
            else Lrr(lx, y + 2, rx, y + rowH - 2, 6, HEX(0xFFFFFF), HEX(0xFFFFFF), .04f);
            float cx = lx + 16, cy = y + rowH / 2;
            if (ok) { Ldisc(cx, cy, 10, HEX(0xFFF3C4), HEX(0xE8B850), 1); draw_tick(cx, cy, 12, HEX(0x7A5410), 1); }
            else ring(LX(cx), LY(cy), 10 * S, 8.4f * S, HEX(0x6A76B8), HEX(0x6A76B8), .9f);
            char u[48]; upcase(u, ACH[k].name);
            char pr[40]; pr[0] = 0;
            int money_ach = k <= 3 || k == 10 || k == 25;
            if (ok) scpy(pr, "DONE"); else if (gl > 1) fmt_prog(pr, c, gl, money_ach);
            float prw = pr[0] ? Tw(F_BOLD, 10, pr, .4f) + 8 : 0;
            T(F_BOLD, Tfit(F_BOLD, land ? 12 : 12.5f, u, .5f, rx - lx - 40 - prw), lx + 34, y + rowH * .46f, u, ok ? HEX(0xFFF3C4) : HEX(0xFFFFFF), 1, 0, .5f);
            T(F_MED, Tfit(F_MED, land ? 9.5f : 10, ACH[k].desc, .2f, rx - lx - 44 - prw), lx + 34, y + rowH * .46f + (land ? 12 : 14), ACH[k].desc, HEX(0xB8C2EC), 1, 0, .2f);
            if (pr[0]) T(F_BOLD, 10, rx - 8, cy + 3.5f, pr, ok ? HEX(0xFFE68A) : HEX(0x9AA6D8), 1, 2, .4f);
        }
        y += rowH;
    }
    reset_clip();
    if (achMax > 0) { float vh = bot - top, th = vh * vh / (vh + achMax), ty = top + (vh - th) * (achScroll / achMax); Lrr(x1 - 9, ty, x1 - 6, ty + th, 1.5f, HEX(0xFFFFFF), HEX(0xFFFFFF), .35f); }
    pill(ACH_BACK, W / 2 - 60, H - (land ? 38 : 50), W / 2 + 60, H - (land ? 12 : 22), "BACK", 0);
}
