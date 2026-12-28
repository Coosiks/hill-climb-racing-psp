#include "AudioEngine.h"
#include <math.h>
#include <stdint.h>

#ifdef _MSC_VER
#include <atomic>
#ifndef __sync_synchronize
#define __sync_synchronize() std::atomic_thread_fence(std::memory_order_seq_cst)
#endif
#endif

#if defined(__PSP__)
#include "core/fpu.h"
#else
// Include stb_vorbis implementation only on non-PSP targets for fallback
#include "stb_vorbis.c"
#endif

SoundBuffer AudioEngine::mSfxBuffers[SFX_COUNT] = { {0} };
SoundBuffer AudioEngine::mEngineBuffer = { 0 };
SoundBuffer AudioEngine::mTurboBuffer = { 0 };
SoundBuffer AudioEngine::mSquealBuffer = { 0 };
float AudioEngine::mTargetPitch = 1.0f;
float AudioEngine::mEnginePitch = 1.0f;
float AudioEngine::mEngineGain = 1.0f;
bool AudioEngine::mEngineActive = false;
float AudioEngine::mTurboPitch = 1.0f;
float AudioEngine::mTurboGain = 0.0f;
bool AudioEngine::mTurboActive = false;
volatile bool AudioEngine::mSirenActive = false;
volatile int AudioEngine::mSirenSfxIndex = SFX_SIREN;
float AudioEngine::mSirenGain = 0.40f;
float AudioEngine::mSirenPitch = 1.0f;
volatile bool AudioEngine::mSquealActive = false;
float AudioEngine::mSquealGain = 0.0f;
float AudioEngine::mSquealPitch = 1.0f;
bool AudioEngine::mPaused = false;
float AudioEngine::mMusicVolume = 1.0f;
float AudioEngine::mSFXVolume = 1.0f;
volatile int AudioEngine::mSfxQueue[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
volatile float AudioEngine::mSfxQueueVol[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
volatile float AudioEngine::mSfxQueuePitch[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
volatile int AudioEngine::mSfxQueueHead = 0;
volatile int AudioEngine::mSfxQueueTail = 0;

struct SfxVoice {
    int sfxIndex;
    uint64_t posFP;
    unsigned int stepFP;
    float gain;
    bool active;
};
#define MAX_SFX_VOICES 6
static SfxVoice sSfxVoices[MAX_SFX_VOICES] = { {0} };
static uint64_t sSharedEnginePosFP = 0;
static uint64_t sSharedTurboPosFP = 0;
static uint64_t sSharedSirenPosFP = 0;
static uint64_t sSharedSquealPosFP = 0;
static volatile bool sSirenResetRequested = false;
static int sEngineMode = 0; // 0=standard, 1=electric, 2=policecar, 3=ambulance

static void MixEngineAndVoices(short* outputBuffer, int samplesCount,
                               const SoundBuffer& engBuf, float engPitch, float engGain, bool engActive,
                               const SoundBuffer& turboBuf, float turboPitch, float turboGain, bool turboActive,
                               bool sirenActive, int sirenSfxIndex, float sirenGain, float sirenPitch,
                               uint64_t& sirenPosFP, volatile bool& sirenResetRequested,
                               const SoundBuffer& squealBuf, bool squealActive, float squealGain, float squealPitch,
                               uint64_t& squealPosFP,
                               const SoundBuffer* sfxBuffers, float sfxVolume,
                               volatile int* qBuf, volatile float* qVol, volatile float* qPitch,
                               volatile int& qHead, volatile int& qTail,
                               SfxVoice* voices, uint64_t& enginePosFP, uint64_t& turboPosFP) {
    // Drain pending SFX trigger queue into active voices (round-robin reuse if full)
    while (qTail != qHead) {
        __sync_synchronize();
        int sfxIdx = qBuf[qTail];
        float sfxGain = qVol[qTail];
        float sfxPitch = qPitch[qTail];
        __sync_synchronize();
        qTail = (qTail + 1) & 7;
        if (sfxIdx >= 0 && sfxIdx < SFX_COUNT && sfxBuffers[sfxIdx].samples && sfxBuffers[sfxIdx].sampleCount > 0) {
            int slot = -1;
            uint64_t maxAgePos = 0;
            int oldestSlot = 0;
            for (int v = 0; v < MAX_SFX_VOICES; ++v) {
                if (!voices[v].active) { slot = v; break; }
                if (voices[v].posFP >= maxAgePos) { maxAgePos = voices[v].posFP; oldestSlot = v; }
            }
            if (slot < 0) slot = oldestSlot;
            float rate = (sfxBuffers[sfxIdx].sampleRate > 0) ? ((float)sfxBuffers[sfxIdx].sampleRate / 44100.0f) : 0.5f;
            if (sfxPitch < 0.1f) sfxPitch = 0.1f;
            if (sfxPitch > 4.0f) sfxPitch = 4.0f;
            if (sfxGain < 0.0f) sfxGain = 0.0f;
            if (sfxGain > 1.5f) sfxGain = 1.5f;
            voices[slot].sfxIndex = sfxIdx;
            voices[slot].posFP = 0;
            voices[slot].stepFP = (unsigned int)(rate * sfxPitch * 65536.0f);
            if (voices[slot].stepFP == 0) voices[slot].stepFP = 32768;
            voices[slot].gain = sfxGain;
            voices[slot].active = true;
        }
    }

    // 1. Mix Engine loop with linear interpolation
    if (engActive && engBuf.samples && engBuf.sampleCount > 1 && engPitch > 0.001f) {
        float pitch = engPitch;
        float minPitch = (sEngineMode == 1) ? 0.30f : ((sEngineMode == 2) ? 0.45f : ((sEngineMode == 3) ? 0.0f : 0.50f));
        if (pitch < minPitch) pitch = minPitch;
        if (pitch > 2.00f) pitch = 2.00f;
        float rateRatio = (engBuf.sampleRate > 0) ? ((float)engBuf.sampleRate / 44100.0f) : 1.0f;
        unsigned int stepFP = (unsigned int)(pitch * rateRatio * 65536.0f);
        uint64_t maxPosFP = (uint64_t)(engBuf.sampleCount) << 16;
        const short* engSamples = engBuf.samples;
        int engChannels = engBuf.channels;
        int volFactor = (int)(sfxVolume * 180.0f * engGain);

        for (int i = 0; i < samplesCount; ++i) {
            int idx0 = (int)(enginePosFP >> 16);
            if (idx0 >= engBuf.sampleCount) idx0 %= engBuf.sampleCount;
            int idx1 = (idx0 + 1 < engBuf.sampleCount) ? (idx0 + 1) : 0;
            unsigned int frac = enginePosFP & 0xFFFF;
            int s0 = (engChannels == 1) ? engSamples[idx0] : engSamples[idx0 * 2];
            int s1 = (engChannels == 1) ? engSamples[idx1] : engSamples[idx1 * 2];
            int interp = s0 + (((s1 - s0) * (int)frac) >> 16);
            int mixed = (interp * volFactor) >> 8;
            if (mixed > 32767) mixed = 32767;
            else if (mixed < -32768) mixed = -32768;
            short sample = (short)mixed;
            outputBuffer[i * 2 + 0] = sample;
            outputBuffer[i * 2 + 1] = sample;
            enginePosFP += stepFP;
            if (enginePosFP >= maxPosFP) enginePosFP -= maxPosFP;
        }
    }

    // 1b. Mix secondary looped turbo/electric motor channel (zero runtime allocs)
    if (turboActive && turboBuf.samples && turboBuf.sampleCount > 1 && turboGain > 0.001f) {
        float tPitch = turboPitch;
        if (tPitch < 0.50f) tPitch = 0.50f;
        if (tPitch > 4.00f) tPitch = 4.00f;
        float rateRatio = (turboBuf.sampleRate > 0) ? ((float)turboBuf.sampleRate / 44100.0f) : 0.5f;
        unsigned int stepFP = (unsigned int)(tPitch * rateRatio * 65536.0f);
        uint64_t maxPosFP = (uint64_t)(turboBuf.sampleCount) << 16;
        const short* tSamples = turboBuf.samples;
        int tChannels = turboBuf.channels;
        int tVol = (int)(sfxVolume * 256.0f * turboGain);

        for (int i = 0; i < samplesCount; ++i) {
            int idx0 = (int)(turboPosFP >> 16);
            if (idx0 >= turboBuf.sampleCount) idx0 %= turboBuf.sampleCount;
            int idx1 = (idx0 + 1 < turboBuf.sampleCount) ? (idx0 + 1) : 0;
            unsigned int frac = turboPosFP & 0xFFFF;
            int s0 = (tChannels == 1) ? tSamples[idx0] : tSamples[idx0 * 2];
            int s1 = (tChannels == 1) ? tSamples[idx1] : tSamples[idx1 * 2];
            int sample = ((s0 + (((s1 - s0) * (int)frac) >> 16)) * tVol) >> 8;
            int left = outputBuffer[i * 2 + 0] + sample;
            int right = outputBuffer[i * 2 + 1] + sample;
            if (left > 32767) left = 32767; else if (left < -32768) left = -32768;
            if (right > 32767) right = 32767; else if (right < -32768) right = -32768;
            outputBuffer[i * 2 + 0] = (short)left;
            outputBuffer[i * 2 + 1] = (short)right;
            turboPosFP += stepFP;
            if (turboPosFP >= maxPosFP) turboPosFP -= maxPosFP;
        }
    }

    // 1c. Mix dedicated stoppable looping siren voice (zero runtime allocs)
    if (sirenResetRequested) {
        sirenPosFP = 0;
        sirenResetRequested = false;
        __sync_synchronize();
    }
    if (sirenActive && sirenSfxIndex >= 0 && sirenSfxIndex < SFX_COUNT && sirenGain > 0.001f) {
        const SoundBuffer& sirenBuf = sfxBuffers[sirenSfxIndex];
        if (sirenBuf.samples && sirenBuf.sampleCount > 1) {
            float rateRatio = (sirenBuf.sampleRate > 0) ? ((float)sirenBuf.sampleRate / 44100.0f) : 0.5f;
            float clampedSirenPitch = (sirenPitch < 0.25f) ? 0.25f : ((sirenPitch > 2.0f) ? 2.0f : sirenPitch);
            unsigned int stepFP = (unsigned int)(rateRatio * clampedSirenPitch * 65536.0f);
            if (stepFP == 0) stepFP = 32768;
            uint64_t maxPosFP = (uint64_t)(sirenBuf.sampleCount) << 16;
            const short* sSamples = sirenBuf.samples;
            int sChannels = sirenBuf.channels;
            int sVol = (int)(sfxVolume * 256.0f * sirenGain);

            for (int i = 0; i < samplesCount; ++i) {
                int idx0 = (int)(sirenPosFP >> 16);
                if (idx0 >= sirenBuf.sampleCount) idx0 %= sirenBuf.sampleCount;
                int idx1 = (idx0 + 1 < sirenBuf.sampleCount) ? (idx0 + 1) : 0;
                unsigned int frac = sirenPosFP & 0xFFFF;
                int s0 = (sChannels == 1) ? sSamples[idx0] : sSamples[idx0 * 2];
                int s1 = (sChannels == 1) ? sSamples[idx1] : sSamples[idx1 * 2];
                int sample = ((s0 + (((s1 - s0) * (int)frac) >> 16)) * sVol) >> 8;
                int left = outputBuffer[i * 2 + 0] + sample;
                int right = outputBuffer[i * 2 + 1] + sample;
                if (left > 32767) left = 32767; else if (left < -32768) left = -32768;
                if (right > 32767) right = 32767; else if (right < -32768) right = -32768;
                outputBuffer[i * 2 + 0] = (short)left;
                outputBuffer[i * 2 + 1] = (short)right;
                sirenPosFP += stepFP;
                if (sirenPosFP >= maxPosFP) sirenPosFP -= maxPosFP;
            }
        }
    }

    // 1d. Mix dedicated looping tire-squeal channel (policecar & ambulance on hard surfaces)
    if (squealActive && squealBuf.samples && squealBuf.sampleCount > 1 && squealGain > 0.005f) {
        float rateRatio = (squealBuf.sampleRate > 0) ? ((float)squealBuf.sampleRate / 44100.0f) : 0.5f;
        float clampedSqPitch = (squealPitch < 0.50f) ? 0.50f : ((squealPitch > 2.00f) ? 2.00f : squealPitch);
        unsigned int stepFP = (unsigned int)(rateRatio * clampedSqPitch * 65536.0f);
        if (stepFP == 0) stepFP = 32768;
        uint64_t maxPosFP = (uint64_t)(squealBuf.sampleCount) << 16;
        const short* sqSamples = squealBuf.samples;
        int sqChannels = squealBuf.channels;
        int sqVol = (int)(sfxVolume * 256.0f * squealGain);

        for (int i = 0; i < samplesCount; ++i) {
            int idx0 = (int)(squealPosFP >> 16);
            if (idx0 >= squealBuf.sampleCount) idx0 %= squealBuf.sampleCount;
            int idx1 = (idx0 + 1 < squealBuf.sampleCount) ? (idx0 + 1) : 0;
            unsigned int frac = squealPosFP & 0xFFFF;
            int s0 = (sqChannels == 1) ? sqSamples[idx0] : sqSamples[idx0 * 2];
            int s1 = (sqChannels == 1) ? sqSamples[idx1] : sqSamples[idx1 * 2];
            int sample = ((s0 + (((s1 - s0) * (int)frac) >> 16)) * sqVol) >> 8;
            int left = outputBuffer[i * 2 + 0] + sample;
            int right = outputBuffer[i * 2 + 1] + sample;
            if (left > 32767) left = 32767; else if (left < -32768) left = -32768;
            if (right > 32767) right = 32767; else if (right < -32768) right = -32768;
            outputBuffer[i * 2 + 0] = (short)left;
            outputBuffer[i * 2 + 1] = (short)right;
            squealPosFP += stepFP;
            if (squealPosFP >= maxPosFP) squealPosFP -= maxPosFP;
        }
    }

    // 2. Mix concurrent SFX voices with sample-rate matching + linear interpolation
    int sfxVol = (int)(sfxVolume * 256.0f);
    for (int v = 0; v < MAX_SFX_VOICES; ++v) {
        if (!voices[v].active) continue;
        const SoundBuffer& sfx = sfxBuffers[voices[v].sfxIndex];
        if (!sfx.samples || sfx.sampleCount <= 0) { voices[v].active = false; continue; }
        uint64_t limitFP = (uint64_t)sfx.sampleCount << 16;
        for (int i = 0; i < samplesCount; ++i) {
            if (voices[v].posFP >= limitFP) { voices[v].active = false; break; }
            int idx0 = (int)(voices[v].posFP >> 16);
            int idx1 = (idx0 + 1 < sfx.sampleCount) ? (idx0 + 1) : idx0;
            unsigned int frac = voices[v].posFP & 0xFFFF;
            int s0 = (sfx.channels == 1) ? sfx.samples[idx0] : sfx.samples[idx0 * 2];
            int s1 = (sfx.channels == 1) ? sfx.samples[idx1] : sfx.samples[idx1 * 2];
            int voiceVol = (voices[v].sfxIndex == SFX_SIREN || voices[v].sfxIndex == SFX_AMBULANCE_SIREN)
                ? ((sfxVol * 102) >> 8)
                : (int)((float)sfxVol * voices[v].gain);
            int sfxSample = ((s0 + (((s1 - s0) * (int)frac) >> 16)) * voiceVol) >> 8;
            int left = outputBuffer[i * 2 + 0] + sfxSample;
            int right = outputBuffer[i * 2 + 1] + sfxSample;
            if (left > 32767) left = 32767; else if (left < -32768) left = -32768;
            if (right > 32767) right = 32767; else if (right < -32768) right = -32768;
            outputBuffer[i * 2 + 0] = (short)left;
            outputBuffer[i * 2 + 1] = (short)right;
            voices[v].posFP += voices[v].stepFP;
        }
    }
}

#if defined(__PSP__)
int AudioEngine::mChannelEngine = -1;
int AudioEngine::mChannelSFX = -1;
int AudioEngine::mAudioThreadId = -1;
volatile bool AudioEngine::mAudioRunning = false;
#define AUDIO_BUF_SAMPLES 512
#else
SDL_AudioDeviceID AudioEngine::mAudioDevice = 0;
#endif

#define MUSIC_RING_BUF_SAMPLES 32768
static FILE* sMusicFile = NULL;
static char sCurrentMusicPath[128] = { 0 };
static long sMusicDataStart = 0;
static long sMusicDataBytes = 0;
static long sMusicFileBytesRead = 0;
static short sMusicRingBuf[MUSIC_RING_BUF_SAMPLES];
static volatile int sMusicRingHead = 0;
static volatile int sMusicRingTail = 0;
static volatile bool sMusicPlaying = false;
static int sMusicSampleRate = 22050;
static int sMusicChannels = 1;
static unsigned int sMusicPosFP = 0;
static volatile int sMusicUnderrunCount = 0;
static volatile bool sAudioInMusicMix = false;
static volatile bool sAudioSwappingEngine = false;
static volatile bool sAudioInEngineMix = false;
#if !defined(__PSP__)
static stb_vorbis* sOggMusicStream = NULL;
#endif

static void ClearSfxState(volatile int& qHead, volatile int& qTail, SfxVoice* voices) {
    qHead = 0;
    qTail = 0;
    for (int v = 0; v < MAX_SFX_VOICES; ++v) {
        voices[v].active = false;
        voices[v].posFP = 0;
        voices[v].gain = 1.0f;
        voices[v].sfxIndex = 0;
    }
}

static void MixStreamingMusic(short* outputBuffer, int samplesCount, float musicVolume) {
    int head = sMusicRingHead;
    __sync_synchronize();
    int tail = sMusicRingTail;
    int avail = (head - tail + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
    if (avail <= 0) return;

    float musicRatio = (sMusicSampleRate > 0) ? ((float)sMusicSampleRate / 44100.0f) : 0.5f;
    unsigned int musicStepFP = (unsigned int)(musicRatio * 65536.0f);
    int musicVol = (int)(musicVolume * 256.0f);

    for (int i = 0; i < samplesCount; ++i) {
        head = sMusicRingHead;
        __sync_synchronize();
        avail = (head - tail + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;

        if (avail <= 1) {
            sMusicUnderrunCount++;
            break;
        }

        int nextTail = (tail + 1) % MUSIC_RING_BUF_SAMPLES;
        int s0 = (int)sMusicRingBuf[tail];
        int s1 = (int)sMusicRingBuf[nextTail];
        unsigned int frac = sMusicPosFP & 0xFFFF;
        int interp = s0 + (((s1 - s0) * (int)frac) >> 16);
        int musicSample = (interp * musicVol) >> 8;

        int left = outputBuffer[i * 2 + 0] + musicSample;
        int right = outputBuffer[i * 2 + 1] + musicSample;

        if (left > 32767) left = 32767;
        if (left < -32768) left = -32768;
        if (right > 32767) right = 32767;
        if (right < -32768) right = -32768;

        outputBuffer[i * 2 + 0] = (short)left;
        outputBuffer[i * 2 + 1] = (short)right;

        sMusicPosFP += musicStepFP;
        while (sMusicPosFP >= 65536) {
            sMusicPosFP -= 65536;
            tail = (tail + 1) % MUSIC_RING_BUF_SAMPLES;
            __sync_synchronize();
            sMusicRingTail = tail;
            head = sMusicRingHead;
            avail = (head - tail + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
            if (avail <= 0) break;
        }
    }
}

static inline unsigned int ReadU32LE(const unsigned char* p) {
    unsigned int v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline unsigned short ReadU16LE(const unsigned char* p) {
    unsigned short v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

bool AudioEngine::LoadWavFromMemory(const void* data, size_t size, SoundBuffer* outBuf) {
    if (!data || size < 44 || !outBuf) return false;
    const unsigned char* p = (const unsigned char*)data;
    if (memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0) {
        return false;
    }

    size_t offset = 12;
    int channels = 0;
    int sampleRate = 0;
    int bitsPerSample = 0;
    const unsigned char* pcmData = NULL;
    size_t dataLen = 0;

    while (offset + 8 <= size) {
        char chunkId[5] = {0};
        memcpy(chunkId, p + offset, 4);
        unsigned int chunkSize = ReadU32LE(p + offset + 4);
        offset += 8;
        if (offset > size) break;

        size_t avail = size - offset;
        size_t boundedSize = (chunkSize <= avail) ? (size_t)chunkSize : avail;

        if (strcmp(chunkId, "fmt ") == 0 && boundedSize >= 16) {
            unsigned short format = ReadU16LE(p + offset);
            if (format != 1) return false; // Uncompressed PCM only
            channels = ReadU16LE(p + offset + 2);
            sampleRate = (int)ReadU32LE(p + offset + 4);
            bitsPerSample = ReadU16LE(p + offset + 14);
        } else if (strcmp(chunkId, "data") == 0) {
            pcmData = p + offset;
            dataLen = boundedSize;
            break;
        }
        size_t paddedSize = ((size_t)chunkSize + 1u) & ~1u;
        if (paddedSize > avail) break;
        offset += paddedSize;
    }

    if (!pcmData || channels <= 0 || sampleRate <= 0 || bitsPerSample != 16 || dataLen == 0) {
        return false;
    }

    short* samples = (short*)malloc(dataLen);
    if (!samples) return false;
    memcpy(samples, pcmData, dataLen);

    outBuf->samples = samples;
    outBuf->channels = channels;
    outBuf->sampleRate = sampleRate;
    outBuf->sampleCount = (int)(dataLen / (channels * sizeof(short)));
    return true;
}

bool AudioEngine::LoadWav(const char* filepath, SoundBuffer* outBuf) {
    if (!filepath || !outBuf) return false;
    FILE* f = fopen(filepath, "rb");
    if (!f) return false;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (sz < 44) {
        fclose(f);
        return false;
    }

    void* buf = malloc(sz);
    if (!buf) {
        fclose(f);
        return false;
    }

    size_t readBytes = fread(buf, 1, sz, f);
    fclose(f);

    bool res = LoadWavFromMemory(buf, readBytes, outBuf);
    free(buf);
    return res;
}

#if !defined(__PSP__)
bool AudioEngine::LoadOgg(const char* filepath, SoundBuffer* outBuf) {
    if (!outBuf) return false;

    short* decoded = NULL;
    int channels = 0;
    int sampleRate = 0;
    int sampleCount = stb_vorbis_decode_filename(filepath, &channels, &sampleRate, &decoded);

    if (sampleCount <= 0 || !decoded) {
        return false;
    }

    outBuf->samples = decoded;
    outBuf->sampleCount = sampleCount;
    outBuf->channels = channels;
    outBuf->sampleRate = sampleRate;
    return true;
}
#else
bool AudioEngine::LoadOgg(const char* filepath, SoundBuffer* outBuf) {
    (void)filepath;
    (void)outBuf;
    return false;
}
#endif

bool AudioEngine::LoadAudioFile(const char* baseNameWithoutExt, SoundBuffer* outBuf) {
    char pathWav[256];
    snprintf(pathWav, sizeof(pathWav), "%s.wav", baseNameWithoutExt);
    if (LoadWav(pathWav, outBuf)) {
        return true;
    }

    char pathOgg[256];
    snprintf(pathOgg, sizeof(pathOgg), "%s.ogg", baseNameWithoutExt);
    return LoadOgg(pathOgg, outBuf);
}

#if defined(__PSP__)

int AudioEngine::AudioThread(SceSize args, void* argp) {
    fpu_no_exceptions();

    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, AUDIO_BUF_SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    if (ch < 0) return 0;
    mChannelEngine = ch;

    static short __attribute__((aligned(64))) mixbuf[2][AUDIO_BUF_SAMPLES * 2];
    int cur = 0;

    while (mAudioRunning) {
        short* outputBuffer = mixbuf[cur];
        memset(outputBuffer, 0, AUDIO_BUF_SAMPLES * 2 * sizeof(short));

        // Strict Dekker order: assert sAudioInEngineMix BEFORE reading sAudioSwappingEngine
        sAudioInEngineMix = true;
        __sync_synchronize();
        if (!sAudioSwappingEngine) {
            bool activeEng = mEngineActive && !mPaused;
            bool activeTurbo = mTurboActive && !mPaused;
            bool activeSiren = mSirenActive && !mPaused;
            bool activeSqueal = mSquealActive && !mPaused;
            MixEngineAndVoices(outputBuffer, AUDIO_BUF_SAMPLES,
                               mEngineBuffer, mEnginePitch, mEngineGain, activeEng,
                               mTurboBuffer, mTurboPitch, mTurboGain, activeTurbo,
                               activeSiren, mSirenSfxIndex, mSirenGain, mSirenPitch,
                               sSharedSirenPosFP, sSirenResetRequested,
                               mSquealBuffer, activeSqueal, mSquealGain, mSquealPitch,
                               sSharedSquealPosFP,
                               mSfxBuffers, mSFXVolume,
                               mSfxQueue, mSfxQueueVol, mSfxQueuePitch, mSfxQueueHead, mSfxQueueTail,
                               sSfxVoices, sSharedEnginePosFP, sSharedTurboPosFP);
        }
        sAudioInEngineMix = false;
        __sync_synchronize();

        if (!mPaused) {
            // 3. Mix Streaming Music Channel (T-132, H17c lock-free SPSC)
            // Strict Dekker order: assert sAudioInMusicMix BEFORE checking sMusicPlaying
            sAudioInMusicMix = true;
            __sync_synchronize();
            if (sMusicPlaying && mMusicVolume > 0.001f) {
                MixStreamingMusic(outputBuffer, AUDIO_BUF_SAMPLES, mMusicVolume);
            }
            sAudioInMusicMix = false;
            __sync_synchronize();
        }

        sceAudioOutputPannedBlocking(mChannelEngine, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, outputBuffer);
        cur ^= 1;
    }

    if (mChannelEngine >= 0) {
        sceAudioChRelease(mChannelEngine);
        mChannelEngine = -1;
    }
    return 0;
}

bool AudioEngine::Init() {
    mEngineActive = false;
    mPaused = false;
    mEnginePitch = 1.0f;
    mTargetPitch = 1.0f;
    mEngineGain = 1.0f;
    mMusicVolume = 1.0f;
    mSFXVolume = 1.0f;

    LoadAudioFile("assets/audio/engine",  &mEngineBuffer);
    LoadAudioFile("assets/audio/coin",    &mSfxBuffers[SFX_COIN]);
    LoadAudioFile("assets/audio/crack",   &mSfxBuffers[SFX_CRACK]);
    LoadAudioFile("assets/audio/refuel",  &mSfxBuffers[SFX_REFUEL]);
    LoadAudioFile("assets/audio/click",   &mSfxBuffers[SFX_CLICK]);
    if (!LoadAudioFile("assets/audio/upgrade", &mSfxBuffers[SFX_UPGRADE]) &&
        !LoadAudioFile("assets/audio/wrench", &mSfxBuffers[SFX_UPGRADE])) {
        // Fallback to click sound for upgrade
        if (mSfxBuffers[SFX_CLICK].samples && mSfxBuffers[SFX_CLICK].sampleCount > 0) {
            SoundBuffer& click = mSfxBuffers[SFX_CLICK];
            size_t bytes = click.sampleCount * click.channels * sizeof(short);
            mSfxBuffers[SFX_UPGRADE].samples = (short*)malloc(bytes);
            if (mSfxBuffers[SFX_UPGRADE].samples) {
                memcpy(mSfxBuffers[SFX_UPGRADE].samples, click.samples, bytes);
                mSfxBuffers[SFX_UPGRADE].sampleCount = click.sampleCount;
                mSfxBuffers[SFX_UPGRADE].channels = click.channels;
                mSfxBuffers[SFX_UPGRADE].sampleRate = click.sampleRate;
            }
        }
    }
    LoadAudioFile("assets/audio/thruster",        &mSfxBuffers[SFX_THRUSTER]);
    LoadAudioFile("assets/audio/crash01",         &mSfxBuffers[SFX_CRASH]);
    if (!LoadAudioFile("assets/audio/crash02",    &mSfxBuffers[SFX_CRASH2])) {
        LoadAudioFile("assets/audio/crash01",     &mSfxBuffers[SFX_CRASH2]);
    }
    LoadAudioFile("assets/audio/splash",          &mSfxBuffers[SFX_SPLASH]);
    LoadAudioFile("assets/audio/purchase",        &mSfxBuffers[SFX_PURCHASE]);
    LoadAudioFile("assets/audio/engine-overheat", &mSfxBuffers[SFX_OVERHEAT]);
    LoadAudioFile("assets/audio/police-siren",    &mSfxBuffers[SFX_SIREN]);
    LoadAudioFile("assets/audio/ambulance-siren", &mSfxBuffers[SFX_AMBULANCE_SIREN]);
    LoadAudioFile("assets/audio/beep",            &mSfxBuffers[SFX_BEEP]);
    LoadAudioFile("assets/audio/turbo-blowoff",   &mSfxBuffers[SFX_TURBO_BLOWOFF]);
    LoadAudioFile("assets/audio/turbo-flutter",   &mSfxBuffers[SFX_TURBO_FLUTTER]);
    LoadAudioFile("assets/audio/steam-release",   &mSfxBuffers[SFX_STEAM_RELEASE]);
    if (!LoadAudioFile("assets/audio/coin-holiday", &mSfxBuffers[SFX_COIN_HOLIDAY])) {
        LoadAudioFile("assets/audio/coin",        &mSfxBuffers[SFX_COIN_HOLIDAY]);
    }
    if (!LoadAudioFile("assets/audio/cracking-wood", &mSfxBuffers[SFX_WOOD_CRACK])) {
        LoadAudioFile("assets/audio/crack",          &mSfxBuffers[SFX_WOOD_CRACK]);
    }
    if (!LoadAudioFile("assets/audio/bone-crack",    &mSfxBuffers[SFX_BONE_CRACK])) {
        LoadAudioFile("assets/audio/crack",          &mSfxBuffers[SFX_BONE_CRACK]);
    }
    LoadAudioFile("assets/audio/splat",              &mSfxBuffers[SFX_SPLAT]);
    LoadAudioFile("assets/audio/lightning",          &mSfxBuffers[SFX_LIGHTNING]);
    LoadAudioFile("assets/audio/hohohou",            &mSfxBuffers[SFX_HOHOHOU]);

    mAudioRunning = true;
    mAudioThreadId = sceKernelCreateThread("hcr_audio", AudioThread, 0x12, 0x10000, THREAD_ATTR_USER | THREAD_ATTR_VFPU, NULL);
    if (mAudioThreadId >= 0) {
        sceKernelStartThread(mAudioThreadId, 0, NULL);
    }
    return true;
}

void AudioEngine::Shutdown() {
    StopMusic();
    mAudioRunning = false;
    if (mAudioThreadId >= 0) {
        sceKernelWaitThreadEnd(mAudioThreadId, NULL);
        sceKernelDeleteThread(mAudioThreadId);
        mAudioThreadId = -1;
    }
    ClearSfxState(mSfxQueueHead, mSfxQueueTail, sSfxVoices);

    if (mEngineBuffer.samples) {
        free(mEngineBuffer.samples);
        mEngineBuffer.samples = NULL;
    }
    if (mTurboBuffer.samples) {
        free(mTurboBuffer.samples);
        mTurboBuffer.samples = NULL;
    }
    if (mSquealBuffer.samples) {
        free(mSquealBuffer.samples);
        mSquealBuffer.samples = NULL;
    }
    for (int i = 0; i < SFX_COUNT; ++i) {
        if (mSfxBuffers[i].samples) {
            free(mSfxBuffers[i].samples);
            mSfxBuffers[i].samples = NULL;
        }
    }
}

#else // PC SDL Audio Implementation

void AudioEngine::AudioCallback(void* userdata, Uint8* stream, int len) {
    (void)userdata;
    short* outputBuffer = (short*)stream;
    int samplesCount = len / (2 * sizeof(short));
    memset(outputBuffer, 0, len);

    bool activeEng = mEngineActive && !mPaused;
    bool activeTurbo = mTurboActive && !mPaused;
    bool activeSiren = mSirenActive && !mPaused;
    bool activeSqueal = mSquealActive && !mPaused;
    MixEngineAndVoices(outputBuffer, samplesCount,
                       mEngineBuffer, mEnginePitch, mEngineGain, activeEng,
                       mTurboBuffer, mTurboPitch, mTurboGain, activeTurbo,
                       activeSiren, mSirenSfxIndex, mSirenGain, mSirenPitch,
                       sSharedSirenPosFP, sSirenResetRequested,
                       mSquealBuffer, activeSqueal, mSquealGain, mSquealPitch,
                       sSharedSquealPosFP,
                       mSfxBuffers, mSFXVolume,
                       mSfxQueue, mSfxQueueVol, mSfxQueuePitch, mSfxQueueHead, mSfxQueueTail,
                       sSfxVoices, sSharedEnginePosFP, sSharedTurboPosFP);

    // 3. Mix Streaming Music Channel (T-132, H17c lock-free SPSC with linear interpolation)
    if (!mPaused && sMusicPlaying && mMusicVolume > 0.001f) {
        MixStreamingMusic(outputBuffer, samplesCount, mMusicVolume);
    }
}

bool AudioEngine::Init() {
    mEngineActive = false;
    mPaused = false;
    mEnginePitch = 1.0f;
    mTargetPitch = 1.0f;
    mEngineGain = 1.0f;
    mMusicVolume = 1.0f;
    mSFXVolume = 1.0f;

    LoadAudioFile("assets/audio/engine",  &mEngineBuffer);
    LoadAudioFile("assets/audio/coin",    &mSfxBuffers[SFX_COIN]);
    LoadAudioFile("assets/audio/crack",   &mSfxBuffers[SFX_CRACK]);
    LoadAudioFile("assets/audio/refuel",  &mSfxBuffers[SFX_REFUEL]);
    LoadAudioFile("assets/audio/click",   &mSfxBuffers[SFX_CLICK]);
    if (!LoadAudioFile("assets/audio/upgrade", &mSfxBuffers[SFX_UPGRADE]) &&
        !LoadAudioFile("assets/audio/wrench", &mSfxBuffers[SFX_UPGRADE])) {
        if (mSfxBuffers[SFX_CLICK].samples && mSfxBuffers[SFX_CLICK].sampleCount > 0) {
            SoundBuffer& click = mSfxBuffers[SFX_CLICK];
            size_t bytes = click.sampleCount * click.channels * sizeof(short);
            mSfxBuffers[SFX_UPGRADE].samples = (short*)malloc(bytes);
            if (mSfxBuffers[SFX_UPGRADE].samples) {
                memcpy(mSfxBuffers[SFX_UPGRADE].samples, click.samples, bytes);
                mSfxBuffers[SFX_UPGRADE].sampleCount = click.sampleCount;
                mSfxBuffers[SFX_UPGRADE].channels = click.channels;
                mSfxBuffers[SFX_UPGRADE].sampleRate = click.sampleRate;
            }
        }
    }
    LoadAudioFile("assets/audio/thruster",        &mSfxBuffers[SFX_THRUSTER]);
    LoadAudioFile("assets/audio/crash01",         &mSfxBuffers[SFX_CRASH]);
    if (!LoadAudioFile("assets/audio/crash02",    &mSfxBuffers[SFX_CRASH2])) {
        LoadAudioFile("assets/audio/crash01",     &mSfxBuffers[SFX_CRASH2]);
    }
    LoadAudioFile("assets/audio/splash",          &mSfxBuffers[SFX_SPLASH]);
    LoadAudioFile("assets/audio/purchase",        &mSfxBuffers[SFX_PURCHASE]);
    LoadAudioFile("assets/audio/engine-overheat", &mSfxBuffers[SFX_OVERHEAT]);
    LoadAudioFile("assets/audio/police-siren",    &mSfxBuffers[SFX_SIREN]);
    LoadAudioFile("assets/audio/ambulance-siren", &mSfxBuffers[SFX_AMBULANCE_SIREN]);
    LoadAudioFile("assets/audio/beep",            &mSfxBuffers[SFX_BEEP]);
    LoadAudioFile("assets/audio/turbo-blowoff",   &mSfxBuffers[SFX_TURBO_BLOWOFF]);
    LoadAudioFile("assets/audio/turbo-flutter",   &mSfxBuffers[SFX_TURBO_FLUTTER]);
    LoadAudioFile("assets/audio/steam-release",   &mSfxBuffers[SFX_STEAM_RELEASE]);
    if (!LoadAudioFile("assets/audio/coin-holiday", &mSfxBuffers[SFX_COIN_HOLIDAY])) {
        LoadAudioFile("assets/audio/coin",        &mSfxBuffers[SFX_COIN_HOLIDAY]);
    }
    if (!LoadAudioFile("assets/audio/cracking-wood", &mSfxBuffers[SFX_WOOD_CRACK])) {
        LoadAudioFile("assets/audio/crack",          &mSfxBuffers[SFX_WOOD_CRACK]);
    }
    if (!LoadAudioFile("assets/audio/bone-crack",    &mSfxBuffers[SFX_BONE_CRACK])) {
        LoadAudioFile("assets/audio/crack",          &mSfxBuffers[SFX_BONE_CRACK]);
    }
    LoadAudioFile("assets/audio/splat",              &mSfxBuffers[SFX_SPLAT]);
    LoadAudioFile("assets/audio/lightning",          &mSfxBuffers[SFX_LIGHTNING]);
    LoadAudioFile("assets/audio/hohohou",            &mSfxBuffers[SFX_HOHOHOU]);

    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = AudioCallback;

    mAudioDevice = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (mAudioDevice > 0) {
        SDL_PauseAudioDevice(mAudioDevice, 0); // Unpause device
    }
    return true;
}

void AudioEngine::Shutdown() {
    StopMusic();
    if (mAudioDevice > 0) {
        SDL_CloseAudioDevice(mAudioDevice);
        mAudioDevice = 0;
    }
    ClearSfxState(mSfxQueueHead, mSfxQueueTail, sSfxVoices);

    if (mEngineBuffer.samples) {
        free(mEngineBuffer.samples);
        mEngineBuffer.samples = NULL;
    }
    if (mTurboBuffer.samples) {
        free(mTurboBuffer.samples);
        mTurboBuffer.samples = NULL;
    }
    if (mSquealBuffer.samples) {
        free(mSquealBuffer.samples);
        mSquealBuffer.samples = NULL;
    }
    for (int i = 0; i < SFX_COUNT; ++i) {
        if (mSfxBuffers[i].samples) {
            free(mSfxBuffers[i].samples);
            mSfxBuffers[i].samples = NULL;
        }
    }
}

#endif

void AudioEngine::PlaySFX(SoundEffect sfx) {
    PlaySFXVolPitch(sfx, 1.0f, (sfx == SFX_TURBO_BLOWOFF) ? 1.5f : 1.0f);
}

void AudioEngine::PlaySFXVolPitch(SoundEffect sfx, float vol, float pitch) {
    if (sfx >= 0 && sfx < SFX_COUNT) {
        int nextHead = (mSfxQueueHead + 1) & 7;
        if (nextHead != mSfxQueueTail) {
            mSfxQueue[mSfxQueueHead] = sfx;
            mSfxQueueVol[mSfxQueueHead] = vol;
            mSfxQueuePitch[mSfxQueueHead] = pitch;
            __sync_synchronize();
            mSfxQueueHead = nextHead;
        }
    }
}

static float sEnginePitchMin = 0.55f;
static float sEnginePitchRange = 0.70f;
static int   sDualAudioStyle = 0; // 0=none, 1=turbo/supercharger, 2=diesel-turbo, 3=minibike-idle-crossfade, 4=roar

void AudioEngine::LoadVehicleEngine(const char* vehicleId) {
    struct EngineMap { const char* id; const char* asset; const char* secondary; int dualStyle; };
    // 1:1 exact audio mapping extracted from libgame_x86.so (all 20 vehicles)
    static const EngineMap kMap[] = {
        { "jeep",          "assets/audio/engine",             "assets/audio/turbo",               1 },
        { "motocross",     "assets/audio/engine",             "assets/audio/turbo",               1 },
        { "monster_truck", "assets/audio/engine-monster",     "assets/audio/supercharger",        1 },
        { "race_car",      "assets/audio/supercharger",       "assets/audio/turbo",               1 },
        { "tractor",       "assets/audio/engine-diesel",      "assets/audio/engine-diesel-turbo", 2 },
        { "hippievan",     "assets/audio/engine-hippievan",   NULL,                               0 },
        { "quadbike",      "assets/audio/engine",             "assets/audio/turbo",               1 },
        { "touristbus",    "assets/audio/engine-diesel",      "assets/audio/engine-diesel-turbo", 2 },
        { "onewheeler",    "assets/audio/engine-diesel-turbo",NULL,                               0 },
        { "screwfinger",   "assets/audio/engine-rallycar",    "assets/audio/supercharger",        1 },
        { "policecar",     "assets/audio/engine-police",      NULL,                               0 },
        { "ambulance",     "assets/audio/engine-ambulance5",  NULL,                               0 },
        { "electric",      "assets/audio/engine-electric",    "assets/audio/turbo-electric3",     0 },
        { "dieseltruck",   "assets/audio/engine-diesel",      "assets/audio/engine-diesel-turbo", 2 },
        { "rallycar",      "assets/audio/engine-rallycar",    "assets/audio/turbo",               1 },
        { "dunebuggy",     "assets/audio/engine-diesel",      "assets/audio/supercharger",        1 },
        { "truck",         "assets/audio/engine-diesel",      "assets/audio/engine-diesel-turbo", 2 },
        { "minibike",      "assets/audio/minibike_running",   "assets/audio/minibike_idle",       3 },
        { "bigfinger",     "assets/audio/engine-bigmonster",  "assets/audio/engine-roar",         4 },
        { "dragster",      "assets/audio/engine-muscle",      "assets/audio/engine-roar",         4 }
    };

    const char* targetBase = "assets/audio/engine";
    const char* secondaryBase = NULL;
    sDualAudioStyle = 0;
    if (vehicleId) {
        for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); ++i) {
            if (strcmp(vehicleId, kMap[i].id) == 0) {
                targetBase = kMap[i].asset;
                secondaryBase = kMap[i].secondary;
                sDualAudioStyle = kMap[i].dualStyle;
                break;
            }
        }
    }

    bool isElectric = (vehicleId && strcmp(vehicleId, "electric") == 0);
    bool isPolice = (vehicleId && strcmp(vehicleId, "policecar") == 0);
    bool isAmbulance = (vehicleId && strcmp(vehicleId, "ambulance") == 0);
    bool isDieselTruck = (vehicleId && strcmp(vehicleId, "dieseltruck") == 0);
    bool isRallyCar = (vehicleId && strcmp(vehicleId, "rallycar") == 0);
    bool isScrewFinger = (vehicleId && strcmp(vehicleId, "screwfinger") == 0);
    bool isMinibike = (vehicleId && strcmp(vehicleId, "minibike") == 0);
    bool isBigFinger = (vehicleId && strcmp(vehicleId, "bigfinger") == 0);
    bool isDragster = (vehicleId && strcmp(vehicleId, "dragster") == 0);
    bool isDuneBuggy = (vehicleId && strcmp(vehicleId, "dunebuggy") == 0);
    int nextMode = isElectric ? 1 : (isPolice ? 2 : (isAmbulance ? 3 : 0));
    if (isElectric) {
        sEnginePitchMin = 0.50f;
        sEnginePitchRange = 1.50f;
    } else if (isPolice) {
        sEnginePitchMin = 0.50f;
        sEnginePitchRange = 1.50f;
    } else if (isAmbulance) {
        sEnginePitchMin = 0.50f;
        sEnginePitchRange = 1.50f;
    } else if (isScrewFinger) {
        // 1:1 libgame_x86.so (0x11818c..0x1181b0): base 0.65, +0.225*(mHudRPM-idle) clamped [0.5, 2.0]
        sEnginePitchMin = 0.65f;
        sEnginePitchRange = 0.92f;
    } else if (isMinibike) {
        sEnginePitchMin = 0.60f;
        sEnginePitchRange = 1.15f;
    } else if (isBigFinger) {
        sEnginePitchMin = 0.52f;
        sEnginePitchRange = 0.85f;
    } else if (isDragster) {
        // 1:1 libgame_x86.so PlayerCarDragster (0xdab5c): engine-muscle base pitch is 0.95f (NOT 0.58f diesel rumble!)
        sEnginePitchMin = 0.95f;
        sEnginePitchRange = 0.65f;
    } else if (isDuneBuggy) {
        sEnginePitchMin = 0.55f;
        sEnginePitchRange = 0.90f;
    } else if (strstr(targetBase, "diesel")) {
        sEnginePitchMin = 0.52f;
        sEnginePitchRange = 0.55f;
    } else if (strstr(targetBase, "supercharger")) {
        sEnginePitchMin = 0.60f;
        sEnginePitchRange = 0.80f;
    } else {
        sEnginePitchMin = 0.55f;
        sEnginePitchRange = 0.70f;
    }

    SoundBuffer nextBuf = { 0 };
    if (!LoadAudioFile(targetBase, &nextBuf) && strcmp(targetBase, "assets/audio/engine") != 0) {
        LoadAudioFile("assets/audio/engine", &nextBuf);
    }
    if (!nextBuf.samples || nextBuf.sampleCount <= 0) return;

    SoundBuffer nextTurboBuf = { 0 };
    if (secondaryBase && secondaryBase[0]) {
        LoadAudioFile(secondaryBase, &nextTurboBuf);
    } else if (isElectric) {
        LoadAudioFile("assets/audio/turbo-electric3", &nextTurboBuf);
    } else if (isDieselTruck) {
        LoadAudioFile("assets/audio/engine-diesel-turbo", &nextTurboBuf);
    } else if (isRallyCar) {
        LoadAudioFile("assets/audio/turbo", &nextTurboBuf);
    }
    SoundBuffer nextSquealBuf = { 0 };
    if (isPolice || isAmbulance) {
        LoadAudioFile("assets/audio/tire-squeal", &nextSquealBuf);
    }

#if defined(__PSP__)
    sAudioSwappingEngine = true;
    __sync_synchronize();
    for (int wait = 0; wait < 40 && sAudioInEngineMix; ++wait) {
        sceKernelDelayThread(500);
    }
    short* oldSamples = mEngineBuffer.samples;
    short* oldTurboSamples = mTurboBuffer.samples;
    short* oldSquealSamples = mSquealBuffer.samples;
    mEngineBuffer = nextBuf;
    mTurboBuffer = nextTurboBuf;
    mSquealBuffer = nextSquealBuf;
    sSharedEnginePosFP = 0;
    sSharedTurboPosFP = 0;
    sSharedSirenPosFP = 0;
    sSharedSquealPosFP = 0;
    mSirenActive = false;
    mSirenPitch = 1.0f;
    mSquealActive = false;
    mSquealGain = 0.0f;
    mSquealPitch = 1.0f;
    sEngineMode = nextMode;
    mTurboActive = false;
    mTurboGain = 0.0f;
    mTurboPitch = 1.0f;
    mEngineGain = 1.0f;
    mEnginePitch = sEnginePitchMin;
    mTargetPitch = sEnginePitchMin;
    __sync_synchronize();
    sAudioSwappingEngine = false;
    if (oldSamples) free(oldSamples);
    if (oldTurboSamples) free(oldTurboSamples);
    if (oldSquealSamples) free(oldSquealSamples);
#else
    if (mAudioDevice > 0) SDL_LockAudioDevice(mAudioDevice);
    short* oldSamples = mEngineBuffer.samples;
    short* oldTurboSamples = mTurboBuffer.samples;
    short* oldSquealSamples = mSquealBuffer.samples;
    mEngineBuffer = nextBuf;
    mTurboBuffer = nextTurboBuf;
    mSquealBuffer = nextSquealBuf;
    sSharedEnginePosFP = 0;
    sSharedTurboPosFP = 0;
    sSharedSirenPosFP = 0;
    sSharedSquealPosFP = 0;
    mSirenActive = false;
    mSirenPitch = 1.0f;
    mSquealActive = false;
    mSquealGain = 0.0f;
    mSquealPitch = 1.0f;
    sEngineMode = nextMode;
    mTurboActive = false;
    mTurboGain = 0.0f;
    mTurboPitch = 1.0f;
    mEngineGain = 1.0f;
    mEnginePitch = sEnginePitchMin;
    mTargetPitch = sEnginePitchMin;
    if (mAudioDevice > 0) SDL_UnlockAudioDevice(mAudioDevice);
    if (oldSamples) free(oldSamples);
    if (oldTurboSamples) free(oldTurboSamples);
    if (oldSquealSamples) free(oldSquealSamples);
#endif
}

void AudioEngine::UpdateEngineSound(float rev, bool active, float dt) {
    mEngineActive = active;
    mEngineGain = 1.0f;
    float minPitch = (sEngineMode == 1) ? 0.37f : 0.50f;
    if (!active) {
        mTargetPitch = minPitch;
    } else {
        float clampedRev = (rev < 0.0f) ? 0.0f : ((rev > 1.0f) ? 1.0f : rev);
        float p = sEnginePitchMin + clampedRev * sEnginePitchRange;
        if (p < minPitch) p = minPitch;
        if (p > 2.00f) p = 2.00f;
        mTargetPitch = p;
    }

    // Smooth lerp
    float lerpSpeed = 8.0f;
    mEnginePitch += (mTargetPitch - mEnginePitch) * (lerpSpeed * dt);
    if (mEnginePitch < minPitch) mEnginePitch = minPitch;
    if (mEnginePitch > 2.00f) mEnginePitch = 2.00f;
}

void AudioEngine::UpdateDualEngineSound(const char* vehicleId, float rev, float boost, bool active, float dt) {
    (void)vehicleId;
    UpdateEngineSound(rev, active, dt);
    float b = (boost < 0.0f) ? 0.0f : ((boost > 3.0f) ? 3.0f : boost);
    float r = (rev < 0.0f) ? 0.0f : ((rev > 1.0f) ? 1.0f : rev);
    bool hasSec = (mTurboBuffer.samples != NULL && mTurboBuffer.sampleCount > 1);
    if (!active || !hasSec || sDualAudioStyle == 0) {
        mTurboActive = false;
        mTurboGain = 0.0f;
        mTurboPitch = 1.0f;
        return;
    }
    if (sDualAudioStyle == 1) {
        // 1:1 turbo / supercharger layer (jeep, motocross, quadbike, monster_truck, race_car, screwfinger, dunebuggy)
        if (vehicleId && strcmp(vehicleId, "dunebuggy") == 0) {
            // Fallback if UpdateDuneBuggySound is not called directly; matches libgame_x86.so (0xdbfd0..0xdc197)
            UpdateDuneBuggySound(r * 6.0f, r, b, active);
        } else {
            float g = (0.05f + 0.5f * b);
            if (g > 1.0f) g = 1.0f;
            mTurboGain = g * 0.32f;
            mTurboPitch = 0.5f + 0.5f * b;
            if (mTurboPitch < 0.5f) mTurboPitch = 0.5f;
            if (mTurboPitch > 2.0f) mTurboPitch = 2.0f;
            mTurboActive = (mTurboGain > 0.005f);
        }
    } else if (sDualAudioStyle == 2) {
        // 1:1 engine-diesel-turbo layer (tractor, touristbus, truck)
        float g = (0.05f + 0.45f * b);
        if (g > 1.0f) g = 1.0f;
        mTurboGain = g * 0.36f;
        mTurboPitch = 0.90f + b / 5.5f;
        if (mTurboPitch > 2.0f) mTurboPitch = 2.0f;
        mTurboActive = (mTurboGain > 0.005f);
    } else if (sDualAudioStyle == 3) {
        // 1:1 minibike_idle <-> minibike_running crossfade (0xff804..0xffa14)
        float runW = (r < 0.12f) ? 0.0f : ((r - 0.12f) / 0.88f);
        if (runW > 1.0f) runW = 1.0f;
        mEngineGain = 0.20f + 0.80f * runW;
        mTurboGain = (1.0f - runW * 0.78f) * 0.72f;
        mTurboPitch = 0.85f + 0.45f * r;
        mTurboActive = (mTurboGain > 0.005f);
    } else if (sDualAudioStyle == 4) {
        // 1:1 engine-roar secondary layer (bigfinger, dragster) — 0xdab82..0xdacb4
        if (vehicleId && strcmp(vehicleId, "dragster") == 0) {
            UpdateDragsterSound(r * 8.0f, 1.0f + r * 6.0f, r, active);
        } else {
            float g = 0.12f + 0.65f * r + 0.25f * b;
            if (g > 1.0f) g = 1.0f;
            mTurboGain = g * 0.42f;
            mTurboPitch = 0.60f + 0.85f * r + 0.15f * b;
            if (mTurboPitch > 2.0f) mTurboPitch = 2.0f;
            mTurboActive = (mTurboGain > 0.005f);
        }
    }
}

void AudioEngine::UpdateElectricEngineSound(float throttleSmooth, float wheelRpm, bool active, float dt) {
    mEngineActive = active;
    float t = (throttleSmooth < 0.0f) ? 0.0f : ((throttleSmooth > 1.0f) ? 1.0f : throttleSmooth);
    if (!active) {
        mTargetPitch = 0.50f;
        mEngineGain = 0.37f;
    } else {
        mEngineGain = 0.37f + 0.15f * t;
        float wheelNorm = 0.5f * wheelRpm;
        float p = 0.50f + 0.05f * wheelNorm;
        if (p < 0.50f) p = 0.50f;
        if (p > 2.00f) p = 2.00f;
        mTargetPitch = p;
    }

    float lerpSpeed = 6.0f;
    mEnginePitch += (mTargetPitch - mEnginePitch) * (lerpSpeed * dt);
    if (mEnginePitch < 0.50f) mEnginePitch = 0.50f;
    if (mEnginePitch > 2.00f) mEnginePitch = 2.00f;
}

void AudioEngine::UpdatePoliceEngineSound(float rev, float wheelRpm, float throttle, bool active, float dt) {
    mEngineActive = active;
    float t = (throttle < 0.0f) ? 0.0f : ((throttle > 1.0f) ? 1.0f : throttle);
    if (!active) {
        mTargetPitch = 0.50f;
        mEngineGain = 0.45f;
        mEnginePitch += (mTargetPitch - mEnginePitch) * fminf(1.0f, 6.0f * dt);
    } else {
        float wheelTerm = (rev >= 0.0f) ? rev : (wheelRpm / 10.0f);
        float p = 0.40f + 0.125f * wheelTerm;
        if (p < 0.50f) p = 0.50f;
        if (p > 2.00f) p = 2.00f;
        mTargetPitch = p;
        mEnginePitch = p;
        mEngineGain = 0.55f * t + 0.45f;
    }
    if (mEnginePitch < 0.50f) mEnginePitch = 0.50f;
    if (mEnginePitch > 2.00f) mEnginePitch = 2.00f;
}

void AudioEngine::UpdateAmbulanceEngineSound(float speed, bool airborne, float wheelRpm, float throttle, bool active, float dt) {
    (void)speed;
    (void)airborne;
    mEngineActive = active;
    float t = (throttle < 0.0f) ? 0.0f : ((throttle > 1.0f) ? 1.0f : throttle);
    if (!active) {
        mTargetPitch = 0.50f;
        mEngineGain = 0.25f;
        mEnginePitch += (mTargetPitch - mEnginePitch) * fminf(1.0f, 6.0f * dt);
    } else {
        float p = 0.40f + 0.125f * (wheelRpm / 10.0f);
        if (p < 0.50f) p = 0.50f;
        if (p > 2.00f) p = 2.00f;
        mTargetPitch = p;
        mEnginePitch = p;
        mEngineGain = 0.50f * t + 0.25f;
    }
    if (mEnginePitch < 0.50f) mEnginePitch = 0.50f;
    if (mEnginePitch > 2.00f) mEnginePitch = 2.00f;
}

void AudioEngine::UpdateDieselTruckSound(float revMinusBase, float throttleSmooth, float turbo, bool engineOn) {
    mEngineActive = engineOn;
    float t = (throttleSmooth < 0.0f) ? 0.0f : ((throttleSmooth > 1.0f) ? 1.0f : throttleSmooth);
    float p = 0.5f + revMinusBase * 0.115f;
    if (p < 0.5f) p = 0.5f;
    if (p > 2.0f) p = 2.0f;
    mTargetPitch = p;
    mEnginePitch = p;
    mEngineGain = 0.45f + 0.55f * t;

    if (!engineOn && turbo < 0.25f) {
        mTurboActive = false;
        mTurboGain = 0.0f;
        mTurboPitch = 1.0f;
    } else {
        float tc = 0.05f + 0.5f * turbo;
        if (tc < 0.0f) tc = 0.0f;
        if (tc > 1.0f) tc = 1.0f;
        mTurboPitch = 1.0f + turbo / 6.0f;
        mTurboGain = tc * 0.95f * 0.40f * (0.7f + 0.5f * (1.0f - t));
        mTurboActive = (mTurboBuffer.samples != NULL && mTurboBuffer.sampleCount > 1 && mTurboGain > 0.001f);
    }
}

void AudioEngine::UpdateRallyCarSound(float revMinusBase, float boost, bool engineOn) {
    mEngineActive = engineOn;
    float p = 0.5f + revMinusBase * 0.115f;
    if (p < 0.5f) p = 0.5f;
    if (p > 2.0f) p = 2.0f;
    mTargetPitch = p;
    mEnginePitch = p;
    mEngineGain = ((0.7f - (p - 0.5f) / 9.5f) * 0.65f) * (256.0f / 180.0f);

    if (!engineOn) {
        mTurboActive = false;
        mTurboGain = 0.0f;
        mTurboPitch = 1.0f;
    } else {
        float tc = 0.05f + 0.5f * boost;
        if (tc < 0.0f) tc = 0.0f;
        if (tc > 1.0f) tc = 1.0f;
        mTurboPitch = 0.75f + 0.5f * boost;
        mTurboGain = tc * 0.35f * 0.40f;
        mTurboActive = (mTurboBuffer.samples != NULL && mTurboBuffer.sampleCount > 1 && mTurboGain > 0.001f);
    }
}

void AudioEngine::UpdateDuneBuggySound(float rpmMinusThrottle, float throttle, float boost, bool engineOn) {
    // Exact 1:1 libgame_x86.so PlayerCarDuneBuggy (0xdbfd0..0xdc197)
    mEngineActive = engineOn;
    float t = (throttle < 0.0f) ? 0.0f : ((throttle > 1.0f) ? 1.0f : throttle);
    float p = 0.5f + rpmMinusThrottle * 0.15f;
    if (p < 0.5f) p = 0.5f;
    if (p > 2.0f) p = 2.0f;
    mTargetPitch = p;
    mEnginePitch = p;
    // Compensate 180/256 mixer scale so engine-diesel : supercharger ratio matches OpenAL 1:1
    float engVol = 0.25f * t + (0.7f - (p - 0.5f) / 8.5f) * 0.15f * 0.3f;
    mEngineGain = engineOn ? (engVol * (256.0f / 180.0f)) : 0.0f;

    if (!engineOn) {
        mTurboActive = false;
        mTurboGain = 0.0f;
        mTurboPitch = 1.0f;
    } else {
        float b = (boost < 0.0f) ? 0.0f : boost;
        float tc = 0.05f + 0.5f * b;
        if (tc > 1.0f) tc = 1.0f;
        mTurboPitch = 0.5f + 0.5f * b;
        if (mTurboPitch > 2.0f) mTurboPitch = 2.0f;
        mTurboGain = tc * 0.35f * 0.20f;
        mTurboActive = (mTurboBuffer.samples != NULL && mTurboBuffer.sampleCount > 1 && mTurboGain > 0.001f);
    }
}

void AudioEngine::UpdateDragsterSound(float rpmMinusThrottle, float hudRpm, float throttleSmooth, bool engineOn) {
    // Exact 1:1 libgame_x86.so PlayerCarDragster (0xdab4f..0xdacb4)
    mEngineActive = engineOn;
    float t = (throttleSmooth < 0.0f) ? 0.0f : ((throttleSmooth > 1.0f) ? 1.0f : throttleSmooth);
    float p = 0.95f + rpmMinusThrottle * 0.055f;
    if (p < 0.5f) p = 0.5f;
    if (p > 2.0f) p = 2.0f;
    mTargetPitch = p;
    mEnginePitch = p;
    float engVol = 0.95f + 0.35f * t;
    if (engVol > 1.0f) engVol = 1.0f;
    mEngineGain = engineOn ? (engVol * (256.0f / 180.0f)) : 0.0f;

    if (!engineOn) {
        mTurboActive = false;
        mTurboGain = 0.0f;
        mTurboPitch = 1.0f;
    } else {
        float rp = 0.5f + rpmMinusThrottle * 0.075f;
        if (rp < 0.5f) rp = 0.5f;
        if (rp > 2.0f) rp = 2.0f;
        float hr = (hudRpm < 0.0f) ? 0.0f : hudRpm;
        float rg = (0.35f + 0.75f * t) * hr * 0.55f;
        if (rg > 1.0f) rg = 1.0f;
        mTurboPitch = rp;
        mTurboGain = rg;
        mTurboActive = (mTurboBuffer.samples != NULL && mTurboBuffer.sampleCount > 1 && mTurboGain > 0.001f);
    }
}

void AudioEngine::UpdateTurboSound(float boostRatio, bool active) {
    float r = (boostRatio < 0.0f) ? 0.0f : ((boostRatio > 3.0f) ? 3.0f : boostRatio);
    float r3 = r * r * r;
    mTurboGain = active ? (0.4f * r3) : 0.0f;
    mTurboPitch = 1.0f + r;
    mTurboActive = active && (r3 >= 0.01f) && (mTurboGain > 0.001f);
}

void AudioEngine::StartSiren(bool isAmbulance) {
    int nextIdx = isAmbulance ? SFX_AMBULANCE_SIREN : SFX_SIREN;
    bool wasSameSiren = mSirenActive && (mSirenSfxIndex == nextIdx);
    mSirenSfxIndex = nextIdx;
    mSirenGain = isAmbulance ? 0.35f : 0.40f;
    mSirenPitch = 1.0f;
    if (!wasSameSiren) {
        sSirenResetRequested = true;
        __sync_synchronize();
    }
    mSirenActive = true;
}

void AudioEngine::StopSiren() {
    mSirenActive = false;
}

void AudioEngine::UpdateTireSqueal(float gain, float pitch) {
    if (gain <= 0.005f || !mSquealBuffer.samples || mSquealBuffer.sampleCount <= 1) {
        mSquealActive = false;
        mSquealGain = 0.0f;
        return;
    }
    float g = (gain > 0.45f) ? 0.45f : gain;
    float p = (pitch < 0.50f) ? 0.50f : ((pitch > 2.00f) ? 2.00f : pitch);
    mSquealGain = g;
    mSquealPitch = p;
    mSquealActive = true;
}

void AudioEngine::PauseAll() {
    mPaused = true;
}

void AudioEngine::ResumeAll() {
    mPaused = false;
}

bool AudioEngine::IsPaused() {
    return mPaused;
}

void AudioEngine::StopAllSFX() {
    mSirenActive = false;
    sSharedSirenPosFP = 0;
    mSquealActive = false;
    mSquealGain = 0.0f;
    sSharedSquealPosFP = 0;
#if !defined(__PSP__)
    if (mAudioDevice > 0) SDL_LockAudioDevice(mAudioDevice);
    ClearSfxState(mSfxQueueHead, mSfxQueueTail, sSfxVoices);
    if (mAudioDevice > 0) SDL_UnlockAudioDevice(mAudioDevice);
#else
    sAudioSwappingEngine = true;
    __sync_synchronize();
    for (int wait = 0; wait < 40 && sAudioInEngineMix; ++wait) {
        sceKernelDelayThread(500);
    }
    ClearSfxState(mSfxQueueHead, mSfxQueueTail, sSfxVoices);
    __sync_synchronize();
    sAudioSwappingEngine = false;
#endif
}

void AudioEngine::SetMusicVolume(float vol) {
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    mMusicVolume = vol;
}

void AudioEngine::SetSFXVolume(float vol) {
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    mSFXVolume = vol;
}

float AudioEngine::GetMusicVolume() {
    return mMusicVolume;
}

float AudioEngine::GetSFXVolume() {
    return mSFXVolume;
}

float AudioEngine::GetEnginePitch() {
    return mEnginePitch;
}

float AudioEngine::GetTargetPitch() {
    return mTargetPitch;
}

bool AudioEngine::IsEngineActive() {
    return mEngineActive;
}

// -----------------------------------------------------------------------------
// Streaming Music API (T-132, H17c lock-free SPSC)
// -----------------------------------------------------------------------------
void AudioEngine::UpdateMusicStream(bool prefill) {
#if !defined(__PSP__)
    if ((sMusicPlaying || prefill) && sOggMusicStream) {
        int head = sMusicRingHead;
        int tail = sMusicRingTail;
        __sync_synchronize();
        int freeSamples = (tail - head - 1 + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
        if (freeSamples < 1024) return;
        while (freeSamples >= 512 && (sMusicPlaying || prefill)) {
            short tmp[1024];
            int toGet = freeSamples > 1024 ? 1024 : freeSamples;
            int got = stb_vorbis_get_samples_short_interleaved(sOggMusicStream, 1, tmp, toGet);
            if (got <= 0) {
                stb_vorbis_seek_start(sOggMusicStream);
                got = stb_vorbis_get_samples_short_interleaved(sOggMusicStream, 1, tmp, toGet);
                if (got <= 0) break;
            }
            for (int k = 0; k < got; ++k) {
                sMusicRingBuf[head] = tmp[k];
                head = (head + 1) % MUSIC_RING_BUF_SAMPLES;
            }
            __sync_synchronize();
            sMusicRingHead = head;
            tail = sMusicRingTail;
            __sync_synchronize();
            freeSamples = (tail - head - 1 + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
        }
        return;
    }
#endif
    if ((!sMusicPlaying && !prefill) || !sMusicFile) return;

    int head = sMusicRingHead;
    int tail = sMusicRingTail;
    __sync_synchronize();
    int freeSamples = (tail - head - 1 + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
    if (freeSamples < (prefill ? 1024 : 2048)) return;

    int reads = 0;
    const int maxReads = prefill ? 16 : 2;
    while (freeSamples >= 512 && (sMusicPlaying || prefill) && reads < maxReads) {
        reads++;
        int toRead = freeSamples > 2048 ? 2048 : freeSamples;
        int bytesToRead = toRead * (int)sizeof(short);

        long remainingBytes = sMusicDataBytes - sMusicFileBytesRead;
        if (remainingBytes < (long)sizeof(short)) {
            fseek(sMusicFile, sMusicDataStart, SEEK_SET);
            sMusicFileBytesRead = 0;
            remainingBytes = sMusicDataBytes;
        }

        if (bytesToRead > remainingBytes) {
            bytesToRead = (int)remainingBytes;
            toRead = bytesToRead / (int)sizeof(short);
        }
        if (toRead <= 0) break;

        int spaceToEnd = MUSIC_RING_BUF_SAMPLES - head;
        int chunk1 = toRead < spaceToEnd ? toRead : spaceToEnd;
        size_t read1 = fread(&sMusicRingBuf[head], sizeof(short), chunk1, sMusicFile);
        head = (head + (int)read1) % MUSIC_RING_BUF_SAMPLES;
        sMusicFileBytesRead += (long)(read1 * sizeof(short));
        freeSamples -= (int)read1;

        if (chunk1 < toRead && read1 == (size_t)chunk1) {
            int chunk2 = toRead - chunk1;
            size_t read2 = fread(&sMusicRingBuf[head], sizeof(short), chunk2, sMusicFile);
            head = (head + (int)read2) % MUSIC_RING_BUF_SAMPLES;
            sMusicFileBytesRead += (long)(read2 * sizeof(short));
            freeSamples -= (int)read2;
        }

        __sync_synchronize();
        sMusicRingHead = head;

        if (read1 == 0) {
            fseek(sMusicFile, sMusicDataStart, SEEK_SET);
            sMusicFileBytesRead = 0;
            break;
        }

        tail = sMusicRingTail;
        __sync_synchronize();
        freeSamples = (tail - head - 1 + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
    }
}

static FILE* TryOpenWavFile(const char* path) {
    if (!path || path[0] == '\0') return NULL;
    FILE* fp = fopen(path, "rb");
    if (!fp) return NULL;
    char hdr[12];
    if (fread(hdr, 1, 12, fp) == 12 && memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVE", 4) == 0) {
        return fp;
    }
    fclose(fp);
    return NULL;
}

bool AudioEngine::PlayMusic(const char* filepath) {
    if (!filepath || filepath[0] == '\0') {
        StopMusic();
        return false;
    }

    if (sMusicPlaying && strcmp(sCurrentMusicPath, filepath) == 0) {
        return true;
    }

    StopMusic();

    FILE* f = TryOpenWavFile(filepath);
    if (!f) {
        char altPath[256];
        strncpy(altPath, filepath, sizeof(altPath) - 1);
        altPath[sizeof(altPath) - 1] = '\0';
        char* ext = strrchr(altPath, '.');
        if (ext && strcmp(ext, ".ogg") == 0) {
            strcpy(ext, ".wav");
            f = TryOpenWavFile(altPath);
        } else if (ext && strcmp(ext, ".wav") == 0) {
            strcpy(ext, ".ogg");
            f = TryOpenWavFile(altPath);
        }
    }
#if defined(__PSP__)
    if (!f) {
        char msPath[256];
        snprintf(msPath, sizeof(msPath), "ms0:/PSP/GAME/HCR/%s", filepath);
        f = TryOpenWavFile(msPath);
        if (!f) {
            char* ext = strrchr(msPath, '.');
            if (ext && strcmp(ext, ".ogg") == 0) {
                strcpy(ext, ".wav");
                f = TryOpenWavFile(msPath);
            }
        }
    }
#endif

    if (!f) {
#if !defined(__PSP__)
        int oggErr = 0;
        stb_vorbis* ogg = stb_vorbis_open_filename(filepath, &oggErr, NULL);
        if (!ogg) {
            char oggPath[256];
            snprintf(oggPath, sizeof(oggPath), "%s", filepath);
            char* ext = strrchr(oggPath, '.');
            if (ext && strcmp(ext, ".wav") == 0) {
                strcpy(ext, ".ogg");
                ogg = stb_vorbis_open_filename(oggPath, &oggErr, NULL);
            }
        }
        if (ogg) {
            stb_vorbis_info info = stb_vorbis_get_info(ogg);
            if (mAudioDevice > 0) SDL_LockAudioDevice(mAudioDevice);
            sOggMusicStream = ogg;
            snprintf(sCurrentMusicPath, sizeof(sCurrentMusicPath), "%s", filepath);
            sMusicSampleRate = (info.sample_rate > 0) ? (int)info.sample_rate : 22050;
            sMusicChannels = 1;
            sMusicRingHead = 0;
            sMusicRingTail = 0;
            sMusicPosFP = 0;
            sMusicUnderrunCount = 0;
            if (mAudioDevice > 0) SDL_UnlockAudioDevice(mAudioDevice);
            UpdateMusicStream(true);
            __sync_synchronize();
            sMusicPlaying = true;
            return true;
        }
#endif
        return false;
    }

    // Determine total file size before parsing chunks
    fseek(f, 0, SEEK_END);
    long totalFileBytes = ftell(f);
    fseek(f, 12, SEEK_SET);

    // Parse WAV header chunks (f is positioned at offset 12, after "RIFF....WAVE")
    int channels = 0;
    int sampleRate = 0;
    int bitsPerSample = 0;
    long dataStart = 0;
    long dataBytes = 0;

    while (!feof(f)) {
        char chunkId[4];
        if (fread(chunkId, 1, 4, f) != 4) break;
        unsigned int chunkSize = 0;
        if (fread(&chunkSize, 1, 4, f) != 4) break;

        long chunkDataPos = ftell(f);
        if (chunkDataPos < 0 || totalFileBytes < chunkDataPos ||
            chunkSize > (unsigned int)(totalFileBytes - chunkDataPos)) {
            break;
        }
        if (memcmp(chunkId, "fmt ", 4) == 0 && chunkSize >= 16) {
            unsigned char fmtBuf[16];
            if (fread(fmtBuf, 1, 16, f) != 16) {
                fclose(f);
                return false;
            }
            unsigned short format = ReadU16LE(fmtBuf + 0);
            if (format != 1) { // PCM only
                fclose(f);
                return false;
            }
            channels = ReadU16LE(fmtBuf + 2);
            sampleRate = (int)ReadU32LE(fmtBuf + 4);
            bitsPerSample = ReadU16LE(fmtBuf + 14);
        } else if (memcmp(chunkId, "data", 4) == 0) {
            dataStart = chunkDataPos;
            dataBytes = (long)chunkSize;
            break;
        }
        long paddedSize = ((long)chunkSize + 1L) & ~1L;
        fseek(f, chunkDataPos + paddedSize, SEEK_SET);
    }

    if (channels != 1 || sampleRate <= 0 || bitsPerSample != 16 || dataBytes <= 0) {
        fclose(f);
        return false;
    }

    if (dataStart + dataBytes > totalFileBytes) {
        dataBytes = totalFileBytes - dataStart;
    }
    dataBytes &= ~1L;
    if (dataBytes <= 0) {
        fclose(f);
        return false;
    }
    fseek(f, dataStart, SEEK_SET);

#if !defined(__PSP__)
    if (mAudioDevice > 0) SDL_LockAudioDevice(mAudioDevice);
#endif
    sMusicFile = f;
    strncpy(sCurrentMusicPath, filepath, sizeof(sCurrentMusicPath) - 1);
    sCurrentMusicPath[sizeof(sCurrentMusicPath) - 1] = '\0';
    sMusicDataStart = dataStart;
    sMusicDataBytes = dataBytes;
    sMusicFileBytesRead = 0;
    sMusicSampleRate = sampleRate;
    sMusicChannels = channels;
    sMusicRingHead = 0;
    sMusicRingTail = 0;
    sMusicPosFP = 0;
    sMusicUnderrunCount = 0;
    sMusicPlaying = false;
#if !defined(__PSP__)
    if (mAudioDevice > 0) SDL_UnlockAudioDevice(mAudioDevice);
#endif

    // Pre-fill ring buffer before enabling audio callback playback
    UpdateMusicStream(true);
    __sync_synchronize();
    sMusicPlaying = true;
    return true;
}

void AudioEngine::StopMusic() {
#if !defined(__PSP__)
    if (mAudioDevice > 0) SDL_LockAudioDevice(mAudioDevice);
    if (sOggMusicStream) {
        stb_vorbis_close(sOggMusicStream);
        sOggMusicStream = NULL;
    }
#endif
    sMusicPlaying = false;
    __sync_synchronize();
#if defined(__PSP__)
    for (int wait = 0; wait < 40 && sAudioInMusicMix; ++wait) {
        sceKernelDelayThread(500);
    }
#endif
    if (sMusicFile) {
        fclose(sMusicFile);
        sMusicFile = NULL;
    }
    sCurrentMusicPath[0] = '\0';
    sMusicRingHead = 0;
    sMusicRingTail = 0;
    sMusicPosFP = 0;
#if !defined(__PSP__)
    if (mAudioDevice > 0) SDL_UnlockAudioDevice(mAudioDevice);
#endif
}

bool AudioEngine::IsMusicPlaying() {
    return sMusicPlaying;
}

int AudioEngine::GetMusicUnderrunCount() {
    return sMusicUnderrunCount;
}

int AudioEngine::GetMusicRingSampleCount() {
    return (sMusicRingHead - sMusicRingTail + MUSIC_RING_BUF_SAMPLES) % MUSIC_RING_BUF_SAMPLES;
}

int AudioEngine::GetMusicRingCapacity() {
    return MUSIC_RING_BUF_SAMPLES - 1;
}
