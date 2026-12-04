#include "../src/plat.h"
/* host stand-ins for AAudio */
i32 AAudio_createStreamBuilder(AAudioStreamBuilder **b) { return -1; }
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder *b, i32 v) {} void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder *b, i32 v) {}
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder *b, i32 v) {} void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder *b, i32 v) {}
void AAudioStreamBuilder_setSharingMode(AAudioStreamBuilder *b, i32 v) {} void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *b, AAudioStream_dataCallback c, void *u) {}
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder *b, AAudioStream_errorCallback c, void *u) {}
i32 AAudioStreamBuilder_openStream(AAudioStreamBuilder *b, AAudioStream **s) { return -1; } i32 AAudioStreamBuilder_delete(AAudioStreamBuilder *b) { return 0; }
i32 AAudioStream_requestStart(AAudioStream *s) { return 0; } i32 AAudioStream_requestStop(AAudioStream *s) { return 0; } i32 AAudioStream_close(AAudioStream *s) { return 0; }
i32 AAudioStream_getSampleRate(AAudioStream *s) { return 44100; } i32 AAudioStream_getChannelCount(AAudioStream *s) { return 2; }
#include "../src/app.c"
int printf(const char*, ...);
void *fopen(const char*, const char*); size_t fwrite(const void*, size_t, size_t, void*); int fclose(void*); int unlink(const char*);
long clock(void);
static void save_ppm(const char *fn) {
    void *f = fopen(fn, "wb");
    char hdr[64]; char *d = scpy(hdr, "P6\n"); d = sint(d, FW, 0); *d++=' '; d = sint(d, FH, 0); d = scpy(d, "\n255\n");
    fwrite(hdr, 1, slen(hdr), f);
    u8 *row = malloc(FW*3);
    for (int y=0;y<FH;y++){ for(int x=0;x<FW;x++){u32 c=fb[y*FW+x]; row[x*3]=c&255; row[x*3+1]=(c>>8)&255; row[x*3+2]=(c>>16)&255;} fwrite(row,1,FW*3,f);}
    fclose(f); free(row);
}
static void setsize(int w,int h){ FW=w; FH=h; free(fb); fb=malloc((size_t)w*h*4); areaX=0; areaY=0; areaW=w; areaH=h; app_layout(); }
static char ori[8] = "p";
static void shot(const char *name){ char fn[128], *d = scpy(fn, "/tmp/shots/"); d = scpy(d, ori); d = scpy(d, "_"); d = scpy(d, name); scpy(d, ".ppm"); app_draw(); save_ppm(fn); }
static int chipsum(void){ int s=0; for(int i=0;i<NP;i++) s+=P[i].chips+P[i].total; return s; }
static void run_to_human(void){ int g=0; while (!(phase==PH_BET && toAct==0) && phase!=PH_GAMEOVER && g++<100000){ NOW+=1500; if(phase==PH_HANDEND) start_hand(NOW); else game_update(NOW);} }
static void advance(int ms){ for (int i=0;i<ms;i+=50){ NOW+=50; app_update(); } }

char *getenv(const char *);
int main(int argc, char **argv){
    { /* the app reads fonts + venue pictures from assets/gamedata.bin; on the host, from build/ */
      static u8 gbuf[4 << 20]; int fd = open(getenv("GAMEDATA") ? getenv("GAMEDATA") : "build/gamedata.bin", 0); long n = fd >= 0 ? read(fd, gbuf, sizeof gbuf) : 0; if (fd >= 0) close(fd);
      if (!gamedata_load(gbuf, n)) { printf("ERROR: gamedata.bin did not load\n"); return 1; } printf("gamedata loaded: %ld bytes\n", n); }
    scpy(savePath, "/tmp/holdem_test.sav"); unlink(savePath); load_game(); synth_all();
    NOW = 100000;
    setsize(1080, 2340);
    /* ---- poker engine stress ---- */
    int errs=0, hands=0;
    for (int g=0; g<200; g++) {
        int v = g % NVENUE; SV.bank = 1<<29; sit_down(v, NOW); start_hand(NOW);
        int guard=0;
        while (phase != PH_GAMEOVER && guard++ < 300000) {
            NOW += 100;
            if (phase==PH_BET && toAct==0) { int r = rnd(10); if (r<2) do_action(0,0,0,NOW); else if (r<8) do_action(0,1,0,NOW); else if (human_can_raise()) do_action(0,2, human_min_to()+rnd(3)*bbAmt, NOW); else do_action(0,1,0,NOW); }
            else if (phase==PH_HANDEND) { hands++; start_hand(NOW); }
            else game_update(NOW + 5000);
            if (phase!=PH_GAMEOVER && chipsum()!=8*VENUES[v].buyin) { errs++; printf("chip mismatch\n"); break; }
        }
        if (guard>=300000) { errs++; printf("stuck\n"); }
    }
    printf("poker: hands %d errors %d\n", hands, errs);
    /* ---- fold fast-forward + continue guard ---- */
    {
        int ffErr = 0, ffHands = 0, runouts = 0, ffShown = 0; screen = SC_HOLDEM;
        defaults();
        for (int g = 0; g < 60; g++) {
            if (SV.bank < 200000) { int add = 1 << 28; SV.bank += add; SV.pokerNet += add; }   /* top up, booked as poker so the check below balances */
            sit_down(g % NVENUE, NOW); start_hand(NOW);
            int guard = 0;
            while (phase != PH_GAMEOVER && guard++ < 200000) {
                NOW += 50;
                if (phase == PH_BET && toAct == 0 && !board_dealing()) {
                    int r = rnd(10);
                    if (r < 4) {
                        holdem_click(HB_FOLD);
                        if (phase == PH_BET || phase == PH_DEAL) {
                            int st = 0; while ((phase == PH_BET || phase == PH_DEAL) && st++ < 200) { NOW += 50; holdem_update(); }
                            if (phase != PH_HANDEND && phase != PH_GAMEOVER) { ffErr++; printf("ffwd did not finish phase %d\n", phase); }
                            if (st > 80) { ffErr++; printf("ffwd too slow %d ticks\n", st); }
                            int anyShown = 0; for (int i = 1; i < NP; i++) anyShown |= P[i].shown;
                            for (int k = 0; k < nboard; k++) if (anyShown && boardT[k] + 280 > NOW) { ffErr++; printf("hands shown before board card %d landed\n", k); }
                            ffShown += anyShown;
                        }
                    } else if (r < 5 && human_can_raise()) { holdem_click(HB_RAISE); holdem_click(HB_ALLIN); }
                    else holdem_click(HB_CALL);
                } else if (phase == PH_HANDEND) {
                    ffHands++; if (nboard == 5) runouts++;
                    int hn = handNo; holdem_click(HB_TABLE); NOW += 100; holdem_click(HB_CONT);
                    if (handNo != hn) { ffErr++; printf("hand advanced without continue\n"); }
                    NOW += 800; holdem_click(HB_CONT);
                    if (handNo == hn && phase != PH_GAMEOVER) { ffErr++; printf("continue ignored\n"); }
                } else holdem_update();
                if (phase != PH_GAMEOVER && chipsum() != 8 * VENUES[venue].buyin) { ffErr++; printf("ff chip mismatch\n"); break; }
            }
            if (guard >= 200000) { ffErr++; printf("ff stuck phase %d\n", phase); }
        }
        if (inGame && phase != PH_GAMEOVER) cash_out();
        printf("money check: bank - start %d, sum of per-game nets %d\n", SV.bank - START_BANK, SV.pokerNet + SV.bjNet + SV.bacNet + SV.hrtEarned + SV.solEarned);
        printf("holdem ui flow: hands %d (5-card boards %d, folded-then-showdown %d) errors %d\n", ffHands, runouts, ffShown, ffErr);
    printf("achievement flags after the Hold'em flow test: 0x%x (hand kinds made: %s%s%s%s)\n", SV.achFlags, SV.achFlags & 16 ? "straight " : "", SV.achFlags & 32 ? "flush " : "", SV.achFlags & 64 ? "full-house " : "", SV.achFlags & 128 ? "quads" : "");
        /* first table: walking away pays nothing, even when ahead */
        sit_down(0, NOW); P[0].chips = 1400; { int b0 = SV.bank; if (cashout_value() != 0) { printf("ERROR back room cashout %d\n", cashout_value()); } cash_out(); printf("back room walk-away: bank change %d (want 0)\n", SV.bank - b0); }
        sit_down(1, NOW); P[0].chips = 1400; printf("venue 1 cashout %d (want 1400)\n", cashout_value()); cash_out();
    }
    /* ---- blackjack stress ---- */
    defaults(); SV.bank = 100000; int bjErr = 0;
    for (int h = 0; h < 3000; h++) {
        int before = SV.bank; bjBet = 5 + rnd(20) * 5; bj_start_deal();
        int guard = 0;
        while (bjPhase != BJ_DONE && guard++ < 5000) {
            NOW += 100; bj_update();
            if (bjPhase == BJ_PLAY) {
                int soft, t = bj_total(bh[bact].c, bh[bact].n, &soft);
                if (can_split() && rnd(2)) bj_click(BB_SPLIT); else if (can_double() && t >= 9 && t <= 11) bj_click(BB_DOUBLE); else if (t < 17) bj_click(BB_HIT); else bj_click(BB_STAND);
            }
        }
        if (guard >= 5000) { bjErr++; printf("bj stuck phase %d\n", bjPhase); break; }
        int bets = bh[0].bet + (nbh > 1 ? bh[1].bet : 0), delta = SV.bank - before;
        if (delta < -bets || delta > bets * 2) { bjErr++; printf("bj delta %d bets %d\n", delta, bets); }
    }
    { bjPhase = BJ_PLAY; nbh = 1; bact = 0; bh[0].n = 2; bh[0].done = 0; bh[0].c[0] = 0; bh[0].c[1] = 1; dn = 2; holeT = 0;
      NOW += 5000; int before = bj_animating(); bj_hit_hand(0); int during = bj_animating(); NOW += 400; int after = bj_animating();
      printf("bj hit animation frames: before %d during %d after %d (want 0 1 0)\n", before, during, after); bjPhase = BJ_BET; }
    printf("blackjack: hands %d wins %d pushes %d bjs %d net %d errors %d\n", SV.bjHands, SV.bjWins, SV.bjPushes, SV.bjBlackjacks, SV.bjNet, bjErr);
    /* ---- old save: Hold'em net worked out from the other games ---- */
    { char keep[512]; scpy(keep, savePath); scpy(savePath, "/tmp/mig.sav");
      defaults(); SV.pokerNetSet = 0; SV.pokerNet = 0; SV.bank = 5000; SV.bjNet = -200; SV.bacNet = 300; SV.hrtEarned = 75; SV.solEarned = 100; SV.inTable = 0; SV.bestCards = 0;
      save_game(); defaults(); load_game();
      printf("migration: poker net %d (want 4475) set %d, best cards %d\n", SV.pokerNet, SV.pokerNetSet, SV.bestCards);
      scpy(savePath, keep); defaults(); }
    /* ---- best hand saved without cards gets its picture from the next hand of the same kind ---- */
    { defaults(); int q1[5] = { 12, 25, 38, 51, 0 }; SV.bestHand = eval_n(q1, 5); SV.bestCards = 0;   /* four aces, no cards */
      Player *me = &P[0]; memset(me, 0, sizeof *me); me->shown = 1;
      me->c[0] = 3; me->c[1] = 16; board[0] = 29; board[1] = 42; board[2] = 8; board[3] = 21; board[4] = 1;   /* four fives */
      int cs[7] = { me->c[0], me->c[1], board[0], board[1], board[2], board[3], board[4] }; me->best = eval_n(cs, 7); me->used = best5_mask(cs);
      on_hand_over(); printf("best-hand fill-in: cards %s, category %s\n", SV.bestCards ? "recorded" : "MISSING", hand_cat(SV.bestHand));
      int fh[7] = { 0, 13, 26, 1, 14, 5, 9 }; me->c[0] = 0; me->c[1] = 13; for (int k = 0; k < 5; k++) board[k] = fh[2 + k]; me->best = eval_n(fh, 7); me->used = best5_mask(fh);
      int before = SV.bestCards; on_hand_over(); printf("lower hand afterwards leaves it alone: %s\n", SV.bestCards == before ? "yes" : "NO"); defaults(); }
    /* ---- solitaire stress: random taps keep 52 cards ---- */
    int solErr = 0, wins = 0;
    sol_layout();
    for (int g = 0; g < 300; g++) {
        solDraw = g & 1 ? 1 : 3;
        sol_new();
        for (int m = 0; m < 600 && !solWon; m++) {
            int r = rnd(10), id;
            if (r < 2) id = SB_STOCK; else if (r < 4) id = SB_WASTE; else { int c = rnd(7); id = SB_TAB + c * 32 + (SS.tabN[c] ? SS.tabDown[c] + rnd(SS.tabN[c] - SS.tabDown[c]) : 0); }
            if (rnd(50) == 0 && undoN) id = SB_UNDO;
            if (auto_ready()) { sol_click(SB_AUTO); for (int k = 0; k < 60; k++) { NOW += 120; sol_update(); } }
            NOW += 10; sol_click(id);
            int n = SS.stockN + SS.wasteN; for (int c = 0; c < 7; c++) n += SS.tabN[c]; for (int f = 0; f < 4; f++) n += SS.fndN[f];
            int seen[52] = {0}, dup = 0;
            for (int c = 0; c < 7; c++) for (int i = 0; i < SS.tabN[c]; i++) dup |= seen[SS.tab[c][i]]++;
            if (n != 52 || dup) { solErr++; break; }
        }
        if (solWon && solReward != (solDraw == 1 ? 100 : 200)) { solErr++; printf("sol reward %d draw %d\n", solReward, solDraw); }
        wins += solWon;
    }
    /* a won game pays by mode */
    for (int md = 1; md <= 3; md += 2) {
        solDraw = md; sol_new(); int b0 = SV.bank;
        memset(&SS, 0, sizeof SS); for (int f = 0; f < 4; f++) { for (int i = 0; i < 12; i++) SS.fnd[f][i] = f * 13 + (i + 12) % 13; SS.fndN[f] = 12; }
        SS.tab[0][0] = 11; SS.tabN[0] = 1;   /* the last king */
        solStarted = 1; for (int f = 0; f < 4; f++) if (f) { SS.fnd[f][12] = f * 13 + 11; SS.fndN[f] = 13; }
        sol_tap_tab(0, 0);
        printf("solitaire draw %d win pays %d (bank +%d)\n", md, solReward, SV.bank - b0);
    }
    /* draw-1 turns one card per tap */
    solDraw = 1; sol_new(); { int s0 = SS.stockN; sol_click(SB_STOCK); printf("draw 1 stock tap: %d card(s) moved\n", s0 - SS.stockN); }
    solDraw = 3; sol_new(); { int s0 = SS.stockN; sol_click(SB_STOCK); printf("draw 3 stock tap: %d card(s) moved\n", s0 - SS.stockN); }
    printf("solitaire: games 300 wins(random play) %d errors %d\n", wins, solErr);

    /* ---- baccarat stress: money conservation + third-card rules ---- */
    defaults(); SV.bank = 1000000; int baErr = 0, baN = 0;
    for (int h = 0; h < 4000; h++) {
        int before = SV.bank; memset(baBet, 0, sizeof baBet);
        int k = rnd(3); baBet[k] = 5 + rnd(40) * 5; if (rnd(4) == 0) baBet[(k + 1) % 3] += 25;
        int stake = ba_total_bet(); ba_start(); if (baPhase != BA_DEAL) { baErr++; break; }
        int g = 0; while (baPhase == BA_DEAL && g++ < 100) { NOW += 1000; ba_update(); }
        if (baPhase != BA_DONE) { baErr++; printf("bac stuck\n"); break; }
        int pt = ba_total(pc, 2), bt = ba_total(bcards, 2), nat = pt >= 8 || bt >= 8;
        int expP = nat ? 2 : pt <= 5 ? 3 : 2;
        int expB = nat ? 2 : banker_draws(bt, pn == 3 ? pc[2] : -1) ? 3 : 2;
        if (pn != expP || bnc != expB) { baErr++; printf("bac draw rule pn %d bn %d\n", pn, bnc); }
        int net = SV.bank - before, exp;
        int r = baResult;
        if (r == 0) exp = baBet[0] * 2 - stake; else if (r == 2) exp = baBet[2] + baBet[2] * 95 / 100 - stake; else exp = baBet[1] * 9 + baBet[0] + baBet[2] - stake;
        if (net != exp) { baErr++; printf("bac pay %d exp %d\n", net, exp); }
        baN++;
    }
    printf("baccarat: hands %d P %d B %d T %d net %d errors %d\n", baN, SV.bacPlayer, SV.bacBanker, SV.bacTies, SV.bacNet, baErr);
    /* ---- hearts stress: AI plays full games; every play legal, 26 points per hand, 52 cards ---- */
    defaults(); int hErr = 0, hGames = 0, hHands = 0, moons = 0;
    int winsBy[4] = {0};
    for (int gm = 0; gm < 400; gm++) {
        hLive = 0; hearts_update();
        int guard = 0;
        while (hPhase != HP_OVER && guard++ < 20000) {
            NOW += 50;
            if (hPhase == HP_PASS) { int g2[3]; ai_pass(0, g2); for (int j = 0; j < 3; j++) for (int i = 0; i < 13; i++) if (hHand[0][i] == g2[j]) hSel[i] = 1; hearts_click(HR_PASS); }
            else if (hPhase == HP_PLAY && hTurn == 0) {
                if (NOW < hNext) continue;
                int c = ai_play(0); if (!legal(0, c)) { hErr++; printf("illegal you\n"); }
                int idx = -1; for (int i = 0; i < hN[0]; i++) if (hHand[0][i] == c) idx = i; hearts_click(HR_CARD + idx);
            } else if (hPhase == HP_PLAY && NOW >= hNext) { int c = ai_play(hTurn); if (!legal(hTurn, c)) { hErr++; printf("illegal ai\n"); } hearts_update(); }
            else if (hPhase == HP_HANDEND) {
                hHands++; int sum = 0; for (int p = 0; p < 4; p++) sum += hLast[p];
                if (hMoon >= 0) { moons++; if (sum != 78) { hErr++; printf("moon sum %d\n", sum); } } else if (sum != 26) { hErr++; printf("hand sum %d\n", sum); }
                hearts_click(HR_CONT);
            } else hearts_update();
            if (hPhase == HP_PLAY || hPhase == HP_PASS) { int tot = hTrickN; for (int p = 0; p < 4; p++) tot += hN[p]; if (tot + hTrickNo * 4 != 52) { hErr++; printf("card count %d\n", tot + hTrickNo * 4); break; } }
        }
        if (guard >= 20000) { hErr++; printf("hearts stuck phase %d\n", hPhase); break; }
        hGames++; winsBy[hGameWinner]++;
    }
    printf("hearts: games %d hands %d moons %d wins %d/%d/%d/%d errors %d (stat games %d wins %d)\n", hGames, hHands, moons, winsBy[0], winsBy[1], winsBy[2], winsBy[3], hErr, SV.hrtGames, SV.hrtWins);

    /* ---- screenshots ---- */
    defaults(); SV.bank = 3750; SV.peakBank = 4200; SV.unlocked = 2; SV.roundsWon[0] = 1; SV.roundsWon[1] = 1; SV.tablesPlayed = 7; SV.tablesWon = 2;
    SV.handsPlayed = 214; SV.handsWon = 61; SV.showdownsWon = 23; SV.biggestPot = 2860; SV.biggestCashout = 3500; SV.totalProfit = 5250; SV.bestHand = (6<<20)|(11<<16)|(4<<12);
    SV.bjHands = 40; SV.bjWins = 19; SV.bjBlackjacks = 2; SV.solPlayed = 6; SV.solWon = 2; SV.solBestTime = 312; SV.solBestMoves = 118;
    int sizes[3][2] = { {1080, 2340}, {2340, 1080}, {1600, 2560} };
    const char *names[3] = { "p", "l", "t" };
    for (int s = 0; s < (argc > 1 ? 3 : 2); s++) {
        scpy(ori, names[s]); setsize(sizes[s][0], sizes[s][1]);
        NOW = 200000; clear_overlays();
        screen = SC_TITLE; titleT0 = NOW - 3000; shot("title");
        inGame = 0; screen = SC_MAIN; selMain = 0; shot("main");
        screen = SC_VENUES; carousel = 1; shot("venues");
        carousel = 3; shot("venues_locked");
        screen = SC_STATS; statTab = 0; shot("stats");
        screen = SC_RANK; shot("rank");
        screen = SC_OPTIONS; shot("options");
        /* holdem */
        rngs = 777; sit_down(1, NOW); screen = SC_INTRO; introT0 = NOW - 1800; shot("intro");
        intro_done(); advance(400); shot("deal");
        run_to_human(); holeT = 0; clear_overlays(); shot("turn");
        do_action(0, 1, 0, NOW); NOW += 200; draw_holdem(); /* layout */
        { int g = 0; while (!(phase==PH_BET && toAct==0) && phase != PH_HANDEND && g++ < 200) { NOW += 1200; game_update(NOW); } }
        NOW -= 500; shot("action");
        { i64 sv = NOW; for (int i = 1; i < NP; i++) if (P[i].folded) { foldT[i] = NOW - 200; break; } shot("foldfly"); NOW = sv; }
        NOW += 1600;
        if (phase == PH_BET && toAct == 0) { raiseMode = 1; raiseAmt = human_min_to() + bbAmt * 4; shot("raise"); raiseMode = 0; do_action(0, 1, 0, NOW); }
        { int g = 0; while (phase != PH_HANDEND && phase != PH_GAMEOVER && g++ < 400) { NOW += 1200; if (phase==PH_BET && toAct==0) do_action(0,1,0,NOW); else game_update(NOW); } }
        { i64 t0 = NOW; shot("showdown"); NOW = potT0 + 330; shot("potslide"); NOW = potT0 + 1200; shot("handend"); (void)t0; }
        screen = SC_HMENU; shot("hmenu");
        /* Hold'em details: hidden cards, long hand name, pot pile sizes, street banner, fold fast-forward */
        screen = SC_HOLDEM; rngs = 4321; sit_down(1, NOW); start_hand(NOW); run_to_human(); holeT = 0; clear_overlays();
        holeHidden = 1; flipT = 0; shot("x_hidden");
        { int sv = holeHidden; start_hand(NOW); if (holeHidden) printf("ERROR: new hand dealt face down\n"); else printf("new hand face up: ok\n"); holeHidden = sv; }
        flipT = NOW - 90; shot("x_flipmid"); flipT = 0; holeHidden = 0;
        { static const int bd[5] = { 10, 23, 31, 44, 0 }; for (int k = 0; k < 5; k++) { board[k] = bd[k]; boardT[k] = 0; } nboard = 5; street = 3; P[0].c[0] = 36; P[0].c[1] = 5; P[0].act[0] = 0; P[0].actKind = 0; }
        shot("x_longhand");
        { int sv[NP]; for (int i = 0; i < NP; i++) sv[i] = P[i].total;
          int mult[4] = { 1, 8, 40, 260 }; const char *nm[4] = { "x_pot1", "x_pot2", "x_pot3", "x_pot4" };
          for (int m = 0; m < 4; m++) { for (int i = 0; i < NP; i++) P[i].total = 0; P[1].total = bbAmt * mult[m]; P[2].total = bbAmt; shot(nm[m]); }
          for (int i = 0; i < NP; i++) P[i].total = sv[i]; }
        rngs = 99; sit_down(1, NOW); start_hand(NOW); run_to_human(); clear_overlays();
        do_action(0, 1, 0, NOW);
        { int g = 0; while (phase != PH_DEAL && phase != PH_HANDEND && g++ < 100) { NOW += 2000; if (phase == PH_BET && toAct == 0) do_action(0, 1, 0, NOW); else game_update(NOW); } }
        if (phase == PH_DEAL) { NOW = tNext; game_update(NOW); NOW += 350; shot("x_flopbanner"); NOW += 1100; clear_overlays(); shot("x_floplanded"); }
        rngs = 555; sit_down(1, NOW); start_hand(NOW); run_to_human(); clear_overlays(); holeT = 0;
        holdem_click(HB_FOLD); NOW += 300; shot("x_folded");
        { int g = 0; while ((phase == PH_BET || phase == PH_DEAL) && g++ < 200) { NOW += 50; holdem_update(); if (nboard >= 3 && boardT[2] < NOW && NOW - boardT[2] < 60) shot("x_ffwd0"); } }
        NOW += 200; shot("x_ffwd1"); NOW = potT0 + POT_SLIDE + 400; shot("x_ffwd2");
        sit_down(0, NOW); start_hand(NOW); screen = SC_HMENU; selH = 0; shot("x_hmenu0"); screen = SC_HOLDEM;
        /* side pot scenario: a short-stacked player all in with trip kings, a deeper stack with aces and kings */
        {
            sit_down(3, NOW); start_hand(NOW); run_to_human(); clear_overlays();
            int J = -1, D = -1; for (int i = 1; i < NP; i++) { if (P[i].name[0] == 'J' && P[i].name[1] == 'a') J = i; if (P[i].name[0] == 'D' && P[i].name[1] == 'i') D = i; }
            if (J < 0) J = 2; if (D < 0) D = 3;
            static const int bd[5] = { 0 + 11, 26 + 5, 26 + 6, 0 + 9, 39 + 11 };   /* Ks 7d 8d Js Kc */
            for (int k = 0; k < 5; k++) { board[k] = bd[k]; boardT[k] = 0; } nboard = 5; street = 3;
            for (int i = 0; i < NP; i++) { P[i].total = 0; P[i].bet = 0; P[i].folded = 1; P[i].act[0] = 0; P[i].actKind = 0; }
            P[0].folded = 1; P[0].c[0] = 26; P[0].c[1] = 13; P[0].total = 40;
            P[J].folded = 0; P[J].c[0] = 13 + 12; P[J].c[1] = 12; P[J].total = 450;
            P[D].folded = 0; P[D].c[0] = 26 + 11; P[D].c[1] = 4; P[D].total = 40; P[D].chips = 0;
            { int o = 1; while (o == J || o == D) o++; P[o].total = 400; }   /* someone called the big bet, then folded */
            int before = P[J].chips, beforeD = P[D].chips;
            street = 4; showdown(); end_hand(NOW);
            printf("side pot test: Dixie won %d (main), Jasper won %d (side); sdMain=%s sdSide=%s\n", P[D].won, P[J].won, sdMain >= 0 ? P[sdMain].name : "tie", sdSide >= 0 ? P[sdSide].name : "-");
            (void)before; (void)beforeD;
            NOW = potT0 + POT_SLIDE + 400; shot("x_sidepot");
        }
        /* table won */
        screen = SC_HOLDEM; for (int i=1;i<NP;i++) P[i].chips=0; P[0].chips=8000; for (int i=0;i<NP;i++) P[i].total=0; start_hand(NOW); NOW += 3000; shot("tablewon");
        /* blackjack */
        screen = SC_BJ; bjPhase = BJ_BET; bjBet = 50; nbh = 0; dn = 0; clear_overlays(); shot("bj_bet");
        rngs = 4242; bj_start_deal(); advance(2200); shot("bj_play");
        { int g=0; while (bjPhase == BJ_PLAY && g++<10) { int soft; if (bj_total(bh[bact].c,bh[bact].n,&soft) < 17) bj_click(BB_HIT); else bj_click(BB_STAND); NOW += 400; } }
        advance(4000); NOW -= 900; shot("bj_done"); NOW += 900;
        /* solitaire */
        rngs = 99; screen = SC_SOL; sol_new(); NOW += 2000;
        for (int m = 0; m < 40; m++) { int c = rnd(7); sol_click(SB_TAB + c * 32 + SS.tabN[c] - 1); sol_click(SB_STOCK); sol_click(SB_WASTE); }
        NOW += 2000; clear_overlays(); shot("sol");
        /* baccarat */
        screen = SC_BAC; baPhase = BA_BET; memset(baBet, 0, sizeof baBet); pn = bnc = 0; roadN = 0; clear_overlays(); shot("bac_empty");
        for (int i = 0; i < 23; i++) road[roadN++] = "PBBTPPBPBBPBTBPPPBBPBPB"[i];
        baChip = 1; ba_click(AB_SPOT2); ba_click(AB_SPOT2); baChip = 0; ba_click(AB_SPOT1); shot("bac_bet");
        rngs = 31337; ba_start(); advance(1500); shot("bac_deal");
        advance(5000); NOW -= 1500; shot("bac_done"); NOW += 1500;
        /* hearts */
        rngs = 2024; screen = SC_HRT; hLive = 0; hearts_update(); clear_overlays(); NOW += 100; shot("hrt_pass");
        { int k = 0; for (int i = 12; i >= 0 && k < 3; i--) { hSel[i] = 1; k++; } } shot("hrt_sel");
        hearts_click(HR_PASS); NOW += 600; shot("hrt_recv");
        for (int g = 0; g < 400 && !(hPhase == HP_PLAY && hTurn == 0 && hTrickNo >= 2 && hTrickN >= 2); g++) {
            NOW += 400; if (hPhase == HP_PLAY && hTurn == 0 && NOW >= hNext) { int c = ai_play(0); for (int i = 0; i < hN[0]; i++) if (hHand[0][i] == c) { hearts_click(HR_CARD + i); break; } } else hearts_update(); }
        NOW += 400; clear_overlays(); shot("hrt_play");
        hScore[0] = 34; hScore[1] = 71; hScore[2] = 88; hScore[3] = 52; hLast[0] = 3; hLast[1] = 13; hLast[2] = 6; hLast[3] = 4; hPhase = HP_HANDEND; clear_overlays(); shot("hrt_handend");
        hScore[2] = 104; hGameWinner = 0; hPhase = HP_OVER; shot("hrt_over");
        hPhase = HP_PLAY;
        screen = SC_STATS; statTab = 2; SV.bacHands = 57; SV.bacPlayer = 25; SV.bacBanker = 27; SV.bacTies = 5; SV.bacNet = 340; SV.bacBiggest = 950; shot("stats_bac");
        statTab = 3; SV.hrtGames = 9; SV.hrtWins = 4; SV.hrtMoons = 1; SV.hrtEarned = 325; shot("stats_hrt");
        /* stats, menus, help pages, solitaire layout, and blackjack results */
        statTab = 4; shot("stats_sol");
        { int cs[5] = { 7, 20, 33, 3, 16 }; SV.bestHand = eval_n(cs, 5); SV.bestCards = 0; for (int i = 0; i < 5; i++) SV.bestCards |= (cs[i] + 1) << (6 * i); SV.pokerNet = -1250; statTab = 0; shot("stats_poker"); }
        screen = SC_SMENU; selS = 0; shot("smenu");
        solDraw = 3; sol_new(); NOW += 200; sol_click(SB_STOCK); NOW += 60; sol_click(SB_STOCK); NOW += 3000; screen = SC_SMENU; selS = 0; shot("smenu_cont");
        /* achievements */
        { Save keep = SV; defaults(); ach_baseline(); screen = SC_ACH; achScroll = 0; shot("ach_empty");
          SV.peakBank = 25000; SV.tablesWon = 3; SV.roundsWon[0] = 1; SV.roundsWon[1] = 2; SV.handsPlayed = 340; SV.showdownsWon = 21; SV.biggestPot = 4200;
          SV.achFlags = (1 << 4) | (1 << 5) | AF_SEVEN_DEUCE | AF_BJ_DOUBLE | AF_SOL_D3; SV.bjBlackjacks = 12; SV.bjHands = 260; SV.hrtWins = 2; SV.solWon = 4; SV.solBestTime = 170;
          shot("ach_some"); achScroll = 100000; shot("ach_end");
          int d, t; ach_count(&d, &t); printf("achievements sample: %d of %d (%d%%)\n", d, t, ach_percent());
          screen = SC_MAIN; selMain = 0; ach_baseline(); SV.achFlags |= 1 << 6; ach_check(); NOW += 400; shot("ach_toast"); NOW += 5000; app_draw();
          SV = keep; ach_baseline(); }
        screen = SC_BJMENU; selG = 0; shot("bjmenu"); screen = SC_BAMENU; shot("bamenu"); screen = SC_HTMENU; shot("htmenu");
        sit_down(2, NOW); start_hand(NOW); screen = SC_LEAVE; selLeave = 1; shot("leave"); sit_down(0, NOW); start_hand(NOW); shot("leave0");
        /* big blinds + big pot */
        sit_down(7, NOW); start_hand(NOW); run_to_human(); clear_overlays(); sbAmt = 1000; bbAmt = 2000; for (int i = 0; i < NP; i++) P[i].total = 0; P[1].total = 4000; screen = SC_HOLDEM; shot("bigpot");
        P[1].total = 640000; shot("hugepot");
        /* hearts: two rows + status */
        rngs = 77; screen = SC_HRT; hearts_new_game(); hPhase = HP_PLAY; hTurn = 0; hLeader = 1; hTrickN = 1; hTrick[1] = 26 + 3; for (int p2 = 0; p2 < 4; p2++) if (p2 != 1) hTrick[p2] = -1;
        { int k = 0; for (int i = 0; i < hN[0]; i++) if (hsuit(hHand[0][i]) != 2) hHand[0][k++] = hHand[0][i]; hN[0] = k; }
        hTaken[0] = 13; clear_overlays(); NOW += 3000; shot("hrt_status");
        if (!land) {   /* every top-row card must be tappable on the strip that shows */
            hearts_new_game(); hPhase = HP_PASS; app_draw();
            int top = (hN[0] + 1) / 2, okc = 0;
            for (int i = 0; i < top; i++) { Btn *bt = btn_find(HR_CARD + i); if (!bt) continue;
                float cx = (bt->x0 + bt->x1) / 2; int hits = 0;
                for (float yy = bt->y0 + 20; yy < bt->y1 - 1; yy += 2) if (btn_hit(cx, yy) == HR_CARD + i) hits++;
                if (hits > 0 && btn_hit(cx, bt->y1 - 3) == HR_CARD + i) okc++; else printf("top-row card %d not tappable near its visible edge\n", i); }
            printf("hearts top row: %d of %d cards tappable across their visible strip\n", okc, top);
        }
        for (int g = 0; g < HP_N; g++) { char nm[16] = "help0"; nm[4] = '0' + g; helpGame = g; helpScroll = 0; screen = SC_HELP; shot(nm); }
        helpGame = HP_HOLDEM; helpScroll = 100000; shot("help0_end");
        /* solitaire: a long column to check the portrait layout */
        solDraw = 1; screen = SC_SOL; sol_new(); NOW += 3000;
        { int used[52] = {0}; for (int c = 0; c < 7; c++) for (int i = 0; i < SS.tabN[c]; i++) used[SS.tab[c][i]] = 1;
          /* column 6: 6 face-down then K..A alternating colors (spades/hearts) */
          int n = 6; for (int r = 12; r >= 0; r--) { int rk = (r + 12) % 13; int suit = (r & 1) ? 0 : 1; int cd = suit * 13 + rk; SS.tab[6][n++] = cd; }
          SS.tabN[6] = n; SS.tabDown[6] = 6; }
        sol_click(SB_STOCK); NOW += 1000; for (int i = 0; i < 52; i++) aT[i] = 0; shot("sol_long1");
        solDraw = 3; shot("sol_long3");
        /* blackjack: dealer total under the cards, and a busted hand */
        screen = SC_BJ; bjPhase = BJ_DONE; nbh = 1; bact = 0; memset(bh, 0, sizeof bh);
        bh[0].n = 3; bh[0].c[0] = 13 + 9; bh[0].c[1] = 26 + 4; bh[0].c[2] = 13 + 0; bh[0].bet = 500; bjResult[0] = 0;
        dn = 2; dcards[0] = 13 + 11; dcards[1] = 26 + 11; holeUp = 1; holeT = 0; for (int i = 0; i < 12; i++) { bh[0].t[i] = 0; dtime[i] = 0; }
        clear_overlays(); shot("bj_lose");
        bh[0].n = 2; bh[0].c[0] = 12; bh[0].c[1] = 26 + 8; bjResult[0] = 3; bjWon[0] = 750; dn = 3; dcards[2] = 26 + 3; shot("bj_win");
    }
    /* timing benchmark of a busy frame */
    scpy(ori, "p"); setsize(1080, 2340); screen = SC_HOLDEM; run_to_human();
    long c0 = clock(); for (int i = 0; i < 20; i++) { NOW += 33; app_draw(); } long c1 = clock();
    printf("holdem frame avg %.1f ms (host)\n", (c1 - c0) / 20.0 / 1000.0);
    screen = SC_TITLE; c0 = clock(); for (int i = 0; i < 20; i++) { NOW += 33; app_draw(); } c1 = clock();
    printf("title frame avg %.1f ms (host)\n", (c1 - c0) / 20.0 / 1000.0);
    unlink(savePath);
    return 0;
}
