/*
 * Copyright (C) 2017 The LineageOS Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>

#define LOG_TAG "oneseg_shim"
#include <log/log.h>

/*
 * AudioSystem::get_audio_flinger() / get_audio_policy_service()
 * ABI adapter (fix 10).
 *
 * Android 5 returns these as `const sp<T>&`: a pointer to the
 * static strong pointer, returned in r0. Android 11 changed both
 * to return `sp<T>` by value, which on ARM uses a hidden sret
 * pointer in r0, but kept the same mangled names. The frozen A5
 * libSDtvAout.so calls them the A5 way: it passes no sret pointer
 * (r0 still holds AudioTrack::start()'s 0 return) and then
 * dereferences the returned pointer once to reach the interface
 * vtable. The A11 function stores 0 to [r0] first thing, so
 * SDtvService dies with SIGSEGV fault 0x0 in
 * AudioSystem::get_audio_flinger()+36 (tombstone_13, SDtvThAudio,
 * on the first audio write after the track starts; the call site
 * is SDTV_WriteAudio's down-mix tail at libSDtvAout.so+0x1e9a).
 * The same trap waits at the two later call sites in
 * SDTV_WriteAudio (a second get_audio_flinger call at +0x2004
 * and a get_audio_policy_service call at +0x2042), so both
 * symbols are interposed here.
 *
 * Each interposed function returns a pointer to its own static
 * slot holding the interface pointer, which is exactly what the
 * A5 caller dereferences. The real A11 function is called once
 * through a raw `void (*)(void*)` pointer, which is its exact
 * machine-level form (r0 = sret out-pointer, returns void); it
 * writes the 4-byte strong pointer into the slot and bumps the
 * refcount. The reference is never released: both services are
 * process-lifetime singletons.
 */

namespace android {
class AudioSystem {
public:
    // A5 ABI: returns const sp<IAudioFlinger>& /
    // const sp<IAudioPolicyService>&, i.e. a pointer to the
    // static strong pointer. The return type is not part of the
    // mangled name, so `const void*` mangles to the same symbols
    // as the A11 by-value versions.
    static const void* get_audio_flinger();
    static const void* get_audio_policy_service();
};
}  // namespace android

namespace {

pthread_mutex_t gAudioSystemLock = PTHREAD_MUTEX_INITIALIZER;
void* gAudioFlinger = nullptr;
void* gAudioPolicyService = nullptr;

// Machine-level form of the A11 by-value getters:
// `sp<T> get_audio_flinger()` is `void get_audio_flinger(void* sret)`.
typedef void (*GetServiceRawFn)(void* sretOut);

void* getRealAudioSystemFn(const char* symbol) {
    static void* handle = nullptr;
    if (handle == nullptr) {
        handle = dlopen("libaudioclient.so", RTLD_NOW | RTLD_NOLOAD);
        if (handle == nullptr) {
            handle = dlopen("libaudioclient.so", RTLD_NOW);
        }
    }
    return handle != nullptr ? dlsym(handle, symbol) : nullptr;
}

// Fill *cache with the interface pointer from the real A11
// getter. A null result is not cached, so a later call retries.
//
// fix-16 (2026-12-21, tombstone_24): log every step. The crash
// pc was inside the real libaudioclient getter, i.e. this
// interpose never ran (lookup lost to libaudioclient; fixed by
// -Wl,-z,global on libshim_oneseg_audio). These lines make the
// next run self-describing: if "fix16: interposed" appears, the
// interpose wins; the resolved/result lines then separate
// "real getter returned null" (service lookup failing) from
// "returned a live interface" (fix-10 working as designed).
void* getCachedService(void** cache, const char* symbol) {
    pthread_mutex_lock(&gAudioSystemLock);
    if (*cache == nullptr) {
        GetServiceRawFn realFn = reinterpret_cast<GetServiceRawFn>(
                getRealAudioSystemFn(symbol));
        ALOGI("oneseg_shim: fix16: interposed %s, real fn %p", symbol,
              reinterpret_cast<void*>(realFn));
        if (realFn != nullptr) {
            void* slot = nullptr;
            realFn(&slot);
            *cache = slot;
            ALOGI("oneseg_shim: fix16: %s real getter returned %p",
                  symbol, slot);
            if (slot == nullptr) {
                ALOGW("oneseg_shim: fix16: %s returned null; A5 caller "
                      "will dereference a null interface pointer",
                      symbol);
            }
        } else {
            ALOGE("oneseg_shim: fix16: cannot resolve real %s: %s",
                  symbol, dlerror());
        }
    }
    void* result = *cache;
    pthread_mutex_unlock(&gAudioSystemLock);
    return result;
}

// fix-17 (2026-12-21, tombstone_28): dual-ABI return.
//
// fix-16 added -Wl,-z,global so this interpose finally wins
// symbol lookup. That also makes it win for libaudioclient's
// *internal* A11 callers (e.g. AudioSystem::getOutputFrameCount
// calling get_audio_policy_service, tombstone_28 frame #01).
// Those callers use the A11 form: hidden sret pointer in r0,
// interface pointer expected at [r0], r0 return ignored. The
// fix-10/16 form ignored incoming r0 and returned &slot, so the
// A11 caller read an uninitialised sret slot and jumped through
// a garbage vtable entry (fault 0x704f5f54, ASCII fragment).
//
// Both forms are now served at once:
//  - r0 return = &slot, exactly what the A5 caller dereferences.
//  - if incoming r0 looks like an A11 sret slot (4-byte aligned
//    and inside the current thread's stack near the caller
//    frame), the interface pointer is also stored to [r0],
//    with an incStrong so the caller's sp destructor balances.
// A5 call sites pass no sret: r0 is leftover (0 at the known
// SDTV_WriteAudio site), not a stack address, so nothing is
// written through it. The classification is logged (fix17) so
// the next device run shows which form each call took.

// fix-18 (2026-12-21, tombstone_29): do not incStrong the
// interface pointer directly. IInterface inherits RefBase
// virtually, so the RefBase subobject is not at offset 0;
// incStrong(iface) read [iface+4] (a vtable-area pointer into
// libaudioclient .rodata) as mRefs and died on strex to
// read-only memory (SEGV_ACCERR). Instead, for the A11 sret
// form, call the real getter straight into the caller's sret
// slot: it stores the interface pointer and bumps the refcount
// with the correct this adjustment, and the caller's sp
// destructor balances it. The A5 form keeps using the cached
// slot (one leaked reference, process-lifetime singleton).
bool fillSretFromRealGetter(const char* symbol, void* sretSlot) {
    GetServiceRawFn realFn = reinterpret_cast<GetServiceRawFn>(
            getRealAudioSystemFn(symbol));
    if (realFn == nullptr) {
        ALOGE("oneseg_shim: fix18: cannot resolve real %s: %s",
              symbol, dlerror());
        return false;
    }
    *reinterpret_cast<void**>(sretSlot) = nullptr;
    realFn(sretSlot);
    ALOGI("oneseg_shim: fix18: %s A11 sret form, real getter "
          "filled %p with %p",
          symbol, sretSlot, *reinterpret_cast<void**>(sretSlot));
    return true;
}

bool looksLikeSretSlot(void* candidate) {
    uintptr_t addr = reinterpret_cast<uintptr_t>(candidate);
    if (addr == 0 || (addr & 3) != 0) return false;
    uintptr_t frame = reinterpret_cast<uintptr_t>(
            __builtin_frame_address(0));
    // Caller frame sits just above this helper's frame; allow a
    // generous window either side, still far from heap/global
    // leftovers an A5 caller might leave in r0.
    return addr >= frame - 0x10000 && addr <= frame + 0x10000;
}

const void* getServiceDualAbi(void** cache, const char* symbol,
                              void* incomingR0) {
    if (looksLikeSretSlot(incomingR0) &&
        fillSretFromRealGetter(symbol, incomingR0)) {
        // Also keep the A5 cache warm for later A5 callers.
        getCachedService(cache, symbol);
    } else {
        void* iface = getCachedService(cache, symbol);
        (void)iface;
        ALOGI("oneseg_shim: fix17: %s A5 form, incoming r0 %p",
              symbol, incomingR0);
    }
    return cache;
}

}  // namespace

// Naked entries: capture incoming r0 before any prologue can
// clobber it, pass it as the helper's third argument.
extern "C" const void* oneseg_get_audio_flinger_impl(void* incomingR0) {
    return getServiceDualAbi(
            &gAudioFlinger,
            "_ZN7android11AudioSystem17get_audio_flingerEv",
            incomingR0);
}

extern "C" const void* oneseg_get_audio_policy_service_impl(
        void* incomingR0) {
    return getServiceDualAbi(
            &gAudioPolicyService,
            "_ZN7android11AudioSystem24get_audio_policy_serviceEv",
            incomingR0);
}

__attribute__((naked)) const void*
android::AudioSystem::get_audio_flinger() {
    asm volatile(
            "push {lr}\n"
            "bl oneseg_get_audio_flinger_impl\n"
            "pop {pc}\n");
}

__attribute__((naked)) const void*
android::AudioSystem::get_audio_policy_service() {
    asm volatile(
            "push {lr}\n"
            "bl oneseg_get_audio_policy_service_impl\n"
            "pop {pc}\n");
}
