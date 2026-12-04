/* Pocket Card Club for Android — pure NativeActivity, software rendered, AAudio sound. */
#include "plat.h"
#include "app.c"

#define LOOPER_ID_CMD 1
#define LOOPER_ID_INPUT 2

static struct {
    pthread_mutex_t mu; pthread_cond_t cv;
    ANativeActivity *act;
    ANativeWindow *pendWin; int winChanged;
    AInputQueue *pendQ; int qChanged;
    ARect content; int contentChanged;
    int destroyReq, running, paused;
    int pipefd[2];
} G;

static ANativeWindow *win;
static AInputQueue *queue;
static ALooper *looper;
static int dirty = 1, layoutDirty = 1;
static ARect content;

static i64 now_ms(void) { struct timespec_ ts; clock_gettime(1, &ts); return (i64)ts.tv_sec * 1000 + ts.tv_nsec / 1000000; }

static void ensure_buffers(int w, int h) {
    if (w == FW && h == FH && fb) return;
    free(fb); FW = w; FH = h;
    fb = malloc((size_t)w * h * 4);
    layoutDirty = 1;
}
static void render(void) {
    if (!win) return;
    ANativeWindow_Buffer buf;
    if (ANativeWindow_lock(win, &buf, NULL) < 0) return;
    ensure_buffers(buf.width, buf.height);
    if (layoutDirty) {
        if (content.right > content.left && content.bottom > content.top && content.right <= FW && content.bottom <= FH) {
            areaX = content.left; areaY = content.top; areaW = content.right - content.left; areaH = content.bottom - content.top;
        } else { areaX = 0; areaY = 0; areaW = FW; areaH = FH; }
        app_layout();
        layoutDirty = 0;
    }
    NOW = now_ms();
    app_draw();
    u32 *dst = buf.bits;
    for (int y = 0; y < FH; y++) memcpy(dst + (size_t)y * buf.stride, fb + (size_t)y * FW, (size_t)FW * 4);
    ANativeWindow_unlockAndPost(win);
}

static int handle_input(const AInputEvent *e) {
    int type = AInputEvent_getType(e);
    if (type == 2) {
        if (!S) return 1;
        int a = AMotionEvent_getAction(e) & 0xff;
        float lx = (AMotionEvent_getX(e, 0) - OX) / S, ly = (AMotionEvent_getY(e, 0) - OY) / S;
        if (a == 0) touch_down(lx, ly);
        else if (a == 2) touch_move(lx, ly);
        else if (a == 1) touch_up(lx, ly);
        else if (a == 3) touch_cancel();
        dirty = 1;
        return 1;
    }
    if (type == 1) {
        int code = AKeyEvent_getKeyCode(e), ka = AKeyEvent_getAction(e);
        if (code == 4) { if (ka == 1) { app_back(); dirty = 1; } return 1; }
    }
    return 0;
}

static void process_cmd(void) {
    char c = 0; read(G.pipefd[0], &c, 1);
    pthread_mutex_lock(&G.mu);
    if (G.winChanged) {
        if (win) ANativeWindow_release(win);
        win = G.pendWin;
        if (win) { ANativeWindow_acquire(win); ANativeWindow_setBuffersGeometry(win, 0, 0, 2 /* RGBX_8888 */); }
        G.winChanged = 0; dirty = 1; layoutDirty = 1;
    }
    if (G.qChanged) {
        if (queue) AInputQueue_detachLooper(queue);
        queue = G.pendQ;
        if (queue) AInputQueue_attachLooper(queue, looper, LOOPER_ID_INPUT, NULL, NULL);
        G.qChanged = 0;
    }
    if (G.contentChanged) { content = G.content; G.contentChanged = 0; layoutDirty = 1; dirty = 1; }
    int paused = G.paused;
    pthread_cond_broadcast(&G.cv);
    pthread_mutex_unlock(&G.mu);
    if (c == 'r') { dirty = 1; layoutDirty = 1; }
    if (win && !paused) audio_open(); else audio_close();
}

static void *app_main(void *arg) {
    (void)arg;
    looper = ALooper_prepare(1);
    ALooper_addFd(looper, G.pipefd[0], LOOPER_ID_CMD, 1, NULL, NULL);
    static int synthed; if (!synthed) { synthed = 1; synth_all(); }
    pthread_mutex_lock(&G.mu); G.running = 1; pthread_cond_broadcast(&G.cv); pthread_mutex_unlock(&G.mu);
    for (;;) {
        NOW = now_ms();
        int t1 = win ? app_frame_wait() : -1, t2 = app_timer_wait(), timeout = -1;
        if (t1 >= 0) timeout = t1;
        if (t2 >= 0 && (timeout < 0 || t2 < timeout)) timeout = t2;
        if (dirty && win) timeout = 0;
        int fd, events; void *data;
        int id = ALooper_pollOnce(timeout, &fd, &events, &data);
        NOW = now_ms();
        if (id == LOOPER_ID_CMD) {
            process_cmd();
            pthread_mutex_lock(&G.mu); int dr = G.destroyReq; pthread_mutex_unlock(&G.mu);
            if (dr) break;
        } else if (id == LOOPER_ID_INPUT && queue) {
            AInputEvent *e;
            while (AInputQueue_getEvent(queue, &e) >= 0) {
                if (AInputQueue_preDispatchEvent(queue, e)) continue;
                int h = handle_input(e);
                AInputQueue_finishEvent(queue, e, h);
            }
        }
        if (audioErr) { audio_close(); if (win) audio_open(); }
        int before = screen;
        app_update();
        if (screen != before) dirty = 1;
        if (app_frame_wait() >= 0) dirty = 1;
        if (quitRequested) { quitRequested = 0; save_game(); ANativeActivity_finish(G.act); }
        if (dirty && win) { dirty = 0; render(); }
    }
    audio_close();
    if (queue) { AInputQueue_detachLooper(queue); queue = NULL; }
    if (win) { ANativeWindow_release(win); win = NULL; }
    pthread_mutex_lock(&G.mu); G.running = 0; pthread_cond_broadcast(&G.cv); pthread_mutex_unlock(&G.mu);
    return NULL;
}

static void send_cmd(char c) { write(G.pipefd[1], &c, 1); }
static void onWindowCreated(ANativeActivity *a, ANativeWindow *w) {
    pthread_mutex_lock(&G.mu); G.pendWin = w; G.winChanged = 1; send_cmd('w');
    while (G.winChanged) pthread_cond_wait(&G.cv, &G.mu);
    pthread_mutex_unlock(&G.mu);
}
static void onWindowDestroyed(ANativeActivity *a, ANativeWindow *w) {
    pthread_mutex_lock(&G.mu); G.pendWin = NULL; G.winChanged = 1; send_cmd('w');
    while (G.winChanged) pthread_cond_wait(&G.cv, &G.mu);
    pthread_mutex_unlock(&G.mu);
}
static void onQueueCreated(ANativeActivity *a, AInputQueue *q) {
    pthread_mutex_lock(&G.mu); G.pendQ = q; G.qChanged = 1; send_cmd('q');
    while (G.qChanged) pthread_cond_wait(&G.cv, &G.mu);
    pthread_mutex_unlock(&G.mu);
}
static void onQueueDestroyed(ANativeActivity *a, AInputQueue *q) {
    pthread_mutex_lock(&G.mu); G.pendQ = NULL; G.qChanged = 1; send_cmd('q');
    while (G.qChanged) pthread_cond_wait(&G.cv, &G.mu);
    pthread_mutex_unlock(&G.mu);
}
static void onRedraw(ANativeActivity *a, ANativeWindow *w) { send_cmd('r'); }
static void onFocus(ANativeActivity *a, int f) { send_cmd('f'); }
static void onResume(ANativeActivity *a) { pthread_mutex_lock(&G.mu); G.paused = 0; pthread_mutex_unlock(&G.mu); send_cmd('r'); }
static void onPause(ANativeActivity *a) { pthread_mutex_lock(&G.mu); G.paused = 1; pthread_mutex_unlock(&G.mu); send_cmd('p'); }
static void onConfig(ANativeActivity *a) { send_cmd('r'); }
static void onContentRect(ANativeActivity *a, const ARect *r) {
    pthread_mutex_lock(&G.mu); G.content = *r; G.contentChanged = 1; pthread_mutex_unlock(&G.mu); send_cmd('r');
}
static void onDestroy(ANativeActivity *a) {
    pthread_mutex_lock(&G.mu); G.destroyReq = 1; send_cmd('d');
    while (G.running) pthread_cond_wait(&G.cv, &G.mu);
    pthread_mutex_unlock(&G.mu);
    close(G.pipefd[0]); close(G.pipefd[1]);
}

__attribute__((visibility("default")))
void ANativeActivity_onCreate(ANativeActivity *activity, void *saved, size_t savedSize) {
    (void)saved; (void)savedSize;
    memset(&G, 0, sizeof G);
    G.act = activity;
    ANativeActivityCallbacks *cb = activity->callbacks;
    cb->onDestroy = onDestroy;
    cb->onNativeWindowCreated = onWindowCreated;
    cb->onNativeWindowDestroyed = onWindowDestroyed;
    cb->onNativeWindowRedrawNeeded = onRedraw;
    cb->onNativeWindowResized = onRedraw;
    cb->onInputQueueCreated = onQueueCreated;
    cb->onInputQueueDestroyed = onQueueDestroyed;
    cb->onWindowFocusChanged = onFocus;
    cb->onResume = onResume;
    cb->onPause = onPause;
    cb->onConfigurationChanged = onConfig;
    cb->onContentRectChanged = onContentRect;
    ANativeActivity_setWindowFlags(activity, 0x00000080 /* KEEP_SCREEN_ON */, 0);
    static int seeded;
    if (!seeded) { seeded = 1; rngs ^= (u32)now_ms() * 2654435761u; if (!rngs) rngs = 1; }
    win = NULL; queue = NULL; dirty = 1; layoutDirty = 1; pressId = -1;
    if (!gdBuf && activity->assetManager) {   /* fonts + venue pictures (assets/gamedata.bin) */
        AAsset *as = AAssetManager_open((AAssetManager *)activity->assetManager, "gamedata.bin", 3 /* AASSET_MODE_BUFFER */);
        if (as) { const void *p = AAsset_getBuffer(as); if (p) gamedata_load((const u8 *)p, AAsset_getLength(as)); AAsset_close(as); }
    }
    if (!gdBuf) { ANativeActivity_finish(activity); return; }   /* broken install: nothing to draw with */
    static int loaded;
    if (!loaded && activity->internalDataPath) {
        loaded = 1;
        char *d = scpy(savePath, activity->internalDataPath); scpy(d, "/holdem.sav");
        load_game();
    }
    pipe(G.pipefd);
    pthread_t th;
    pthread_create(&th, NULL, app_main, NULL);
    pthread_detach(th);
    pthread_mutex_lock(&G.mu);
    while (!G.running) pthread_cond_wait(&G.cv, &G.mu);
    pthread_mutex_unlock(&G.mu);
}
