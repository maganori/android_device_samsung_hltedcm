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

#include <stdint.h>
#include <sys/types.h>
#include <system/audio.h>

#define LOG_TAG "oneseg_shim"
#include <log/log.h>

/*
 * This adapter only forwards between two explicitly-named symbols, so
 * it does not need the real AudioTrack class. Including the Android 11
 * <media/AudioTrack.h> drags in a chain of headers (MediaMetricsItem,
 * Modulo, ...) that are not on this module's include path. Declare
 * just the two nested types the signatures below use; the values of
 * transfer_type are passed through unchanged.
 */
namespace android {
class AudioTrack {
public:
    typedef void (*callback_t)(int event, void* user, void* info);
    enum transfer_type {
        TRANSFER_CALLBACK,
        TRANSFER_OBTAIN,
        TRANSFER_SYNC,
    };
};
}  // namespace android

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * Opaque stand-in for the std::string parameter of the Android 11
 * constructor below; only its address is ever passed.
 */
class AudioTrackOpPackageName;

/*
 * Backing storage for an empty package name. A zeroed 24-byte buffer
 * is a valid empty libc++ std::string (short-string form, length 0),
 * which is all the constructor needs for a caller that has no
 * package name to attribute.
 */
/*
 * fix-20 (2026-12-21): alignas(8) is load-bearing. As a plain char
 * array (alignment 1) the linker placed this buffer at an odd
 * address right after a format string, and the real constructor's
 * std::string copy did aligned word loads from it: tombstone_32,
 * SIGBUS BUS_ADRALN, fault address == this buffer. The trailing
 * arguments themselves (false / 1.0f / AUDIO_PORT_HANDLE_NONE /
 * empty string, the Android 11 header defaults) were already
 * being passed correctly; only the buffer alignment was wrong.
 */
alignas(8) static const char kEmptyPackageName[24] = {};

/*
android::AudioTrack::AudioTrack(audio_stream_type_t, unsigned int, audio_format_t, unsigned int, unsigned int, audio_output_flags_t, void (*)(int, void*, void*), void*, int, audio_session_t, android::AudioTrack::transfer_type, audio_offload_info_t const*, unsigned int, int, audio_attributes_t const*, bool, float, int, std::string const&)
*/
extern void _ZN7android10AudioTrackC1E19audio_stream_type_tj14audio_format_tjj20audio_output_flags_tPFviPvS4_ES4_i15audio_session_tNS0_13transfer_typeEPK20audio_offload_info_tjiPK18audio_attributes_tbfiRKNSt3__112basic_stringIcNSF_11char_traitsIcEENSF_9allocatorIcEEEE(
        void *self, audio_stream_type_t streamType, uint32_t sampleRate, audio_format_t format, audio_channel_mask_t channelMask, size_t frameCount, audio_output_flags_t flags, android::AudioTrack::callback_t cbf, void* user, unsigned int notificationFrames, audio_session_t sessionId, android::AudioTrack::transfer_type transferType, audio_offload_info_t const *offloadInfo, uid_t uid, pid_t pid, audio_attributes_t const *pAttributes, bool doNotReconnect, float maxRequiredSpeed, int portId, const AudioTrackOpPackageName& opPackageName);


/*
android::AudioTrack::AudioTrack(audio_stream_type_t, unsigned int, audio_format_t, unsigned int, unsigned int, audio_output_flags_t, void (*)(int, void*, void*), void*, unsigned int, int, android::AudioTrack::transfer_type, audio_offload_info_t const*, int, int, audio_attributes_t const*)
*/
void _ZN7android10AudioTrackC1E19audio_stream_type_tj14audio_format_tjj20audio_output_flags_tPFviPvS4_ES4_jiNS0_13transfer_typeEPK20audio_offload_info_tiiPK18audio_attributes_t(
        void *self, audio_stream_type_t streamType, uint32_t sampleRate, audio_format_t format, audio_channel_mask_t channelMask, size_t frameCount, audio_output_flags_t flags, android::AudioTrack::callback_t cbf, void* user, unsigned int notificationFrames, audio_session_t sessionId, android::AudioTrack::transfer_type transferType, audio_offload_info_t const *offloadInfo, uid_t uid, pid_t pid, audio_attributes_t const *pAttributes,
        /* fix-19: two extra stack words the frozen caller actually
         * passes (see below); reading them is what makes the real
         * pid / pAttributes reachable. */
        pid_t realPid, audio_attributes_t const *realAttributes)
{
    /*
     * fix-19 (2026-12-21): the frozen libSDtvAout.so SDTV_OpenAudio
     * call site (+0x2710) does not lay its arguments out the way
     * this signature declares. Disassembly of the call:
     *   r1 = 3 (AUDIO_STREAM_MUSIC), r2 = sampleRate,
     *   r3 = channelMask (1 mono / 3 stereo, from channel count),
     *   [sp+0] = 1 (AUDIO_FORMAT_PCM_16_BIT), [sp+4] = 0,
     *   [sp+8] = channelMask, [sp+12] = frameCount (computed:
     *   5 * outputFrameCount * sampleRate / outputSampleRate),
     *   [sp+16..40] = 0 (flags, cbf, user, notificationFrames,
     *   sessionId, transferType, offloadInfo),
     *   [sp+44] = -1 (uid), [sp+48] = -1 (pid), [sp+52] = 0
     *   (pAttributes).
     * Read through the declared signature that is a two-word shift
     * from [sp+0] on: format=channelMask, channelMask=1,
     * frameCount=0, flags=channelMask, cbf=frameCount (4800 =
     * 0x12c0 for 48 kHz stereo), ..., pAttributes=-1 (the fix-9
     * "sentinel" was really uid). With cbf=4800 the A11
     * AudioTrackThread calls 0x12c0 as the EVENT_MORE_DATA
     * callback in processAudioBuffer()+1708 about a second after
     * playback starts (2026-12-21 16:08, fault 0x12c0, twice).
     * libSDtvAout.so is the only importer of this constructor in
     * the oneseg blobs, so rotate every argument back to its
     * intended slot unconditionally and log the result.
     */
    {
        format = static_cast<audio_format_t>(channelMask);
        channelMask = static_cast<audio_channel_mask_t>(flags);
        frameCount = reinterpret_cast<size_t>(cbf);
        flags = static_cast<audio_output_flags_t>(
                reinterpret_cast<uintptr_t>(user));
        cbf = reinterpret_cast<android::AudioTrack::callback_t>(
                static_cast<uintptr_t>(notificationFrames));
        user = reinterpret_cast<void*>(static_cast<intptr_t>(sessionId));
        notificationFrames = static_cast<unsigned int>(transferType);
        sessionId = static_cast<audio_session_t>(
                reinterpret_cast<intptr_t>(offloadInfo));
        transferType = static_cast<android::AudioTrack::transfer_type>(uid);
        offloadInfo = reinterpret_cast<audio_offload_info_t const*>(
                static_cast<intptr_t>(pid));
        uid = static_cast<uid_t>(reinterpret_cast<intptr_t>(pAttributes));
        pid = realPid;
        pAttributes = realAttributes;
        ALOGI("oneseg_shim: fix19: AudioTrack stream=%d rate=%u "
              "format=%d channelMask=%u frameCount=%zu flags=%u "
              "cbf=%p user=%p notif=%u session=%d transfer=%d "
              "offload=%p uid=%d pid=%d attr=%p",
              streamType, sampleRate, format, channelMask, frameCount,
              flags, reinterpret_cast<void*>(cbf), user,
              notificationFrames, sessionId, transferType,
              static_cast<const void*>(offloadInfo), uid, pid,
              static_cast<const void*>(pAttributes));
    }

    /*
     * fix-9 originally read the -1 at the declared pAttributes slot
     * as a "no attributes" sentinel; fix-19 showed that slot is
     * really uid and the real pAttributes is NULL. Keep the guard
     * anyway: Android 11's set() memcpy()s from pAttributes
     * whenever it is non-NULL, so a stray -1 would segfault
     * (tombstone_11). Valid pointers are forwarded unchanged.
     */
    if (pAttributes == reinterpret_cast<const audio_attributes_t*>(-1)) {
        pAttributes = nullptr;
    }
    ALOGI("oneseg_shim: fix20: opPackageName=%p",
          static_cast<const void*>(kEmptyPackageName));
    _ZN7android10AudioTrackC1E19audio_stream_type_tj14audio_format_tjj20audio_output_flags_tPFviPvS4_ES4_i15audio_session_tNS0_13transfer_typeEPK20audio_offload_info_tjiPK18audio_attributes_tbfiRKNSt3__112basic_stringIcNSF_11char_traitsIcEENSF_9allocatorIcEEEE(
	self, streamType, sampleRate, format, channelMask, frameCount, flags, cbf, user, notificationFrames, sessionId, transferType, offloadInfo, uid, pid, pAttributes, false, 1.0f, 0 /* AUDIO_PORT_HANDLE_NONE */, *reinterpret_cast<const AudioTrackOpPackageName*>(kEmptyPackageName));
}

#ifdef __cplusplus
}
#endif
