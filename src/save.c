/* Shared bankroll, poker venue progression, lifetime stats for all games, save file. */
#define SAVE_MAGIC 0x484F4C44u /* 'HOLD' */
#define SAVE_VERSION 3
#define START_BANK 250

typedef struct {
    u32 magic; int version;
    int bank, unlocked, roundsWon[NVENUE];
    int speed, theme;
    int tablesPlayed, tablesWon, handsPlayed, handsWon, showdownsWon;
    int biggestPot, bestHand, biggestCashout, peakBank, totalProfit;
    int inTable, venue, handNo, dealer, chips[NP], out[NP];
    /* ---- v3 ---- */
    int sound;
    int bjHands, bjWins, bjPushes, bjBlackjacks, bjBiggestWin, bjNet, bjLastBet;
    int solPlayed, solWon, solBestTime, solBestMoves, solStreak, solBestStreak;
    int solEarned;
    int bacHands, bacPlayer, bacBanker, bacTies, bacNet, bacBiggest;
    int hrtGames, hrtWins, hrtMoons, hrtEarned;
    /* these five ints replaced a reserved block of the same size, so older saves load with them zeroed */
    int pokerNet, pokerNetSet;   /* Hold'em money won or lost overall (buy-ins out, cash-outs in) */
    int bestCards;               /* best hand's five cards, 6 bits each (card + 1); 0 = not recorded */
    int solDraw;                 /* last solitaire mode chosen (1 or 3) */
    int achFlags;                /* achievement events: see AF_* below */
} Save;
#define SAVE_V2_SIZE (int)(4 * (2 + 2 + NVENUE + 2 + 10 + 4 + 2 * NP))

static Save SV;
/* achievement events that no other stat records. Bits 0-9: Hold'em hand categories the player has made
   (hand_cat index, 9 = royal flush); the rest are one-off moments. */
enum { AF_SEVEN_DEUCE = 1 << 10, AF_ALLIN_WIN = 1 << 11, AF_BJ_DOUBLE = 1 << 12, AF_BJ_SPLIT = 1 << 13,
       AF_BJ_STREAK = 1 << 14, AF_BAC_TIE = 1 << 15, AF_SOL_D1 = 1 << 16, AF_SOL_D3 = 1 << 17 };
static char savePath[512];
static char overMsg[80], overSub[80];
static int lastTableWon, lastTablePay;

static void save_game(void) {
    if (!savePath[0]) return;
    SV.magic = SAVE_MAGIC; SV.version = SAVE_VERSION;
    SV.speed = speedSet; SV.sound = soundOn;
    int fd = open(savePath, 01 | 0100 | 01000, 0600); /* O_WRONLY|O_CREAT|O_TRUNC */
    if (fd < 0) return;
    write(fd, &SV, sizeof SV);
    close(fd);
}
static void defaults(void) {
    memset(&SV, 0, sizeof SV);
    SV.bestHand = -1; SV.pokerNetSet = 1; SV.solDraw = 3; SV.speed = 1; SV.sound = 1; SV.bank = START_BANK; SV.peakBank = START_BANK; SV.bjLastBet = 10;
}
static void load_game(void) {
    defaults();
    if (savePath[0]) {
        int fd = open(savePath, 0);
        if (fd >= 0) {
            Save t; memset(&t, 0, sizeof t);
            ssize_t n = read(fd, &t, sizeof t);
            close(fd);
            if (n >= SAVE_V2_SIZE && t.magic == SAVE_MAGIC && t.version == 2) {
                int oldFast = t.speed;
                memcpy(&SV, &t, SAVE_V2_SIZE);
                SV.version = SAVE_VERSION; SV.speed = oldFast ? 2 : 1; SV.sound = 1; SV.bjLastBet = 10;
            } else if (n == (ssize_t)sizeof t && t.magic == SAVE_MAGIC && t.version == SAVE_VERSION) SV = t;
        }
    }
    speedSet = SV.speed; soundOn = SV.sound;
    if (!SV.pokerNetSet) {
        /* older saves never tracked Hold'em on its own: every other game's result is known,
           so whatever is left of the bankroll's change since the start came from poker */
        SV.pokerNet = SV.bank - START_BANK - SV.bjNet - SV.bacNet - SV.hrtEarned - SV.solEarned;
        if (SV.inTable && SV.venue > 0 && SV.venue < NVENUE) SV.pokerNet += VENUES[SV.venue].buyin;   /* still in play */
        SV.pokerNetSet = 1;
    }
    if (SV.inTable && SV.venue >= 0 && SV.venue < NVENUE) {
        new_game(SV.venue);
        handNo = SV.handNo; dealer = SV.dealer;
        for (int i = 0; i < NP; i++) { P[i].chips = SV.chips[i]; P[i].out = SV.out[i]; }
        phase = PH_IDLE;
    } else SV.inTable = 0;
}
static void reset_progress(void) { int sp = speedSet, so = soundOn; defaults(); speedSet = sp; soundOn = so; inGame = 0; save_game(); }
static void snapshot_table(void) {
    SV.inTable = inGame && phase != PH_GAMEOVER;
    SV.venue = venue; SV.handNo = handNo; SV.dealer = dealer;
    for (int i = 0; i < NP; i++) { SV.chips[i] = P[i].chips + P[i].total; SV.out[i] = P[i].out; }
}
static void bank_add(int amt) {
    SV.bank += amt;
    if (SV.bank > SV.peakBank) SV.peakBank = SV.bank;
}
/* the Back Room is free: the house spots the $500 and takes it back at cash-out */
static int venue_spot(int v) { return v == 0 ? VENUES[0].buyin : 0; }
static int spot(void) { return venue_spot(venue); }
static int can_afford(int v) { return v == 0 || SV.bank >= VENUES[v].buyin; }
static int first_prize(int v) { return VENUES[v].buyin * NP - venue_spot(v); }

static void sit_down(int v, i64 now) {
    if (v != 0) { SV.bank -= VENUES[v].buyin; SV.pokerNet -= VENUES[v].buyin; }
    new_game(v);
    SV.tablesPlayed++;
    save_game();
    (void)now;
}
/* the Back Room is the house's money: win the table or walk away with nothing */
static int cashout_value(void) { if (venue == 0) return 0; int pay = P[0].chips - spot(); return pay < 0 ? 0 : pay; }
static void cash_out(void) {
    int pay = cashout_value();
    bank_add(pay); SV.pokerNet += pay;
    int profit = pay - (venue == 0 ? 0 : tableBuyin);
    if (profit > 0) SV.totalProfit += profit;
    if (pay > SV.biggestCashout) SV.biggestCashout = pay;
    inGame = 0; SV.inTable = 0;
    save_game();
}

static void on_hand_start(void) {
    if (P[0].inhand) SV.handsPlayed++;
    snapshot_table();
    save_game();
}
static void on_hand_over(void) {
    Player *me = &P[0];
    /* the player's final hand: at a showdown, or still in at the river when everyone else folded */
    if (me->inhand && !me->folded && nboard == 5) {
        int cs[7] = { me->c[0], me->c[1] }; for (int i = 0; i < 5; i++) cs[2 + i] = board[i];
        int v = me->shown ? me->best : eval_n(cs, 7), c = v >> 20;
        if (c == 8 && ((v >> 16) & 15) == 12) c = 9;   /* royal flush */
        SV.achFlags |= 1 << c;
    }
    if (me->won > 0) {
        int a = me->c[0] % 13, b = me->c[1] % 13;
        if ((a == 5 && b == 0) || (a == 0 && b == 5)) SV.achFlags |= AF_SEVEN_DEUCE;   /* 7 and 2 */
        if (me->allin) SV.achFlags |= AF_ALLIN_WIN;
    }
    if (me->won > 0) {
        SV.handsWon++;
        if (me->won > SV.biggestPot) SV.biggestPot = me->won;
        if (me->shown) SV.showdownsWon++;
    }
    /* a best hand recorded before cards were stored has none: the next hand of the same kind fills them in */
    int fillIn = me->shown && SV.bestHand >= 0 && !SV.bestCards && (me->best >> 20) == (SV.bestHand >> 20);
    if (me->shown && (me->best > SV.bestHand || fillIn)) {
        SV.bestHand = me->best;
        /* keep the five cards that made it, so the stats page can show the real hand */
        int cs[7] = { me->c[0], me->c[1] }, k = 0, packed = 0;
        for (int i = 0; i < 5; i++) cs[2 + i] = board[i];
        for (int i = 0; i < 7 && k < 5; i++) if (me->used >> i & 1) packed |= (cs[i] + 1) << (6 * k++);
        SV.bestCards = k == 5 ? packed : 0;
    }
}
static void on_table_over(int won) {
    const Venue *V = &VENUES[venue];
    char *d;
    lastTableWon = won; lastTablePay = 0;
    overSub[0] = 0;
    if (won) {
        int pay = P[0].chips - spot();
        lastTablePay = pay;
        bank_add(pay); SV.pokerNet += pay;
        int profit = pay - (venue == 0 ? 0 : tableBuyin);
        SV.totalProfit += profit;
        if (pay > SV.biggestCashout) SV.biggestCashout = pay;
        SV.tablesWon++;
        int wasCleared = SV.roundsWon[venue] >= V->rounds;
        if (!wasCleared) SV.roundsWon[venue]++;
        d = scpy(overMsg, "YOU WON THE TABLE  +"); money(d, pay);
        if (!wasCleared && SV.roundsWon[venue] >= V->rounds) {
            if (venue + 1 < NVENUE && SV.unlocked < venue + 1) {
                SV.unlocked = venue + 1;
                d = scpy(overSub, VENUES[venue + 1].name); scpy(d, " is now open!");
            } else if (venue + 1 >= NVENUE) scpy(overSub, "World Champion! You beat every table.");
            else { d = scpy(overSub, V->name); scpy(d, " cleared!"); }
        } else if (!wasCleared) {
            d = scpy(overSub, "Round "); d = sint(d, SV.roundsWon[venue], 0); d = scpy(d, " of "); d = sint(d, V->rounds, 0); scpy(d, " complete");
        }
    } else {
        int place = 1; for (int i = 1; i < NP; i++) if (!P[i].out) place++;
        d = scpy(overMsg, "BUSTED  -  FINISHED "); d = sint(d, place, 0); scpy(d, place == 2 ? "ND" : place == 3 ? "RD" : "TH");
        if (venue == 0) scpy(overSub, "The house will spot you another $500");
        else { d = scpy(overSub, "Lost the "); d = money(d, tableBuyin); scpy(d, " buy-in"); }
    }
    scpy(msg, overMsg); scpy(sub, overSub);
    SV.inTable = 0;
    save_game();
}
