/* Minimal freestanding declarations for bionic libc, libandroid, and libaaudio, so the app builds without the NDK. */
#pragma once
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;
typedef long long i64;
typedef unsigned long long u64;
typedef unsigned long size_t;
typedef long ssize_t;
#define NULL ((void*)0)

/* libc */
void *malloc(size_t);
void *calloc(size_t, size_t);
void free(void *);
void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
int pipe(int fds[2]);
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
int close(int);
struct timespec_ { long tv_sec; long tv_nsec; };
int clock_gettime(int, struct timespec_ *);
typedef long pthread_t;
typedef struct { long long v[8]; } pthread_mutex_t; /* bionic: 40B (64-bit), zero = default init */
typedef struct { long long v[8]; } pthread_cond_t;  /* bionic: 48B (64-bit), zero = default init */
int pthread_create(pthread_t *, const void *attr, void *(*)(void *), void *);
int pthread_detach(pthread_t);
int pthread_mutex_lock(pthread_mutex_t *);
int pthread_mutex_unlock(pthread_mutex_t *);
int pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
int pthread_cond_broadcast(pthread_cond_t *);
int open(const char *, int, ...);

/* libandroid */
typedef struct AAssetManager AAssetManager;
typedef struct AAsset AAsset;
AAsset *AAssetManager_open(AAssetManager *, const char *, int);
const void *AAsset_getBuffer(AAsset *);
long AAsset_getLength(AAsset *);
void AAsset_close(AAsset *);
typedef struct ANativeWindow ANativeWindow;
typedef struct AInputQueue AInputQueue;
typedef struct AInputEvent AInputEvent;
typedef struct ALooper ALooper;
typedef struct ARect { i32 left, top, right, bottom; } ARect;
typedef struct ANativeWindow_Buffer { i32 width, height, stride, format; void *bits; u32 reserved[6]; } ANativeWindow_Buffer;
struct ANativeActivity;
typedef struct ANativeActivityCallbacks {
    void (*onStart)(struct ANativeActivity *);
    void (*onResume)(struct ANativeActivity *);
    void *(*onSaveInstanceState)(struct ANativeActivity *, size_t *);
    void (*onPause)(struct ANativeActivity *);
    void (*onStop)(struct ANativeActivity *);
    void (*onDestroy)(struct ANativeActivity *);
    void (*onWindowFocusChanged)(struct ANativeActivity *, int);
    void (*onNativeWindowCreated)(struct ANativeActivity *, ANativeWindow *);
    void (*onNativeWindowResized)(struct ANativeActivity *, ANativeWindow *);
    void (*onNativeWindowRedrawNeeded)(struct ANativeActivity *, ANativeWindow *);
    void (*onNativeWindowDestroyed)(struct ANativeActivity *, ANativeWindow *);
    void (*onInputQueueCreated)(struct ANativeActivity *, AInputQueue *);
    void (*onInputQueueDestroyed)(struct ANativeActivity *, AInputQueue *);
    void (*onContentRectChanged)(struct ANativeActivity *, const ARect *);
    void (*onConfigurationChanged)(struct ANativeActivity *);
    void (*onLowMemory)(struct ANativeActivity *);
} ANativeActivityCallbacks;
typedef struct ANativeActivity {
    ANativeActivityCallbacks *callbacks;
    void *vm, *env, *clazz;
    const char *internalDataPath, *externalDataPath;
    i32 sdkVersion;
    void *instance, *assetManager;
    const char *obbPath;
} ANativeActivity;

int ANativeWindow_setBuffersGeometry(ANativeWindow *, i32, i32, i32);
int ANativeWindow_lock(ANativeWindow *, ANativeWindow_Buffer *, ARect *);
int ANativeWindow_unlockAndPost(ANativeWindow *);
void ANativeWindow_acquire(ANativeWindow *);
void ANativeWindow_release(ANativeWindow *);
ALooper *ALooper_prepare(int);
int ALooper_addFd(ALooper *, int fd, int ident, int events, void *cb, void *data);
int ALooper_pollOnce(int timeoutMillis, int *outFd, int *outEvents, void **outData);
void AInputQueue_attachLooper(AInputQueue *, ALooper *, int ident, void *cb, void *data);
void AInputQueue_detachLooper(AInputQueue *);
i32 AInputQueue_getEvent(AInputQueue *, AInputEvent **);
i32 AInputQueue_preDispatchEvent(AInputQueue *, AInputEvent *);
void AInputQueue_finishEvent(AInputQueue *, AInputEvent *, int handled);
i32 AInputEvent_getType(const AInputEvent *);
i32 AMotionEvent_getAction(const AInputEvent *);
float AMotionEvent_getX(const AInputEvent *, size_t);
float AMotionEvent_getY(const AInputEvent *, size_t);
i32 AKeyEvent_getKeyCode(const AInputEvent *);
i32 AKeyEvent_getAction(const AInputEvent *);
void ANativeActivity_finish(ANativeActivity *);
void ANativeActivity_setWindowFlags(ANativeActivity *, u32 add, u32 remove);

/* libaaudio (API 26+) */
typedef struct AAudioStreamBuilderStruct AAudioStreamBuilder;
typedef struct AAudioStreamStruct AAudioStream;
typedef int (*AAudioStream_dataCallback)(AAudioStream *, void *user, void *audioData, i32 numFrames);
typedef void (*AAudioStream_errorCallback)(AAudioStream *, void *user, i32 error);
i32 AAudio_createStreamBuilder(AAudioStreamBuilder **);
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder *, i32);
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder *, i32);
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder *, i32);
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder *, i32);
void AAudioStreamBuilder_setSharingMode(AAudioStreamBuilder *, i32);
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *, AAudioStream_dataCallback, void *);
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder *, AAudioStream_errorCallback, void *);
i32 AAudioStreamBuilder_openStream(AAudioStreamBuilder *, AAudioStream **);
i32 AAudioStreamBuilder_delete(AAudioStreamBuilder *);
i32 AAudioStream_requestStart(AAudioStream *);
i32 AAudioStream_requestStop(AAudioStream *);
i32 AAudioStream_close(AAudioStream *);
i32 AAudioStream_getSampleRate(AAudioStream *);
i32 AAudioStream_getChannelCount(AAudioStream *);
