/* Platform-independent app: module includes, screen dispatch, touch routing, frame logic. */
#include "gfx.c"
#include "audio.c"
#include "game.c"
#include "save.c"
#include "ui_core.c"
#include "holdem_ui.c"
#include "blackjack.c"
#include "solitaire.c"
#include "baccarat.c"
#include "hearts.c"
#include "ach.c"
#include "help.c"
#include "menus.c"

static void app_layout(void) {
    S = (areaW < areaH ? areaW : areaH) / 300.f;
    W = areaW / S; H = areaH / S;
    land = W > H * 1.05f;
    OX = areaX; OY = areaY;
    bgKind = -1;
}
static void app_draw(void) {
    nbtn = 0;
    reset_clip();
    switch (screen) {
    case SC_TITLE: draw_title(); break;
    case SC_MAIN: draw_main(); break;
    case SC_HMENU: draw_hmenu(); break;
    case SC_VENUES: draw_venues(); break;
    case SC_INTRO: draw_intro(); break;
    case SC_HOLDEM: draw_holdem(); break;
    case SC_RANK: draw_rank(); break;
    case SC_BJ: draw_bj(); break;
    case SC_SOL: draw_sol(); break;
    case SC_BAC: draw_bac(); break;
    case SC_HRT: draw_hearts(); break;
    case SC_STATS: draw_stats(); break;
    case SC_SMENU: draw_smenu(); break;
    case SC_BJMENU: case SC_BAMENU: case SC_HTMENU: draw_game_menu(screen); break;
    case SC_LEAVE: draw_leave(); break;
    case SC_HELP: draw_help(); break;
    case SC_ACH: draw_ach(); break;
    case SC_OPTIONS: draw_options(); break;
    case SC_RESET: draw_reset(); break;
    }
    if (screen != SC_TITLE && screen != SC_INTRO) draw_ach_toast();   /* unlock banner over any screen */
}
static void app_update(void) {
    switch (screen) {
    case SC_HOLDEM: holdem_update(); break;
    case SC_BJ: bj_update(); break;
    case SC_SOL: sol_update(); break;
    case SC_BAC: ba_update(); break;
    case SC_HRT: hearts_update(); break;
    case SC_INTRO: if (NOW - introT0 > 3200) intro_done(); break;
    }
    ach_check();
}
/* ms until the next frame is needed; -1 = idle */
static int app_frame_wait_inner(void);
static i64 settleUntil;
static int app_frame_wait(void) {
    /* after an animation stops, draw a couple more frames so its final state (e.g. a faded-out
       banner) actually reaches the screen instead of leaving the last half-faded frame up */
    int w = app_frame_wait_inner();
    if (ach_toast_active() && (w < 0 || w > 33)) w = 33;
    if (w >= 0 && w <= 40) settleUntil = NOW + 90;
    else if (NOW < settleUntil) return w >= 0 && w < 33 ? w : 33;
    return w;
}
static int app_frame_wait_inner(void) {
    switch (screen) {
    case SC_TITLE: case SC_VENUES: case SC_INTRO: return 33;
    case SC_HOLDEM: if (inGame && (phase == PH_BET || phase == PH_DEAL || overlays_active() || NOW - holeT < 800 || holdem_anim())) return 33; return -1;
    case SC_BJ: return bj_animating() ? 33 : -1;
    case SC_SOL: if (sol_animating()) return 33; return solWon || !solStarted ? -1 : (int)(1000 - (NOW - solTick)) + 5;
    case SC_BAC: return ba_animating() ? 33 : -1;
    case SC_HRT: return hearts_animating() ? 33 : -1;
    }
    return -1;
}
/* game timers that must fire even without input */
static int app_timer_wait(void) {
    if (screen == SC_HRT) return hearts_timer();
    if (screen == SC_HOLDEM && inGame && (phase == PH_BET || phase == PH_DEAL) && !(phase == PH_BET && toAct == 0)) { i64 d = tNext - NOW; return d < 0 ? 0 : d > 1000 ? 1000 : (int)d; }
    return -1;
}

static void app_click(int id) {
    switch (screen) {
    case SC_TITLE: screen = SC_MAIN; play(S_START); break;
    case SC_MAIN: if (id >= MB_ITEM && id < MB_ITEM + 10) main_click(id - MB_ITEM); break;
    case SC_HMENU: if (id >= MB_ITEM && id < MB_ITEM + 10) hmenu_click(id - MB_ITEM); break;
    case SC_VENUES: venues_click(id); break;
    case SC_HOLDEM: holdem_click(id); break;
    case SC_RANK: if (id == MB_BACK) { play(S_BACK); screen = SC_HMENU; } break;
    case SC_BJ: bj_click(id); break;
    case SC_SOL: sol_click(id); break;
    case SC_BAC: ba_click(id); break;
    case SC_HRT: hearts_click(id); break;
    case SC_STATS: if (id >= MB_STATTAB && id < MB_STATTAB + 5) { statTab = id - MB_STATTAB; play(S_CLICK); } else if (id == MB_BACK) { play(S_BACK); screen = SC_MAIN; } break;
    case SC_OPTIONS: if (id >= MB_ITEM && id < MB_ITEM + 4) options_click(id - MB_ITEM); break;
    case SC_RESET: if (id >= MB_ITEM && id < MB_ITEM + 2) reset_click(id - MB_ITEM); break;
    case SC_SMENU: if (id >= MB_ITEM && id < MB_ITEM + 10) smenu_click(id - MB_ITEM); break;
    case SC_BJMENU: case SC_BAMENU: case SC_HTMENU: if (id >= MB_ITEM && id < MB_ITEM + 10) game_menu_click(screen, id - MB_ITEM); break;
    case SC_LEAVE: if (id >= MB_ITEM && id < MB_ITEM + 2) leave_click(id - MB_ITEM); break;
    case SC_HELP: if (id == HLP_BACK) { play(S_BACK); help_back(); } break;
    case SC_ACH: if (id == ACH_BACK) { play(S_BACK); screen = SC_MAIN; } break;
    }
}
/* returns 1 if the app should quit */
static void app_back(void) {
    switch (screen) {
    case SC_TITLE: case SC_MAIN: quitRequested = 1; break;
    case SC_HMENU: case SC_STATS: case SC_OPTIONS: case SC_SMENU: case SC_BJMENU: case SC_BAMENU: case SC_HTMENU: screen = SC_MAIN; break;
    case SC_BJ: screen = SC_BJMENU; break;
    case SC_BAC: screen = SC_BAMENU; break;
    case SC_HRT: screen = SC_HTMENU; break;
    case SC_LEAVE: screen = SC_HMENU; break;
    case SC_SOL: screen = SC_SMENU; break;
    case SC_HELP: help_back(); break;
    case SC_ACH: screen = SC_MAIN; break;
    case SC_VENUES: case SC_RANK: screen = SC_HMENU; break;
    case SC_INTRO: intro_done(); break;
    case SC_HOLDEM: if (raiseMode) raiseMode = 0; else screen = SC_HMENU; break;
    case SC_RESET: screen = SC_OPTIONS; break;
    }
    play(S_BACK);
}
static void touch_down(float lx, float ly) {
    touching = 1; touchX0 = touchX = lx; touchY0 = touchY = ly;
    pressId = btn_hit(lx, ly);
    if (pressId == HB_SLIDER) holdem_slider(lx);
    if (screen == SC_HELP) { helpScroll0 = helpScroll; helpDragging = 0; }
    if (screen == SC_ACH) { achScroll0 = achScroll; achDragging = 0; }
}
static void touch_move(float lx, float ly) {
    touchX = lx; touchY = ly;
    if (pressId == HB_SLIDER) { holdem_slider(lx); return; }
    if (screen == SC_ACH) {
        float dy = ly - touchY0;
        if (achDragging || dy * dy > 64) { achDragging = 1; achScroll = achScroll0 - dy; if (pressId != ACH_BACK) pressId = -1; }
    }
    if (screen == SC_HELP) {   /* drag to scroll the rules */
        float dy = ly - touchY0;
        if (helpDragging || dy * dy > 64) { helpDragging = 1; helpScroll = helpScroll0 - dy; if (pressId != HLP_BACK) pressId = -1; }
    }
    if (pressId >= 0) {
        Btn *b = btn_find(pressId);
        float dx = lx - touchX0, dy = ly - touchY0;
        if (!b || lx < b->x0 - 10 || lx > b->x1 + 10 || ly < b->y0 - 10 || ly > b->y1 + 10) pressId = -1;
        else if (screen == SC_VENUES && dx * dx + dy * dy > 400) pressId = -1;
    }
}
static void touch_up(float lx, float ly) {
    int id = pressId; pressId = -1; touching = 0;
    float dx = lx - touchX0, dy = ly - touchY0;
    if (screen == SC_INTRO) { intro_done(); return; }
    if (screen == SC_VENUES && fabs_(dx) > 40 && fabs_(dx) > fabs_(dy)) { venue_go(dx < 0 ? 1 : -1); return; }
    if (id >= 0 && id != HB_SLIDER) app_click(id);
}
static void touch_cancel(void) { pressId = -1; touching = 0; }
