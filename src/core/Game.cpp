#include "Game.h"
#include "Config.h"
#include "graphics/ParticleSystem.h"
#include <math.h>
#include <stdio.h>
#include <stdarg.h>

#ifndef GIT_SHA
#define GIT_SHA "unknown"
#endif

#if defined(__PSP__)
#include <psprtc.h>
static u64 sTotalStepTicks = 0;
static int sStepCount = 0;
static u32 sBootStartUs = 0;
#endif

static bool sBenchmarkMode = false;
static float sElectricOverheatTimerEst = 0.0f;
static float sElectricOverheatBlinkAccum = 0.0f;
static FILE* gLogFile = NULL;
static void HCR_Log(const char* fmt, ...) {
    if (!gLogFile) {
        gLogFile = fopen("hcr_log.txt", "w");
    }
    if (gLogFile) {
        va_list args;
        va_start(args, fmt);
        vfprintf(gLogFile, fmt, args);
        va_end(args);
        fprintf(gLogFile, "\n");
        fflush(gLogFile);
    }
}

static uint64_t FNV1a_64(const void* data, size_t numBytes) {
    const uint8_t* ptr = (const uint8_t*)data;
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < numBytes; ++i) {
        hash ^= ptr[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

static void RunHeightfieldHashBenchmark() {
    const int NUM_HASH_POINTS = 4001; // 2000m / 0.5m + 1
    float* heightBuffer = (float*)malloc(NUM_HASH_POINTS * sizeof(float));
    if (!heightBuffer) return;

    b2World dummyWorld(b2Vec2(0.0f, -10.0f));
    const char* stageNames[STAGE_COUNT] = {
        "Countryside", "Desert", "Arctic", "Moon",
        "Highway", "Cave", "Mars", "Forest",
        "Mountain", "Mudpool",
        "Xmas", "AlienPlanet", "ArcticCave", "Volcano",
        "Beach", "Rollercoaster", "Night", "Rooftops",
        "Haunted", "Northpole"
    };

    const uint64_t EXPECTED_STAGE_HASHES[STAGE_COUNT] = {
        0xdeede44a9dae6965ULL, // 0: Countryside
        0xa685d35cdca7413dULL, // 1: Desert
        0x909d1295410fad02ULL, // 2: Arctic (1:1 0x14936c domain warp + 2.5f clamp)
        0x1f551f8d0698a4cfULL, // 3: Moon
        0x80b39bf5bb93b863ULL, // 4: Highway
        0xb879120db98787d9ULL, // 5: Cave (1:1 0x148b25 difficulty clamp 2.5)
        0xbaf64507ac4ff128ULL, // 6: Mars
        0x27500954c10c8438ULL, // 7: Forest
        0xe1bc138992363747ULL, // 8: Mountain
        0xc94ce23642f1f046ULL, // 9: Mudpool
        0x5440b87b17c5cbc0ULL, // 10: Xmas
        0x9d1725c2bfae7a97ULL, // 11: AlienPlanet
        0x6651fd9bcc9fad4aULL, // 12: ArcticCave
        0x200faae64dbf530eULL, // 13: Volcano
        0x0e05daaea92a48d1ULL, // 14: Beach
        0xb7fd75ffed5aa25dULL, // 15: Rollercoaster
        0x3a64fecfe2343314ULL, // 16: Night
        0x332e7c57faadd5f5ULL, // 17: Rooftops
        0xd691c668a03a8651ULL, // 18: Haunted
        0x482ff127244d11eeULL  // 19: Northpole
    };

    FILE* hf = fopen("heightfield_hashes_psp.txt", "w");
    if (!hf) hf = fopen("ms0:/PSP/GAME/HCR/heightfield_hashes_psp.txt", "w");

    if (hf) {
        fprintf(hf, "=== PSP Heightfield Hashes (4001 pts, 0-2000m, step 0.5m) ===\n");
    }

    for (int s = 0; s < STAGE_COUNT; ++s) {
        Terrain terrain(&dummyWorld, (StageType)s);
        for (int i = 0; i < NUM_HASH_POINTS; ++i) {
            float x = (float)i * 0.5f;
            heightBuffer[i] = terrain.GetHeightAtX(x);
        }
        uint64_t hash = FNV1a_64(heightBuffer, NUM_HASH_POINTS * sizeof(float));
        bool match = (hash == EXPECTED_STAGE_HASHES[s]);
        printf("[HASH] Stage %-13s (4001 pts) -> FNV-1a: 0x%016llx (match=%s)\n",
               stageNames[s], (unsigned long long)hash, match ? "YES" : "NO");
        HCR_Log("[HASH] Stage %-13s (4001 pts) -> FNV-1a: 0x%016llx (match=%s)",
                stageNames[s], (unsigned long long)hash, match ? "YES" : "NO");
        if (hf) {
            fprintf(hf, "%s=0x%016llx (match=%s)\n", stageNames[s], (unsigned long long)hash, match ? "YES" : "NO");
        }
    }
    if (hf) fclose(hf);
    free(heightBuffer);
}

Game::Game()
    : mState(STATE_GARAGE), mCurrentStage(0), mCurrentVehicle(0),
      mGarageTab(0), mSelectedUpgradeSlot(0), mPauseMenuIndex(0), mGameOverCursor(0),
      mPhysics(NULL), mTerrain(NULL), mCar(NULL),
      mSessionCoins(0), mRaceCollectedCoins(0), mRaceTrickBonusCoins(0),
      mRaceDistanceBonusCoins(0),
      mStageGoalLevel(0), mStageGoalDist(0), mStageGoalReward(0), mStageGoalCompleted(false),
      mDistanceBonusPaid(0), mDistanceBonusPending(0),
      mGameOverBonusDelay(1.0f), mGameOverBonusTick(0.0f),
      mRaceTime(0.0f),
      mStuntCountAirTime(0), mStuntCountFlip(0), mStuntCountBackflip(0), mStuntCountNeckFlip(0),
      mIsNewRecord(false),
      mMaxDistance(0.0f), mGameOverReasonDriverDown(false), mResultsCommitted(false),
      mStuntTimer(0.0f), mStuntName(NULL), mStuntCoins(0),
      mMilestoneTimer(0.0f), mMilestoneCoins(0),
      mOutOfFuelStopTimer(0.0f), mOutOfFuelFallbackTimer(0.0f), mGameOverTimer(0.0f),
      mThrusterSfxTimer(0.0f), mSplashSfxTimer(0.0f), mCrashSfxTimer(0.0f),
      mSirenTimer(0.0f), mSirenDebounceTimer(0.0f), mLowFuelBeepTimer(0.0f), mCoinSfxCooldown(0.0f), mWasOverheated(false),
      mHudRpmSmooth(0.0f), mHudBoostSmooth(0.0f), mHudTime(0.0f),
      mCameraX(0.0f), mCameraY(0.0f), mCameraZoom(1.0f),
      mLastTime(0.0), mAccumulator(0.0f), mRenderAlpha(1.0f),
      mSplashTimer(0.0f), mSplashSkipping(false), mFadeAlpha(0.0f) {
}

extern FILE* gLogFile;
Game::~Game() {
    EndRace();
    AudioEngine::Shutdown();
    if (gLogFile) {
        fclose(gLogFile);
        gLogFile = NULL;
    }
}

#if defined(__PSP__)
static float sAssetLoadTimeUI = 0.0f;
static float sAssetLoadTimeTerrain = 0.0f;
static float sAssetLoadTimeCar = 0.0f;
#endif

void Game::LoadStagePreview() {
    for (int i = 0; i < 3; ++i) mTexStageCarousel[i].Destroy();
    if (Config::StageCount <= 0) return;

    int indices[3] = {
        ((mCurrentStage - 1) % Config::StageCount + Config::StageCount) % Config::StageCount,
        ((mCurrentStage) % Config::StageCount + Config::StageCount) % Config::StageCount,
        ((mCurrentStage + 1) % Config::StageCount + Config::StageCount) % Config::StageCount
    };
    for (int i = 0; i < 3; ++i) {
        const char* id = Config::Stages[indices[i]].id;
        const char* iconId = id;
        if (strcmp(id, "mountain") == 0) iconId = "cliffs";
        else if (strcmp(id, "mudpool") == 0) iconId = "mud";

        char path[128];
        snprintf(path, sizeof(path), "assets/lowres-stage-icon-%s.png", iconId);
        if (!mTexStageCarousel[i].LoadPNG(path)) {
            snprintf(path, sizeof(path), "assets/lowres-stage-icon-%s.png", id);
            mTexStageCarousel[i].LoadPNG(path);
        }
    }
}

void Game::LoadVehiclePreview() {
    for (int i = 0; i < 3; ++i) mTexVehicleCarousel[i].Destroy();
    if (Config::VehicleCount <= 0) return;

    int indices[3] = {
        ((mCurrentVehicle - 1) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount,
        ((mCurrentVehicle) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount,
        ((mCurrentVehicle + 1) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount
    };
    for (int i = 0; i < 3; ++i) {
        const VehicleConfig* vConfig = Config::GetVehicle(indices[i]);
        const char* prevPath = (vConfig && vConfig->preview_texture[0]) ? vConfig->preview_texture :
                               ((vConfig && vConfig->body_texture[0]) ? vConfig->body_texture : "assets/Car.png");
        mTexVehicleCarousel[i].LoadPNG(prevPath);
    }
}

bool Game::CanStartRace() const {
    if (mCurrentStage < 0 || mCurrentStage >= Config::StageCount) return false;
    if (mCurrentVehicle < 0 || mCurrentVehicle >= Config::VehicleCount) return false;
    uint32_t sHash = PlayerInfo::HashId(Config::Stages[mCurrentStage].id);
    if (!PlayerInfo::IsStageUnlocked(sHash)) return false;
    uint32_t vHash = PlayerInfo::HashId(Config::Vehicles[mCurrentVehicle].id);
    if (!PlayerInfo::IsVehicleUnlocked(vHash)) return false;
    return true;
}

void Game::FlushPendingSave() {
    if (PlayerInfo::IsDirty()) {
        PlayerInfo::Save();
    }
}

void Game::FlushPendingDistanceBonus() {
    if (mDistanceBonusPending > 0) {
        int rem = mDistanceBonusPending;
        mDistanceBonusPending = 0;
        mDistanceBonusPaid += rem;
        mRaceDistanceBonusCoins += rem;
        mSessionCoins += rem;
        if (mResultsCommitted) {
            PlayerInfo::AddCoins(rem);
        }
    }
}

void Game::UpdateGameOverBonusTick(float dt) {
    if (dt <= 0.0f || mDistanceBonusPending <= 0) return;
    if (mGameOverBonusDelay > 0.0f) {
        mGameOverBonusDelay -= dt;
        if (mGameOverBonusDelay > 0.0f) return;
        // Carry over negative remainder into tick timer
        dt = -mGameOverBonusDelay;
        mGameOverBonusDelay = 0.0f;
    }
    const float kTickInterval = 1.0f / 12.0f; // 0.083333s @ 0x7fa05
    mGameOverBonusTick += dt;
    while (mGameOverBonusTick >= kTickInterval && mDistanceBonusPending > 0) {
        mGameOverBonusTick -= kTickInterval;
        int chunk = (mDistanceBonusPending > 500) ? 500 : mDistanceBonusPending;
        mDistanceBonusPending -= chunk;
        mDistanceBonusPaid += chunk;
        mRaceDistanceBonusCoins += chunk;
        mSessionCoins += chunk;
        if (mResultsCommitted) {
            PlayerInfo::AddCoins(chunk);
        }
        if (mCoinSfxCooldown <= 0.0f) {
            AudioEngine::PlaySFXVolPitch(SFX_COIN, 0.35f, 1.0f);
            mCoinSfxCooldown = 0.1f;
        }
    }
}

void Game::CommitRaceResults(bool flushSave) {
    if (!mResultsCommitted) {
        // Note: if CommitRaceResults is called from Pause/Garage/Restart, flush pending milestone bonus immediately
        if (mState != STATE_GAMEOVER) {
            FlushPendingDistanceBonus();
        }
        mResultsCommitted = true;
        PlayerInfo::AddCoins(mSessionCoins);
        mIsNewRecord = false;
        if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
            uint32_t stageHash = PlayerInfo::HashId(Config::Stages[mCurrentStage].id);
            int curBest = PlayerInfo::GetStageRecord(stageHash);
            if ((int)mMaxDistance > curBest) {
                mIsNewRecord = true;
                PlayerInfo::SetStageRecord(stageHash, (int)mMaxDistance);
            }
            if (mCurrentStage < STAGE_COUNT && (int)mMaxDistance > PlayerInfo::HighScores[mCurrentStage]) {
                PlayerInfo::HighScores[mCurrentStage] = (int)mMaxDistance;
            }
        }
    } else {
        FlushPendingDistanceBonus();
    }
    if (flushSave) {
        FlushPendingSave();
    }
}

bool Game::Init() {
#if defined(__PSP__)
    sBootStartUs = sceKernelGetSystemTimeLow();
#endif
    HCR_Log("[BOOT] sha=%s date=%s %s", GIT_SHA, __DATE__, __TIME__);
    PlayerInfo::Load();
    AudioEngine::Init();

#if defined(__PSP__)
    u32 t0 = sceKernelGetSystemTimeLow();
#endif

    if (!mFont.Load("assets/fonts/gamefont.fnt", "assets/fonts/gamefont_0.png")) {
        mFont.Load("assets/fonts/gamefont_lowres.fnt", "assets/fonts/gamefont_lowres_0.png");
    }

    mTexCoinIcon.LoadPNG("assets/coin-icon.png");
    mTexFuelIcon.LoadPNG("assets/fuel-icon.png");
    mTexFuelWarning.LoadPNG("assets/fuel-warning.png");
    mTexProgressBg.LoadPNG("assets/progressbar-bg.png");
    mTexProgressBar.LoadPNG("assets/progressbar.png");
    mTexMeterRpm.LoadPNG("assets/meter-rpm.png");
    mTexMeterBoost.LoadPNG("assets/meter-boost.png");
    mTexMeterOverheat.LoadPNG("assets/meter-overheat.png");
    mTexMeterOverheatElectric.LoadPNG("assets/meter-overheat-electric.png");
    mTexMeterNeedle.LoadPNG("assets/meter-needle.png");
    mTexPedalGas.LoadPNG("assets/pedal-gas-normal.png");
    mTexPedalGasPressed.LoadPNG("assets/pedal-gas-pressed.png");
    mTexPedalBrake.LoadPNG("assets/pedal-brake-normal.png");
    mTexPedalBrakePressed.LoadPNG("assets/pedal-brake-pressed.png");

    mTexUpgEngine.LoadPNG("assets/MainMenuUpgradeEngine.png");
    mTexUpgSusp.LoadPNG("assets/MainMenuUpgradeSuspension.png");
    mTexUpgTires.LoadPNG("assets/MainMenuUpgradeTires.png");
    mTexUpgAWD.LoadPNG("assets/MainMenuUpgradeAWD.png");
    mTexUpgFuel.LoadPNG("assets/MainMenuUpgradeFuel.png");
    mTexUpgAir.LoadPNG("assets/MainMenuUpgradeBikeRotation.png");
    mTexUpgDownforce.LoadPNG("assets/MainMenuUpgradeDownforce.png");
    mTexUpgBoost.LoadPNG("assets/MainMenuUpgradeBoost.png");
    mTexUpgRollCage.LoadPNG("assets/MainMenuUpgradeRollCage.png");
    mTexUpgThruster.LoadPNG("assets/MainMenuUpgradeThruster.png");
    mTexUpgBatteryCar.LoadPNG("assets/MainMenuUpgradeBatteryCar.png");
    mTexUpgTiresSize.LoadPNG("assets/MainMenuUpgradeTiresSize.png");
    mTexUpgBattery.LoadPNG("assets/MainMenuUpgradeBattery.png");
    mTexUpgScrew.LoadPNG("assets/MainMenuUpgradeScrew.png");

    mTexMenuTitlebar.LoadPNG("assets/menu-titlebar.png");
    mTexButtonSmall.LoadPNG("assets/button-small.png");
    mTexButtonSmallBlue.LoadPNG("assets/button-small-blue.png");
    mTexWideButtonBg.LoadPNG("assets/wide-button-bg.png");
    mTexWideButtonBgFocus.LoadPNG("assets/wide-button-bg_focus.png");
    mTexIconPrevious.LoadPNG("assets/icon-previous.png");
    mTexIconNext.LoadPNG("assets/icon-next.png");
    mTexIconStart.LoadPNG("assets/icon-start.png");
    mTexIconLock.LoadPNG("assets/icon-lock.png");
    mTexStar.LoadPNG("assets/star.png");
    mTexUpgradeItemBg.LoadPNG("assets/upgrade-item-bg.png");
    mTexUpgradeLevelBg.LoadPNG("assets/upgrade-level-bg.png");
    mTexUpgradeArrow.LoadPNG("assets/upgrade-arrow.png");
    mTexUIIconCircle.LoadPNG("assets/ui-icon-circle.png");
    mTexUIPspIcons.LoadPNG("assets/ui-psp-icons.png");
    mTexUIRoundFill.LoadPNG("assets/ui-round-fill.png");
    mTexUIRoundBorder.LoadPNG("assets/ui-round-border.png");

    mTexButtonBg.LoadPNG("assets/button-bg.png");
    mTexBtnMusicEnabled.LoadPNG("assets/button-music-enabled.png");
    mTexBtnMusicDisabled.LoadPNG("assets/button-music-disabled.png");
    mTexBtnSoundEnabled.LoadPNG("assets/button-sound-enabled.png");
    mTexBtnSoundDisabled.LoadPNG("assets/button-sound-disabled.png");
    mTexSliderBg.LoadPNG("assets/slider-background.png");
    mTexSliderProgress.LoadPNG("assets/slider-progress.png");
    mTexSliderThumb.LoadPNG("assets/slider-thumb.png");
    mTexIconRestart.LoadPNG("assets/icon-restart.png");
    mTexUIIconRestart.LoadPNG("assets/ui-icon-restart.png");
    mTexGameLogo.LoadPNG("assets/game-logo-HD.png");

    // Sync active selection with Config
    uint32_t selStage = PlayerInfo::GetSelectedStageIdHash();
    for (int i = 0; i < Config::StageCount; ++i) {
        if (PlayerInfo::HashId(Config::Stages[i].id) == selStage) {
            mCurrentStage = i;
            break;
        }
    }
    uint32_t selVeh = PlayerInfo::GetSelectedVehicleIdHash();
    for (int i = 0; i < Config::VehicleCount; ++i) {
        if (PlayerInfo::HashId(Config::Vehicles[i].id) == selVeh) {
            mCurrentVehicle = i;
            break;
        }
    }

    LoadStagePreview();
    LoadVehiclePreview();

    {
        size_t garageBytes =
            mTexMenuTitlebar.GetDataSize() +
            mTexButtonSmall.GetDataSize() +
            mTexButtonSmallBlue.GetDataSize() +
            mTexWideButtonBg.GetDataSize() +
            mTexWideButtonBgFocus.GetDataSize() +
            mTexIconPrevious.GetDataSize() +
            mTexIconNext.GetDataSize() +
            mTexIconStart.GetDataSize() +
            mTexIconLock.GetDataSize() +
            mTexStar.GetDataSize() +
            mTexCoinIcon.GetDataSize() +
            mTexUpgradeItemBg.GetDataSize() +
            mTexUpgradeLevelBg.GetDataSize() +
            mTexUpgradeArrow.GetDataSize() +
            mTexUpgEngine.GetDataSize() +
            mTexUpgSusp.GetDataSize() +
            mTexUpgTires.GetDataSize() +
            mTexUpgAWD.GetDataSize() +
            mTexUpgFuel.GetDataSize() +
            mTexUpgAir.GetDataSize() +
            mTexUpgDownforce.GetDataSize() +
            mTexUpgBoost.GetDataSize() +
            mTexUpgRollCage.GetDataSize() +
            mTexUpgThruster.GetDataSize() +
            mTexStageCarousel[0].GetDataSize() + mTexStageCarousel[1].GetDataSize() + mTexStageCarousel[2].GetDataSize() +
            mTexVehicleCarousel[0].GetDataSize() + mTexVehicleCarousel[1].GetDataSize() + mTexVehicleCarousel[2].GetDataSize();
        printf("[GARAGE_RAM] Garage UI textures total = %u bytes (%.1f KB)\n",
               (unsigned int)garageBytes, (double)garageBytes / 1024.0);

        size_t overlayBytes =
            mTexButtonBg.GetDataSize() +
            mTexBtnMusicEnabled.GetDataSize() +
            mTexBtnMusicDisabled.GetDataSize() +
            mTexBtnSoundEnabled.GetDataSize() +
            mTexBtnSoundDisabled.GetDataSize() +
            mTexSliderBg.GetDataSize() +
            mTexSliderProgress.GetDataSize() +
            mTexSliderThumb.GetDataSize() +
            mTexIconRestart.GetDataSize();
        printf("[OVERLAY_RAM] Added overlay UI textures total = %u bytes (%.1f KB)\n",
               (unsigned int)overlayBytes, (double)overlayBytes / 1024.0);
    }

#if defined(__PSP__)
    u32 t1 = sceKernelGetSystemTimeLow();
    sAssetLoadTimeUI = (float)(t1 - t0) / 1000.0f;
    printf("[PERF_ASSETS] Game::Init UI textures loaded in %u us (%.2f ms)\n", (unsigned int)(t1 - t0), sAssetLoadTimeUI);
    HCR_Log("[PERF_ASSETS] Game::Init UI textures loaded in %u us (%.2f ms)", (unsigned int)(t1 - t0), sAssetLoadTimeUI);
#endif

    mState = STATE_SPLASH;
    mSplashTimer = 0.0f;
    mSplashSkipping = false;
    mFadeAlpha = 1.0f;
    AudioEngine::PlayMusic("assets/audio/bgmusic00.ogg");
    return true;
}

void Game::StartRace() {
    if (!CanStartRace()) {
        AudioEngine::PlaySFX(SFX_CLICK);
        return;
    }
    HCR_Log("StartRace: begin");
    mTexGameLogo.Free();
    EndRace();

    HCR_Log("StartRace: creating PhysicsWorld");
    float grav = (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) ? Config::Stages[mCurrentStage].gravity : Config::Stages[0].gravity;
    mPhysics = new PhysicsWorld(grav, this);

    HCR_Log("StartRace: creating Terrain");
#if defined(__PSP__)
    u32 tc0 = sceKernelGetSystemTimeLow();
#endif
    mTerrain = new Terrain(mPhysics->GetWorld(), (StageType)mCurrentStage);
#if defined(__PSP__)
    u32 tc1 = sceKernelGetSystemTimeLow();
    sAssetLoadTimeTerrain = (float)(tc1 - tc0) / 1000.0f;
    HCR_Log("[PERF_ASSETS] Terrain loaded in %u us (%.2f ms)", (unsigned int)(tc1 - tc0), sAssetLoadTimeTerrain);
#endif
    mPhysics->SetTerrain(mTerrain);
    if (mTerrain) {
        const StageConfig* sc = mTerrain->GetStageConfig();
        if (sc) {
            mTerrain->SetBestDistance((float)PlayerInfo::GetStageRecord(PlayerInfo::HashId(sc->id)));
        }
        mStageParallax.LoadForStage(mCurrentStage, sc, mTerrain->GetStgParallax(), mTerrain->GetStgParallaxCount());
    }

    HCR_Log("StartRace: creating PlayerCar");
#if defined(__PSP__)
    u32 tp0 = sceKernelGetSystemTimeLow();
#endif
    const VehicleConfig* vConfig = Config::GetVehicle(mCurrentVehicle);
    if (mTerrain) {
        mTerrain->SetVehicleId(vConfig ? vConfig->id : "jeep");
    }

    // Calculate safe spawn height based on ground height, wheel radius and offsets (BUG-014)
    float rR = (vConfig && vConfig->rear_wheel_radius > 0.0f) ? vConfig->rear_wheel_radius : (vConfig ? vConfig->wheel_radius : 0.40f);
    float rF = (vConfig && vConfig->front_wheel_radius > 0.0f) ? vConfig->front_wheel_radius : (vConfig ? vConfig->wheel_radius : 0.40f);
    float offYR = vConfig ? vConfig->rear_wheel_offset[1] : -0.50f;
    float offYF = vConfig ? vConfig->front_wheel_offset[1] : -0.50f;

    float groundH = mTerrain ? mTerrain->GetHeightAtX(0.0f) : 0.0f;
    if (mTerrain && vConfig) {
        // Keep the h(0) clearance as a minimum. Wide vehicles can span a rise.
        const float rearEdge = vConfig->rear_wheel_offset[0] - rR;
        const float frontEdge = vConfig->front_wheel_offset[0] + rF;
        groundH = fmaxf(groundH, fmaxf(mTerrain->GetHeightAtX(rearEdge),
                                      mTerrain->GetHeightAtX(frontEdge)));
        for (float x = ceilf(rearEdge / CHUNK_STEP_METERS) * CHUNK_STEP_METERS;
             x < frontEdge; x += CHUNK_STEP_METERS) {
            groundH = fmaxf(groundH, mTerrain->GetHeightAtX(x));
        }
    }
    float startY = groundH + fmaxf(rR + fabsf(offYR), rF + fabsf(offYF)) + 0.25f;

    if (mTerrain && mTerrain->HasCeiling()) {
        float ceilH = mTerrain->GetCeilingHeightAtX(0.0f);
        if (vConfig) {
            const float rearEdge = vConfig->rear_wheel_offset[0] - rR;
            const float frontEdge = vConfig->front_wheel_offset[0] + rF;
            ceilH = fminf(ceilH, fminf(mTerrain->GetCeilingHeightAtX(rearEdge),
                                       mTerrain->GetCeilingHeightAtX(frontEdge)));
            for (float x = ceilf(rearEdge / CHUNK_STEP_METERS) * CHUNK_STEP_METERS;
                 x < frontEdge; x += CHUNK_STEP_METERS) {
                ceilH = fminf(ceilH, mTerrain->GetCeilingHeightAtX(x));
            }
        }
        float headOffY = vConfig ? vConfig->driver_head_offset[1] : 0.50f;
        float headR = vConfig ? vConfig->driver_head_radius : 0.24f;
        float maxAllowedY = ceilH - headOffY - headR - 0.5f;
        if (startY > maxAllowedY) {
            startY = maxAllowedY;
        }
    }
    b2Vec2 startPos(0.0f, startY);

    uint32_t vHash = PlayerInfo::HashId(vConfig ? vConfig->id : "jeep");
    SavedVehicleEntry* vEntry = PlayerInfo::GetVehicleEntry(vHash);
    int storedEng  = vEntry ? vEntry->levelEngine : PlayerInfo::EngineLevel;
    int storedSusp = vEntry ? vEntry->levelSuspension : PlayerInfo::SuspensionLevel;
    int storedTire = vEntry ? vEntry->levelTires : PlayerInfo::TiresLevel;
    int storedAwd  = vEntry ? vEntry->level4th : PlayerInfo::AWDLevel;
    int maxEng  = Config::GetVehicleMaxUpgradeLevel(vConfig, 0);
    int maxSusp = Config::GetVehicleMaxUpgradeLevel(vConfig, 1);
    int maxTire = Config::GetVehicleMaxUpgradeLevel(vConfig, 2);
    int maxAwd  = Config::GetVehicleMaxUpgradeLevel(vConfig, 3);
    int eng  = (storedEng + 1 > maxEng) ? maxEng : ((storedEng < 0) ? 1 : (storedEng + 1));
    int susp = (storedSusp + 1 > maxSusp) ? maxSusp : ((storedSusp < 0) ? 1 : (storedSusp + 1));
    int tire = (storedTire + 1 > maxTire) ? maxTire : ((storedTire < 0) ? 1 : (storedTire + 1));
    int awd  = (storedAwd + 1 > maxAwd) ? maxAwd : ((storedAwd < 0) ? 1 : (storedAwd + 1));

#if defined(__PSP__)
    sTotalStepTicks = 0;
    sStepCount = 0;
#endif
    mCar = new PlayerCar(mPhysics->GetWorld(), startPos, eng, susp, tire, awd, vConfig, mTerrain);
#if defined(__PSP__)
    u32 tp1 = sceKernelGetSystemTimeLow();
    sAssetLoadTimeCar = (float)(tp1 - tp0) / 1000.0f;
    HCR_Log("[PERF_ASSETS] PlayerCar loaded in %u us (%.2f ms)", (unsigned int)(tp1 - tp0), sAssetLoadTimeCar);
#endif

    mSessionCoins = 0;
    mRaceCollectedCoins = 0;
    mRaceTrickBonusCoins = 0;
    mRaceDistanceBonusCoins = 0;
    mStageGoalLevel = 0;
    mStageGoalDist = 0;
    mStageGoalReward = 0;
    mStageGoalCompleted = false;
    mDistanceBonusPaid = 0;
    mDistanceBonusPending = 0;
    mGameOverBonusDelay = 1.0f;
    mGameOverBonusTick = 0.0f;
    mRaceTime = 0.0f;
    mStuntCountAirTime = 0;
    mStuntCountFlip = 0;
    mStuntCountBackflip = 0;
    mStuntCountNeckFlip = 0;
    if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
        const StageConfig* stCfg = &Config::Stages[mCurrentStage];
        mStageGoalLevel = PlayerInfo::GetStageMilestoneLevel(stCfg->id);
        mStageGoalDist = Config::GetGoalDistance(stCfg, mStageGoalLevel);
        mStageGoalReward = Config::GetGoalReward(stCfg, mStageGoalLevel);
    }
    mIsNewRecord = false;
    mResultsCommitted = false;
    mMaxDistance = 0.0f;
    mPauseMenuIndex = 0;
    mGameOverCursor = 0;
    mStuntTimer = 0.0f;
    mStuntName = NULL;
    mStuntCoins = 0;
    mMilestoneTimer = 0.0f;
    mMilestoneBannerBuf[0] = '\0';
    mMilestoneCoins = 0;
    mOutOfFuelStopTimer = 0.0f;
    mOutOfFuelFallbackTimer = 0.0f;
    mGameOverTimer = 0.0f;
    mThrusterSfxTimer = 0.0f;
    mSplashSfxTimer = 0.0f;
    mCrashSfxTimer = 0.0f;
    mSirenTimer = 0.0f;
    mSirenDebounceTimer = 0.0f;
    mLowFuelBeepTimer = 0.0f;
    mCoinSfxCooldown = 0.0f;
    mWasOverheated = false;
    sElectricOverheatTimerEst = 0.0f;
    sElectricOverheatBlinkAccum = 0.0f;
    mHudRpmSmooth = 0.0f;
    mHudBoostSmooth = 0.0f;
    mHudTime = 0.0f;
    mCameraX = 0.0f;
    mCameraY = startY;
    mCameraZoom = Config::Physics.zoom_base;
    mLastTime = System::GetTimeSeconds();
    mAccumulator = 0.0f;
    mRenderAlpha = 1.0f;
    mFadeAlpha = 1.0f;
    mState = STATE_PLAYING;

    ParticleSystem::Init();
    ParticleSystem::Reset();

    AudioEngine::LoadVehicleEngine(vConfig ? vConfig->id : "jeep");

    const char* fIconPath = "assets/fuel-icon.png";
    if (vConfig && (strcmp(vConfig->id, "onewheeler") == 0 || strcmp(vConfig->id, "electric") == 0)) {
        fIconPath = "assets/fuel-icon-battery.png";
    }
    if (!mTexFuelIcon.LoadPNG(fIconPath) && strcmp(fIconPath, "assets/fuel-icon.png") != 0) {
        mTexFuelIcon.LoadPNG("assets/fuel-icon.png");
    }

    // Start stage music streaming (T-132)
    if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
        const char* stageMusic = Config::Stages[mCurrentStage].music;
        if (stageMusic && stageMusic[0] != '\0') {
            AudioEngine::PlayMusic(stageMusic);
        }
    }

    AudioEngine::PlaySFX(SFX_CLICK);
    HCR_Log("StartRace: complete, state = STATE_PLAYING");
}

void Game::EndRace() {
    AudioEngine::StopMusic();
    AudioEngine::StopSiren();
    AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
    AudioEngine::StopAllSFX();
    AudioEngine::UpdateEngineSound(0.0f, false);
    AudioEngine::UpdateTurboSound(0.0f, false);
    mAccumulator = 0.0f;
    mMilestoneTimer = 0.0f;
    mMilestoneCoins = 0;
    mThrusterSfxTimer = 0.0f;
    mSplashSfxTimer = 0.0f;
    mCrashSfxTimer = 0.0f;
    mSirenTimer = 0.0f;
    mSirenDebounceTimer = 0.0f;
    mLowFuelBeepTimer = 0.0f;
    mCoinSfxCooldown = 0.0f;
    mWasOverheated = false;
    sElectricOverheatTimerEst = 0.0f;
    sElectricOverheatBlinkAccum = 0.0f;
    ParticleSystem::Reset();
    mStageParallax.Reset();

    if (mCar) {
        delete mCar;
        mCar = NULL;
    }
    if (mTerrain) {
        delete mTerrain;
        mTerrain = NULL;
    }
    if (mPhysics) {
        delete mPhysics;
        mPhysics = NULL;
    }
}

void Game::OnDriverDown() {
    if (mState == STATE_PLAYING) {
        mGameOverReasonDriverDown = true;
        mGameOverTimer = 0.0f;
        mAccumulator = 0.0f;
        mRenderAlpha = 1.0f;
        if (mCar) mCar->Kill();
        AudioEngine::PlaySFX(SFX_BONE_CRACK);
        mGameOverCursor = 0;
        mState = STATE_GAMEOVER;
        CommitRaceResults(false);
    }
}

void Game::OnCoinCollected(int value) {
    if (mState != STATE_PLAYING) return;
    float mult = mTerrain ? mTerrain->GetCoinMultiplier() : 1.0f;
    int earned = (int)(value * mult);
    mRaceCollectedCoins += earned;
    mSessionCoins += earned;
    if (mCoinSfxCooldown <= 0.0f) {
        AudioEngine::PlaySFXVolPitch((mCurrentStage == STAGE_XMAS) ? SFX_COIN_HOLIDAY : SFX_COIN, 0.35f, 1.0f);
        mCoinSfxCooldown = 0.1f; // Exact libgame_x86.so @ 0x7382b..0x738b8
    }
    if (mCar && mCar->GetConfig()) {
        if (strcmp(mCar->GetConfig()->id, "policecar") == 0) {
            if (mSirenDebounceTimer <= 0.0f && mCar->IsEmergencyLampIntact()) {
                mSirenTimer = 2.85f;
                mSirenDebounceTimer = 0.5f;
                mCar->SetSirenActive(true);
                AudioEngine::StartSiren(false);
            }
        } else if (strcmp(mCar->GetConfig()->id, "ambulance") == 0) {
            if (mSirenDebounceTimer <= 0.0f && mCar->IsEmergencyLampIntact()) {
                mSirenTimer = 5.0f;
                mSirenDebounceTimer = 0.5f;
                mCar->SetSirenActive(true);
                AudioEngine::StartSiren(true);
            }
        }
    }
}

void Game::OnFuelCollected() {
    if (mState != STATE_PLAYING) return;
    if (mCar) {
        float maxF = mCar->GetMaxFuel();
        if (maxF <= 0.0f) maxF = Config::Physics.max_fuel;
        mCar->AddFuel(maxF);
    }
    mLowFuelBeepTimer = 0.0f;
    if (mCar && mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "policecar") == 0) {
        if (mSirenDebounceTimer <= 0.0f && mCar->IsEmergencyLampIntact()) {
            mSirenTimer = 2.85f;
            mSirenDebounceTimer = 0.5f;
            mCar->SetSirenActive(true);
            AudioEngine::StartSiren(false);
        }
    } else if (mCar && mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "ambulance") == 0) {
        if (mSirenDebounceTimer <= 0.0f && mCar->IsEmergencyLampIntact()) {
            mSirenTimer = 5.0f;
            mSirenDebounceTimer = 0.5f;
            mCar->SetSirenActive(true);
            AudioEngine::StartSiren(true);
        }
    } else {
        AudioEngine::PlaySFX(SFX_REFUEL);
    }
}

void Game::OnChassisImpact(float normalImpulse, const b2Vec2& worldPoint) {
    if (mCar && mState == STATE_PLAYING) {
        mCar->OnImpact(normalImpulse, worldPoint);
        if (normalImpulse >= 7.5f && mCrashSfxTimer <= 0.0f) {
            AudioEngine::PlaySFX((normalImpulse >= 12.0f) ? SFX_CRASH2 : SFX_CRASH);
            mCrashSfxTimer = 0.25f;
        }
    }
}

void Game::OnBodyImpact(b2Body* body, float normalImpulse, const b2Vec2& worldPoint) {
    if (mCar && mState == STATE_PLAYING) {
        mCar->OnBodyImpact(body, normalImpulse, worldPoint);
    }
}

void Game::Run() {
#if defined(__PSP__)
    bool firstGarageFrame = true;
#endif
    mLastTime = System::GetTimeSeconds();
    mAccumulator = 0.0f;

    while (System::IsRunning()) {
        double currentTime = System::GetTimeSeconds();
        float frameTime = (float)(currentTime - mLastTime);
        mLastTime = currentTime;

        System::PollInput();

        switch (mState) {
            case STATE_SPLASH:
                mAccumulator = 0.0f;
                UpdateSplash(frameTime);
                break;
            case STATE_GARAGE:
                mAccumulator = 0.0f;
                UpdateGarage();
                break;
            case STATE_PLAYING:
                UpdatePlaying(frameTime);
                break;
            case STATE_PAUSE:
                mAccumulator = 0.0f;
                UpdatePause();
                break;
            case STATE_GAMEOVER:
                UpdateGameOver(frameTime);
                break;
        }

        if (mState != STATE_SPLASH && mFadeAlpha > 0.0f) {
            float fadeDt = frameTime;
            if (fadeDt < 0.0f) fadeDt = 0.0f;
            if (fadeDt > 0.05f) fadeDt = 0.05f;
            mFadeAlpha -= 3.5f * fadeDt;
            if (mFadeAlpha < 0.0f) mFadeAlpha = 0.0f;
        }

        System::BeginFrame();

        switch (mState) {
            case STATE_SPLASH:
                RenderSplash();
                break;
            case STATE_GARAGE:
                RenderGarage();
                break;
            case STATE_PLAYING:
                RenderPlaying();
                break;
            case STATE_PAUSE:
                RenderPause();
                break;
            case STATE_GAMEOVER:
                RenderGameOver();
                break;
        }

        RenderFadeOverlay();
        Renderer2D::EndFrame();
        System::EndFrame();
#if defined(__PSP__)
        if (firstGarageFrame && mState == STATE_GARAGE) {
            firstGarageFrame = false;
            HCR_Log("[BOOT] garage_ready_us=%u", (unsigned int)(sceKernelGetSystemTimeLow() - sBootStartUs));
        }
#endif
    }
    FlushPendingSave();
}

void Game::UpdateSplash(float frameTime) {
    AudioEngine::UpdateMusicStream();
    float dt = frameTime;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;

    mSplashTimer += dt;

    // Wait on splash screen until any controller/keyboard button is pressed (after 0.35s fade-in guard)
    if (!mSplashSkipping && mSplashTimer >= 0.35f && (System::ButtonsPressed & 0x0000FFFFu) != 0) {
        mSplashSkipping = true;
        if (mFadeAlpha < 0.0f) mFadeAlpha = 0.0f;
    }

    if (!mSplashSkipping) {
        if (mSplashTimer < 0.45f) {
            mFadeAlpha = 1.0f - (mSplashTimer / 0.45f);
        } else {
            mFadeAlpha = 0.0f;
        }
    } else {
        mFadeAlpha += dt / 0.35f;
        if (mFadeAlpha >= 1.0f) {
            mFadeAlpha = 1.0f;
            mTexGameLogo.Free();
            mState = STATE_GARAGE;
            return;
        }
    }

    if (mFadeAlpha < 0.0f) mFadeAlpha = 0.0f;
    if (mFadeAlpha > 1.0f) mFadeAlpha = 1.0f;
}

void Game::RenderSplash() {
    RenderSplashScreen(mSplashTimer, mFont, &mTexGameLogo);
}

void Game::RenderFadeOverlay() {
    if (mFadeAlpha <= 0.004f) return;
    float a = mFadeAlpha;
    if (a > 1.0f) a = 1.0f;
    unsigned int alphaByte = (unsigned int)(a * 255.0f);
    uint32_t fadeCol = (alphaByte << 24);
    Renderer2D::DrawFilledRect(0.0f, 0.0f, 480.0f, 272.0f, fadeCol);
}

void Game::UpdateGarage() {
    AudioEngine::UpdateMusicStream();
    static bool sCheckedBenchmark = false;
    if (!sCheckedBenchmark) {
        sCheckedBenchmark = true;
        FILE* bf = fopen("benchmark.txt", "r");
        if (!bf) bf = fopen("ms0:/PSP/GAME/HCR/benchmark.txt", "r");
        if (bf) {
            fclose(bf);
            sBenchmarkMode = true;
            printf("[PERF] benchmark.txt found: enabling automated benchmark mode\n");
            HCR_Log("[PERF] benchmark.txt found: enabling automated benchmark mode");
            RunHeightfieldHashBenchmark();
        }
    }
    if (sBenchmarkMode) {
        static int sGarageDelay = 0;
        if (++sGarageDelay >= 10) {
            StartRace();
            return;
        }
    }

    // Switch tabs with L / R Triggers
    if (System::ButtonsPressed & PSP_CTRL_LTRIGGER) {
        mGarageTab = (mGarageTab + 2) % 3;
        AudioEngine::PlaySFX(SFX_CLICK);
    }
    if (System::ButtonsPressed & PSP_CTRL_RTRIGGER) {
        mGarageTab = (mGarageTab + 1) % 3;
        AudioEngine::PlaySFX(SFX_CLICK);
    }

    if (mGarageTab == 0) {
        // Tab 0: Stage Selection (Left/Right +-1, Up/Down +-5 quick jump)
        int step = 0;
        if (System::ButtonsPressed & PSP_CTRL_LEFT) step = -1;
        else if (System::ButtonsPressed & PSP_CTRL_RIGHT) step = 1;
        else if (System::ButtonsPressed & PSP_CTRL_UP) step = -5;
        else if (System::ButtonsPressed & PSP_CTRL_DOWN) step = 5;
        if (step != 0 && Config::StageCount > 0) {
            mCurrentStage = ((mCurrentStage + step) % Config::StageCount + Config::StageCount) % Config::StageCount;
            LoadStagePreview();
            uint32_t sHash = PlayerInfo::HashId(Config::Stages[mCurrentStage].id);
            if (PlayerInfo::IsStageUnlocked(sHash)) {
                PlayerInfo::SetSelectedStageIdHash(sHash);
            }
            AudioEngine::PlaySFX(SFX_CLICK);
        }
        if (System::ButtonsPressed & PSP_CTRL_CROSS) {
            uint32_t sHash = PlayerInfo::HashId(Config::Stages[mCurrentStage].id);
            if (!PlayerInfo::IsStageUnlocked(sHash)) {
                int cost = Config::Stages[mCurrentStage].unlock_cost;
                if (PlayerInfo::GetCoins() >= cost) {
                    PlayerInfo::AddCoins(-cost);
                    PlayerInfo::UnlockStage(sHash);
                    PlayerInfo::SetSelectedStageIdHash(sHash);
                    PlayerInfo::Save();
                    AudioEngine::PlaySFX(SFX_PURCHASE);
                } else {
                    AudioEngine::PlaySFX(SFX_CLICK);
                }
            } else {
                StartRace();
                return;
            }
        }
    } else if (mGarageTab == 1) {
        // Tab 1: Vehicle Selection (Left/Right +-1, Up/Down +-5 quick jump)
        int step = 0;
        if (System::ButtonsPressed & PSP_CTRL_LEFT) step = -1;
        else if (System::ButtonsPressed & PSP_CTRL_RIGHT) step = 1;
        else if (System::ButtonsPressed & PSP_CTRL_UP) step = -5;
        else if (System::ButtonsPressed & PSP_CTRL_DOWN) step = 5;
        if (step != 0 && Config::VehicleCount > 0) {
            mCurrentVehicle = ((mCurrentVehicle + step) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount;
            LoadVehiclePreview();
            uint32_t vHash = PlayerInfo::HashId(Config::Vehicles[mCurrentVehicle].id);
            if (PlayerInfo::IsVehicleUnlocked(vHash)) {
                PlayerInfo::SetSelectedVehicleIdHash(vHash);
            }
            AudioEngine::PlaySFX(SFX_CLICK);
        }
        if (System::ButtonsPressed & PSP_CTRL_CROSS) {
            uint32_t vHash = PlayerInfo::HashId(Config::Vehicles[mCurrentVehicle].id);
            if (!PlayerInfo::IsVehicleUnlocked(vHash)) {
                int cost = Config::Vehicles[mCurrentVehicle].unlock_cost;
                if (PlayerInfo::GetCoins() >= cost) {
                    PlayerInfo::AddCoins(-cost);
                    PlayerInfo::UnlockVehicle(vHash);
                    PlayerInfo::SetSelectedVehicleIdHash(vHash);
                    PlayerInfo::Save();
                    AudioEngine::PlaySFX(SFX_PURCHASE);
                } else {
                    AudioEngine::PlaySFX(SFX_CLICK);
                }
            } else {
                mGarageTab = 2; // Jump to Upgrades tab
                AudioEngine::PlaySFX(SFX_CLICK);
            }
        }
    } else if (mGarageTab == 2) {
        // Tab 2: Upgrades
        if (System::ButtonsPressed & PSP_CTRL_LEFT) {
            mSelectedUpgradeSlot = (mSelectedUpgradeSlot + 3) % 4;
            AudioEngine::PlaySFX(SFX_CLICK);
        }
        if (System::ButtonsPressed & PSP_CTRL_RIGHT) {
            mSelectedUpgradeSlot = (mSelectedUpgradeSlot + 1) % 4;
            AudioEngine::PlaySFX(SFX_CLICK);
        }

        int slotToUpgrade = -1;
        if (System::ButtonsPressed & PSP_CTRL_TRIANGLE) slotToUpgrade = 0;
        else if (System::ButtonsPressed & PSP_CTRL_SQUARE) slotToUpgrade = 1;
        else if (System::ButtonsPressed & PSP_CTRL_CIRCLE) slotToUpgrade = 2;
        else if (System::ButtonsPressed & PSP_CTRL_SELECT) slotToUpgrade = 3;
        else if (System::ButtonsPressed & PSP_CTRL_CROSS) slotToUpgrade = mSelectedUpgradeSlot;

        if (slotToUpgrade >= 0) {
            uint32_t vHash = PlayerInfo::HashId(Config::Vehicles[mCurrentVehicle].id);
            if (!PlayerInfo::IsVehicleUnlocked(vHash)) {
                AudioEngine::PlaySFX(SFX_CLICK);
            } else {
                int curLevel = PlayerInfo::GetVehicleUpgrade(vHash, slotToUpgrade);
                int maxLevel = Config::GetVehicleMaxUpgradeLevel(&Config::Vehicles[mCurrentVehicle], slotToUpgrade);
                int cost = GetUpgradeCost(curLevel, Config::GetVehicleBaseUpgradeCost(&Config::Vehicles[mCurrentVehicle], slotToUpgrade));
                if (PlayerInfo::GetCoins() >= cost && curLevel < maxLevel - 1) {
                    PlayerInfo::AddCoins(-cost);
                    PlayerInfo::SetVehicleUpgrade(vHash, slotToUpgrade, curLevel + 1);
                    PlayerInfo::Save();
                    AudioEngine::PlaySFX(SFX_UPGRADE);
                } else {
                    AudioEngine::PlaySFX(SFX_CLICK);
                }
            }
        }
    }

    // Start Race prompt
    if (System::ButtonsPressed & PSP_CTRL_START) {
        StartRace();
        return;
    }
}

void Game::RenderGarage() {
    GarageState g = {};
    g.garageTab = mGarageTab;
    g.coins = PlayerInfo::GetCoins();
    g.canStartRace = CanStartRace();

    if (Config::StageCount > 0) {
        int prevS = ((mCurrentStage - 1) % Config::StageCount + Config::StageCount) % Config::StageCount;
        int curS  = ((mCurrentStage) % Config::StageCount + Config::StageCount) % Config::StageCount;
        int nextS = ((mCurrentStage + 1) % Config::StageCount + Config::StageCount) % Config::StageCount;
        uint32_t sHash = PlayerInfo::HashId(Config::Stages[curS].id);
        g.stageName = Config::Stages[curS].name;
        g.stageUnlocked = PlayerInfo::IsStageUnlocked(sHash);
        g.stagePrevUnlocked = PlayerInfo::IsStageUnlocked(PlayerInfo::HashId(Config::Stages[prevS].id));
        g.stageNextUnlocked = PlayerInfo::IsStageUnlocked(PlayerInfo::HashId(Config::Stages[nextS].id));
        g.stageBestMeters = PlayerInfo::GetStageRecord(sHash);
        g.stageUnlockCost = Config::Stages[curS].unlock_cost;
        g.stageCount = (Config::StageCount > 20) ? 20 : Config::StageCount;
        g.currentStage = curS;
        for (int s = 0; s < g.stageCount; ++s) {
            g.stageUnlockedList[s] = PlayerInfo::IsStageUnlocked(PlayerInfo::HashId(Config::Stages[s].id));
        }
    }

    int curV = 0;
    uint32_t vHash = 0;
    if (Config::VehicleCount > 0) {
        int prevV = ((mCurrentVehicle - 1) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount;
        curV      = ((mCurrentVehicle) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount;
        int nextV = ((mCurrentVehicle + 1) % Config::VehicleCount + Config::VehicleCount) % Config::VehicleCount;
        vHash = PlayerInfo::HashId(Config::Vehicles[curV].id);
        g.vehicleName = Config::Vehicles[curV].name;
        g.vehicleUnlocked = PlayerInfo::IsVehicleUnlocked(vHash);
        g.vehiclePrevUnlocked = PlayerInfo::IsVehicleUnlocked(PlayerInfo::HashId(Config::Vehicles[prevV].id));
        g.vehicleNextUnlocked = PlayerInfo::IsVehicleUnlocked(PlayerInfo::HashId(Config::Vehicles[nextV].id));
        g.vehicleUnlockCost = Config::Vehicles[curV].unlock_cost;
        g.vehicleCount = (Config::VehicleCount > 20) ? 20 : Config::VehicleCount;
        g.currentVehicle = curV;
        for (int v = 0; v < g.vehicleCount; ++v) {
            g.vehicleUnlockedList[v] = PlayerInfo::IsVehicleUnlocked(PlayerInfo::HashId(Config::Vehicles[v].id));
        }
    }

    g.selectedUpgradeSlot = mSelectedUpgradeSlot;
    const VehicleConfig* vConfig = Config::GetVehicle(curV);
    g.maxUpgradeLevel = vConfig ? vConfig->max_upgrade_level : 20;

    const char* fourthName = "4WD";
    Texture* fourthTex = &mTexUpgAWD;
    if (vConfig) {
        switch (vConfig->fourth_upgrade_type) {
            case 0: fourthName = "4WD"; fourthTex = &mTexUpgAWD; break;
            case 1: fourthName = "FUEL"; if (mTexUpgFuel.GetWidth() > 0) fourthTex = &mTexUpgFuel; break;
            case 2: fourthName = "MID-AIR CONTROL"; if (mTexUpgAir.GetWidth() > 0) fourthTex = &mTexUpgAir; break;
            case 3: fourthName = "DOWNFORCE"; if (mTexUpgDownforce.GetWidth() > 0) fourthTex = &mTexUpgDownforce; break;
            case 4: fourthName = "STABILITY"; fourthTex = &mTexUpgAWD; break;
            case 5: fourthName = "BOOST"; if (mTexUpgBoost.GetWidth() > 0) fourthTex = &mTexUpgBoost; break;
            default: fourthName = "SPECIAL"; fourthTex = &mTexUpgAWD; break;
        }
    }

    g.upgradeNames[0] = "ENGINE";
    g.upgradeNames[1] = "SUSPENSION";
    g.upgradeNames[2] = "TIRES";
    g.upgradeNames[3] = fourthName;
    if (vConfig) {
        if (strcmp(vConfig->id, "electric") == 0) {
            g.upgradeNames[0] = "ENGINE REAR";
            g.upgradeNames[1] = "BATTERY";
            g.upgradeNames[2] = "TIRE SIZE";
            g.upgradeNames[3] = "ENGINE FRONT";
        } else if (strcmp(vConfig->id, "tractor") == 0) {
            g.upgradeNames[1] = "TIRES";
            g.upgradeNames[2] = "FUEL";
            g.upgradeNames[3] = "STABILITY";
        } else if (strcmp(vConfig->id, "hippievan") == 0) {
            g.upgradeNames[2] = "BOOST";
            g.upgradeNames[3] = "FUEL";
        } else if (strcmp(vConfig->id, "onewheeler") == 0) {
            g.upgradeNames[3] = "BATTERY";
        } else if (strcmp(vConfig->id, "screwfinger") == 0) {
            g.upgradeNames[1] = "STABILITY";
            g.upgradeNames[2] = "SCREW";
            g.upgradeNames[3] = "FUEL";
        } else if (strcmp(vConfig->id, "bigfinger") == 0) {
            g.upgradeNames[1] = "STABILITY";
            g.upgradeNames[2] = "ROLL CAGE";
            g.upgradeNames[3] = "FUEL";
        } else if (strcmp(vConfig->id, "dragster") == 0) {
            g.upgradeNames[1] = "TIRES";
            g.upgradeNames[2] = "FUEL";
            g.upgradeNames[3] = "STABILITY";
        }
    }
    for (int i = 0; i < 4; ++i) {
        int maxLvl = Config::GetVehicleMaxUpgradeLevel(vConfig, i);
        int stored = PlayerInfo::GetVehicleUpgrade(vHash, i);
        if (stored < 0) stored = 0;
        if (maxLvl > 0 && stored > maxLvl - 1) stored = maxLvl - 1;
        g.maxUpgradeLevels[i] = maxLvl;
        g.upgradeLevels[i] = stored + 1;
        int slotBaseCost = Config::GetVehicleBaseUpgradeCost(vConfig, i);
        g.upgradeCosts[i] = GetUpgradeCost(stored, slotBaseCost);
    }

    GarageTextures tex = {};
    tex.menuTitlebar = &mTexMenuTitlebar;
    tex.buttonSmall = &mTexButtonSmall;
    tex.buttonSmallBlue = &mTexButtonSmallBlue;
    tex.wideButtonBg = &mTexWideButtonBg;
    tex.wideButtonBgFocus = &mTexWideButtonBgFocus;
    tex.iconPrevious = &mTexIconPrevious;
    tex.iconNext = &mTexIconNext;
    tex.iconStart = &mTexIconStart;
    tex.iconLock = &mTexIconLock;
    tex.star = &mTexStar;
    tex.coinIcon = &mTexCoinIcon;
    tex.upgradeItemBg = &mTexUpgradeItemBg;
    tex.upgradeLevelBg = &mTexUpgradeLevelBg;
    tex.upgradeArrow = &mTexUpgradeArrow;
    tex.uiIconCircle = &mTexUIIconCircle;
    tex.uiPspIcons = &mTexUIPspIcons;
    tex.uiRoundFill = &mTexUIRoundFill;
    tex.uiRoundBorder = &mTexUIRoundBorder;
    for (int i = 0; i < 3; ++i) {
        tex.stageCarousel[i] = &mTexStageCarousel[i];
        tex.vehicleCarousel[i] = &mTexVehicleCarousel[i];
    }
    tex.upgIcons[0] = &mTexUpgEngine;
    tex.upgIcons[1] = &mTexUpgSusp;
    tex.upgIcons[2] = &mTexUpgTires;
    tex.upgIcons[3] = fourthTex;
    if (vConfig) {
        if (strcmp(vConfig->id, "electric") == 0) {
            tex.upgIcons[1] = (mTexUpgBatteryCar.GetWidth() > 0) ? &mTexUpgBatteryCar : &mTexUpgFuel;
            tex.upgIcons[2] = (mTexUpgTiresSize.GetWidth() > 0) ? &mTexUpgTiresSize : &mTexUpgTires;
            tex.upgIcons[3] = &mTexUpgEngine;
        } else if (strcmp(vConfig->id, "tractor") == 0) {
            tex.upgIcons[1] = &mTexUpgTires;
            tex.upgIcons[2] = (mTexUpgFuel.GetWidth() > 0) ? &mTexUpgFuel : &mTexUpgTires;
            tex.upgIcons[3] = (mTexUpgDownforce.GetWidth() > 0) ? &mTexUpgDownforce : &mTexUpgAWD;
        } else if (strcmp(vConfig->id, "hippievan") == 0) {
            tex.upgIcons[2] = (mTexUpgBoost.GetWidth() > 0) ? &mTexUpgBoost : &mTexUpgTires;
            tex.upgIcons[3] = (mTexUpgFuel.GetWidth() > 0) ? &mTexUpgFuel : &mTexUpgAWD;
        } else if (strcmp(vConfig->id, "onewheeler") == 0) {
            tex.upgIcons[3] = (mTexUpgBattery.GetWidth() > 0) ? &mTexUpgBattery : &mTexUpgFuel;
        } else if (strcmp(vConfig->id, "screwfinger") == 0) {
            tex.upgIcons[1] = &mTexUpgSusp;
            tex.upgIcons[2] = (mTexUpgScrew.GetWidth() > 0) ? &mTexUpgScrew : &mTexUpgTires;
            tex.upgIcons[3] = (mTexUpgFuel.GetWidth() > 0) ? &mTexUpgFuel : &mTexUpgAWD;
        } else if (strcmp(vConfig->id, "bigfinger") == 0) {
            tex.upgIcons[1] = (mTexUpgDownforce.GetWidth() > 0) ? &mTexUpgDownforce : &mTexUpgSusp;
            tex.upgIcons[2] = (mTexUpgRollCage.GetWidth() > 0) ? &mTexUpgRollCage : &mTexUpgTires;
            tex.upgIcons[3] = (mTexUpgFuel.GetWidth() > 0) ? &mTexUpgFuel : &mTexUpgAWD;
        } else if (strcmp(vConfig->id, "dragster") == 0) {
            tex.upgIcons[1] = &mTexUpgTires;
            tex.upgIcons[2] = (mTexUpgFuel.GetWidth() > 0) ? &mTexUpgFuel : &mTexUpgTires;
            tex.upgIcons[3] = (mTexUpgDownforce.GetWidth() > 0) ? &mTexUpgDownforce : &mTexUpgAWD;
        }
    }

    Game::RenderGarageOverlay(g, mFont, tex);
}

void Game::UpdatePhysicsStep(float dt) {
    if (!mCar || !mPhysics || !mTerrain) return;

    bool gasHeld = (System::ButtonsHeld & (PSP_CTRL_RTRIGGER | PSP_CTRL_CROSS | PSP_CTRL_RIGHT)) != 0;
    bool brakeHeld = (System::ButtonsHeld & (PSP_CTRL_LTRIGGER | PSP_CTRL_SQUARE | PSP_CTRL_LEFT)) != 0;

    if (sBenchmarkMode) {
        mCar->Accelerate();
    } else if (gasHeld) {
        mCar->Accelerate();
    } else if (brakeHeld) {
        mCar->Decelerate();
    } else {
        mCar->Idle();
    }

    // Capture previous transforms right before physics integration
    mCar->CapturePreviousTransforms();
    if (mTerrain) mTerrain->CapturePreviousTransforms();

    // Step physics (with PSP telemetry)
#if defined(__PSP__)
    u64 t0 = 0, t1 = 0;
    sceRtcGetCurrentTick(&t0);
    mPhysics->Step(dt);
    sceRtcGetCurrentTick(&t1);
    sTotalStepTicks += (t1 - t0);
    sStepCount++;
    if (sBenchmarkMode && sStepCount % 60 == 0) {
        u32 res = sceRtcGetTickResolution();
        if (res == 0) res = 1000000;
        double avgStepMs = ((double)sTotalStepTicks / (double)sStepCount) * 1000.0 / (double)res;
        printf("[PERF] Physics step avg: %.3f ms (%d steps)\n", avgStepMs, sStepCount);
        HCR_Log("[PERF] Physics step avg: %.3f ms (%d steps)", avgStepMs, sStepCount);
    }
#else
    mPhysics->Step(dt);
#endif

    b2Vec2 pos = mCar->GetPosition();
    mTerrain->ProcessDeferredDestroy(pos.x);
    if (mState != STATE_PLAYING) {
        return;
    }

    mCar->Update(dt);
    if (mCar->IsDead() && mState == STATE_PLAYING) {
        OnDriverDown();
        return;
    }
    if (mTerrain && mTerrain->GetStageType() == STAGE_ROOFTOPS && mState == STATE_PLAYING) {
        if (pos.y < mTerrain->GetRooftopFallLimitY(pos.x)) {
            mCar->Kill();
            OnDriverDown();
            return;
        }
    }
    mTerrain->Update(pos.x, dt);
    {
        b2Body* ch = mCar->GetChassisBody();
        b2Vec2 carVel = ch ? ch->GetLinearVelocity() : b2Vec2_zero;
        mTerrain->UpdateForestTrees(dt, pos, carVel, ch);
        mTerrain->UpdateStageMechanics(dt, pos, ch);
        int santaBonus = mTerrain->ConsumeSantaBonusCoins();
        if (santaBonus > 0) {
            mRaceTrickBonusCoins += santaBonus;
            mSessionCoins += santaBonus;
            mStuntName = "PRESENT DELIVERED!";
            mStuntCoins = santaBonus;
            mStuntTimer = 3.0f;
        }
        int loopBonus = mTerrain->ConsumeLoopBonusCoins();
        if (loopBonus > 0) {
            mRaceTrickBonusCoins += loopBonus;
            mSessionCoins += loopBonus;
            mStuntName = "LOOP";
            mStuntCoins = loopBonus;
            mStuntTimer = 2.0f;
            AudioEngine::PlaySFX(SFX_COIN);
        }
    }
    {
        b2Vec2 rPos = mCar->GetRearWheelBody() ? mCar->GetRearWheelBody()->GetPosition() : pos;
        b2Vec2 fPos = mCar->GetFrontWheelBody() ? mCar->GetFrontWheelBody()->GetPosition() : pos;
        b2Vec2 hPos = mCar->GetDriverHeadBody() ? mCar->GetDriverHeadBody()->GetPosition() : pos;
        mTerrain->CheckCollectibles(pos, rPos, fPos, hPos, this);
    }

    mRaceTime += dt;

    // Update Distance and 1:1 Stage Level Milestone (libgame_x86.so @ 0x7a5e3..0x7a6bc)
    if (pos.x > mMaxDistance) {
        mMaxDistance = pos.x;
    }
    if (!mStageGoalCompleted && mStageGoalDist > 0 && (int)mMaxDistance >= mStageGoalDist) {
        mStageGoalCompleted = true;
        mDistanceBonusPending = mStageGoalReward;
        if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
            PlayerInfo::SetStageMilestoneLevel(Config::Stages[mCurrentStage].id, mStageGoalLevel + 1);
        }
        snprintf(mMilestoneBannerBuf, sizeof(mMilestoneBannerBuf), "LEVEL %d COMPLETE", mStageGoalLevel + 1);
        mMilestoneCoins = mStageGoalReward;
        mMilestoneTimer = 3.0f;
        AudioEngine::PlaySFX(SFX_COIN);
    }

    // Stunt Tracking (1:1 libgame_x86.so v1.30.0 — WHEELIE removed)
    // 1. Flips in air (handles multiple rotations per tick + NECK FLIP @ 0x79ed2)
    int flips = mCar->PopFlips();
    if (flips != 0) {
        int n = (flips > 0) ? flips : -flips;
        if (mCar->IsDead()) {
            int bonus = n * 2500;
            mRaceTrickBonusCoins += bonus;
            mSessionCoins += bonus;
            mStuntCountNeckFlip += n;
            mStuntName = "NECK FLIP";
            mStuntCoins = bonus;
            mStuntTimer = 2.0f;
            AudioEngine::PlaySFX(SFX_COIN);
        } else {
            int perFlip = (Config::Physics.flip_bonus_coins > 0) ? Config::Physics.flip_bonus_coins : 1000;
            int bonus = n * perFlip;
            mRaceTrickBonusCoins += bonus;
            mSessionCoins += bonus;
            if (flips > 0) {
                mStuntCountBackflip += n;
                mStuntName = "BACK FLIP";
            } else {
                mStuntCountFlip += n;
                mStuntName = "FLIP";
            }
            mStuntCoins = bonus;
            mStuntTimer = 2.0f;
            AudioEngine::PlaySFX(SFX_COIN);
        }
    }

    // 2. Live AIR TIME ticks (0x7f6b9..0x7f920: +25 / +100 / +500 every 0.2s after 0.75s)
    float airSec = 0.0f;
    int airTier = 0;
    int airJumpTotal = 0;
    bool airNewJump = false;
    int airBonus = mCar->PopAirTimeBonus(&airSec, &airTier, &airJumpTotal, &airNewJump);
    if (airBonus > 0) {
        mRaceTrickBonusCoins += airBonus;
        mSessionCoins += airBonus;
        if (airNewJump) mStuntCountAirTime++;
        if (airTier >= 3)      mStuntName = "INSANE AIR TIME";
        else if (airTier == 2) mStuntName = "BIG AIR TIME";
        else                   mStuntName = "AIR TIME";
        mStuntCoins = airJumpTotal;
        mStuntTimer = 2.0f;
        if (mCoinSfxCooldown <= 0.0f) {
            AudioEngine::PlaySFXVolPitch(SFX_COIN, 0.35f, 1.0f);
            mCoinSfxCooldown = 0.1f;
        }
    }

    if (mStuntTimer > 0.0f) {
        mStuntTimer -= dt;
    }
    if (mMilestoneTimer > 0.0f) {
        mMilestoneTimer -= dt;
    }
    mStageParallax.Update(dt);

    // Check Out of Fuel Coasting
    if (mCar->IsOutOfFuel()) {
        mOutOfFuelFallbackTimer += dt;
        b2Vec2 cVelOOF = mCar->GetChassisBody() ? mCar->GetChassisBody()->GetLinearVelocity() : b2Vec2(0.0f, 0.0f);
        if (fabsf(cVelOOF.x) < 0.35f && fabsf(cVelOOF.y) < 0.55f) {
            mOutOfFuelStopTimer += dt;
        } else {
            mOutOfFuelStopTimer = 0.0f; // still moving, keep coasting
        }

        if (mOutOfFuelStopTimer >= 1.0f || mOutOfFuelFallbackTimer >= 15.0f) {
            mGameOverReasonDriverDown = false;
            mAccumulator = 0.0f;
            mRenderAlpha = 1.0f;
            mGameOverCursor = 0;
            mState = STATE_GAMEOVER;
            CommitRaceResults(false);
            return;
        }
    } else {
        mOutOfFuelStopTimer = 0.0f;
        mOutOfFuelFallbackTimer = 0.0f;
    }

    // Particle Emissions & Vehicle Alerts
    if (mThrusterSfxTimer > 0.0f) mThrusterSfxTimer -= dt;
    if (mSplashSfxTimer > 0.0f) mSplashSfxTimer -= dt;
    if (mCrashSfxTimer > 0.0f) mCrashSfxTimer -= dt;
    if (mSirenTimer > 0.0f) {
        mSirenTimer -= dt;
        if (mSirenTimer <= 0.0f || !mCar || mCar->IsDead() || !mCar->IsEmergencyLampIntact()) {
            mSirenTimer = 0.0f;
            AudioEngine::StopSiren();
        }
    }
    if (mSirenDebounceTimer > 0.0f) {
        mSirenDebounceTimer -= dt;
        if (mSirenDebounceTimer < 0.0f) mSirenDebounceTimer = 0.0f;
    }
    if (mCoinSfxCooldown > 0.0f) {
        mCoinSfxCooldown -= dt;
        if (mCoinSfxCooldown < 0.0f) mCoinSfxCooldown = 0.0f;
    }
    if (mCar) {
        mCar->SetSirenActive(mSirenTimer > 0.0f);
        if (mCar->ConsumeElectricOverheatEvent()) {
            AudioEngine::PlaySFX(SFX_TURBO_BLOWOFF);
            sElectricOverheatTimerEst = 0.0f;
            sElectricOverheatBlinkAccum = 0.0f;
        }
    }
    if (mLowFuelBeepTimer > 0.0f) mLowFuelBeepTimer -= dt;
    if (mCar && !mCar->IsDriverDead()) {
        float maxF = (mCar->GetMaxFuel() > 0.0f) ? mCar->GetMaxFuel() : Config::Physics.max_fuel;
        float fuelFrac = (maxF > 0.0f) ? (mCar->GetFuel() / maxF) : 1.0f;
        if (!mCar->IsOutOfFuel() && fuelFrac < 0.15f && mLowFuelBeepTimer <= 0.0f) {
            AudioEngine::PlaySFX(SFX_BEEP);
            mLowFuelBeepTimer = 0.70f;
        }

        const char* vehId = mCar->GetConfig() ? mCar->GetConfig()->id : "";
        bool isEmergencyVeh = (strcmp(vehId, "policecar") == 0 || strcmp(vehId, "ambulance") == 0);
        if (isEmergencyVeh) {
            bool showWheels = (!mCar->GetConfig() || mCar->GetConfig()->hide_wheels == 0);
            if (showWheels) {
                static float sEmergSmokeAccum[2] = { 0.0f, 0.0f };
                bool isHighway = (mTerrain && mTerrain->GetStageType() == STAGE_HIGHWAY);
                auto emitEmergencySlip = [&](int idx, b2Body* w, float r, float slipVal) {
                    if (!w) return;
                    float absSlip = fabsf(slipVal);
                    if (absSlip > 0.20f) {
                        b2Vec2 wp = w->GetPosition();
                        b2Vec2 wv = w->GetLinearVelocity();
                        if (!isHighway && mTerrain && mTerrain->IsInMudZone(wp.x)) {
                            // 1:1 libgame_x86.so splash tints: Volcano @ 0xc5c4d (1.0, 0.7, 0.0), Beach @ 0xc5cc9 (0.235, 0.60, 0.815)
                            StageType st = mTerrain->GetStageType();
                            uint32_t splashCol = (st == STAGE_VOLCANO) ? 0xFF00B2FFu :
                                                 (st == STAGE_BEACH)   ? 0xFFD0993Cu : 0xFF284868u;
                            ParticleSystem::SpawnParticle(wp.x, wp.y - r * 0.7f, wv.x * 0.3f - 1.8f, 3.2f, 0.22f, 0.24f, 0.42f, splashCol, PARTICLE_DIRT);
                            // SFX_SPLASH is triggered strictly once on pit entry edge in PlayerCar (1:1 0x7b1a8..0x7b1d2)
                        } else {
                            sEmergSmokeAccum[idx] += dt * 20.0f;
                            if (sEmergSmokeAccum[idx] > 3.0f) sEmergSmokeAccum[idx] = 3.0f;
                            while (sEmergSmokeAccum[idx] >= 1.0f) {
                                sEmergSmokeAccum[idx] -= 1.0f;
                                if (isHighway) {
                                    float alpha = (absSlip - 0.20f) * 0.5f;
                                    if (alpha < 0.0f) alpha = 0.0f;
                                    if (alpha > 1.0f) alpha = 1.0f;
                                    ParticleSystem::EmitTireSmoke(wp.x, wp.y - r * 0.85f, wv.x, alpha);
                                } else {
                                    ParticleSystem::EmitWheelDirt(wp.x, wp.y - r * 0.85f, wv.x, wv.y, mCurrentStage);
                                }
                            }
                        }
                    } else {
                        sEmergSmokeAccum[idx] = 0.0f;
                    }
                };
                if (mCar->IsRearWheelOnGround()) {
                    float rwR = (mCar->GetConfig() && mCar->GetConfig()->rear_wheel_radius > 0.0f) ? mCar->GetConfig()->rear_wheel_radius : 0.40f;
                    emitEmergencySlip(0, mCar->GetRearWheelBody(), rwR, mCar->GetRearWheelSlip());
                } else {
                    sEmergSmokeAccum[0] = 0.0f;
                }
                if (mCar->IsFrontWheelOnGround()) {
                    float fwR = (mCar->GetConfig() && mCar->GetConfig()->front_wheel_radius > 0.0f) ? mCar->GetConfig()->front_wheel_radius : 0.40f;
                    emitEmergencySlip(1, mCar->GetFrontWheelBody(), fwR, mCar->GetFrontWheelSlip());
                } else {
                    sEmergSmokeAccum[1] = 0.0f;
                }
            }
        }

        static float sElectricCooldownSmokeAccum = 0.0f;
        if (mCar->IsElectricCooldownActive()) {
            float t = mCar->GetElectricCooldownTimer();
            if (t < 0.0f) t = 0.0f;
            if (t > 5.0f) t = 5.0f;
            float x = 10.0f * (t / 5.0f);
            float rate = 5.0f * (10.0f - x);
            float sizeScale = 0.1f * (10.0f - x);
            float c = (10.0f - x) / 10.0f + 0.2f;
            if (c < 0.0f) c = 0.0f;
            if (c > 1.0f) c = 1.0f;
            c *= 0.25f;
            uint32_t rgb = (uint32_t)((1.0f - 0.8f * c) * 255.0f);
            if (rgb > 255u) rgb = 255u;
            uint32_t a = (uint32_t)(c * 255.0f);
            if (a > 255u) a = 255u;
            uint32_t smokeCol = (a << 24) | (rgb << 16) | (rgb << 8) | rgb;
            b2Vec2 cVel = mCar->GetChassisBody() ? mCar->GetChassisBody()->GetLinearVelocity() : b2Vec2(0.0f, 0.0f);
            sElectricCooldownSmokeAccum += dt * rate;
            if (sElectricCooldownSmokeAccum > 4.0f) sElectricCooldownSmokeAccum = 4.0f;
            while (sElectricCooldownSmokeAccum >= 1.0f) {
                sElectricCooldownSmokeAccum -= 1.0f;
                for (int p = 0; p < 2; ++p) {
                    b2Vec2 podPos;
                    if (mCar->GetElectricPodWorldPos(p, &podPos)) {
                        ParticleSystem::EmitElectricPodSmoke(podPos.x, podPos.y, cVel.x, sizeScale, smokeCol);
                    }
                }
            }
        } else {
            sElectricCooldownSmokeAccum = 0.0f;
        }

        if (mCar->IsThrottleActive()) {
            bool showWheels = (!mCar->GetConfig() || mCar->GetConfig()->hide_wheels == 0);
            auto emitSplashOrDirt = [&](b2Body* w, float r) {
                b2Vec2 wp = w->GetPosition();
                b2Vec2 wv = w->GetLinearVelocity();
                if (mTerrain && mTerrain->IsInMudZone(wp.x)) {
                    // 1:1 libgame_x86.so splash tints: Volcano @ 0xc5c4d (1.0, 0.7, 0.0), Beach @ 0xc5cc9 (0.235, 0.60, 0.815)
                    StageType st = mTerrain->GetStageType();
                    uint32_t splashCol = (st == STAGE_VOLCANO) ? 0xFF00B2FFu :
                                         (st == STAGE_BEACH)   ? 0xFFD0993Cu : 0xFF284868u;
                    ParticleSystem::SpawnParticle(wp.x, wp.y - r * 0.7f, wv.x * 0.3f - 1.8f, 3.2f, 0.22f, 0.24f, 0.42f, splashCol, PARTICLE_DIRT);
                    // SFX_SPLASH is triggered strictly once on pit entry edge in PlayerCar (1:1 0x7b1a8..0x7b1d2)
                } else {
                    ParticleSystem::EmitWheelDirt(wp.x, wp.y - r, wv.x, wv.y, mCurrentStage);
                }
            };
            if (!isEmergencyVeh && showWheels && mCar->IsRearWheelOnGround()) {
                float rwRadius = (mCar->GetConfig() && mCar->GetConfig()->rear_wheel_radius > 0.0f) ?
                                  mCar->GetConfig()->rear_wheel_radius : 0.40f;
                emitSplashOrDirt(mCar->GetRearWheelBody(), rwRadius);
            }
            if (!isEmergencyVeh && showWheels && mCar->GetConfig() && mCar->GetConfig()->drive_type == 2 && mCar->IsFrontWheelOnGround()) {
                float fwRadius = (mCar->GetConfig() && mCar->GetConfig()->front_wheel_radius > 0.0f) ?
                                  mCar->GetConfig()->front_wheel_radius : 0.40f;
                emitSplashOrDirt(mCar->GetFrontWheelBody(), fwRadius);
            }
        }
    }
    int curWeather = (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) ? Config::Stages[mCurrentStage].weather_type : 0;
    ParticleSystem::EmitWeather(mCameraX, mCameraY, curWeather, dt);
    float gravY = (mPhysics && mPhysics->GetWorld()) ? mPhysics->GetWorld()->GetGravity().y : -9.8f;
    ParticleSystem::Update(dt, gravY);
}

void Game::UpdatePlaying(float frameTime) {
    if (!mCar || !mPhysics || !mTerrain) return;

    // Check Pause Toggle (T-133)
    if (System::ButtonsPressed & PSP_CTRL_START) {
        mState = STATE_PAUSE;
        mPauseMenuIndex = 0;
        mAccumulator = 0.0f;
        AudioEngine::PauseAll();
        AudioEngine::PlaySFX(SFX_CLICK);
        return;
    }

    if (frameTime > 0.10f) frameTime = 0.10f; // Protection against spiral of death
    mAccumulator += frameTime;

    float fixedDt = Config::Physics.fixed_timestep;
    int maxSubSteps = Config::Physics.max_sub_steps;
    int substeps = 0;

    while (mAccumulator >= fixedDt && substeps < maxSubSteps) {
        UpdatePhysicsStep(fixedDt);
        substeps++;
        if (mState != STATE_PLAYING) {
            break;
        }
        mAccumulator -= fixedDt;
    }
    if (substeps >= maxSubSteps && mAccumulator > fixedDt) {
        mAccumulator = fixedDt;
    }

    if (fixedDt > 0.0f) {
        mRenderAlpha = mAccumulator / fixedDt;
        if (mRenderAlpha > 1.0f) mRenderAlpha = 1.0f;
        if (mRenderAlpha < 0.0f) mRenderAlpha = 0.0f;
    } else {
        mRenderAlpha = 1.0f;
    }

    // Engine Audio, Music Stream & HUD Dial Smoothing
    if (mCar) {
        bool carActive = !mCar->IsDead() && !mCar->IsOutOfFuel();
        if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "electric") == 0) {
            AudioEngine::UpdateElectricEngineSound(mCar->GetElectricThrottleSmooth(),
                                                   mCar->GetElectricWheelRPM(),
                                                   carActive, frameTime);
            AudioEngine::UpdateTurboSound(mCar->GetElectricChargeRatio(), carActive);
            AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
        } else if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "policecar") == 0) {
            float smoothedRpmTerm = mCar->GetEmergencySmoothedRPMTerm();
            AudioEngine::UpdatePoliceEngineSound(smoothedRpmTerm, smoothedRpmTerm * 10.0f,
                                                 carActive ? mCar->GetEmergencyThrottleSmooth() : 0.0f,
                                                 carActive, frameTime);
            AudioEngine::UpdateTurboSound(0.0f, false);
        } else if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "ambulance") == 0) {
            float smoothedRpmTerm = mCar->GetEmergencySmoothedRPMTerm();
            AudioEngine::UpdateAmbulanceEngineSound(mCar->GetChassisSpeed(), mCar->IsInAir(),
                                                    smoothedRpmTerm * 10.0f,
                                                    carActive ? mCar->GetEmergencyThrottleSmooth() : 0.0f,
                                                    carActive, frameTime);
            AudioEngine::UpdateTurboSound(0.0f, false);
        } else if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "dieseltruck") == 0) {
            bool engineOn = mCar->IsDieselEngineOn();
            float base = engineOn ? 1.0f : 0.0f;
            float revMinusBase = mCar->GetDieselEngineRev() - base;
            if (revMinusBase < 0.0f) revMinusBase = 0.0f;
            AudioEngine::UpdateDieselTruckSound(revMinusBase,
                                                carActive ? mCar->GetDieselThrottleSmooth() : 0.0f,
                                                mCar->GetDieselTurbo(),
                                                engineOn);
            AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
            if (mCar->GetChassisBody() && !mCar->IsDead()) {
                b2Vec2 exPos = mCar->GetChassisBody()->GetWorldPoint(b2Vec2(-0.881720f, 0.989247f));
                b2Vec2 cVel = mCar->GetChassisBody()->GetLinearVelocity();
                ParticleSystem::EmitDieselExhaust(exPos.x, exPos.y, cVel.x, cVel.y,
                                                  mCar->GetDieselThrottleSmooth(),
                                                  mCar->GetDieselTurbo(),
                                                  engineOn, frameTime);
            }
        } else if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "rallycar") == 0) {
            bool engineOn = mCar->IsRallyEngineOn();
            float base = engineOn ? 1.0f : 0.0f;
            float revMinusBase = mCar->GetRallyRPM() - base;
            if (revMinusBase < 0.0f) revMinusBase = 0.0f;
            AudioEngine::UpdateRallyCarSound(revMinusBase, mCar->GetRallyBoost(), engineOn);
            AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
        } else if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "dunebuggy") == 0) {
            float thr = mCar->GetDuneDragThrottleSmooth();
            float rpmTerm = mCar->GetHudRPMRaw() - thr;
            if (rpmTerm < 0.0f) rpmTerm = 0.0f;
            AudioEngine::UpdateDuneBuggySound(rpmTerm, thr, mCar->GetHudBoost(), carActive);
            AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
        } else if (mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "dragster") == 0) {
            float thr = mCar->GetDuneDragThrottleSmooth();
            float rpmRaw = mCar->GetHudRPMRaw();
            float rpmTerm = rpmRaw - thr;
            if (rpmTerm < 0.0f) rpmTerm = 0.0f;
            AudioEngine::UpdateDragsterSound(rpmTerm, rpmRaw, thr, carActive);
            AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
            b2Vec2 exPos;
            if (mCar->GetChassisBody() && mCar->GetExhaustWorldPos(&exPos)) {
                b2Vec2 cVel = mCar->GetChassisBody()->GetLinearVelocity();
                ParticleSystem::EmitDragsterExhaust(exPos.x, exPos.y, cVel.x, cVel.y,
                                                    mCar->GetEngineRev(), mCar->GetHudBoost(),
                                                    mCar->IsThrottleActive(), carActive, frameTime);
            }
        } else {
            const char* cid = (mCar->GetConfig() && mCar->GetConfig()->id[0]) ? mCar->GetConfig()->id : "";
            AudioEngine::UpdateDualEngineSound(cid, mCar->GetEngineRev(), mCar->GetHudBoost(), carActive, frameTime);
            AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
            b2Vec2 exPos;
            if (mCar->GetChassisBody() && mCar->GetExhaustWorldPos(&exPos)) {
                b2Vec2 cVel = mCar->GetChassisBody()->GetLinearVelocity();
                if (strcmp(cid, "tractor") == 0 || strcmp(cid, "truck") == 0) {
                    ParticleSystem::EmitDieselSmoke1300(exPos.x, exPos.y, cVel.x, cVel.y,
                                                        mCar->IsThrottleActive() ? 1.0f : 0.0f,
                                                        mCar->GetHudBoost(), 1.0f,
                                                        carActive, frameTime);
                } else if (mCar->IsHippieVan()) {
                    // 1:1 libgame_x86.so @ 0xe9352..0xe96bd: NO constant exhaust smoke on normal driving.
                    // Emit light smoke strictly from rear radiator grille during tire repair or periodic boost.
                    b2Vec2 grillePos;
                    if ((mCar->IsHippieRepairSmoking() || mCar->IsHippieBoostActive()) &&
                        mCar->GetHippieGrilleWorldPos(&grillePos)) {
                        float density = mCar->IsHippieRepairSmoking() ? 0.65f : 0.30f;
                        ParticleSystem::EmitDieselSmoke1300(grillePos.x, grillePos.y, cVel.x, cVel.y,
                                                            density,
                                                            mCar->IsHippieBoostActive() ? 0.45f : 0.10f,
                                                            1.0f, carActive, frameTime, 2);
                    }
                } else if (strcmp(cid, "screwfinger") == 0) {
                    ParticleSystem::EmitScrewFingerExhaust(exPos.x, exPos.y, cVel.x, cVel.y,
                                                         mCar->GetHudBoost(), mCar->GetEngineLevel(),
                                                         carActive, frameTime);
                } else if (strcmp(cid, "minibike") == 0) {
                    ParticleSystem::EmitMinibikeExhaust(exPos.x, exPos.y, cVel.x, cVel.y,
                                                        mCar->GetEngineRev(), mCar->GetHudBoost(),
                                                        mCar->IsThrottleActive(), carActive, frameTime);
                }
            }
        }

        if (mCar->GetConfig() && (strcmp(mCar->GetConfig()->id, "policecar") == 0 || strcmp(mCar->GetConfig()->id, "ambulance") == 0)) {
            StageType st = mTerrain ? mTerrain->GetStageType() : STAGE_COUNTRYSIDE;
            bool hardSurface = (st == STAGE_HIGHWAY || st == STAGE_CAVE || st == STAGE_MARS ||
                                st == STAGE_ROOFTOPS || st == STAGE_ROLLERCOASTER);
            float squealGain = 0.0f;
            if (hardSurface && !mCar->IsDead()) {
                bool brakingSkid = mCar->IsEmergencyBrakingSkid();
                float speed = mCar->GetChassisSpeed();
                bool burnout = (carActive &&
                                mCar->GetAirFrames() <= 4 &&
                                mCar->GetEmergencySmoothedRPM() > 2.0f &&
                                mCar->IsThrottleActive() &&
                                speed < 12.0f &&
                                mCar->GetEmergencyThrottleHeldTime() > 0.5f);
                if (brakingSkid) {
                    squealGain = 0.45f;
                } else if (burnout) {
                    squealGain = (12.0f - speed) * 0.2f;
                    if (squealGain < 0.0f) squealGain = 0.0f;
                    if (squealGain > 0.45f) squealGain = 0.45f;
                }
            }
            static float sSquealPitchTimer = 0.0f;
            static float sSquealPitchVal = 1.0f;
            static unsigned int sSquealRng = 0x12345678u;
            if (squealGain > 0.005f) {
                sSquealPitchTimer += frameTime;
                if (sSquealPitchTimer > 0.30f) {
                    sSquealPitchTimer = 0.0f;
                    sSquealRng = sSquealRng * 1664525u + 1013904223u;
                    unsigned int fastRand = (sSquealRng >> 16);
                    sSquealPitchVal = 0.90f + 0.0015f * (float)(fastRand % 100);
                }
            } else {
                sSquealPitchTimer = 0.0f;
            }
            AudioEngine::UpdateTireSqueal(squealGain, sSquealPitchVal);
        }
        AudioEngine::UpdateMusicStream();

        mHudTime += frameTime;
        float targetRpm = carActive ? mCar->GetHUDRPM() : 0.0f;
        if (targetRpm < 0.0f) targetRpm = 0.0f;
        if (targetRpm > 1.0f) targetRpm = 1.0f;

        float targetBoost = carActive ? mCar->GetBoostGauge() : 0.0f;
        float hudAlpha = 1.0f - powf(0.82f, frameTime * 60.0f);
        if (targetBoost < 0.0f) targetBoost = 0.0f;
        if (targetBoost > 1.0f) targetBoost = 1.0f;
        mHudRpmSmooth += (targetRpm - mHudRpmSmooth) * hudAlpha;
        mHudBoostSmooth += (targetBoost - mHudBoostSmooth) * hudAlpha;

        if (carActive && mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "electric") == 0) {
            float rawBoost = mCar->GetBoostGauge();
            const float kElecMax = 5.0f * 0.56f * (87.0f / 270.0f);
            if (mCar->IsThrottleActive() && !mCar->IsOutOfFuel() && rawBoost >= (kElecMax - 0.001f)) {
                sElectricOverheatTimerEst += frameTime * 1.6f;
                if (sElectricOverheatTimerEst > 5.0f) sElectricOverheatTimerEst = 5.0f;
            } else {
                sElectricOverheatTimerEst -= frameTime * 2.0f;
                if (sElectricOverheatTimerEst < 0.0f) sElectricOverheatTimerEst = 0.0f;
            }
            if (rawBoost >= (2.0f / 2.80f) * kElecMax) {
                float blinkRate = 2.0f + 8.0f * (sElectricOverheatTimerEst / 5.0f);
                sElectricOverheatBlinkAccum += frameTime * blinkRate;
            } else {
                sElectricOverheatBlinkAccum = 0.0f;
            }
        } else {
            sElectricOverheatTimerEst = 0.0f;
            sElectricOverheatBlinkAccum = 0.0f;
        }
    }

    // Camera follow (dt-normalized smoothing + HCR 1.30.0 unified zoom)
    if (mCar) {
        b2Vec2 interpPos = mCar->GetInterpolatedPosition(mRenderAlpha);
        float vehW = (mCar->GetConfig() && mCar->GetConfig()->sprite_width > 0.0f) ? mCar->GetConfig()->sprite_width : 3.5f;
        float leadScale = (vehW > 3.5f) ? (vehW / 3.5f) : 1.0f;
        if (leadScale > 1.35f) leadScale = 1.35f;

        float targetCamX = interpPos.x + Config::Physics.camera_lead_x * leadScale;
        float targetCamY = interpPos.y + Config::Physics.camera_lead_y;

        float sm = Config::Physics.camera_smoothing;
        if (sm < 0.01f) sm = 0.01f;
        if (sm > 0.99f) sm = 0.99f;
        float camAlpha = 1.0f - powf(1.0f - sm, frameTime * 60.0f);

        mCameraX += (targetCamX - mCameraX) * camAlpha;
        mCameraY += (targetCamY - mCameraY) * camAlpha;
        if (mTerrain && mTerrain->GetStageType() == STAGE_ROOFTOPS) {
            float minCamY = mTerrain->GetRooftopFallLimitY(mCameraX) + 4.0f;
            if (mCameraY < minCamY) mCameraY = minCamY;
        }

        float speed = mCar->GetChassisSpeed();
        if (speed > 20.0f) speed = 20.0f;
        if (mCar->IsDead()) speed *= 0.5f;
        float targetZoom = Config::Physics.zoom_base * (1.0f - 0.01875f * speed);
        float zoomAlpha = 1.0f - powf(0.95f, frameTime * 60.0f);
        mCameraZoom += (targetZoom - mCameraZoom) * zoomAlpha;
    }

#if defined(__PSP__)
    if (sBenchmarkMode) {
        static int sBenchmarkFrames = 0;
        sBenchmarkFrames++;
        if (sBenchmarkFrames >= 400) { // ~6.6 seconds of active simulation
            u32 res = sceRtcGetTickResolution();
            if (res == 0) res = 1000000;
            double avgStepMs = (sStepCount > 0) ? (((double)sTotalStepTicks / sStepCount) * 1000.0 / res) : 0.0;
            float avgChunkMs = Terrain::GetAverageChunkGenMs();
            float maxPerFrameMs = Terrain::GetMaxPerFrameGenMs();
            float avgPerFrameMs = Terrain::GetAveragePerFrameGenMs();
            int chunkCount = Terrain::GetChunkGenCount();

            FILE* pf = fopen("perf_snapshot.txt", "w");
            if (!pf) pf = fopen("ms0:/PSP/GAME/HCR/perf_snapshot.txt", "w");
            if (pf) {
                fprintf(pf, "=== PPSSPP PSP-1000 Performance Snapshot ===\n");
                fprintf(pf, "Hardware Profile: PSP-1000 (32 MB RAM @ 333 MHz Allegrex MIPS)\n");
                fprintf(pf, "Asset Load Time UI: %.2f ms (13 textures + font)\n", sAssetLoadTimeUI);
                fprintf(pf, "Asset Load Time Terrain: %.2f ms (7 stage textures)\n", sAssetLoadTimeTerrain);
                fprintf(pf, "Asset Load Time PlayerCar: %.2f ms (4 vehicle textures)\n", sAssetLoadTimeCar);
                fprintf(pf, "Physics Step Avg: %.3f ms (%d steps measured)\n", avgStepMs, sStepCount);
                fprintf(pf, "Chunk Gen (Full) Avg: %.3f ms (%d chunks measured)\n", avgChunkMs, chunkCount);
                fprintf(pf, "Per-Frame Gen Max: %.3f ms\n", maxPerFrameMs);
                fprintf(pf, "Per-Frame Gen Avg: %.3f ms\n", avgPerFrameMs);
                fprintf(pf, "Car Distance Reached: %.1f m\n", mMaxDistance);
                fclose(pf);
            }
            HCR_Log("[PERF] Asset Load UI: %.2f ms, Terrain: %.2f ms, Car: %.2f ms", sAssetLoadTimeUI, sAssetLoadTimeTerrain, sAssetLoadTimeCar);
            HCR_Log("[PERF] Physics Step Avg: %.3f ms (%d steps)", avgStepMs, sStepCount);
            HCR_Log("[PERF] Chunk Gen (Full) Avg: %.3f ms (%d chunks)", avgChunkMs, chunkCount);
            HCR_Log("[PERF] Per-Frame Gen Max: %.3f ms", maxPerFrameMs);
            HCR_Log("[PERF] Per-Frame Gen Avg: %.3f ms", avgPerFrameMs);
            HCR_Log("[PERF] Car Distance Reached: %.1f m", mMaxDistance);
            printf("==================================================\n");
            printf("  PPSSPP PSP-1000 Performance Snapshot\n");
            printf("  Physics Step Avg:     %.3f ms (%d steps)\n", avgStepMs, sStepCount);
            printf("  Chunk Gen (Full) Avg: %.3f ms (%d chunks)\n", avgChunkMs, chunkCount);
            printf("  Per-Frame Gen Max:    %.3f ms\n", maxPerFrameMs);
            printf("  Per-Frame Gen Avg:    %.3f ms\n", avgPerFrameMs);
            printf("  Car Distance:         %.1f m\n", mMaxDistance);
            printf("==================================================\n");
            sceKernelExitGame();
        }
    }
#endif
}

void Game::RenderWorldScene() {
    // 0. Parallax Sky Gradient (Screen space 480x272)
    Renderer2D::SetupScreenSpace();
    uint32_t skyTop = 0xFFD87820;
    uint32_t skyBot = 0xFFFFF0D0;
    if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
        skyTop = Config::Stages[mCurrentStage].sky_color_top;
        skyBot = Config::Stages[mCurrentStage].sky_color_bottom;
    }
    Renderer2D::DrawGradientRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, skyTop, skyBot);

    // Smooth atmospheric horizon band without rectangular wrap seams (skip on STAGE_NIGHT)
    const bool isNightSky = (mCurrentStage >= 0 && mCurrentStage < Config::StageCount && Config::Stages[mCurrentStage].is_night == 1);
    if (!isNightSky) {
        uint32_t fogTop = (skyBot & 0x00FFFFFF);
        uint32_t fogBot = (skyBot & 0x00FFFFFF) | 0x28000000;
        Renderer2D::DrawGradientRect(0.0f, 150.0f, (float)PSP_SCREEN_WIDTH, 122.0f, fogTop, fogBot);
    }

    mStageParallax.Render(mCameraX, mCameraY, mCameraZoom);

    // 1. World Rendering
    const bool isNightStage = (mCurrentStage >= 0 && mCurrentStage < Config::StageCount && Config::Stages[mCurrentStage].is_night == 1);
    if (isNightStage && mCar) {
        b2Vec2 origin(0.0f, 0.0f);
        float angle = 0.0f;
        if (!mCar->GetDriverRig().GetHeadLampOrigin(mRenderAlpha, &origin, &angle)) {
            origin = mCar->GetInterpolatedPosition(mRenderAlpha);
            angle = mCar->GetInterpolatedAngle(mRenderAlpha);
        }
        Renderer2D::SetNightLight(true, origin.x, origin.y, angle);
    } else {
        Renderer2D::SetNightLight(false, 0.0f, 0.0f, 0.0f);
    }

    Renderer2D::SetupCamera(mCameraX, mCameraY, mCameraZoom);

    ParticleSystem::RenderBehindTerrain();

    if (mTerrain) {
        mTerrain->Render(mCameraX, mCameraY, mRenderAlpha);
    }

    ParticleSystem::Render();

    if (mCar) {
        mCar->Render(mRenderAlpha);
    }

    ParticleSystem::RenderLayer(2); // Foreground vehicle smoke (Hippie Van rear grille)

    if (mTerrain) {
        mTerrain->RenderForeground(mCameraX, mCameraY, mRenderAlpha);
        mTerrain->RenderMudOverlay(mCameraX, mCameraY, mCameraZoom);
    }

    Renderer2D::SetNightLight(false, 0.0f, 0.0f, 0.0f);
}

void Game::RenderPlaying() {
    RenderWorldScene();

    // Subtle dimmed lightning flash overlay on STAGE_HAUNTED (0 runtime allocs)
    if (mTerrain) {
        float flash = mTerrain->GetHauntedLightningFlash();
        if (flash > 0.005f) {
            unsigned int a = (unsigned int)(flash * 255.0f);
            if (a > 120u) a = 120u;
            Renderer2D::SetupScreenSpace();
            Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, (a << 24) | 0x00FFF6E0u);
        }
    }

    // 2. HUD Rendering in Screen Space
    RenderHUD();
}

void Game::RenderHUD() {
    float maxFuel = mCar ? mCar->GetMaxFuel() : Config::Physics.max_fuel;
    if (maxFuel <= 0.0f) maxFuel = Config::Physics.max_fuel;
    float fuelPct = (mCar ? mCar->GetFuel() : 0.0f) / maxFuel;
    if (fuelPct < 0.0f) fuelPct = 0.0f;
    if (fuelPct > 1.0f) fuelPct = 1.0f;

    int bestMeters = 0;
    if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
        uint32_t sHash = PlayerInfo::HashId(Config::Stages[mCurrentStage].id);
        bestMeters = PlayerInfo::GetStageRecord(sHash);
    }

    HudState hud;
    hud.fuelPct = fuelPct;
    hud.distanceMeters = (int)mMaxDistance;
    hud.bestMeters = bestMeters;
    hud.stageGoalDist = mStageGoalDist;
    hud.stageGoalLevel = mStageGoalLevel;
    hud.stageGoalCompleted = mStageGoalCompleted;
    hud.showPedals = PlayerInfo::GetShowHudPedals();
    hud.coins = mSessionCoins;
    hud.rpmSmooth = mHudRpmSmooth;
    hud.boostSmooth = mHudBoostSmooth;
    hud.hudTime = mHudTime;
    hud.lowFuelBeepTimer = mLowFuelBeepTimer;
    hud.burningInLava = (mCar && mCar->IsBurningInLava());
    hud.brakePressed = (System::ButtonsHeld & (PSP_CTRL_LTRIGGER | PSP_CTRL_SQUARE | PSP_CTRL_LEFT)) != 0;
    hud.gasPressed   = (System::ButtonsHeld & (PSP_CTRL_RTRIGGER | PSP_CTRL_CROSS | PSP_CTRL_RIGHT)) != 0;
    hud.stuntTimer = mStuntTimer;
    hud.stuntName = mStuntName;
    hud.stuntCoins = mStuntCoins;
    hud.milestoneTimer = mMilestoneTimer;
    hud.milestoneLabel = mMilestoneBannerBuf;
    hud.milestoneCoins = mMilestoneCoins;

    HudTextures tex;
    tex.coinIcon = &mTexCoinIcon;
    tex.fuelIcon = &mTexFuelIcon;
    tex.fuelWarning = &mTexFuelWarning;
    tex.progressBg = &mTexProgressBg;
    tex.progressBar = &mTexProgressBar;
    tex.star = &mTexStar;
    tex.meterRpm = &mTexMeterRpm;
    bool isElectric = (mCar && mCar->GetConfig() && strcmp(mCar->GetConfig()->id, "electric") == 0);
    tex.meterBoost = (isElectric && mTexMeterOverheat.GetWidth() > 0)
        ? &mTexMeterOverheat
        : &mTexMeterBoost;
    tex.meterOverheatElectric = NULL;
    tex.meterNeedle = &mTexMeterNeedle;
    tex.pedalGas = &mTexPedalGas;
    tex.pedalGasPressed = &mTexPedalGasPressed;
    tex.pedalBrake = &mTexPedalBrake;
    tex.pedalBrakePressed = &mTexPedalBrakePressed;
    tex.uiRoundFill = &mTexUIRoundFill;
    tex.uiRoundBorder = &mTexUIRoundBorder;

    RenderHUDOverlay(hud, mFont, tex);

    if (isElectric && mTexMeterOverheatElectric.GetWidth() > 0 && mCar && !mCar->IsDead()) {
        float rawBoost = mCar->GetBoostGauge();
        const float kElecMax = 5.0f * 0.56f * (87.0f / 270.0f);
        if (rawBoost >= (2.0f / 2.80f) * kElecMax && (((int)sElectricOverheatBlinkAccum) & 1) == 0) {
            const float dialScale = 58.0f / 256.0f;
            Renderer2D::DrawSpriteScreen(&mTexMeterOverheatElectric,
                                         244.0f + 99.0f * dialScale,
                                         208.0f + 165.0f * dialScale,
                                         64.0f * dialScale,
                                         64.0f * dialScale,
                                         0xFFFFFFFFu);
            if (mTexMeterNeedle.GetWidth() > 0) {
                float boostVal = mHudBoostSmooth;
                if (boostVal < 0.0f) boostVal = 0.0f;
                if (boostVal > 1.0f) boostVal = 1.0f;
                float boostAngle = (-135.0f + 270.0f * boostVal) * (3.14159265f / 180.0f);
                Renderer2D::DrawSpriteScreenRotated(&mTexMeterNeedle, 273.0f, 237.0f, 9.0f, 34.0f, 0.5f, 0.8125f, boostAngle);
            }
        }
    }
}

void Game::UpdatePause() {
    mAccumulator = 0.0f;
    mLastTime = System::GetTimeSeconds();

    // Toggle resume with Start
    if (System::ButtonsPressed & PSP_CTRL_START) {
        mState = STATE_PLAYING;
        mAccumulator = 0.0f;
        mLastTime = System::GetTimeSeconds();
        AudioEngine::ResumeAll();
        AudioEngine::PlaySFX(SFX_CLICK);
        return;
    }

    // Menu Navigation: Up / Down (0=Resume, 1=Restart, 2=Garage, 3=Music, 4=SFX, 5=HUD Pedals)
    const int kPauseCount = 6;
    if (System::ButtonsPressed & PSP_CTRL_UP) {
        mPauseMenuIndex = (mPauseMenuIndex - 1 + kPauseCount) % kPauseCount;
        AudioEngine::PlaySFX(SFX_CLICK);
    }
    if (System::ButtonsPressed & PSP_CTRL_DOWN) {
        mPauseMenuIndex = (mPauseMenuIndex + 1) % kPauseCount;
        AudioEngine::PlaySFX(SFX_CLICK);
    }

    int volDir = 0;
    if (System::ButtonsPressed & PSP_CTRL_LEFT) volDir = -1;
    else if (System::ButtonsPressed & PSP_CTRL_RIGHT) volDir = 1;
    if (volDir != 0) {
        if (mPauseMenuIndex == 3) {
            float v = AudioEngine::GetMusicVolume() + 0.25f * (float)volDir;
            AudioEngine::SetMusicVolume(v);
            AudioEngine::PlaySFX(SFX_CLICK);
        } else if (mPauseMenuIndex == 4) {
            float v = AudioEngine::GetSFXVolume() + 0.25f * (float)volDir;
            AudioEngine::SetSFXVolume(v);
            AudioEngine::PlaySFX(SFX_CLICK);
        } else if (mPauseMenuIndex == 5) {
            PlayerInfo::SetShowHudPedals(!PlayerInfo::GetShowHudPedals());
            FlushPendingSave();
            AudioEngine::PlaySFX(SFX_CLICK);
        }
    }

    // Select with Cross
    if (System::ButtonsPressed & PSP_CTRL_CROSS) {
        AudioEngine::PlaySFX(SFX_CLICK);
        if (mPauseMenuIndex == 0) {
            // Resume
            mState = STATE_PLAYING;
            mAccumulator = 0.0f;
            mLastTime = System::GetTimeSeconds();
            AudioEngine::ResumeAll();
            return;
        } else if (mPauseMenuIndex == 1) {
            // Restart
            AudioEngine::ResumeAll();
            CommitRaceResults(true);
            EndRace();
            StartRace();
            return;
        } else if (mPauseMenuIndex == 2) {
            // Garage
            AudioEngine::ResumeAll();
            CommitRaceResults(true);
            EndRace();
            AudioEngine::PlayMusic("assets/audio/bgmusic00.ogg");
            mFadeAlpha = 1.0f;
            mState = STATE_GARAGE;
            return;
        } else if (mPauseMenuIndex == 3) {
            float v = AudioEngine::GetMusicVolume() - 0.25f;
            if (v < -0.05f) v = 1.0f;
            AudioEngine::SetMusicVolume(v);
        } else if (mPauseMenuIndex == 4) {
            float v = AudioEngine::GetSFXVolume() - 0.25f;
            if (v < -0.05f) v = 1.0f;
            AudioEngine::SetSFXVolume(v);
        } else if (mPauseMenuIndex == 5) {
            PlayerInfo::SetShowHudPedals(!PlayerInfo::GetShowHudPedals());
            FlushPendingSave();
        }
    }

    // Circle acts as Resume / Cancel
    if (System::ButtonsPressed & PSP_CTRL_CIRCLE) {
        mState = STATE_PLAYING;
        mAccumulator = 0.0f;
        mLastTime = System::GetTimeSeconds();
        AudioEngine::ResumeAll();
        AudioEngine::PlaySFX(SFX_CLICK);
        return;
    }
}

void Game::RenderPause() {
    // 1. Render current race scene frozen in background
    RenderPlaying();

    PauseTextures tex = {};
    tex.buttonBg = &mTexButtonBg;
    tex.buttonSmall = &mTexButtonSmall;
    tex.buttonSmallBlue = &mTexButtonSmallBlue;
    tex.iconStart = &mTexIconStart;
    tex.iconRestart = (mTexUIIconRestart.GetWidth() > 0) ? &mTexUIIconRestart : &mTexIconRestart;
    tex.iconPrevious = &mTexIconPrevious;
    tex.btnMusicEnabled = &mTexBtnMusicEnabled;
    tex.btnMusicDisabled = &mTexBtnMusicDisabled;
    tex.btnSoundEnabled = &mTexBtnSoundEnabled;
    tex.btnSoundDisabled = &mTexBtnSoundDisabled;
    tex.sliderBg = &mTexSliderBg;
    tex.sliderProgress = &mTexSliderProgress;
    tex.sliderThumb = &mTexSliderThumb;
    tex.uiRoundFill = &mTexUIRoundFill;
    tex.uiRoundBorder = &mTexUIRoundBorder;
    tex.uiPspIcons = &mTexUIPspIcons;

    PauseState p = {};
    p.menuIndex = mPauseMenuIndex;
    p.musicVolume = AudioEngine::GetMusicVolume();
    p.sfxVolume = AudioEngine::GetSFXVolume();
    p.showPedals = PlayerInfo::GetShowHudPedals();
    p.stageName = (mCurrentStage >= 0 && mCurrentStage < Config::StageCount)
        ? Config::Stages[mCurrentStage].name : "";
    p.distanceMeters = (int)mMaxDistance;

    RenderPauseOverlay(p, mFont, tex);
}

void Game::UpdateGameOver(float frameTime) {
    AudioEngine::StopSiren();
    AudioEngine::UpdateTireSqueal(0.0f, 1.0f);
    AudioEngine::UpdateEngineSound(0.0f, false, Config::Physics.fixed_timestep);
    AudioEngine::UpdateTurboSound(0.0f, false);
    AudioEngine::UpdateMusicStream();

    if (mCoinSfxCooldown > 0.0f) mCoinSfxCooldown -= frameTime;
    if (mStuntTimer > 0.0f) mStuntTimer -= frameTime;
    if (mMilestoneTimer > 0.0f) mMilestoneTimer -= frameTime;
    UpdateGameOverBonusTick(frameTime);

    // Advance post-crash physics & flying detached parts with fixed-timestep accumulator
    if (frameTime > 0.0f && mGameOverTimer < 2.5f) {
        if (frameTime > 0.10f) frameTime = 0.10f;
        mGameOverTimer += frameTime;
        mAccumulator += frameTime;
        float fixedDt = Config::Physics.fixed_timestep;
        if (fixedDt > 0.0f) {
            int substeps = 0;
            while (mAccumulator >= fixedDt && substeps < Config::Physics.max_sub_steps) {
                if (mCar) mCar->CapturePreviousTransforms();
                if (mPhysics) mPhysics->Step(fixedDt);
                if (mCar) {
                    mCar->Update(fixedDt);
                    int postFlips = mCar->PopFlips();
                    if (postFlips != 0) {
                        int n = (postFlips > 0) ? postFlips : -postFlips;
                        int bonus = n * 2500; // NECK FLIP @ 0x79ed2..0x79fb8
                        mRaceTrickBonusCoins += bonus;
                        mSessionCoins += bonus;
                        mStuntCountNeckFlip += n;
                        mStuntName = "NECK FLIP";
                        mStuntCoins = bonus;
                        mStuntTimer = 2.0f;
                        if (mResultsCommitted) {
                            PlayerInfo::AddCoins(bonus);
                        }
                        AudioEngine::PlaySFX(SFX_COIN);
                    }
                }
                mStageParallax.Update(fixedDt);
                if (mTerrain) mTerrain->AdvanceVisualTime(fixedDt);
                float gravY = (mPhysics && mPhysics->GetWorld()) ? mPhysics->GetWorld()->GetGravity().y : -9.8f;
                ParticleSystem::Update(fixedDt, gravY);
                mAccumulator -= fixedDt;
                substeps++;
            }
            if (substeps >= Config::Physics.max_sub_steps && mAccumulator > fixedDt) {
                mAccumulator = fixedDt;
            }
            mRenderAlpha = mAccumulator / fixedDt;
            if (mRenderAlpha < 0.0f) mRenderAlpha = 0.0f;
            if (mRenderAlpha > 1.0f) mRenderAlpha = 1.0f;
        }
        // Smooth camera tracking of driver/chassis so high-speed wrecks remain visible in frame
        if (mCar) {
            b2Body* focusBody = mCar->GetDriverHeadBody() ? mCar->GetDriverHeadBody() : mCar->GetChassisBody();
            if (focusBody) {
                b2Vec2 fp = focusBody->GetPosition();
                float followAlpha = 1.0f - powf(0.88f, frameTime * 60.0f);
                mCameraX += (fp.x + 1.5f - mCameraX) * followAlpha;
                mCameraY += (fp.y + 0.5f - mCameraY) * followAlpha;
                if (mTerrain && mTerrain->GetStageType() == STAGE_ROOFTOPS) {
                    float minCamY = mTerrain->GetRooftopFallLimitY(mCameraX) + 4.0f;
                    if (mCameraY < minCamY) mCameraY = minCamY;
                }
            }
        }
    }

    // D-Pad Left/Right toggles focus between RETRY (0) and GARAGE (1)
    if ((System::ButtonsPressed & PSP_CTRL_LEFT) || (System::ButtonsPressed & PSP_CTRL_RIGHT)) {
        mGameOverCursor = (mGameOverCursor == 0) ? 1 : 0;
        AudioEngine::PlaySFX(SFX_CLICK);
    }

    // Cross activates focused button
    if (System::ButtonsPressed & PSP_CTRL_CROSS) {
        FlushPendingDistanceBonus();
        FlushPendingSave();
        if (mGameOverCursor == 0) {
            StartRace();
        } else {
            EndRace();
            AudioEngine::PlayMusic("assets/audio/bgmusic00.ogg");
            mFadeAlpha = 1.0f;
            mState = STATE_GARAGE;
            AudioEngine::PlaySFX(SFX_CLICK);
        }
        return;
    }

    // Circle or Start acts as quick shortcut back to Garage
    if ((System::ButtonsPressed & PSP_CTRL_CIRCLE) || (System::ButtonsPressed & PSP_CTRL_START)) {
        FlushPendingDistanceBonus();
        FlushPendingSave();
        EndRace();
        AudioEngine::PlayMusic("assets/audio/bgmusic00.ogg");
        mFadeAlpha = 1.0f;
        mState = STATE_GARAGE;
        AudioEngine::PlaySFX(SFX_CLICK);
        return;
    }
}

void Game::RenderGameOver() {
    RenderWorldScene();

    GameOverTextures tex = {};
    tex.buttonBg = &mTexButtonBg;
    tex.buttonSmall = &mTexButtonSmall;
    tex.buttonSmallBlue = &mTexButtonSmallBlue;
    tex.iconRestart = (mTexUIIconRestart.GetWidth() > 0) ? &mTexUIIconRestart : &mTexIconRestart;
    tex.iconPrevious = &mTexIconPrevious;
    tex.star = &mTexStar;
    tex.coinIcon = &mTexCoinIcon;
    tex.uiRoundFill = &mTexUIRoundFill;
    tex.uiRoundBorder = &mTexUIRoundBorder;
    tex.uiPspIcons = &mTexUIPspIcons;

    int bestMeters = 0;
    if (mCurrentStage >= 0 && mCurrentStage < Config::StageCount) {
        bestMeters = PlayerInfo::GetStageRecord(PlayerInfo::HashId(Config::Stages[mCurrentStage].id));
    }

    GameOverState go = {};
    go.driverDown = mGameOverReasonDriverDown;
    go.isNewRecord = mIsNewRecord;
    go.distanceMeters = (int)mMaxDistance;
    go.bestMeters = bestMeters;
    go.stageGoalDist = mStageGoalDist;
    go.stageGoalLevel = mStageGoalLevel;
    go.stageGoalCompleted = mStageGoalCompleted;
    go.distanceBonusPaid = mDistanceBonusPaid;
    go.distanceBonusPending = mDistanceBonusPending;
    go.coinsCollected = mRaceCollectedCoins;
    go.stuntBonus = mRaceTrickBonusCoins;
    go.distanceBonus = mRaceDistanceBonusCoins;
    go.cursor = mGameOverCursor;

    RenderGameOverOverlay(go, mFont, tex);
}

