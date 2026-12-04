/* Texas Hold'em engine + NPC AI */
#define NP 8

typedef struct {
    const char *name;
    int chips, bet, total;
    int folded, allin, out, acted, shown, won, inhand;
    int c[2];
    char act[24]; int actKind; /* 0 none 1 fold 2 check/call 3 bet/raise 4 allin 5 win */
    float loose, aggr, bluff;
    int best; /* evaluated hand at showdown */
    int used; /* bit k set: card k of {hole0, hole1, board0..4} is in the best five */
} Player;

enum { PH_IDLE, PH_BET, PH_DEAL, PH_HANDEND, PH_GAMEOVER };

static Player P[NP];
static int deck[52], deckPos, board[5], nboard;
static int dealer, sbSeat, bbSeat, sbAmt, bbAmt, handNo, street, curBet, minRaise, toAct, raises, phase, inGame;
static i64 tNext;
static int g_streetPause;   /* ms the UI needs to announce a street before its cards land */
static int g_quiet;         /* fast-forwarding: hooks skip their sounds and banners */
static char msg[80], sub[64];
/* showdown summary for the UI: who took the main pot (-1 = tied), with what, and any side pot won by someone else */
static int sdValid, sdMain, sdMainBest, sdSide, sdSideAmt;   /* sdSide: -1 none, -2 several players */
static int speedSet = 1; /* 0 relaxed, 1 normal, 2 fast */
static void hk_action(int i);
static void hk_street(void);
static void hk_deal(void);
static void hk_win(int w, int amt, int showdown);
static u32 rngs = 2463534242u;

static u32 rnd32(void) { rngs ^= rngs << 13; rngs ^= rngs >> 17; rngs ^= rngs << 5; return rngs; }
static int rnd(int n) { return (int)(rnd32() % (u32)n); }
static float frnd(void) { return (rnd32() & 0xFFFFFF) / 16777216.f; }

#define NVENUE 8
typedef struct { const char *name; int buyin, rounds; const char *npc[7]; } Venue;
static const Venue VENUES[NVENUE] = {
    { "The Back Room", 500, 1, { "Duke", "Rosa", "Viktor", "Mei", "Tex", "Lola", "Gus" } },
    { "Riverboat", 1000, 2, { "Captain Lou", "Belle", "Jasper", "Ming", "Cole", "Dixie", "Hank" } },
    { "Desert Saloon", 2500, 2, { "Wyatt", "Clara", "Rusty", "Juniper", "Boone", "Ivy", "Silas" } },
    { "Boardwalk Club", 5000, 3, { "Vinnie", "Marla", "Sal", "June", "Frankie", "Dot", "Eddie" } },
    { "Grand Casino", 10000, 3, { "Sterling", "Vivian", "Dmitri", "Akiko", "Reggie", "Monique", "Walt" } },
    { "Penthouse Suite", 25000, 4, { "Preston", "Celeste", "Ivan", "Yuki", "Maxwell", "Delphine", "Rex" } },
    { "Royal Palace", 50000, 4, { "Count Orlov", "Isabella", "Laurent", "Mai", "Sebastian", "Odette", "Bruno" } },
    { "World Championship", 100000, 5, { "The Professor", "Ace", "Shark", "Lucky Li", "Big Tony", "Queenie", "Doc" } },
};
static int venue, tableBuyin = 500;
static void on_table_over(int won);
static void on_hand_start(void);
static void on_hand_over(void);
static const float PERS[NP][3] = { /* loose, aggr, bluff */
    {0, 0, 0}, {0.25f, 0.75f, 0.30f}, {0.70f, 0.25f, 0.10f}, {0.80f, 0.90f, 0.55f},
    {0.15f, 0.40f, 0.10f}, {0.65f, 0.70f, 0.40f}, {0.45f, 0.50f, 0.25f}, {0.85f, 0.15f, 0.05f} };
static const int BLINDS[][2] = { {5,10},{10,20},{15,30},{25,50},{50,100},{75,150},{100,200},{150,300},{250,500},{400,800},{500,1000},{750,1500},{1000,2000},{1500,3000} };
#define HANDS_PER_LEVEL 8

/* ---------- hand evaluation ---------- */
static int straight_hi(int m) {
    for (int hi = 12; hi >= 4; hi--) { int s = 0x1F << (hi - 4); if ((m & s) == s) return hi; }
    if ((m & 0x100F) == 0x100F) return 3;
    return -1;
}
static int eval_n(const int *cs, int n) {
    int cnt[13] = {0}, sc[4] = {0}, sm[4] = {0}, rm = 0;
    for (int i = 0; i < n; i++) { int r = cs[i] % 13, s = cs[i] / 13; cnt[r]++; sc[s]++; sm[s] |= 1 << r; rm |= 1 << r; }
    int fl = -1;
    for (int s = 0; s < 4; s++) if (sc[s] >= 5) fl = s;
    if (fl >= 0) { int sf = straight_hi(sm[fl]); if (sf >= 0) return (8 << 20) | (sf << 16); }
    int quad = -1, t1 = -1, t2 = -1, p1 = -1, p2 = -1;
    for (int r = 12; r >= 0; r--) {
        if (cnt[r] == 4 && quad < 0) quad = r;
        else if (cnt[r] == 3) { if (t1 < 0) t1 = r; else if (t2 < 0) t2 = r; }
        else if (cnt[r] == 2) { if (p1 < 0) p1 = r; else if (p2 < 0) p2 = r; }
    }
    if (quad >= 0) { int k = -1; for (int r = 12; r >= 0; r--) if (r != quad && cnt[r]) { k = r; break; } return (7 << 20) | (quad << 16) | ((k < 0 ? 0 : k) << 12); }
    if (t1 >= 0) { int pp = t2 > p1 ? t2 : p1; if (pp >= 0) return (6 << 20) | (t1 << 16) | (pp << 12); }
    if (fl >= 0) { int v = 5 << 20, sh = 16, m = sm[fl]; for (int r = 12; r >= 0 && sh >= 0; r--) if (m & (1 << r)) { v |= r << sh; sh -= 4; } return v; }
    int st = straight_hi(rm); if (st >= 0) return (4 << 20) | (st << 16);
    int v, sh, need;
    if (t1 >= 0) { v = (3 << 20) | (t1 << 16); sh = 12; need = 2; for (int r = 12; r >= 0 && need; r--) if (r != t1 && cnt[r]) { v |= r << sh; sh -= 4; need--; } return v; }
    if (p1 >= 0 && p2 >= 0) { v = (2 << 20) | (p1 << 16) | (p2 << 12); for (int r = 12; r >= 0; r--) if (r != p1 && r != p2 && cnt[r]) { v |= r << 8; break; } return v; }
    if (p1 >= 0) { v = (1 << 20) | (p1 << 16); sh = 12; need = 3; for (int r = 12; r >= 0 && need; r--) if (r != p1 && cnt[r]) { v |= r << sh; sh -= 4; need--; } return v; }
    v = 0; sh = 16; need = 5; for (int r = 12; r >= 0 && need; r--) if (cnt[r]) { v |= r << sh; sh -= 4; need--; }
    return v;
}
static const char *RANKNAME_PL[13] = { "Twos","Threes","Fours","Fives","Sixes","Sevens","Eights","Nines","Tens","Jacks","Queens","Kings","Aces" };
static const char *RANKNAME[13] = { "Two","Three","Four","Five","Six","Seven","Eight","Nine","Ten","Jack","Queen","King","Ace" };
static const char *HAND_CAT[10] = { "High Card", "One Pair", "Two Pair", "Three of a Kind", "Straight", "Flush", "Full House", "Four of a Kind", "Straight Flush", "Royal Flush" };
static const char *hand_cat(int v) { int c = v >> 20; if (c == 8 && ((v >> 16) & 15) == 12) return HAND_CAT[9]; return HAND_CAT[c]; }
/* detail in common poker phrasing; empty when the category says it all */
static void hand_detail(int v, char *d) {
    int cat = v >> 20, a = (v >> 16) & 15, b = (v >> 12) & 15;
    *d = 0;
    switch (cat) {
    case 8: if (a != 12) { d = scpy(d, RANKNAME[a]); scpy(d, " high"); } break;
    case 7: scpy(d, RANKNAME_PL[a]); break;
    case 6: d = scpy(d, RANKNAME_PL[a]); d = scpy(d, " full of "); scpy(d, RANKNAME_PL[b]); break;
    case 5: case 4: d = scpy(d, RANKNAME[a]); scpy(d, " high"); break;
    case 3: scpy(d, RANKNAME_PL[a]); break;
    case 2: d = scpy(d, RANKNAME_PL[a]); d = scpy(d, " and "); scpy(d, RANKNAME_PL[b]); break;
    case 1: d = scpy(d, "Pair of "); scpy(d, RANKNAME_PL[a]); break;
    default: d = scpy(d, RANKNAME[a]); scpy(d, " high"); break;
    }
}
/* full name: standard category first, e.g. "Full House (Nines full of Fives)", "One Pair (Queens)" */
static void hand_name(int v, char *out) {
    char det[40]; hand_detail(v, det);
    char *d = scpy(out, hand_cat(v));
    if ((v >> 20) == 1) { d = scpy(d, " ("); d = scpy(d, RANKNAME_PL[(v >> 16) & 15]); scpy(d, ")"); return; }
    if (det[0]) { d = scpy(d, " ("); d = scpy(d, det); scpy(d, ")"); }
}
/* which 5 of the 7 cards make the best hand */
static int best5_mask(const int *cs7) {
    int best = -1, mask = 0;
    for (int i = 0; i < 7; i++) for (int j = i + 1; j < 7; j++) {
        int c5[5], n = 0;
        for (int k = 0; k < 7; k++) if (k != i && k != j) c5[n++] = cs7[k];
        int v = eval_n(c5, 5);
        if (v > best) { best = v; mask = 0x7F & ~((1 << i) | (1 << j)); }
    }
    return mask;
}

/* ---------- helpers ---------- */
static int pot_total(void) { int s = 0; for (int i = 0; i < NP; i++) s += P[i].total; return s; }
static int next_alive(int i) { for (int k = 1; k <= NP; k++) { int j = (i + k) % NP; if (!P[j].out) return j; } return i; }
static int next_actor(int i) { for (int k = 1; k <= NP; k++) { int j = (i + k) % NP; if (P[j].inhand && !P[j].folded && !P[j].allin) return j; } return -1; }
static int count_alive(void) { int n = 0; for (int i = 0; i < NP; i++) if (!P[i].out) n++; return n; }
static int count_live(void) { int n = 0; for (int i = 0; i < NP; i++) if (P[i].inhand && !P[i].folded) n++; return n; }
static int count_canact(void) { int n = 0; for (int i = 0; i < NP; i++) if (P[i].inhand && !P[i].folded && !P[i].allin) n++; return n; }
static int npc_delay(void) { return speedSet == 0 ? 1550 : speedSet == 1 ? 1100 : 480; }

static void put_chips(Player *p, int amt) {
    if (amt > p->chips) amt = p->chips;
    p->chips -= amt; p->bet += amt; p->total += amt;
    if (p->chips == 0) p->allin = 1;
}
static void set_act(Player *p, const char *verb, int amt, int kind) {
    char *d = scpy(p->act, verb);
    if (amt > 0) { *d++ = ' '; money(d, amt); }
    p->actKind = kind;
}

static void new_game(int v) {
    venue = v; tableBuyin = VENUES[v].buyin;
    for (int i = 0; i < NP; i++) {
        memset(&P[i], 0, sizeof P[i]);
        P[i].name = i ? VENUES[v].npc[i - 1] : "You"; P[i].chips = tableBuyin;
        P[i].loose = PERS[i][0]; P[i].aggr = PERS[i][1]; P[i].bluff = PERS[i][2];
    }
    dealer = rnd(NP); handNo = 0; inGame = 1; phase = PH_IDLE; nboard = 0;
}

static void start_hand(i64 now);
static void start_round(i64 now);

static void begin_hand_prompt(void) { scpy(sub, "Tap the table to deal the next hand"); }

static void deal_card_to_board(void) { board[nboard++] = deck[deckPos++]; }

static void finish_hand_single(int w) {
    int pot = pot_total();
    P[w].chips += pot;
    for (int i = 0; i < NP; i++) { P[i].total = 0; P[i].bet = 0; }
    P[w].won = pot;
    set_act(&P[w], "+", pot, 5);
    char *d = scpy(msg, P[w].name); d = scpy(d, w == 0 ? " win " : " wins "); money(d, pot);
    hk_win(w, pot, 0);
}

static void showdown(void) {
    /* refund uncalled portion */
    int m = -1, s2 = 0;
    for (int i = 0; i < NP; i++) if (P[i].total > 0 && (m < 0 || P[i].total > P[m].total)) m = i;
    for (int i = 0; i < NP; i++) if (i != m && P[i].total > s2) s2 = P[i].total;
    if (m >= 0 && P[m].total > s2) { P[m].chips += P[m].total - s2; P[m].total = s2; }
    for (int i = 0; i < NP; i++) if (P[i].inhand && !P[i].folded) {
        int cs[7] = { P[i].c[0], P[i].c[1] }; for (int k = 0; k < 5; k++) cs[2 + k] = board[k];
        P[i].best = eval_n(cs, 7); P[i].used = best5_mask(cs); P[i].shown = 1;
    }
    int won[NP] = {0}, prev = 0, mainWinners[NP], nMain = 0, mainBest = -1;
    for (;;) {
        int L = 0x7fffffff;
        for (int i = 0; i < NP; i++) if (P[i].total > prev && P[i].total < L) L = P[i].total;
        if (L == 0x7fffffff) break;
        int amt = 0;
        for (int i = 0; i < NP; i++) { int t = P[i].total; amt += (t < L ? t : L) - (t < prev ? t : prev); }
        int best = -1, ws[NP], nw = 0;
        for (int i = 0; i < NP; i++) if (P[i].inhand && !P[i].folded && P[i].total >= L) {
            if (P[i].best > best) { best = P[i].best; nw = 0; }
            if (P[i].best == best) ws[nw++] = i;
        }
        if (!nw) for (int i = 0; i < NP; i++) if (P[i].inhand && !P[i].folded) {
            if (P[i].best > best) { best = P[i].best; nw = 0; }
            if (P[i].best == best) ws[nw++] = i;
        }
        if (nw) {
            int share = amt / nw, rem = amt - share * nw;
            for (int k = 0; k < nw; k++) won[ws[k]] += share;
            for (int k = 1; k <= NP && rem; k++) { int j = (dealer + k) % NP; for (int q = 0; q < nw; q++) if (ws[q] == j) { won[j]++; rem--; } }
            if (nMain == 0) { nMain = nw; for (int k = 0; k < nw; k++) mainWinners[k] = ws[k]; mainBest = best; }
        }
        prev = L;
    }
    for (int i = 0; i < NP; i++) {
        P[i].total = 0; P[i].bet = 0;
        if (won[i]) { P[i].chips += won[i]; P[i].won = won[i]; set_act(&P[i], "+", won[i], 5); }
        else if (P[i].actKind != 1) P[i].act[0] = 0, P[i].actKind = 0;
    }
    sdValid = 1; sdMain = nMain == 1 ? mainWinners[0] : -1; sdMainBest = mainBest; sdSide = -1; sdSideAmt = 0;
    for (int i = 0; i < NP; i++) if (won[i]) {
        int inMain = 0; for (int k = 0; k < nMain; k++) if (mainWinners[k] == i) inMain = 1;
        if (!inMain) { sdSide = sdSide == -1 ? i : -2; sdSideAmt += won[i]; }
    }
    char hn[40]; hand_name(mainBest, hn);
    char *d = msg;
    if (nMain == 1) { int w = mainWinners[0]; d = scpy(d, P[w].name); d = scpy(d, w == 0 ? " win " : " wins "); d = money(d, won[w]); d = scpy(d, " - "); d = scpy(d, hn); }
    else { d = scpy(d, "Split pot - "); d = scpy(d, hn); }
    hk_win(nMain == 1 ? mainWinners[0] : -1, nMain == 1 ? won[mainWinners[0]] : 0, 1);
}

static void end_hand(i64 now) {
    on_hand_over();
    phase = PH_HANDEND; toAct = -1;
    begin_hand_prompt();
    tNext = now + 3600000;
}

static void advance_after_round(i64 now) {
    for (int i = 0; i < NP; i++) { P[i].bet = 0; P[i].acted = 0; if (P[i].actKind != 1) { P[i].act[0] = 0; P[i].actKind = 0; } }
    if (street == 3) { street = 4; showdown(); end_hand(now); return; }
    phase = PH_DEAL; tNext = now + npc_delay() * 2 / 3;
}

static void after_action(i64 now) {
    if (count_live() == 1) {
        int w = -1; for (int i = 0; i < NP; i++) if (P[i].inhand && !P[i].folded) w = i;
        for (int i = 0; i < NP; i++) if (i != w && P[i].actKind != 1) { P[i].act[0] = 0; P[i].actKind = 0; }
        finish_hand_single(w); end_hand(now); return;
    }
    /* round complete? */
    int done = 1, ca = count_canact();
    for (int i = 0; i < NP; i++) {
        Player *p = &P[i];
        if (!p->inhand || p->folded || p->allin) continue;
        if (ca == 1) { if (p->bet < curBet) done = 0; }
        else if (!p->acted || p->bet < curBet) done = 0;
    }
    if (done) { advance_after_round(now); return; }
    toAct = next_actor(toAct);
    tNext = now + npc_delay();
}

/* action: 0 fold, 1 check/call, 2 raise to amt */
static void do_action(int i, int kind, int amt, i64 now) {
    Player *p = &P[i];
    char *d;
    if (kind == 0) {
        p->folded = 1; set_act(p, "Fold", 0, 1);
        d = scpy(msg, p->name); scpy(d, i == 0 ? " fold" : " folds");
    } else if (kind == 1) {
        int call = curBet - p->bet;
        if (call <= 0) { set_act(p, "Check", 0, 2); d = scpy(msg, p->name); scpy(d, i == 0 ? " check" : " checks"); }
        else {
            put_chips(p, call);
            if (p->allin) { set_act(p, "All In", 0, 4); d = scpy(msg, p->name); scpy(d, i == 0 ? " call all in" : " calls all in"); }
            else { set_act(p, "Call", call, 2); d = scpy(msg, p->name); d = scpy(d, i == 0 ? " call " : " calls "); money(d, call); }
        }
    } else {
        int maxTo = p->bet + p->chips;
        if (amt > maxTo) amt = maxTo;
        int wasBet = curBet > 0;
        put_chips(p, amt - p->bet);
        if (p->bet > curBet) {
            if (p->bet - curBet >= minRaise) minRaise = p->bet - curBet;
            curBet = p->bet; raises++;
            for (int j = 0; j < NP; j++) if (j != i) P[j].acted = 0;
        }
        d = scpy(msg, p->name);
        if (p->allin) { set_act(p, "All In", 0, 4); d = scpy(d, i == 0 ? " go all in " : " goes all in "); money(d, p->bet); }
        else if (wasBet) { set_act(p, "Raise", p->bet, 3); d = scpy(d, i == 0 ? " raise to " : " raises to "); money(d, p->bet); }
        else { set_act(p, "Bet", p->bet, 3); d = scpy(d, i == 0 ? " bet " : " bets "); money(d, p->bet); }
    }
    p->acted = 1;
    sub[0] = 0;
    hk_action(i);
    after_action(now);
}

static void shuffle(void) {
    for (int i = 0; i < 52; i++) deck[i] = i;
    for (int i = 51; i > 0; i--) { int j = rnd(i + 1), t = deck[i]; deck[i] = deck[j]; deck[j] = t; }
    deckPos = 0;
}

static void start_hand(i64 now) {
    sdValid = 0;
    for (int i = 0; i < NP; i++) if (!P[i].out && P[i].chips <= 0) P[i].out = 1;
    if (P[0].out || count_alive() < 2) { phase = PH_GAMEOVER; toAct = -1; on_table_over(!P[0].out); return; }
    int level = handNo / HANDS_PER_LEVEL; if (level > 13) level = 13;
    int newLevel = handNo > 0 && handNo % HANDS_PER_LEVEL == 0 && handNo / HANDS_PER_LEVEL <= 13;
    sbAmt = BLINDS[level][0] * (tableBuyin / 500); bbAmt = BLINDS[level][1] * (tableBuyin / 500);
    handNo++;
    dealer = next_alive(dealer);
    shuffle(); nboard = 0; street = 0; raises = 0;
    for (int i = 0; i < NP; i++) {
        Player *p = &P[i];
        p->bet = p->total = 0; p->folded = p->allin = p->acted = p->shown = p->won = p->used = 0; p->act[0] = 0; p->actKind = 0;
        p->inhand = !p->out;
    }
    for (int r = 0; r < 2; r++) for (int k = 1; k <= NP; k++) { int j = (dealer + k) % NP; if (P[j].inhand) P[j].c[r] = deck[deckPos++]; }
    if (count_alive() == 2) { sbSeat = dealer; bbSeat = next_alive(dealer); }
    else { sbSeat = next_alive(dealer); bbSeat = next_alive(sbSeat); }
    put_chips(&P[sbSeat], sbAmt); put_chips(&P[bbSeat], bbAmt);
    set_act(&P[sbSeat], "Blind", P[sbSeat].bet, 6); set_act(&P[bbSeat], "Blind", P[bbSeat].bet, 6);
    hk_deal();
    curBet = bbAmt; minRaise = bbAmt;
    char *d = scpy(msg, "Hand "); d = sint(d, handNo, 0); d = scpy(d, "  -  Blinds "); d = money(d, sbAmt); *d++ = '/'; money(d, bbAmt);
    if (newLevel) scpy(sub, "Blinds are going up!"); else sub[0] = 0;
    on_hand_start();
    phase = PH_BET;
    toAct = next_actor(bbSeat);
    tNext = now + npc_delay() + 900;
    if (toAct < 0 || (count_canact() == 1 && P[toAct].bet >= curBet)) { advance_after_round(now); }
}

static void start_round(i64 now) {
    street++;
    if (street == 1) { deckPos++; deal_card_to_board(); deal_card_to_board(); deal_card_to_board(); }
    else { deckPos++; deal_card_to_board(); }
    curBet = 0; minRaise = bbAmt; raises = 0;
    for (int i = 0; i < NP; i++) { P[i].bet = 0; P[i].acted = 0; }
    hk_street();
    int pause = g_quiet ? 0 : g_streetPause;
    if (count_canact() < 2) {   /* nobody left to bet: run out the board, then show down */
        for (int i = 0; i < NP; i++) { P[i].acted = 0; if (P[i].actKind != 1) { P[i].act[0] = 0; P[i].actKind = 0; } }
        phase = PH_DEAL; toAct = -1; tNext = now + npc_delay() + 700 + pause; return;
    }
    phase = PH_BET;
    toAct = next_actor(dealer);
    tNext = now + npc_delay() + 800 + pause;
}

/* ---------- AI ---------- */
static float equity(int me, int iters) {
    int known[52] = {0}, rest[52], nr = 0, opp = 0;
    known[P[me].c[0]] = known[P[me].c[1]] = 1;
    for (int k = 0; k < nboard; k++) known[board[k]] = 1;
    for (int c = 0; c < 52; c++) if (!known[c]) rest[nr++] = c;
    for (int i = 0; i < NP; i++) if (i != me && P[i].inhand && !P[i].folded) opp++;
    if (opp > 6) opp = 6;
    float score = 0;
    int need = opp * 2 + (5 - nboard);
    for (int it = 0; it < iters; it++) {
        for (int k = 0; k < need; k++) { int j = k + rnd(nr - k), t = rest[k]; rest[k] = rest[j]; rest[j] = t; }
        int b[5]; for (int k = 0; k < nboard; k++) b[k] = board[k];
        int pos = opp * 2; for (int k = nboard; k < 5; k++) b[k] = rest[pos++];
        int cs[7] = { P[me].c[0], P[me].c[1], b[0], b[1], b[2], b[3], b[4] };
        int mine = eval_n(cs, 7), best = 0, ties = 0, lost = 0;
        for (int o = 0; o < opp && !lost; o++) {
            cs[0] = rest[o * 2]; cs[1] = rest[o * 2 + 1];
            int v = eval_n(cs, 7);
            if (v > mine) lost = 1; else if (v == mine) ties++;
            (void)best;
        }
        if (!lost) score += 1.f / (ties + 1);
    }
    return score / iters;
}

static int round_to(int v, int unit) { if (unit <= 0) return v; return (v + unit / 2) / unit * unit; }

static void npc_act(int i, i64 now) {
    Player *p = &P[i];
    int call = curBet - p->bet; if (call < 0) call = 0;
    int pot = pot_total();
    int opp = count_live() - 1;
    float e = equity(i, 350);
    float fair = 1.f / (opp + 1);
    float rel = e / fair;                     /* >1 = better than average */
    float L = p->loose, A = p->aggr, B = p->bluff;
    float noise = (frnd() - .5f) * (0.34f - 0.035f * venue);
    B *= 1.f + venue * 0.06f;
    rel += noise + (L - .5f) * 0.3f;
    int canRaise = p->chips > call && raises < 4 && count_canact() > 1;
    int maxTo = p->bet + p->chips;
    int minTo = curBet + minRaise; if (minTo > maxTo) minTo = maxTo;

    int raiseTo = 0;
    if (canRaise) {
        int want = 0;
        if (rel > 1.9f && frnd() < 0.55f + A * 0.4f) want = 1;
        else if (rel > 1.4f && frnd() < A * 0.55f) want = 1;
        else if (frnd() < B * (call == 0 ? 0.18f : 0.06f) && street < 3) want = 1; /* bluff */
        if (want) {
            float frac = 0.45f + 0.5f * frnd() + (rel > 2.5f ? 0.4f : 0);
            int size = (int)((pot + call) * frac);
            if (street == 0 && curBet <= bbAmt) size = bbAmt * (2 + rnd(3));
            raiseTo = curBet + (size > minRaise ? size : minRaise);
            raiseTo = round_to(raiseTo, bbAmt > 0 ? (bbAmt >= 100 ? bbAmt / 2 : 5) : 5);
            if (raiseTo < minTo) raiseTo = minTo;
            if (raiseTo > maxTo * 0.65f && rel > 2.0f) raiseTo = maxTo;
            if (raiseTo > maxTo) raiseTo = maxTo;
            if (e < 0.5f && raiseTo == maxTo && rel < 2.2f && frnd() > B) raiseTo = 0; /* don't shove weak */
        }
    }
    if (raiseTo > 0) { do_action(i, 2, raiseTo, now); return; }
    if (call == 0) { do_action(i, 1, 0, now); return; }
    float potOdds = (float)call / (pot + call);
    float need = potOdds * (1.05f - 0.35f * L);
    if (call >= p->chips) need += 0.08f * (1 - L);  /* calling all in needs more */
    if (street == 0 && call <= bbAmt && rel > (1.25f - 0.55f * L)) { do_action(i, 1, 0, now); return; }
    if (e >= need) do_action(i, 1, 0, now);
    else do_action(i, 0, 0, now);
}

/* human helpers */
static int human_call(void) { int c = curBet - P[0].bet; return c < 0 ? 0 : c; }
static int human_can_raise(void) { return P[0].chips > human_call() && count_canact() > 1; }
static int human_min_to(void) { int m = curBet + minRaise, mx = P[0].bet + P[0].chips; return m > mx ? mx : m; }
static int human_max_to(void) { return P[0].bet + P[0].chips; }

static void game_update(i64 now) {
    if (!inGame) return;
    if (phase == PH_BET && toAct > 0 && now >= tNext) npc_act(toAct, now);
    else if (phase == PH_DEAL && now >= tNext) { if (street >= 3) { street = 4; showdown(); end_hand(now); } else start_round(now); }
    else if (phase == PH_HANDEND && now >= tNext) start_hand(now);
}
