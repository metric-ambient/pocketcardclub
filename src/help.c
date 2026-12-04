/* How to Play pages: one scrollable page of rules per game. */

enum { MB_ITEM = 500, MB_STATTAB = 560, MB_BACK = 570, MB_TITLE = 580 };

enum { HP_HOLDEM, HP_BJ, HP_BAC, HP_HRT, HP_SOL, HP_N };
static int helpGame, helpFrom = SC_MAIN;
static float helpScroll, helpScroll0, helpMax;
static int helpDragging;
enum { HLP_BACK = 1300 };

typedef struct { const char *head, *body; } HelpSec;
static const char *HELP_TITLE[HP_N] = { "TEXAS HOLD'EM", "BLACKJACK", "BACCARAT", "HEARTS", "SOLITAIRE" };
static const HelpSec HELP_HOLDEM[] = {
    { "THE GOAL", "Win chips from the seven other players. You win a table when everyone else is out of chips." },
    { "A HAND", "Two players post the blinds (forced bets). Everyone gets two cards only they can see. Then there are four rounds of betting: before the flop, after the flop (three shared cards), after the turn (a fourth card) and after the river (a fifth card). Your hand is the best five cards you can make from your two plus the five on the table." },
    { "YOUR CHOICES", "CHECK - pass without betting, if nobody has bet.\nCALL - match the current bet.\nBET / RAISE - put in more and make others match it.\nFOLD - give up the hand and anything you've put in.\nALL IN - bet every chip you have." },
    { "WINNING A HAND", "If everyone else folds, you take the pot. Otherwise the remaining hands are shown and the best one wins. Hand Rankings in the Hold'em menu lists the hands from best to worst. If a short-stacked player is all in, they can only win the main pot; bets they couldn't match go into a side pot for the others." },
    { "THE TOUR", "Start at The Back Room: the house spots you $500 to play. Win the table to keep your winnings, or walk away with nothing. Every other location costs a buy-in, and you can leave with whatever chips you have. Win a location's rounds to clear it and open the next one. Blinds go up every 8 hands." },
    { "HANDY TOUCHES", "Tap your two cards to turn them face down; tap again to peek. Tap the table to hurry the other players. If you fold, the rest of the hand plays out quickly." },
};
static const HelpSec HELP_BJ[] = {
    { "THE GOAL", "Beat the dealer by getting closer to 21 without going over." },
    { "CARD VALUES", "2 to 10 are worth their number. J, Q and K are worth 10. An ace is 11, or 1 if 11 would put you over 21. A hand with an ace counted as 11 is \"soft\"." },
    { "PLAYING", "Pick your bet with the chips, then DEAL. You and the dealer get two cards; one of the dealer's is face down.\nHIT - take another card.\nSTAND - keep what you have.\nDOUBLE - double your bet, take exactly one more card.\nSPLIT - with a pair, split it into two hands with a bet on each. Split aces get one card each." },
    { "THE DEALER", "After you stand, the dealer turns over the hidden card and must keep hitting until reaching 17 or more. The dealer stands on all 17s." },
    { "PAYOUTS", "Win: you get your bet back plus the same again.\nBlackjack (an ace and a 10-value card as your first two cards) pays 3 to 2: bet $10, win $15.\nPush (a tie): your bet is returned.\nGo over 21 and you bust, losing the bet even if the dealer busts later." },
};
static const HelpSec HELP_BAC[] = {
    { "THE GOAL", "Bet on which of two hands, Player or Banker, ends up closer to 9, or bet on a tie. You don't make any choices once the cards are dealt." },
    { "CARD VALUES", "Aces are 1, 2 to 9 are their number, and 10, J, Q and K are 0. A hand's total is just the last digit: 7 + 8 = 15, which counts as 5." },
    { "THE DEAL", "Each side gets two cards. An 8 or 9 is a \"natural\" and ends the hand. Otherwise a fixed rule decides whether each side takes a third card; the game handles it for you." },
    { "PAYOUTS", "PLAYER pays 1 to 1.\nBANKER pays 1 to 1 minus a 5% commission (19 to 20), because it wins slightly more often.\nTIE pays 8 to 1, and Player and Banker bets are returned.\nThe dots along the top show the last few results." },
};
static const HelpSec HELP_HRT[] = {
    { "THE GOAL", "Take as few points as you can. Each heart is 1 point and the queen of spades is 13. The game ends when someone reaches 100; the lowest score wins." },
    { "PASSING", "Before each hand, pick three cards to pass: left, then right, then across, then no pass, and repeat." },
    { "PLAYING TRICKS", "Whoever holds the 2 of clubs leads it. Everyone plays one card and must follow the suit that was led if they can. The highest card of the led suit wins the trick and leads next. If you can't follow suit you may play anything (except points on the very first trick)." },
    { "HEARTS BROKEN", "You can't lead a heart until one has been played on another suit, unless you have nothing but hearts." },
    { "SHOOTING THE MOON", "Take every heart and the queen of spades in one hand and you score 0 while everyone else gets 26." },
    { "PAYOUTS", "Win a game: $75. Shoot the moon: $25 extra." },
};
static const HelpSec HELP_SOL[] = {
    { "THE GOAL", "Move all 52 cards onto the four foundations at the top, one pile per suit, in order from ace up to king." },
    { "THE TABLEAU", "Build the seven columns downward in alternating colors: a black 7 goes on a red 8. You can move a run of face-up cards together. Only a king (or a run starting with one) can go into an empty column. When a face-down card is uncovered it turns over." },
    { "THE DECK", "Tap the deck to deal cards onto the pile beside it: one at a time in Draw 1, three at a time in Draw 3 (only the top one can be played). When the deck runs out, tap it to turn the pile over and go again, as many times as you like." },
    { "MOVING", "Tap a card and it goes to the best place it can: a foundation if possible, otherwise a column. UNDO takes back a move. When every card is face up, AUTO finishes the game for you." },
    { "PAYOUTS", "Win a Draw 1 game: $100.\nWin a Draw 3 game: $200 (it's harder)." },
};
static const HelpSec *help_secs(int g, int *n) {
    switch (g) {
    case HP_HOLDEM: *n = sizeof HELP_HOLDEM / sizeof *HELP_HOLDEM; return HELP_HOLDEM;
    case HP_BJ: *n = sizeof HELP_BJ / sizeof *HELP_BJ; return HELP_BJ;
    case HP_BAC: *n = sizeof HELP_BAC / sizeof *HELP_BAC; return HELP_BAC;
    case HP_HRT: *n = sizeof HELP_HRT / sizeof *HELP_HRT; return HELP_HRT;
    default: *n = sizeof HELP_SOL / sizeof *HELP_SOL; return HELP_SOL;
    }
}
static void open_help(int g, int from) { helpGame = g; helpFrom = from; helpScroll = 0; screen = SC_HELP; play(S_SELECT); }

static void draw_help(void) {
    use_bg(BG_DIAMOND);
    float x0, y0, x1, y1; big_panel(&x0, &y0, &x1, &y1, HELP_TITLE[helpGame]);
    float top = y0 + 40, bot = y1 - 8, tx = x0 + 18, tw = x1 - x0 - 36;
    float hs = land ? 11 : 11.5f, bs = land ? 11 : 12, lh = bs * 1.42f;
    int n; const HelpSec *sec = help_secs(helpGame, &n);
    /* measure, then clamp the scroll */
    float total = 0;
    for (int i = 0; i < n; i++) { total += hs + 8; total = Twrap(F_MED, bs, 0, total, tw, lh, sec[i].body, 0, 0, 0, 0) - 0 + 10; }
    helpMax = total - (bot - top) + 6; if (helpMax < 0) helpMax = 0;
    if (helpScroll < 0) helpScroll = 0; if (helpScroll > helpMax) helpScroll = helpMax;
    set_clip((int)LX(x0 + 4), (int)LY(top - 4), (int)LX(x1 - 4), (int)LY(bot));
    float y = top - helpScroll;
    for (int i = 0; i < n; i++) {
        y += hs;
        T(F_BOLD, hs, tx, y, sec[i].head, HEX(0x8CCBFF), 1, 0, 1.1f);
        y += 8 + bs * .9f;
        y = Twrap(F_MED, bs, tx, y, tw, lh, sec[i].body, HEX(0xF2F4FF), 1, .15f, 1) - bs * .9f + 10;
    }
    reset_clip();
    /* scroll hint: a thin bar on the right edge */
    if (helpMax > 0) {
        float vh = bot - top, th = vh * vh / (vh + helpMax), ty = top + (vh - th) * (helpScroll / helpMax);
        Lrr(x1 - 9, ty, x1 - 6, ty + th, 1.5f, HEX(0xFFFFFF), HEX(0xFFFFFF), .35f);
    }
    pill(HLP_BACK, W / 2 - 60, H - (land ? 38 : 50), W / 2 + 60, H - (land ? 12 : 22), "BACK", 0);
}
static void help_back(void) { screen = helpFrom; }

