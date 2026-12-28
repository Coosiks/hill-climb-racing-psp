#ifndef HCR_AUDIO_ENGINE_H
#define HCR_AUDIO_ENGINE_H

#if defined(__PSP__)
#include <pspaudio.h>
#include <pspkernel.h>
#else
#include <SDL2/SDL.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum SoundEffect {
    SFX_COIN = 0,
    SFX_CRACK,
    SFX_REFUEL,
    SFX_CLICK,
    SFX_UPGRADE,
    SFX_THRUSTER,
    SFX_CRASH,
    SFX_CRASH2,
    SFX_SPLASH,
    SFX_PURCHASE,
    SFX_OVERHEAT,
    SFX_SIREN,
    SFX_AMBULANCE_SIREN,
    SFX_BEEP,
    SFX_TURBO_BLOWOFF,
    SFX_TURBO_FLUTTER,
    SFX_STEAM_RELEASE,
    SFX_COIN_HOLIDAY,
    SFX_WOOD_CRACK,
    SFX_BONE_CRACK,
    SFX_SPLAT,
    SFX_LIGHTNING,
    SFX_HOHOHOU,
    SFX_COUNT
};

struct SoundBuffer {
    short* samples;
    int sampleCount;
    int channels;
    int sampleRate;
};

class AudioEngine {
public:
    static bool Init();
    static void Shutdown();

    static void PlaySFX(SoundEffect sfx);
    static void PlaySFXVolPitch(SoundEffect sfx, float vol, float pitch);
    static void UpdateEngineSound(float rev, bool active, float dt = 0.0166667f);
    static void UpdateDualEngineSound(const char* vehicleId, float rev, float boost, bool active, float dt = 0.0166667f);
    static void UpdateElectricEngineSound(float throttleSmooth, float wheelRpm, bool active, float dt = 0.0166667f);
    static void UpdatePoliceEngineSound(float rev, float wheelRpm, float throttle, bool active, float dt = 0.0166667f);
    static void UpdateAmbulanceEngineSound(float speed, bool airborne, float wheelRpm, float throttle, bool active, float dt = 0.0166667f);
    static void UpdateDieselTruckSound(float revMinusBase, float throttleSmooth, float turbo, bool engineOn);
    static void UpdateRallyCarSound(float revMinusBase, float boost, bool engineOn);
    static void UpdateDuneBuggySound(float rpmMinusThrottle, float throttle, float boost, bool engineOn);
    static void UpdateDragsterSound(float rpmMinusThrottle, float hudRpm, float throttleSmooth, bool engineOn);
    static void UpdateTurboSound(float boostRatio, bool active);
    static void StartSiren(bool isAmbulance);
    static void StopSiren();
    static void UpdateTireSqueal(float gain, float pitch);
    static void LoadVehicleEngine(const char* vehicleId);

    static void PauseAll();
    static void ResumeAll();
    static bool IsPaused();
    static void StopAllSFX();

    // INVARIANT: mMusicVolume scales ONLY the streaming background music channel.
    // Motor sound, vehicles SFX, and UI clicks/coins scale strictly with mSFXVolume.
    static void SetMusicVolume(float vol);
    static void SetSFXVolume(float vol);
    static float GetMusicVolume();
    static float GetSFXVolume();

    static float GetEnginePitch();
    static float GetTargetPitch();
    static bool IsEngineActive();

    // Streaming Music API (T-132, H17c lock-free SPSC)
    static bool PlayMusic(const char* filepath);
    static void StopMusic();
    static void UpdateMusicStream(bool prefill = false);
    static bool IsMusicPlaying();
    static int GetMusicUnderrunCount();
    static int GetMusicRingSampleCount();
    static int GetMusicRingCapacity();

    // Fast 16-bit PCM WAV loader (zero runtime decode overhead)
    static bool LoadWav(const char* filepath, SoundBuffer* outBuf);

    // Memory buffer WAV loader (useful for tests and embedded buffers)
    static bool LoadWavFromMemory(const void* data, size_t size, SoundBuffer* outBuf);

private:
    static SoundBuffer mSfxBuffers[SFX_COUNT];
    static SoundBuffer mEngineBuffer;
    static SoundBuffer mTurboBuffer;
    static SoundBuffer mSquealBuffer;

    static float mTargetPitch;
    static float mEnginePitch;
    static float mEngineGain;
    static bool mEngineActive;
    static float mTurboPitch;
    static float mTurboGain;
    static bool mTurboActive;
    static volatile bool mSirenActive;
    static volatile int mSirenSfxIndex;
    static float mSirenGain;
    static bool mPaused;
    static float mMusicVolume;
    static float mSFXVolume;
    static volatile int mSfxQueue[8];
    static volatile float mSfxQueueVol[8];
    static volatile float mSfxQueuePitch[8];
    static volatile int mSfxQueueHead;
    static volatile int mSfxQueueTail;
    static float mSirenPitch;
    static volatile bool mSquealActive;
    static float mSquealGain;
    static float mSquealPitch;

    static bool LoadOgg(const char* filepath, SoundBuffer* outBuf);
    static bool LoadAudioFile(const char* baseNameWithoutExt, SoundBuffer* outBuf);

#if defined(__PSP__)
    static int mChannelEngine;
    static int mChannelSFX;
    static int mAudioThreadId;
    static volatile bool mAudioRunning;
    static int AudioThread(SceSize args, void* argp);
#else
    static SDL_AudioDeviceID mAudioDevice;
    static void AudioCallback(void* userdata, Uint8* stream, int len);
#endif
};

#endif // HCR_AUDIO_ENGINE_H
