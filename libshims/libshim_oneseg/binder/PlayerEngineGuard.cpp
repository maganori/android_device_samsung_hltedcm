/*
 * fix-sigsegv (2026-12-23): guard SDtvPlayerGetLapsedTime against a
 * not-yet-created / already-closed Player Engine.
 *
 * Evidence (tombstone_28/29, 2026-12-23 22:44/22:53): switching from
 * live to FilePlayer after an Open failure + PlayerClose, the
 * FilePlayer playback-time timer (~0.5s) called getPlayBackTime()
 * while the Player Engine global was null. SDtvPlayerGetLapsedTime
 * in libSDtvStack.so is 16 bytes: load global, load [global+40],
 * return -- no null check (neighbouring AudioMute/SetAudioMode do
 * check "Player Engine is not ready"). Result: SIGSEGV fault 0x28
 * in the SDtvService child, via BnSDtvService::onTransact.
 *
 * Why interpose SDtvStackGetPlaybacktime and not only
 * SDtvPlayerGetLapsedTime: SDtvStackGetPlaybacktime is a direct
 * tail branch (b.w) to SDtvPlayerGetLapsedTime inside
 * libSDtvStack.so, so interposing the latter alone never sees the
 * call. libSDtvService.so (the only importer of these symbols,
 * verified 2026-12-23) calls SDtvStackGetPlaybacktime through its
 * PLT, and this shim is LD_SHIM_LIBS-interposed into
 * libSDtvService.so, so the wrapper below is on the real path.
 * SDtvPlayerGetLapsedTime is wrapped as well for any external
 * caller.
 *
 * State tracking: SDtvStackOpen/SDtvStackClose/SDtvStackDeInit and
 * SDtvPlayerEngineClose (all imported by libSDtvService.so) are
 * wrapped; a recursive mutex serializes Open/Close/DeInit against
 * GetPlaybacktime so the timer cannot run mid-Close. While the
 * engine is not open, GetPlaybacktime returns 0 (the same value
 * the app observed after the crash) instead of dereferencing the
 * null global. SDtvStackOpen returns a bool (uxtb in the thunk,
 * same convention as SDtvStackInit), so only a return of 1 (255/-1 is the PE-not-created failure, verified on device 2026-12-23)
 * marks the engine open; the return value is logged to verify
 * this on device.
 */

#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>

#include <log/log.h>

namespace {

typedef int (*StackOpenFn)(void* arg);
typedef int (*StackCloseFn)(void* arg);
typedef int (*StackDeInitFn)();
typedef int (*EngineCloseFn)(void* arg);
typedef int (*GetPlaybacktimeFn)();
typedef int (*GetLapsedTimeFn)();

pthread_mutex_t gLock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
bool gEngineOpen = false;
bool gBlockedLogged = false;

void* realSymbol(const char* name) {
    void* handle = dlopen("libSDtvStack.so", RTLD_NOW | RTLD_NOLOAD);
    if (handle == nullptr) {
        handle = dlopen("libSDtvStack.so", RTLD_NOW);
    }
    if (handle == nullptr) {
        ALOGE("oneseg_shim: fix-sigsegv: cannot open libSDtvStack.so: %s",
              dlerror());
        return nullptr;
    }
    void* sym = dlsym(handle, name);
    if (sym == nullptr) {
        ALOGE("oneseg_shim: fix-sigsegv: cannot resolve %s: %s", name,
              dlerror());
    }
    return sym;
}

struct Autolock {
    Autolock() { pthread_mutex_lock(&gLock); }
    ~Autolock() { pthread_mutex_unlock(&gLock); }
};

int guardedGetPlaybacktime(const char* realName) {
    Autolock lock;
    if (!gEngineOpen) {
        if (!gBlockedLogged) {
            ALOGI("oneseg_shim: fix-sigsegv: %s while engine not open, "
                  "returning 0", realName);
            gBlockedLogged = true;
        }
        return 0;
    }
    GetPlaybacktimeFn real = reinterpret_cast<GetPlaybacktimeFn>(
            realSymbol(realName));
    if (real == nullptr) {
        return 0;
    }
    return real();
}

} // namespace

extern "C" int SDtvStackOpen(void* arg) {
    Autolock lock;
    StackOpenFn real = reinterpret_cast<StackOpenFn>(
            realSymbol("SDtvStackOpen"));
    if (real == nullptr) {
        gEngineOpen = false;
        return 0;
    }
    int ret = real(arg);
    gEngineOpen = (ret == 1);
    gBlockedLogged = false;
    ALOGI("oneseg_shim: fix-sigsegv: SDtvStackOpen ret=%d open=%d",
          ret, gEngineOpen ? 1 : 0);
    return ret;
}

extern "C" int SDtvStackClose(void* arg) {
    Autolock lock;
    gEngineOpen = false;
    gBlockedLogged = false;
    StackCloseFn real = reinterpret_cast<StackCloseFn>(
            realSymbol("SDtvStackClose"));
    if (real == nullptr) {
        return 0;
    }
    int ret = real(arg);
    ALOGI("oneseg_shim: fix-sigsegv: SDtvStackClose ret=%d", ret);
    return ret;
}

extern "C" int SDtvStackDeInit() {
    Autolock lock;
    gEngineOpen = false;
    gBlockedLogged = false;
    StackDeInitFn real = reinterpret_cast<StackDeInitFn>(
            realSymbol("SDtvStackDeInit"));
    if (real == nullptr) {
        return 0;
    }
    int ret = real();
    ALOGI("oneseg_shim: fix-sigsegv: SDtvStackDeInit ret=%d", ret);
    return ret;
}

extern "C" int SDtvPlayerEngineClose(void* arg) {
    Autolock lock;
    gEngineOpen = false;
    gBlockedLogged = false;
    EngineCloseFn real = reinterpret_cast<EngineCloseFn>(
            realSymbol("SDtvPlayerEngineClose"));
    if (real == nullptr) {
        return 0;
    }
    int ret = real(arg);
    ALOGI("oneseg_shim: fix-sigsegv: SDtvPlayerEngineClose ret=%d", ret);
    return ret;
}

extern "C" int SDtvStackGetPlaybacktime() {
    return guardedGetPlaybacktime("SDtvStackGetPlaybacktime");
}

extern "C" int SDtvPlayerGetLapsedTime() {
    return guardedGetPlaybacktime("SDtvPlayerGetLapsedTime");
}
