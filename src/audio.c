/* Procedurally synthesized SFX + tiny lock-free mixer on AAudio. */
#define SR 44100
enum { S_CLICK, S_CARD, S_FLIP, S_CHIP, S_CHECK, S_FOLD, S_SHUFFLE, S_CHIME, S_BIGWIN, S_LOSE, S_WHOOSH, S_ALLIN, S_NOPE, S_DING,
       S_TICK, S_SELECT, S_BACK, S_START, S_COUNT };
typedef struct { short *d; int n; } Snd;
static Snd SND[S_COUNT];
static int soundOn = 1;

static u32 nseed = 22222;
static float noise(void) { nseed = nseed * 1664525u + 1013904223u; return ((int)(nseed >> 9) - (1 << 22)) / (float)(1 << 22); }
static float frand01(void) { return noise() * .5f + .5f; }
static float fexp(float x) { /* e^x for x <= 0 */
    if (x < -30) return 0;
    int k = (int)(x * 1.442695f) - 1; float r = x - k * 0.693147f;
    float e = 1 + r * (1 + r / 2 * (1 + r / 3 * (1 + r / 4 * (1 + r / 5 * (1 + r / 6)))));
    float p = 1; if (k < 0) { for (int i = 0; i < -k; i++) p *= .5f; } else for (int i = 0; i < k; i++) p *= 2;
    return e * p;
}
#define PI2 6.2831853f
static float *buf_new(int n) { float *b = malloc(sizeof(float) * n); memset(b, 0, sizeof(float) * n); return b; }
/* small Schroeder reverb, mixed in place (buffer must include tail room) */
static void reverb(float *b, int n, float wet, float room) {
    static const int CD[4] = { 1116, 1188, 1277, 1356 }, AD[2] = { 556, 441 };
    float *out = buf_new(n);
    for (int c = 0; c < 4; c++) {
        float *line = buf_new(CD[c]); int p = 0; float lp = 0;
        for (int i = 0; i < n; i++) { float y = line[p]; lp = y * .6f + lp * .4f; line[p] = b[i] + lp * room; p = (p + 1) % CD[c]; out[i] += y * .25f; }
        free(line);
    }
    for (int a = 0; a < 2; a++) {
        float *line = buf_new(AD[a]); int p = 0;
        for (int i = 0; i < n; i++) { float bufv = line[p], x = out[i]; float y = -x + bufv; line[p] = x + bufv * .5f; p = (p + 1) % AD[a]; out[i] = y; }
        free(line);
    }
    for (int i = 0; i < n; i++) b[i] += out[i] * wet;
    free(out);
}
static void finish(int id, float *b, int n, float gain) {
    float pk = 0; for (int i = 0; i < n; i++) { float v = b[i] < 0 ? -b[i] : b[i]; if (v > pk) pk = v; }
    float g = gain / (pk > .0001f ? pk : 1);           /* normalize to the requested peak */
    int end = n; while (end > 1 && (b[end - 1] * g < .0005f && b[end - 1] * g > -.0005f)) end--;
    short *d = malloc(sizeof(short) * end);
    for (int i = 0; i < end; i++) { float v = b[i] * g; v = v > 1 ? 1 : v < -1 ? -1 : v; d[i] = (short)(v * 32000); }
    free(b); SND[id].d = d; SND[id].n = end;
}
/* RBJ band-pass biquad over a noise burst */
typedef struct { float b0, b1, b2, a1, a2, x1, x2, y1, y2; } BQ;
static void bq_bp(BQ *q, float f, float Q) {   /* sets coefficients, keeps filter state */
    float w = PI2 * f / SR, al = fsin(w) / (2 * Q), a0 = 1 + al;
    q->b0 = al / a0; q->b1 = 0; q->b2 = -al / a0; q->a1 = -2 * fcos(w) / a0; q->a2 = (1 - al) / a0;
}
static float bq(BQ *q, float x) { float y = q->b0 * x + q->b1 * q->x1 + q->b2 * q->x2 - q->a1 * q->y1 - q->a2 * q->y2; q->x2 = q->x1; q->x1 = x; q->y2 = q->y1; q->y1 = y; return y; }
static void add_noise_bp(float *b, int n, int at, float dur, float f0, float f1, float Q, float atk, float decay, float amp) {
    BQ q; memset(&q, 0, sizeof q); int len = (int)(dur * SR);
    for (int i = 0; i < len && at + i < n; i++) {
        float t = i / (float)SR;
        if ((i & 31) == 0) bq_bp(&q, f0 + (f1 - f0) * (i / (float)len), Q);
        float env = (t < atk ? t / atk : 1) * fexp(-(t > atk ? t - atk : 0) * decay);
        b[at + i] += bq(&q, noise()) * env * amp;
    }
}
/* damped sinusoid (one mode of a struck object) */
static void add_mode(float *b, int n, int at, float f, float decay, float amp) {
    int len = (int)(SR * 7 / decay);
    float ph = frand01() * PI2;
    for (int i = 0; i < len && at + i < n; i++) { float t = i / (float)SR; b[at + i] += fsin(PI2 * f * t + ph) * fexp(-t * decay) * amp * (t < .0006f ? t / .0006f : 1); }
}
/* marimba-like bar: fundamental + 4th & 10th partials */
static void add_marimba(float *b, int n, int at, float f, float decay, float amp) {
    add_mode(b, n, at, f, decay, amp);
    add_mode(b, n, at, f * 3.93f, decay * 2.6f, amp * .32f);
    add_mode(b, n, at, f * 9.2f, decay * 6, amp * .1f);
    add_noise_bp(b, n, at, .006f, f * 4, f * 4, 1.5f, .0004f, 900, amp * .25f);
}
/* electric piano (2-op FM, decaying index) */
static void add_epiano(float *b, int n, int at, float f, float dur, float decay, float amp) {
    int len = (int)(dur * SR);
    for (int i = 0; i < len && at + i < n; i++) {
        float t = i / (float)SR;
        float idx = 1.7f * fexp(-t * 5.5f) + .25f;
        float m = fsin(PI2 * f * t) * idx;
        float v = fsin(PI2 * f * t + m) + .12f * fsin(PI2 * f * 7.01f * t) * fexp(-t * 22);
        float env = (t < .003f ? t / .003f : 1) * fexp(-t * decay);
        b[at + i] += v * env * amp;
    }
}
static void add_thump(float *b, int n, int at, float f, float decay, float amp) {
    int len = (int)(SR * 6 / decay);
    for (int i = 0; i < len && at + i < n; i++) { float t = i / (float)SR; float fr = f * (1 + .6f * fexp(-t * 60)); b[at + i] += fsin(PI2 * fr * t) * fexp(-t * decay) * amp; }
}
static void card_flick(float *b, int n, int at, float amp, int slide) {
    if (slide) add_noise_bp(b, n, at, .07f, 2200, 3600, 1.1f, .05f, 30, amp * .35f);
    int hit = at + (slide ? (int)(SR * .055f) : 0);
    add_noise_bp(b, n, hit, .045f, 3800, 2400, 1.4f, .0008f, 110, amp);
    add_thump(b, n, hit, 140, 55, amp * .35f);
}
static void chip_click(float *b, int n, int at, float amp) {
    float f = 2600 + frand01() * 900;
    add_mode(b, n, at, f, 140, amp * .55f);
    add_mode(b, n, at, f * 1.47f, 170, amp * .35f);
    add_mode(b, n, at, f * 2.31f, 230, amp * .22f);
    add_mode(b, n, at, f * .41f, 120, amp * .15f);
    add_noise_bp(b, n, at, .004f, 6000, 6000, 1, .0002f, 1200, amp * .5f);
}
static void knock(float *b, int n, int at, float amp) {
    add_mode(b, n, at, 205, 48, amp * .8f);
    add_mode(b, n, at, 512, 75, amp * .45f);
    add_mode(b, n, at, 1130, 140, amp * .15f);
    add_noise_bp(b, n, at, .012f, 900, 600, 1.2f, .0005f, 300, amp * .5f);
}
static void synth_all(void) {
    int n; float *b;
#define NEW(sec) (n = (int)(SR * (sec)), b = buf_new(n))
    /* --- UI --- */
    NEW(.12f); add_marimba(b, n, 0, 1568, 34, .6f); finish(S_TICK, b, n, .22f);
    NEW(.35f); add_marimba(b, n, 0, 1174.7f, 22, .7f); reverb(b, n, .18f, .7f); finish(S_CLICK, b, n, .38f);
    NEW(.6f); add_marimba(b, n, 0, 1046.5f, 20, .6f); add_marimba(b, n, (int)(SR * .07f), 1568, 18, .7f); reverb(b, n, .25f, .75f); finish(S_SELECT, b, n, .42f);
    NEW(.6f); add_marimba(b, n, 0, 1318.5f, 20, .6f); add_marimba(b, n, (int)(SR * .07f), 880, 18, .7f); reverb(b, n, .25f, .75f); finish(S_BACK, b, n, .38f);
    NEW(.45f); add_marimba(b, n, 0, 330, 26, .7f); add_marimba(b, n, (int)(SR * .1f), 262, 26, .7f); finish(S_NOPE, b, n, .35f);
    { static const float ch[4] = { 523.25f, 659.25f, 783.99f, 987.77f };
      NEW(2.4f); for (int k = 0; k < 4; k++) add_epiano(b, n, (int)(SR * k * .045f), ch[k], 2.0f, 2.2f, .25f);
      add_epiano(b, n, (int)(SR * .3f), 1318.5f, 1.4f, 3.0f, .12f); reverb(b, n, .35f, .82f); finish(S_START, b, n, .6f); }
    /* --- cards --- */
    NEW(.18f); card_flick(b, n, 0, 1, 1); finish(S_CARD, b, n, .5f);
    NEW(.12f); card_flick(b, n, 0, 1, 0); finish(S_FLIP, b, n, .42f);
    NEW(.24f); add_noise_bp(b, n, 0, .17f, 1700, 650, 2.2f, .05f, 16, .8f); add_noise_bp(b, n, (int)(SR * .13f), .04f, 2600, 1900, 1.8f, .001f, 140, .45f); add_thump(b, n, (int)(SR * .135f), 120, 60, .25f); finish(S_FOLD, b, n, .26f);
    NEW(.7f);
    { float t = 0, gap = .022f; for (int k = 0; k < 30; k++) { add_noise_bp(b, n, (int)(t * SR), .03f, 3200 + frand01() * 800, 2600, 1.6f, .0005f, 160, .5f + .3f * frand01()); t += gap; gap *= .96f; }
      add_thump(b, n, (int)(t * SR + SR * .04f), 120, 40, .5f); add_noise_bp(b, n, (int)(t * SR + SR * .04f), .05f, 1800, 1200, 1, .001f, 80, .4f); }
    finish(S_SHUFFLE, b, n, .42f);
    /* --- chips & table --- */
    NEW(.25f); chip_click(b, n, 0, 1); chip_click(b, n, (int)(SR * .032f), .7f); chip_click(b, n, (int)(SR * .058f), .5f); chip_click(b, n, (int)(SR * .095f), .3f); finish(S_CHIP, b, n, .5f);
    NEW(.35f); knock(b, n, 0, 1); knock(b, n, (int)(SR * .12f), .85f); finish(S_CHECK, b, n, .55f);
    NEW(.8f); add_thump(b, n, 0, 70, 9, .9f);
    for (int k = 0; k < 9; k++) chip_click(b, n, (int)(SR * (.04f + k * .035f + .01f * frand01())), .8f - k * .07f);
    finish(S_ALLIN, b, n, .6f);
    /* --- music --- */
    { static const float ar[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
      NEW(2.4f); for (int k = 0; k < 4; k++) add_epiano(b, n, (int)(SR * k * .09f), ar[k], 1.6f, 2.6f, .22f);
      reverb(b, n, .32f, .8f); finish(S_CHIME, b, n, .62f); }
    { static const float ar[6] = { 523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f, 1568 };
      NEW(3.2f); for (int k = 0; k < 6; k++) add_epiano(b, n, (int)(SR * k * .085f), ar[k], 1.8f, 2.4f, .2f);
      for (int k = 0; k < 4; k++) add_epiano(b, n, (int)(SR * (.6f + k * .02f)), ar[k] * (k == 3 ? 1 : 1), 2.2f, 1.6f, .16f);
      reverb(b, n, .35f, .84f); finish(S_BIGWIN, b, n, .66f); }
    NEW(1.8f); add_epiano(b, n, 0, 440, 1.2f, 3.2f, .25f); add_epiano(b, n, (int)(SR * .2f), 349.23f, 1.4f, 2.8f, .25f); add_epiano(b, n, (int)(SR * .2f), 261.63f, 1.4f, 2.8f, .15f);
    reverb(b, n, .3f, .8f); finish(S_LOSE, b, n, .45f);
    NEW(1.4f); add_epiano(b, n, 0, 783.99f, 1.0f, 3.5f, .25f); add_epiano(b, n, (int)(SR * .06f), 1174.7f, 1.0f, 4.0f, .12f); reverb(b, n, .3f, .8f); finish(S_DING, b, n, .34f);
    NEW(1.2f); add_noise_bp(b, n, 0, .9f, 400, 2400, .8f, .35f, 3, .8f); reverb(b, n, .4f, .82f); finish(S_WHOOSH, b, n, .3f);
#undef NEW
}

/* ---- mixer ---- */
typedef struct { int id, delay; float gain; } Req;
static Req reqs[64]; static int reqHead, reqTail;   /* head: written by app thread, tail: audio thread */
typedef struct { const short *d; int n, pos, delay; int gain; } Voice;
static Voice voices[16];
static AAudioStream *astream; static int audioErr, aChannels = 2, aRate = SR;

static void play_snd(int id, int delayMs, float gain) {
    if (!soundOn || id < 0 || id >= S_COUNT) return;
    int h = __atomic_load_n(&reqHead, __ATOMIC_RELAXED), t = __atomic_load_n(&reqTail, __ATOMIC_ACQUIRE);
    if (((h + 1) & 63) == t) return;
    reqs[h].id = id; reqs[h].delay = delayMs; reqs[h].gain = gain;
    __atomic_store_n(&reqHead, (h + 1) & 63, __ATOMIC_RELEASE);
}
static void play(int id) { play_snd(id, 0, 1); }

static int audio_cb(AAudioStream *s, void *user, void *data, i32 frames) {
    short *out = data;
    int t = __atomic_load_n(&reqTail, __ATOMIC_RELAXED), h = __atomic_load_n(&reqHead, __ATOMIC_ACQUIRE);
    while (t != h) {
        Req *r = &reqs[t];
        for (int v = 0; v < 16; v++) if (!voices[v].d) {
            voices[v].d = SND[r->id].d; voices[v].n = SND[r->id].n; voices[v].pos = 0;
            voices[v].delay = r->delay * (aRate / 1000); voices[v].gain = (int)(r->gain * 256); break;
        }
        t = (t + 1) & 63;
    }
    __atomic_store_n(&reqTail, t, __ATOMIC_RELEASE);
    int step = aRate == SR ? 0 : 1; /* if the device rate differs, resample by index ratio */
    for (int i = 0; i < frames; i++) {
        int acc = 0;
        for (int v = 0; v < 16; v++) {
            Voice *vc = &voices[v];
            if (!vc->d) continue;
            if (vc->delay > 0) { vc->delay--; continue; }
            int idx = step ? (int)((long long)vc->pos * SR / aRate) : vc->pos;
            if (idx >= vc->n) { vc->d = NULL; continue; }
            acc += vc->d[idx] * vc->gain >> 8;
            vc->pos++;
        }
        if (acc > 32767) acc = 32767; if (acc < -32768) acc = -32768;
        for (int c = 0; c < aChannels; c++) *out++ = (short)acc;
    }
    return 0;
}
static void audio_errcb(AAudioStream *s, void *user, i32 err) { audioErr = 1; }
static void audio_open(void) {
    if (astream) return;
    AAudioStreamBuilder *b;
    if (AAudio_createStreamBuilder(&b) != 0) return;
    AAudioStreamBuilder_setFormat(b, 1);            /* PCM_I16 */
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, SR);
    AAudioStreamBuilder_setPerformanceMode(b, 12);  /* low latency */
    AAudioStreamBuilder_setSharingMode(b, 1);       /* shared */
    AAudioStreamBuilder_setDataCallback(b, audio_cb, NULL);
    AAudioStreamBuilder_setErrorCallback(b, audio_errcb, NULL);
    if (AAudioStreamBuilder_openStream(b, &astream) != 0) astream = NULL;
    AAudioStreamBuilder_delete(b);
    if (!astream) return;
    aChannels = AAudioStream_getChannelCount(astream); if (aChannels < 1 || aChannels > 8) aChannels = 2;
    aRate = AAudioStream_getSampleRate(astream); if (aRate < 8000) aRate = SR;
    audioErr = 0;
    AAudioStream_requestStart(astream);
}
static void audio_close(void) {
    if (!astream) return;
    AAudioStream_requestStop(astream);
    AAudioStream_close(astream);
    astream = NULL;
    for (int v = 0; v < 16; v++) voices[v].d = NULL;
}
