#ifndef HCR_GAME_H
#define HCR_GAME_H

#include "GameConstants.h"
#include "System.h"
#include "PlayerInfo.h"
#include "physics/PhysicsWorld.h"
#include "physics/Terrain.h"
#include "physics/PlayerCar.h"
#include "audio/AudioEngine.h"
#include "graphics/Renderer2D.h"
#include "graphics/Texture.h"
#include "graphics/Font.h"
#include "graphics/StageParallax.h"
#include <math.h>
#include <stdio.h>

enum GameState {
    STATE_GARAGE,
    STATE_PLAYING,
    STATE_PAUSE,
    STATE_GAMEOVER,
    STATE_SPLASH
};

struct HudTextures {
    Texture* coinIcon;
    Texture* fuelIcon;
    Texture* fuelWarning;
    Texture* progressBg;
    Texture* progressBar;
    Texture* meterRpm;
    Texture* meterBoost;
    Texture* meterOverheatElectric;
    Texture* meterNeedle;
    Texture* pedalGas;
    Texture* pedalGasPressed;
    Texture* pedalBrake;
    Texture* pedalBrakePressed;
};

struct HudState {
    float fuelPct;
    int distanceMeters;
    int bestMeters;
    int coins;
    float rpmSmooth;
    float boostSmooth;
    float hudTime;
    float lowFuelBeepTimer;
    bool brakePressed;
    bool gasPressed;
    float stuntTimer;
    const char* stuntName;
    int stuntCoins;
    float milestoneTimer;
    int milestoneCoins;
};

struct GarageTextures {
    Texture* menuTitlebar;
    Texture* buttonSmall;
    Texture* buttonSmallBlue;
    Texture* wideButtonBg;
    Texture* wideButtonBgFocus;
    Texture* iconPrevious;
    Texture* iconNext;
    Texture* iconStart;
    Texture* iconLock;
    Texture* star;
    Texture* coinIcon;
    Texture* upgradeItemBg;
    Texture* upgradeLevelBg;
    Texture* upgradeArrow;
    Texture* stageCarousel[3];
    Texture* vehicleCarousel[3];
    Texture* upgIcons[4];
};

struct GarageState {
    int garageTab;
    int64_t coins;
    bool canStartRace;

    const char* stageName;
    bool stageUnlocked;
    bool stagePrevUnlocked;
    bool stageNextUnlocked;
    int stageBestMeters;
    int stageUnlockCost;
    int stageCount;
    int currentStage;
    bool stageUnlockedList[16];

    const char* vehicleName;
    bool vehicleUnlocked;
    bool vehiclePrevUnlocked;
    bool vehicleNextUnlocked;
    int vehicleUnlockCost;
    int vehicleCount;
    int currentVehicle;
    bool vehicleUnlockedList[16];

    int selectedUpgradeSlot;
    int maxUpgradeLevel;
    int maxUpgradeLevels[4];
    const char* upgradeNames[4];
    int upgradeLevels[4];
    int upgradeCosts[4];
};

struct PauseTextures {
    Texture* buttonBg;
    Texture* buttonSmall;
    Texture* buttonSmallBlue;
    Texture* iconStart;
    Texture* iconRestart;
    Texture* iconPrevious;
    Texture* btnMusicEnabled;
    Texture* btnMusicDisabled;
    Texture* btnSoundEnabled;
    Texture* btnSoundDisabled;
    Texture* sliderBg;
    Texture* sliderProgress;
    Texture* sliderThumb;
};

struct PauseState {
    int menuIndex;
    float musicVolume;
    float sfxVolume;
};

struct GameOverTextures {
    Texture* buttonBg;
    Texture* buttonSmall;
    Texture* buttonSmallBlue;
    Texture* iconRestart;
    Texture* iconPrevious;
    Texture* star;
    Texture* coinIcon;
};

struct GameOverState {
    bool driverDown;
    bool isNewRecord;
    int distanceMeters;
    int bestMeters;
    int coinsCollected;
    int stuntBonus;
    int distanceBonus;
    int cursor; // 0 = RETRY, 1 = GARAGE
};

class Game : public GameListener {
public:
    Game();
    ~Game();

    bool Init();
    void Run();

    // GameListener callbacks
    virtual void OnDriverDown();
    virtual void OnCoinCollected(int value);
    virtual void OnFuelCollected();
    virtual void OnChassisImpact(float normalImpulse, const b2Vec2& worldPoint);
    virtual void OnBodyImpact(b2Body* body, float normalImpulse, const b2Vec2& worldPoint);

    // Race management & testability helpers (T-033, T-133)
    void StartRace();
    void EndRace();
    void CommitRaceResults(bool flushSave = true);
    void FlushPendingSave();
    void UpdatePhysicsStep(float dt);
    void UpdatePlaying(float frameTime);
    void UpdateSplash(float frameTime);
    void UpdateGarage();
    void UpdatePause();
    void UpdateGameOver(float frameTime = 0.0f);
    float GetCameraZoom() const { return mCameraZoom; }
    float GetAccumulator() const { return mAccumulator; }
    bool IsGameOverDriverDown() const { return mGameOverReasonDriverDown; }
    void LoadStagePreview();
    const Texture& GetStagePreviewTexture() const { return mTexStageCarousel[1]; }

    int GetRaceCollectedCoins() const { return mRaceCollectedCoins; }
    int GetRaceTrickBonusCoins() const { return mRaceTrickBonusCoins; }
    int GetRaceDistanceBonusCoins() const { return mRaceDistanceBonusCoins; }
    int GetSessionCoins() const { return mSessionCoins; }
    bool IsNewRecord() const { return mIsNewRecord; }
    float GetMaxDistance() const { return mMaxDistance; }
    void SetMaxDistance(float dist) { mMaxDistance = dist; }

    GameState GetState() const { return mState; }
    void SetState(GameState state) {
        mState = state;
        if (state != STATE_SPLASH) mTexGameLogo.Free();
    }
    int GetPauseMenuIndex() const { return mPauseMenuIndex; }
    void SetPauseMenuIndex(int idx) { mPauseMenuIndex = idx; }
    int GetGameOverCursor() const { return mGameOverCursor; }
    void SetGameOverCursor(int idx) { mGameOverCursor = idx; }
    int GetCurrentStage() const { return mCurrentStage; }
    void SetCurrentStage(int stage) { mCurrentStage = stage; }
    int GetCurrentVehicle() const { return mCurrentVehicle; }
    void SetCurrentVehicle(int veh) { mCurrentVehicle = veh; }

    static inline void RenderSplashScreen(float splashTime, Font& font, Texture* logoTex) {
        Renderer2D::DrawGradientRect(0.0f, 0.0f, 480.0f, 272.0f, 0xFF28221D, 0xFF14110F);

        if (logoTex && logoTex->GetWidth() > 0) {
            float logoW = 236.0f;
            float logoH = 170.0f;
            float logoX = (480.0f - logoW) * 0.5f;
            float logoY = 36.0f;
            if (logoTex->GetWidth() == logoTex->GetHeight()) {
                // game-logo-HD.png (512x512) has transparent padding around a 503x362 logo
                logoW = 240.0f;
                logoH = 240.0f;
                logoX = (480.0f - logoW) * 0.5f;
                logoY = 2.0f;
            }
            Renderer2D::DrawSpriteScreen(logoTex, logoX, logoY, logoW, logoH, 0xFFFFFFFF);
        }

        float pulse = 0.5f + 0.5f * sinf(splashTime * 4.5f);
        unsigned int textAlpha = (unsigned int)(135.0f + 120.0f * pulse);
        if (textAlpha > 255) textAlpha = 255;
        uint32_t textCol = (textAlpha << 24) | 0x00A8C8D0; // Muted silver-gold (ABGR)
        uint32_t shdCol  = ((textAlpha * 3 / 4) << 24) | 0x00000000;
        font.DrawTextCenteredShadowed("PRESS ANY BUTTON", 240.0f, 230.0f, 0.24f, textCol, shdCol, 1.0f);
    }
    static void RenderHUDOverlay(const HudState& hud, Font& font, const HudTextures& tex);
    static void RenderGarageOverlay(const GarageState& g, Font& font, const GarageTextures& tex);
    static void RenderPauseOverlay(const PauseState& p, Font& font, const PauseTextures& tex);
    static void RenderGameOverOverlay(const GameOverState& go, Font& font, const GameOverTextures& tex);

    PlayerCar* GetCar() const { return mCar; }
    Terrain* GetTerrain() const { return mTerrain; }
    PhysicsWorld* GetPhysics() const { return mPhysics; }

private:
    GameState mState;
    int mCurrentStage;
    int mCurrentVehicle;
    int mGarageTab;
    int mSelectedUpgradeSlot;
    int mPauseMenuIndex;
    int mGameOverCursor;

    PhysicsWorld* mPhysics;
    Terrain* mTerrain;
    PlayerCar* mCar;
    StageParallax mStageParallax;

    // Session stats (T-033 detailed breakdown)
    int mSessionCoins;
    int mRaceCollectedCoins;
    int mRaceTrickBonusCoins;
    int mRaceDistanceBonusCoins;
    bool mIsNewRecord;
    float mMaxDistance;
    bool mGameOverReasonDriverDown;
    bool mResultsCommitted;

    // Stunt & milestone banners (2-slot stack)
    float mStuntTimer;
    const char* mStuntName;
    int mStuntCoins;
    float mMilestoneTimer;
    int mMilestoneCoins;
    float mOutOfFuelStopTimer;
    float mOutOfFuelFallbackTimer;
    float mGameOverTimer;
    float mThrusterSfxTimer;
    float mSplashSfxTimer;
    float mCrashSfxTimer;
    float mSirenTimer;
    float mSirenDebounceTimer;
    float mLowFuelBeepTimer;
    float mCoinSfxCooldown;
    bool mWasOverheated;
    float mHudRpmSmooth;
    float mHudBoostSmooth;
    float mHudTime;

    // Camera
    float mCameraX;
    float mCameraY;
    float mCameraZoom;

    // Timestep & Accumulator
    double mLastTime;
    float mAccumulator;
    float mRenderAlpha;
    float mSplashTimer;
    bool mSplashSkipping;
    float mFadeAlpha;

    void RenderSplash();
    void RenderFadeOverlay();

    // UI Textures
    Texture mTexCoinIcon;
    Texture mTexFuelIcon;
    Texture mTexFuelWarning;
    Texture mTexProgressBg;
    Texture mTexProgressBar;
    Texture mTexMeterRpm;
    Texture mTexMeterBoost;
    Texture mTexMeterOverheat;
    Texture mTexMeterOverheatElectric;
    Texture mTexMeterNeedle;
    Texture mTexPedalGas;
    Texture mTexPedalGasPressed;
    Texture mTexPedalBrake;
    Texture mTexPedalBrakePressed;
    Texture mTexUpgEngine;
    Texture mTexUpgSusp;
    Texture mTexUpgTires;
    Texture mTexUpgAWD;
    Texture mTexUpgFuel;
    Texture mTexUpgAir;
    Texture mTexUpgDownforce;
    Texture mTexUpgBoost;
    Texture mTexUpgThruster;
    Texture mTexUpgBatteryCar;
    Texture mTexUpgTiresSize;
    Texture mTexUpgBattery;
    Texture mTexUpgScrew;
    Texture mTexUpgRollCage;
    Texture mTexStageCarousel[3];
    Texture mTexVehicleCarousel[3];
    Texture mTexMenuTitlebar;
    Texture mTexButtonSmall;
    Texture mTexButtonSmallBlue;
    Texture mTexWideButtonBg;
    Texture mTexWideButtonBgFocus;
    Texture mTexIconPrevious;
    Texture mTexIconNext;
    Texture mTexIconStart;
    Texture mTexIconLock;
    Texture mTexStar;
    Texture mTexUpgradeItemBg;
    Texture mTexUpgradeLevelBg;
    Texture mTexUpgradeArrow;
    Texture mTexButtonBg;
    Texture mTexBtnMusicEnabled;
    Texture mTexBtnMusicDisabled;
    Texture mTexBtnSoundEnabled;
    Texture mTexBtnSoundDisabled;
    Texture mTexSliderBg;
    Texture mTexSliderProgress;
    Texture mTexSliderThumb;
    Texture mTexIconRestart;
    Texture mTexGameLogo;

    Font mFont;

    void LoadVehiclePreview();
    bool CanStartRace() const;

    void RenderGarage();

    void RenderWorldScene();
    void RenderPlaying();

    void RenderPause();
    void RenderGameOver();

    void RenderHUD();
};

inline void Game::RenderHUDOverlay(const HudState& hud, Font& font, const HudTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // 1. Top-Left: Fuel Gauge (x=8..140, y=8..32) + Coins directly underneath (y=34..54)
    float fuelPct = hud.fuelPct;
    if (fuelPct < 0.0f) fuelPct = 0.0f;
    if (fuelPct > 1.0f) fuelPct = 1.0f;

    if (tex.progressBg && tex.progressBg->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.progressBg, 24.0f, 12.0f, 116.0f, 16.0f);
    } else {
        Renderer2D::DrawFilledRect(24.0f, 12.0f, 116.0f, 16.0f, 0xFF222222);
    }

    bool lowFuel = (fuelPct < 0.15f);
    float pulse = 0.5f + 0.5f * sinf(hud.hudTime * 8.0f);
    uint32_t fuelColor = 0xFF40E030; // Green (#30E040 ABGR)
    if (fuelPct <= 0.15f) {
        fuelColor = (pulse > 0.45f) ? 0xFF3030FF : 0xFF2020B0; // Pulsing Red (#FF3030 ABGR)
    } else if (fuelPct <= 0.50f) {
        fuelColor = 0xFF00B8FF; // Warm Orange/Amber (#FFB800 ABGR)
    }

    if (fuelPct > 0.0f) {
        float fillW = 112.0f * fuelPct;
        if (tex.progressBar && tex.progressBar->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.progressBar, 26.0f, 14.0f, fillW, 12.0f, fuelColor);
        } else {
            Renderer2D::DrawFilledRect(26.0f, 14.0f, fillW, 12.0f, fuelColor);
        }
    }

    if (tex.fuelIcon && tex.fuelIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.fuelIcon, 8.0f, 8.0f, 24.0f, 24.0f);
    }

    // Coins directly underneath fuel bar
    if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.coinIcon, 10.0f, 34.0f, 20.0f, 20.0f);
    }
    char coinBuf[32];
    snprintf(coinBuf, sizeof(coinBuf), "%d", hud.coins);
    font.DrawTextShadowed(coinBuf, 34.0f, 33.0f, 0.36f, 0xFF00D7FF, 0xCC000000, 1.5f);

    // 2. Top-Center: Clean Distance + Best Record
    char distBuf[32];
    snprintf(distBuf, sizeof(distBuf), "%dm", hud.distanceMeters);
    font.DrawTextCenteredShadowed(distBuf, 240.0f, 5.0f, 0.54f, 0xFFFFFFFF, 0xCC000000, 1.5f);

    if (hud.bestMeters > 0) {
        char bestBuf[32];
        snprintf(bestBuf, sizeof(bestBuf), "BEST %dm", hud.bestMeters);
        font.DrawTextCenteredShadowed(bestBuf, 240.0f, 35.0f, 0.26f, 0xFF00D7FF, 0xCC000000, 1.2f);
    }

    // 3. Top-Right: Clean Classic Pause Icon Only
    {
        const float px = 448.0f, py = 8.0f, ps = 24.0f;
        Renderer2D::DrawFilledRect(px, py, ps, ps, 0x70000000);
        Renderer2D::DrawFilledRect(px, py, ps, 1.0f, 0xCCFFFFFF);
        Renderer2D::DrawFilledRect(px, py + ps - 1.0f, ps, 1.0f, 0xCCFFFFFF);
        Renderer2D::DrawFilledRect(px, py + 1.0f, 1.0f, ps - 2.0f, 0xCCFFFFFF);
        Renderer2D::DrawFilledRect(px + ps - 1.0f, py + 1.0f, 1.0f, ps - 2.0f, 0xCCFFFFFF);
        // Two crisp vertical pause bars with subtle drop shadow
        Renderer2D::DrawFilledRect(px + 7.0f, py + 7.0f, 4.0f, 12.0f, 0xAA000000);
        Renderer2D::DrawFilledRect(px + 15.0f, py + 7.0f, 4.0f, 12.0f, 0xAA000000);
        Renderer2D::DrawFilledRect(px + 6.0f, py + 6.0f, 4.0f, 12.0f, 0xFFFFFFFF);
        Renderer2D::DrawFilledRect(px + 14.0f, py + 6.0f, 4.0f, 12.0f, 0xFFFFFFFF);
    }

    // 4. Stunt & Distance Milestone Popups (centered upper-middle y=58..98)
    bool hasBanner = (hud.stuntTimer > 0.0f && hud.stuntName) || (hud.milestoneTimer > 0.0f && hud.milestoneCoins > 0);
    float bannerY = 58.0f;
    if (hud.stuntTimer > 0.0f && hud.stuntName) {
        float fade = (hud.stuntTimer < 0.35f) ? (hud.stuntTimer / 0.35f) : 1.0f;
        if (fade < 0.0f) fade = 0.0f;
        unsigned int a = (unsigned int)(fade * 255.0f);
        unsigned int sa = (unsigned int)(fade * 204.0f);
        uint32_t goldA = (a << 24) | 0x0000D7FF;
        uint32_t whiteA = (a << 24) | 0x00FFFFFF;
        uint32_t shdA = (sa << 24);

        font.DrawTextCenteredShadowed(hud.stuntName, 240.0f, bannerY, 0.48f, goldA, shdA, 1.5f);
        char cBuf[32];
        snprintf(cBuf, sizeof(cBuf), "+%d COINS", hud.stuntCoins);
        font.DrawTextCenteredShadowed(cBuf, 240.0f, bannerY + 20.0f, 0.32f, whiteA, shdA, 1.5f);
        bannerY += 38.0f;
    }
    if (hud.milestoneTimer > 0.0f && hud.milestoneCoins > 0) {
        float fade = (hud.milestoneTimer < 0.35f) ? (hud.milestoneTimer / 0.35f) : 1.0f;
        if (fade < 0.0f) fade = 0.0f;
        unsigned int a = (unsigned int)(fade * 255.0f);
        unsigned int sa = (unsigned int)(fade * 204.0f);
        uint32_t greenA = (a << 24) | 0x0040E030;
        uint32_t shdA = (sa << 24);
        char mBuf[40];
        snprintf(mBuf, sizeof(mBuf), "DISTANCE BONUS +%d!", hud.milestoneCoins);
        font.DrawTextCenteredShadowed(mBuf, 240.0f, bannerY, 0.36f, greenA, shdA, 1.5f);
    }

    // Low-Fuel Warning: Icon ONLY (centered upper-middle if no banner, else cleanly below coins)
    if (lowFuel && tex.fuelWarning && tex.fuelWarning->GetWidth() > 0) {
        unsigned int warnAlpha = (unsigned int)(140.0f + 115.0f * pulse);
        if (warnAlpha > 255) warnAlpha = 255;
        uint32_t warnTint = (warnAlpha << 24) | 0x00FFFFFF;
        float warnScale = 1.0f + 0.06f * pulse;
        float ww = 48.0f * warnScale;
        float wh = 48.0f * warnScale;
        float cx = hasBanner ? 34.0f : 240.0f;
        float cy = hasBanner ? 84.0f : 82.0f;
        Renderer2D::DrawSpriteScreen(tex.fuelWarning, cx - ww * 0.5f, cy - wh * 0.5f, ww, wh, warnTint);
    }

    // 5. Bottom-Center: Iconic Analog RPM & Boost Dials (58x58 each)
    const float kDegToRad = 3.1415926535f / 180.0f;
    float rpmVal = hud.rpmSmooth;
    if (rpmVal < 0.0f) rpmVal = 0.0f;
    if (rpmVal > 1.0f) rpmVal = 1.0f;
    float boostVal = hud.boostSmooth;
    if (boostVal < 0.0f) boostVal = 0.0f;
    if (boostVal > 1.0f) boostVal = 1.0f;

    if (tex.meterRpm && tex.meterRpm->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.meterRpm, 178.0f, 208.0f, 58.0f, 58.0f);
    }
    if (tex.meterNeedle && tex.meterNeedle->GetWidth() > 0) {
        float rpmAngle = (-135.0f + 270.0f * rpmVal) * kDegToRad;
        Renderer2D::DrawSpriteScreenRotated(tex.meterNeedle, 207.0f, 237.0f, 9.0f, 34.0f, 0.5f, 0.8125f, rpmAngle);
    }

    if (tex.meterBoost && tex.meterBoost->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.meterBoost, 244.0f, 208.0f, 58.0f, 58.0f);
    }
    if (tex.meterOverheatElectric && tex.meterOverheatElectric->GetWidth() > 0) {
        unsigned int badgeAlpha = (unsigned int)(110.0f + 145.0f * boostVal);
        if (badgeAlpha > 255) badgeAlpha = 255;
        unsigned int badgeCol = (badgeAlpha << 24) | 0x00FFFFFFu;
        if (boostVal > 0.70f) {
            float pulse = 0.5f + 0.5f * sinf(hud.hudTime * 14.0f);
            unsigned int r = (unsigned int)(100.0f + 155.0f * pulse);
            unsigned int g = (unsigned int)(210.0f + 45.0f * pulse);
            badgeCol = 0xFF000000u | (0xFFu << 16) | (g << 8) | r;
        }
        Renderer2D::DrawSpriteScreen(tex.meterOverheatElectric, 264.0f, 243.5f, 18.0f, 18.0f, badgeCol);
    }
    if (tex.meterNeedle && tex.meterNeedle->GetWidth() > 0) {
        float boostAngle = (-135.0f + 270.0f * boostVal) * kDegToRad;
        Renderer2D::DrawSpriteScreenRotated(tex.meterNeedle, 273.0f, 237.0f, 9.0f, 34.0f, 0.5f, 0.8125f, boostAngle);
    }

    // 6. Bottom-Left & Bottom-Right: Matched-tier Pedals (no labels)
    unsigned int brakeColor = hud.brakePressed ? 0xFFFFFFFF : 0xD8FFFFFF;
    Texture* brakeTex = (hud.brakePressed && tex.pedalBrakePressed && tex.pedalBrakePressed->GetWidth() > 0)
                            ? tex.pedalBrakePressed : tex.pedalBrake;
    if (brakeTex && brakeTex->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(brakeTex, 12.0f, 206.0f, 66.0f, 58.0f, brakeColor);
    }

    unsigned int gasColor = hud.gasPressed ? 0xFFFFFFFF : 0xD8FFFFFF;
    Texture* gasTex = (hud.gasPressed && tex.pedalGasPressed && tex.pedalGasPressed->GetWidth() > 0)
                          ? tex.pedalGasPressed : tex.pedalGas;
    if (gasTex && gasTex->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(gasTex, 402.0f, 206.0f, 66.0f, 58.0f, gasColor);
    }
}

inline void Game::RenderGarageOverlay(const GarageState& g, Font& font, const GarageTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // 1. Dark Charcoal/Gunmetal Backdrop (y = 42..222)
    Renderer2D::DrawGradientRect(0.0f, 42.0f, (float)PSP_SCREEN_WIDTH, 180.0f,
                                 0xFF28221D, 0xFF1A1613);
    // Subtle darker horizontal metallic band behind carousel (y = 86..158)
    Renderer2D::DrawFilledRect(0.0f, 86.0f, (float)PSP_SCREEN_WIDTH, 72.0f, 0x40000000);
    Renderer2D::DrawFilledRect(0.0f, 86.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0x28FFFFFF);
    Renderer2D::DrawFilledRect(0.0f, 157.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0x28FFFFFF);

    // 2. Tall Metallic Header Bar (y = 0..42)
    Renderer2D::DrawGradientRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, 42.0f,
                                 0xFF3E3833, 0xFF24201C);
    Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0x30FFFFFF);
    Renderer2D::DrawFilledRect(0.0f, 41.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0xFF0E0C0A);

    // 3 equal-sized tab pills strictly flush inside y = 6..36 (h = 30, w = 96)
    const char* tabNames[3] = { "STAGE", "VEHICLE", "TUNE" };
    for (int t = 0; t < 3; ++t) {
        float px = 10.0f + t * 104.0f;
        bool active = (t == g.garageTab);
        Texture* btnTex = active ? (tex.buttonSmallBlue ? tex.buttonSmallBlue : tex.buttonSmall) : tex.buttonSmall;
        uint32_t btnTint = active ? 0xFFFFFFFF : 0xFFB8B0A8;
        if (btnTex && btnTex->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(btnTex, px, 6.0f, 96.0f, 30.0f, btnTint);
        } else {
            Renderer2D::DrawFilledRect(px, 6.0f, 96.0f, 30.0f, active ? 0xFF4A423A : 0xFF2E2925);
        }
        if (active) {
            Renderer2D::DrawFilledRect(px + 8.0f, 33.0f, 80.0f, 2.0f, 0xFF20D0FF);
        }
        uint32_t textCol = active ? 0xFF20D0FF : 0xFFD0C8C0;
        font.DrawTextCenteredShadowed(tabNames[t], px + 48.0f, 13.0f, 0.29f, textCol, 0xCC000000, 1.2f);
    }

    // Right of Title Bar: coin icon (20x20) + shadowed Gold coin balance
    char strBuf[64];
    snprintf(strBuf, sizeof(strBuf), "%lld", (long long)g.coins);
    float coinTextW = font.GetTextWidth(strBuf, 0.36f);
    float coinTextX = (float)PSP_SCREEN_WIDTH - 10.0f - coinTextW;
    if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.coinIcon, coinTextX - 24.0f, 11.0f, 20.0f, 20.0f);
    }
    font.DrawTextShadowed(strBuf, coinTextX, 11.0f, 0.36f, 0xFF00D7FF, 0xCC000000, 1.5f);

    if (g.garageTab == 0 || g.garageTab == 1) {
        // Tab 0 (Stage Select) or Tab 1 (Vehicle Select): Integrated Carousel Cards
        bool isStageTab = (g.garageTab == 0);
        Texture* prevTex = isStageTab ? tex.stageCarousel[0] : tex.vehicleCarousel[0];
        Texture* selTex  = isStageTab ? tex.stageCarousel[1] : tex.vehicleCarousel[1];
        Texture* nextTex = isStageTab ? tex.stageCarousel[2] : tex.vehicleCarousel[2];

        bool prevUnlocked = isStageTab ? g.stagePrevUnlocked : g.vehiclePrevUnlocked;
        bool selUnlocked  = isStageTab ? g.stageUnlocked     : g.vehicleUnlocked;
        bool nextUnlocked = isStageTab ? g.stageNextUnlocked : g.vehicleNextUnlocked;

        // Side Neighbor Cards (prev at x=12, next at x=358, y=74..142, 110x68 dark bezel)
        const float sideXs[2] = { 12.0f, 358.0f };
        Texture* sideTexs[2] = { prevTex, nextTex };
        bool sideUnlocked[2] = { prevUnlocked, nextUnlocked };
        for (int s = 0; s < 2; ++s) {
            float sx = sideXs[s];
            Renderer2D::DrawFilledRect(sx + 3.0f, 77.0f, 110.0f, 68.0f, 0x60000000);
            Renderer2D::DrawFilledRect(sx, 74.0f, 110.0f, 68.0f, 0xFF524942);
            Renderer2D::DrawFilledRect(sx + 1.0f, 75.0f, 108.0f, 66.0f, 0xFF2B241F);
            if (sideTexs[s] && sideTexs[s]->GetWidth() > 0) {
                uint32_t tint = sideUnlocked[s] ? 0xAACCCCCC : 0x77777777;
                Renderer2D::DrawSpriteScreen(sideTexs[s], sx + 4.0f, 82.0f, 102.0f, 51.0f, tint);
            }
            if (!sideUnlocked[s] && tex.iconLock && tex.iconLock->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.iconLock, sx + 43.0f, 95.0f, 24.0f, 24.0f, 0xCCFFFFFF);
            }
        }

        // Center Active Card (x=140..340, y=52..194, 200x142 unified bezel)
        Renderer2D::DrawFilledRect(143.0f, 55.0f, 200.0f, 142.0f, 0x80000000);
        Renderer2D::DrawFilledRect(140.0f, 52.0f, 200.0f, 142.0f, 0xFF524942);
        Renderer2D::DrawFilledRect(141.0f, 53.0f, 198.0f, 140.0f, 0xFF2B241F);

        // Top artwork area (192x96 at x=144, y=56) inside crisp 2px warm gold border
        uint32_t artRim = selUnlocked ? 0xFF20C8FF : 0xFF888078;
        Renderer2D::DrawFilledRect(142.0f, 54.0f, 196.0f, 100.0f, artRim);
        if (selTex && selTex->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(selTex, 144.0f, 56.0f, 192.0f, 96.0f, selUnlocked ? 0xFFFFFFFF : 0xFF777777);
        } else {
            Renderer2D::DrawFilledRect(144.0f, 56.0f, 192.0f, 96.0f, 0xFF1A1613);
        }
        if (!selUnlocked && tex.iconLock && tex.iconLock->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.iconLock, 220.0f, 84.0f, 40.0f, 40.0f);
        }

        // Integrated bottom title strip (x=144..336, y=154..192, fill 0xFF221D19)
        Renderer2D::DrawFilledRect(144.0f, 154.0f, 192.0f, 37.0f, 0xFF221D19);
        const char* title = isStageTab ? (g.stageName ? g.stageName : "") : (g.vehicleName ? g.vehicleName : "");
        font.DrawTextCenteredShadowed(title, 240.0f, 155.0f, 0.34f, 0xFFFFFFFF, 0xCC000000, 1.2f);

        if (isStageTab) {
            if (g.stageUnlocked) {
                snprintf(strBuf, sizeof(strBuf), "BEST %dm", g.stageBestMeters);
                float tw = font.GetTextWidth(strBuf, 0.24f);
                float totalW = 13.0f + 4.0f + tw;
                float sx = 240.0f - totalW * 0.5f;
                if (tex.star && tex.star->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.star, sx, 174.0f, 13.0f, 13.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 17.0f, 174.0f, 0.24f, 0xFF00D7FF, 0xCC000000, 1.0f);
            } else {
                snprintf(strBuf, sizeof(strBuf), "%d", g.stageUnlockCost);
                float tw = font.GetTextWidth(strBuf, 0.24f);
                float totalW = 13.0f + 4.0f + tw;
                float sx = 240.0f - totalW * 0.5f;
                uint32_t col = (g.coins >= g.stageUnlockCost) ? 0xFF00D7FF : 0xFF5555FF;
                if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, 174.0f, 13.0f, 13.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 17.0f, 174.0f, 0.24f, col, 0xCC000000, 1.0f);
            }
        } else {
            if (g.vehicleUnlocked) {
                Renderer2D::DrawFilledRect(202.0f, 174.0f, 76.0f, 14.0f, 0xFF60E060);
                Renderer2D::DrawFilledRect(203.0f, 175.0f, 74.0f, 12.0f, 0xFF2E9E2E);
                font.DrawTextCenteredShadowed("EQUIPPED", 240.0f, 175.0f, 0.20f, 0xFFFFFFFF, 0xAA000000, 1.0f);
            } else {
                snprintf(strBuf, sizeof(strBuf), "%d", g.vehicleUnlockCost);
                float tw = font.GetTextWidth(strBuf, 0.24f);
                float totalW = 13.0f + 4.0f + tw;
                float sx = 240.0f - totalW * 0.5f;
                uint32_t col = (g.coins >= g.vehicleUnlockCost) ? 0xFF00D7FF : 0xFF5555FF;
                if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, 174.0f, 13.0f, 13.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 17.0f, 174.0f, 0.24f, col, 0xCC000000, 1.0f);
            }
        }

        // Navigation Arrow Badges (22x22 at x=125 and x=333, y=95)
        Renderer2D::DrawFilledRect(125.0f, 95.0f, 22.0f, 22.0f, 0xFF605850);
        Renderer2D::DrawFilledRect(126.0f, 96.0f, 20.0f, 20.0f, 0xCC181412);
        if (tex.iconPrevious && tex.iconPrevious->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.iconPrevious, 129.0f, 100.5f, 14.0f, 11.0f);
        }

        Renderer2D::DrawFilledRect(333.0f, 95.0f, 22.0f, 22.0f, 0xFF605850);
        Renderer2D::DrawFilledRect(334.0f, 96.0f, 20.0f, 20.0f, 0xCC181412);
        if (tex.iconNext && tex.iconNext->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.iconNext, 337.0f, 100.5f, 14.0f, 11.0f);
        }

        // 10 Pagination Dots (y = 203, 6x6 px, 12px pitch)
        int dotCount = isStageTab ? g.stageCount : g.vehicleCount;
        if (dotCount > 16) dotCount = 16;
        int activeIdx = isStageTab ? g.currentStage : g.currentVehicle;
        if (dotCount > 0) {
            float totalDotsW = (float)(dotCount - 1) * 12.0f + 6.0f;
            float dotStartX = 240.0f - totalDotsW * 0.5f;
            for (int d = 0; d < dotCount; ++d) {
                bool isUnl = isStageTab ? g.stageUnlockedList[d] : g.vehicleUnlockedList[d];
                uint32_t dotCol = (d == activeIdx) ? 0xFF00D7FF : (isUnl ? 0xFF5A524C : 0xFF332E2A);
                Renderer2D::DrawFilledRect(dotStartX + d * 12.0f, 203.0f, 6.0f, 6.0f, dotCol);
            }
        }
    } else {
        // Tab 2: Tune / Upgrades (4 Authentic HCR Upgrade Cards)
        const float cy = 52.0f;
        const float cw = 108.0f;
        const float ch = 158.0f;

        for (int i = 0; i < 4; ++i) {
            float cx = 12.0f + i * 116.0f;
            bool focused = (i == g.selectedUpgradeSlot);

            if (tex.upgradeItemBg && tex.upgradeItemBg->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.upgradeItemBg, cx, cy, cw, ch, focused ? 0xFFFFFFFF : 0xFF888888);
            } else {
                Renderer2D::DrawFilledRect(cx, cy, cw, ch, focused ? 0xFF403020 : 0xFF2B241F);
            }

            if (focused && tex.upgradeArrow && tex.upgradeArrow->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.upgradeArrow, cx + (cw - 18.0f) * 0.5f, 44.0f, 18.0f, 7.0f, 0xFF20D0FF);
            }

            // 1. Upgrade Name
            const char* uName = g.upgradeNames[i] ? g.upgradeNames[i] : "";
            font.DrawTextCenteredShadowed(uName, cx + cw * 0.5f, cy + 9.0f, 0.27f,
                                          focused ? 0xFF00D7FF : 0xFFE0E0E0, 0xCC000000, 1.2f);

            // 2. Upgrade Icon (52x52 centered)
            if (tex.upgIcons[i] && tex.upgIcons[i]->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.upgIcons[i], cx + (cw - 52.0f) * 0.5f, cy + 30.0f, 52.0f, 52.0f);
            }

            // 3. Level Badge (88x26) + slim 3px green progress bar along bottom
            float bx = cx + 10.0f;
            float by = cy + 91.0f;
            if (tex.upgradeLevelBg && tex.upgradeLevelBg->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.upgradeLevelBg, bx, by, 88.0f, 26.0f);
            } else {
                Renderer2D::DrawFilledRect(bx, by, 88.0f, 26.0f, 0xFF202020);
            }
            int slotMax = (g.maxUpgradeLevels[i] > 0) ? g.maxUpgradeLevels[i] : g.maxUpgradeLevel;
            snprintf(strBuf, sizeof(strBuf), "LVL %d/%d", g.upgradeLevels[i], slotMax);
            font.DrawTextCenteredShadowed(strBuf, cx + cw * 0.5f, by + 4.0f, 0.26f, 0xFFFFFFFF, 0xCC000000, 1.0f);

            float pct = (slotMax > 0) ? ((float)g.upgradeLevels[i] / (float)slotMax) : 0.0f;
            if (pct < 0.0f) pct = 0.0f;
            if (pct > 1.0f) pct = 1.0f;
            Renderer2D::DrawFilledRect(bx + 4.0f, by + 20.0f, 80.0f, 3.0f, 0x88000000);
            if (pct > 0.0f) {
                Renderer2D::DrawFilledRect(bx + 4.0f, by + 20.0f, 80.0f * pct, 3.0f, 0xFF40E030);
            }

            // 4. Bottom Price Row
            float py = cy + 127.0f;
            if (!g.vehicleUnlocked) {
                font.DrawTextCenteredShadowed("LOCKED", cx + cw * 0.5f, py, 0.27f, 0xFF6060FF, 0xCC000000, 1.2f);
            } else if (g.upgradeLevels[i] >= slotMax) {
                font.DrawTextCenteredShadowed("MAX", cx + cw * 0.5f, py, 0.30f, 0xFF40E030, 0xCC000000, 1.2f);
            } else {
                int cost = g.upgradeCosts[i];
                snprintf(strBuf, sizeof(strBuf), "%d", cost);
                float tw = font.GetTextWidth(strBuf, 0.28f);
                float totalW = 14.0f + 4.0f + tw;
                float sx = cx + (cw - totalW) * 0.5f;
                uint32_t cCol = (g.coins >= cost) ? 0xFF00D7FF : 0xFF5555FF;
                if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, py + 1.0f, 14.0f, 14.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 18.0f, py, 0.28f, cCol, 0xCC000000, 1.2f);
            }
        }
    }

    // 4. Bottom Metallic Footer Dock (y = 222..272)
    Renderer2D::DrawGradientRect(0.0f, 222.0f, (float)PSP_SCREEN_WIDTH, 50.0f,
                                 0xFF38322D, 0xFF201C19);
    Renderer2D::DrawFilledRect(0.0f, 222.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0xFF0E0C0A);
    Renderer2D::DrawFilledRect(0.0f, 223.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0x28FFFFFF);

    // Left Mini-Preview (x=10..90, y=226..268, 80x42 dark bezel with exact 2:1 76x38 artwork)
    Renderer2D::DrawFilledRect(10.0f, 226.0f, 80.0f, 42.0f, 0xFF524942);
    Renderer2D::DrawFilledRect(11.0f, 227.0f, 78.0f, 40.0f, 0xFF221D19);
    Texture* miniTex = (g.garageTab == 0) ? tex.vehicleCarousel[1] : tex.stageCarousel[1];
    const char* miniName = (g.garageTab == 0) ? (g.vehicleName ? g.vehicleName : "") : (g.stageName ? g.stageName : "");
    if (miniTex && miniTex->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(miniTex, 12.0f, 228.0f, 76.0f, 38.0f);
    }
    Renderer2D::DrawFilledRect(12.0f, 254.0f, 76.0f, 12.0f, 0xB4000000);
    {
        float nameScale = 0.20f;
        float nw = font.GetTextWidth(miniName, nameScale);
        if (nw > 70.0f && nw > 0.0f) {
            nameScale *= (70.0f / nw);
        }
        font.DrawTextCenteredShadowed(miniName, 50.0f, 255.0f, nameScale, 0xFFFFFFFF, 0xCC000000, 1.0f);
    }

    // Primary Action Buttons (y = 229..265, h = 36)
    Texture* btnBg = tex.wideButtonBg ? tex.wideButtonBg : tex.wideButtonBgFocus;
    auto drawStartBtn = [&](float bx, float bw) {
        Renderer2D::DrawFilledRect(bx, 229.0f, bw, 36.0f, 0xFFB8E8B8);
        Renderer2D::DrawGradientRect(bx + 1.0f, 230.0f, bw - 2.0f, 34.0f, 0xFF38E038, 0xFF189818);
        Renderer2D::DrawFilledRect(bx + 2.0f, 231.0f, bw - 4.0f, 14.0f, 0x38FFFFFF);
        float tw = font.GetTextWidth("START", 0.36f);
        float totalW = 18.0f + 6.0f + tw;
        float sx = bx + (bw - totalW) * 0.5f;
        if (tex.iconStart && tex.iconStart->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.iconStart, sx, 240.0f, 18.0f, 14.0f);
        }
        font.DrawTextShadowed("START", sx + 24.0f, 237.0f, 0.36f, 0xFFFFFFFF, 0xCC000000, 1.5f);
    };

    auto drawUnlockBtn = [&](float bx, float bw, int cost) {
        bool canAfford = (g.coins >= cost);
        uint32_t tint = canAfford ? 0xFF20C8FF : 0xCC665599;
        if (btnBg && btnBg->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(btnBg, bx, 229.0f, bw, 36.0f, tint);
        } else {
            Renderer2D::DrawFilledRect(bx, 229.0f, bw, 36.0f, canAfford ? 0xFF3A3020 : 0xFF252035);
        }
        snprintf(strBuf, sizeof(strBuf), "UNLOCK %d", cost);
        float tw = font.GetTextWidth(strBuf, 0.30f);
        float totalW = 16.0f + 6.0f + tw;
        float sx = bx + (bw - totalW) * 0.5f;
        if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, 239.0f, 16.0f, 16.0f);
        }
        font.DrawTextShadowed(strBuf, sx + 22.0f, 238.0f, 0.30f, canAfford ? 0xFF00D7FF : 0xFF8888FF, 0xCC000000, 1.2f);
    };

    if (g.garageTab == 0) {
        if (g.stageUnlocked) {
            drawStartBtn(166.0f, 180.0f);
        } else {
            drawUnlockBtn(166.0f, 180.0f, g.stageUnlockCost);
        }
    } else if (g.garageTab == 1) {
        if (g.vehicleUnlocked) {
            // Metallic TUNE button (120x36 at x=152) + Vibrant Green START button (180x36 at x=286)
            if (btnBg && btnBg->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(btnBg, 152.0f, 229.0f, 120.0f, 36.0f, 0xFFD0C8C0);
            } else {
                Renderer2D::DrawFilledRect(152.0f, 229.0f, 120.0f, 36.0f, 0xFF44403C);
            }
            font.DrawTextCenteredShadowed("TUNE", 212.0f, 237.0f, 0.34f, 0xFFFFFFFF, 0xCC000000, 1.4f);
            drawStartBtn(286.0f, 180.0f);
        } else {
            drawUnlockBtn(166.0f, 180.0f, g.vehicleUnlockCost);
        }
    } else {
        if (g.canStartRace) {
            drawStartBtn(166.0f, 180.0f);
        } else {
            if (btnBg && btnBg->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(btnBg, 166.0f, 229.0f, 180.0f, 36.0f, 0xCC665599);
            } else {
                Renderer2D::DrawFilledRect(166.0f, 229.0f, 180.0f, 36.0f, 0xFF252035);
            }
            font.DrawTextCenteredShadowed("LOCKED", 256.0f, 237.0f, 0.34f, 0xFF8888FF, 0xCC000000, 1.4f);
        }
    }
}

inline void Game::RenderPauseOverlay(const PauseState& p, Font& font, const PauseTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // Dim frozen race frame underneath
    Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, 0xB8000000);

    // Centered sleek dark gunmetal modal card (w=276, h=216, x=102, y=28)
    const float cardX = 102.0f;
    const float cardY = 28.0f;
    const float cardW = 276.0f;
    const float cardH = 216.0f;

    // Drop shadow + 1px steel outer border + charcoal/gunmetal body
    Renderer2D::DrawFilledRect(cardX + 4.0f, cardY + 4.0f, cardW, cardH, 0x80000000);
    Renderer2D::DrawFilledRect(cardX, cardY, cardW, cardH, 0xFF5A524C);
    Renderer2D::DrawGradientRect(cardX + 1.0f, cardY + 1.0f, cardW - 2.0f, cardH - 2.0f,
                                 0xF02B241F, 0xF0241E1A);

    // Dark metallic header band (h=32)
    Renderer2D::DrawGradientRect(cardX + 1.0f, cardY + 1.0f, cardW - 2.0f, 32.0f,
                                 0xFF3E3833, 0xFF24201C);
    Renderer2D::DrawFilledRect(cardX + 1.0f, cardY + 1.0f, cardW - 2.0f, 1.0f, 0x30FFFFFF);
    Renderer2D::DrawFilledRect(cardX + 1.0f, cardY + 33.0f, cardW - 2.0f, 1.0f, 0xFF0E0C0A);
    font.DrawTextCenteredShadowed("PAUSED", 240.0f, cardY + 7.0f, 0.40f, 0xFFFFFFFF, 0xCC000000, 1.4f);

    const float rowX = cardX + 20.0f;
    const float rowW = cardW - 40.0f; // 236
    const float rowH = 28.0f;
    const float rowPitch = 33.0f;
    const float rowStartY = cardY + 42.0f; // y = 70..230

    Texture* btnSmall = tex.buttonSmall;
    Texture* btnSmallBlue = tex.buttonSmallBlue;
    if (!btnSmall) {
        static Texture sFallbackBtnSmall;
        if (sFallbackBtnSmall.GetWidth() == 0) sFallbackBtnSmall.LoadPNG("assets/button-small.png");
        btnSmall = &sFallbackBtnSmall;
    }
    if (!btnSmallBlue) {
        static Texture sFallbackBtnSmallBlue;
        if (sFallbackBtnSmallBlue.GetWidth() == 0) sFallbackBtnSmallBlue.LoadPNG("assets/button-small-blue.png");
        btnSmallBlue = &sFallbackBtnSmallBlue;
    }

    // Rows 0..2: RESUME, RESTART, GARAGE
    const char* actionLabels[3] = { "RESUME", "RESTART", "GARAGE" };
    Texture* actionIcons[3] = { tex.iconStart, tex.iconRestart, tex.iconPrevious };
    const float iconWs[3] = { 15.0f, 15.0f, 15.0f };
    const float iconHs[3] = { 11.0f, 14.0f, 11.0f };

    for (int i = 0; i < 3; ++i) {
        float ry = rowStartY + (float)i * rowPitch;
        bool focused = (p.menuIndex == i);

        if (i == 0 && focused) {
            // Glossy green primary action button
            Renderer2D::DrawFilledRect(rowX, ry, rowW, rowH, 0xFFB8E8B8);
            Renderer2D::DrawGradientRect(rowX + 1.0f, ry + 1.0f, rowW - 2.0f, rowH - 2.0f,
                                         0xFF38E038, 0xFF189818);
            Renderer2D::DrawFilledRect(rowX + 2.0f, ry + 2.0f, rowW - 4.0f, 11.0f, 0x38FFFFFF);
        } else {
            Texture* btnTex = focused ? (btnSmallBlue ? btnSmallBlue : btnSmall) : btnSmall;
            if (btnTex && btnTex->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(btnTex, rowX, ry, rowW, rowH,
                                             focused ? 0xFFFFFFFF : 0xFFD0D0D0);
            } else {
                Renderer2D::DrawGradientRect(rowX, ry, rowW, rowH,
                                             focused ? 0xFF4A423B : 0xFF342E2A,
                                             focused ? 0xFF302A25 : 0xFF24201C);
            }
            if (focused) {
                Renderer2D::DrawFilledRect(rowX + 10.0f, ry + rowH - 3.0f, rowW - 20.0f, 2.0f, 0xFF20D0FF);
            }
        }

        const float textScale = 0.30f;
        float tw = font.GetTextWidth(actionLabels[i], textScale);
        float iw = iconWs[i];
        float ih = iconHs[i];
        bool hasIcon = (actionIcons[i] && actionIcons[i]->GetWidth() > 0);
        float totalW = hasIcon ? (iw + 7.0f + tw) : tw;
        float sx = rowX + (rowW - totalW) * 0.5f;
        if (hasIcon) {
            float iconY = ry + (rowH - ih) * 0.5f;
            if (i == 1) {
                Renderer2D::DrawSpriteScreen(actionIcons[i], sx + 1.0f, iconY + 1.0f, iw, ih, 0xAA000000);
            }
            Renderer2D::DrawSpriteScreen(actionIcons[i], sx, iconY, iw, ih);
            sx += iw + 7.0f;
        }
        uint32_t txtCol = (i == 0 && focused) ? 0xFFFFFFFF : (focused ? 0xFF20D0FF : 0xFFFFFFFF);
        font.DrawTextShadowed(actionLabels[i], sx, ry + 6.0f, textScale, txtCol, 0xCC000000, 1.3f);
    }

    // Rows 3..4: MUSIC, SFX sliders
    const char* volLabels[2] = { "MUSIC", "SFX" };
    float vols[2] = { p.musicVolume, p.sfxVolume };
    Texture* volIconsOn[2] = { tex.btnMusicEnabled, tex.btnSoundEnabled };
    Texture* volIconsOff[2] = { tex.btnMusicDisabled, tex.btnSoundDisabled };

    for (int v = 0; v < 2; ++v) {
        int rowIdx = 3 + v;
        float ry = rowStartY + (float)rowIdx * rowPitch;
        bool focused = (p.menuIndex == rowIdx);

        float vol = vols[v];
        if (vol < 0.0f) vol = 0.0f;
        if (vol > 1.0f) vol = 1.0f;

        if (focused) {
            Renderer2D::DrawFilledRect(rowX, ry, rowW, rowH, 0xFF00D7FF);
            Renderer2D::DrawFilledRect(rowX + 1.0f, ry + 1.0f, rowW - 2.0f, rowH - 2.0f, 0xFF383028);
            Renderer2D::DrawFilledRect(rowX + 1.0f, ry + 1.0f, 3.0f, rowH - 2.0f, 0xFF00D7FF);
        } else {
            Renderer2D::DrawFilledRect(rowX, ry, rowW, rowH, 0xFF423B36);
            Renderer2D::DrawFilledRect(rowX + 1.0f, ry + 1.0f, rowW - 2.0f, rowH - 2.0f, 0xCC1E1916);
        }

        Texture* vIcon = (vol > 0.01f) ? volIconsOn[v] : volIconsOff[v];
        if (vIcon && vIcon->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(vIcon, rowX + 6.0f, ry + 3.0f, 22.0f, 22.0f);
        }

        font.DrawTextShadowed(volLabels[v], rowX + 33.0f, ry + 7.0f, 0.25f,
                              focused ? 0xFF00D7FF : 0xFFE0D8D0, 0xCC000000, 1.1f);

        // Slider track (x = rowX + 86, w = 100, h = 10)
        const float slX = rowX + 86.0f;
        const float slY = ry + 9.0f;
        const float slW = 100.0f;
        const float slH = 10.0f;
        if (tex.sliderBg && tex.sliderBg->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.sliderBg, slX, slY, slW, slH, 0xFF55504C);
        } else {
            Renderer2D::DrawFilledRect(slX, slY, slW, slH, 0xFF14110F);
        }
        if (vol > 0.0f) {
            if (tex.sliderProgress && tex.sliderProgress->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.sliderProgress, slX, slY, slW * vol, slH);
            } else {
                Renderer2D::DrawFilledRect(slX, slY, slW * vol, slH, 0xFF38E038);
            }
        }
        if (tex.sliderThumb && tex.sliderThumb->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.sliderThumb, slX + slW * vol - 4.0f, ry + 7.0f, 8.0f, 14.0f);
        } else {
            Renderer2D::DrawFilledRect(slX + slW * vol - 3.0f, ry + 7.0f, 6.0f, 14.0f, 0xFFFFFFFF);
        }

        char pctBuf[16];
        snprintf(pctBuf, sizeof(pctBuf), "%d%%", (int)(vol * 100.0f + 0.5f));
        float pctW = font.GetTextWidth(pctBuf, 0.24f);
        font.DrawTextShadowed(pctBuf, rowX + rowW - 6.0f - pctW, ry + 7.5f, 0.24f,
                              focused ? 0xFFFFFFFF : 0xFFC8C0B8, 0xCC000000, 1.0f);
    }
}

inline void Game::RenderGameOverOverlay(const GameOverState& go, Font& font, const GameOverTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // Dim frozen race frame underneath
    Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, 0xB8000000);

    // Centered dark charcoal/gunmetal results card (w=340, h=218, x=70, y=27)
    const float cardX = 70.0f;
    const float cardY = 27.0f;
    const float cardW = 340.0f;
    const float cardH = 218.0f;

    Renderer2D::DrawFilledRect(cardX + 4.0f, cardY + 4.0f, cardW, cardH, 0x80000000);
    Renderer2D::DrawFilledRect(cardX, cardY, cardW, cardH, 0xFF5A524C);
    Renderer2D::DrawGradientRect(cardX + 1.0f, cardY + 1.0f, cardW - 2.0f, cardH - 2.0f,
                                 0xF02B241F, 0xF0241E1A);

    // Top Status Banner (h=40)
    const float hdrY = cardY + 1.0f;
    const float hdrH = 40.0f;
    uint32_t hdrTop = go.driverDown ? 0xFF2828B8 : 0xFF1078D8;
    uint32_t hdrBot = go.driverDown ? 0xFF181878 : 0xFF084898;
    Renderer2D::DrawGradientRect(cardX + 1.0f, hdrY, cardW - 2.0f, hdrH, hdrTop, hdrBot);
    Renderer2D::DrawFilledRect(cardX + 1.0f, hdrY, cardW - 2.0f, 1.0f, 0x38FFFFFF);
    Renderer2D::DrawFilledRect(cardX + 1.0f, hdrY + hdrH, cardW - 2.0f, 1.0f, 0xFF0E0C0A);

    const char* titleText = go.driverDown ? "DRIVER DOWN" : "OUT OF FUEL";
    if (go.isNewRecord) {
        font.DrawTextShadowed(titleText, cardX + 14.0f, hdrY + 10.0f, 0.42f, 0xFFFFFFFF, 0xCC000000, 1.5f);

        const char* recLabel = "NEW RECORD!";
        float recW = font.GetTextWidth(recLabel, 0.22f);
        float badgeW = 14.0f + 4.0f + recW + 12.0f;
        float badgeH = 22.0f;
        float badgeX = cardX + cardW - 10.0f - badgeW;
        float badgeY = hdrY + 9.0f;
        Renderer2D::DrawFilledRect(badgeX, badgeY, badgeW, badgeH, 0xFF00D7FF);
        Renderer2D::DrawFilledRect(badgeX + 1.0f, badgeY + 1.0f, badgeW - 2.0f, badgeH - 2.0f, 0xFF1A2838);
        if (tex.star && tex.star->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.star, badgeX + 5.0f, badgeY + 4.0f, 14.0f, 14.0f);
        }
        font.DrawTextShadowed(recLabel, badgeX + 22.0f, badgeY + 5.0f, 0.22f, 0xFF00D7FF, 0xCC000000, 1.0f);
    } else {
        font.DrawTextCenteredShadowed(titleText, 240.0f, hdrY + 9.0f, 0.44f, 0xFFFFFFFF, 0xCC000000, 1.5f);
    }

    // Compact Results Breakdown Table (x = cardX + 16 .. cardX + cardW - 16)
    const float tblX = cardX + 16.0f;
    const float tblW = cardW - 32.0f; // 308
    const float tblR = tblX + tblW;
    char buf[64];

    // Row 0: DISTANCE
    float ry = 76.0f;
    font.DrawTextShadowed("DISTANCE", tblX, ry + 1.0f, 0.26f, 0xFFD0C8C0, 0xCC000000, 1.0f);
    snprintf(buf, sizeof(buf), "BEST %dm", go.bestMeters);
    float bestW = font.GetTextWidth(buf, 0.22f);
    font.DrawTextShadowed(buf, tblR - bestW, ry + 3.0f, 0.22f, 0xFF00D7FF, 0xCC000000, 1.0f);
    snprintf(buf, sizeof(buf), "%dm", go.distanceMeters);
    float distW = font.GetTextWidth(buf, 0.28f);
    font.DrawTextShadowed(buf, tblR - bestW - 10.0f - distW, ry, 0.28f, 0xFFFFFFFF, 0xCC000000, 1.1f);
    Renderer2D::DrawFilledRect(tblX, ry + 20.0f, tblW, 1.0f, 0x22FFFFFF);

    // Rows 1..3: COINS COLLECTED, STUNT BONUS, DISTANCE BONUS
    const char* bonusLabels[3] = { "COINS COLLECTED", "STUNT BONUS", "DISTANCE BONUS" };
    const int bonusVals[3] = { go.coinsCollected, go.stuntBonus, go.distanceBonus };
    const uint32_t bonusCols[3] = { 0xFFFFFFFF, 0xFF55FF55, 0xFFE8E0D8 };

    for (int i = 0; i < 3; ++i) {
        ry = 99.0f + (float)i * 23.0f;
        font.DrawTextShadowed(bonusLabels[i], tblX, ry + 1.0f, 0.26f, 0xFFD0C8C0, 0xCC000000, 1.0f);
        snprintf(buf, sizeof(buf), "+%d", bonusVals[i]);
        float vw = font.GetTextWidth(buf, 0.27f);
        if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.coinIcon, tblR - vw - 18.0f, ry + 1.0f, 14.0f, 14.0f);
        }
        font.DrawTextShadowed(buf, tblR - vw, ry, 0.27f, bonusCols[i], 0xCC000000, 1.1f);
        if (i < 2) {
            Renderer2D::DrawFilledRect(tblX, ry + 20.0f, tblW, 1.0f, 0x22FFFFFF);
        }
    }

    // Highlighted TOTAL EARNED summary strip (y = 168..192)
    const float sumY = 168.0f;
    Renderer2D::DrawFilledRect(tblX - 4.0f, sumY, tblW + 8.0f, 24.0f, 0x44000000);
    Renderer2D::DrawFilledRect(tblX - 4.0f, sumY, tblW + 8.0f, 1.0f, 0x30FFFFFF);
    font.DrawTextShadowed("TOTAL EARNED", tblX, sumY + 4.0f, 0.28f, 0xFFFFFFFF, 0xCC000000, 1.2f);

    int totalEarned = go.coinsCollected + go.stuntBonus + go.distanceBonus;
    snprintf(buf, sizeof(buf), "+%d", totalEarned);
    float totW = font.GetTextWidth(buf, 0.33f);
    if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.coinIcon, tblR - totW - 23.0f, sumY + 3.0f, 18.0f, 18.0f);
    }
    font.DrawTextShadowed(buf, tblR - totW, sumY + 2.0f, 0.33f, 0xFF00D7FF, 0xCC000000, 1.3f);

    // Bottom Action Buttons (y = 199..233, h = 34) - Garage tab style (button-small / button-small-blue)
    const float btnY = 199.0f;
    const float btnH = 34.0f;
    const float btnW = 148.0f;
    const float btnGap = 14.0f;
    const float garX = cardX + (cardW - (btnW * 2.0f + btnGap)) * 0.5f; // 85.0f
    const float retX = garX + btnW + btnGap; // 247.0f

    Texture* btnSmall = tex.buttonSmall;
    Texture* btnSmallBlue = tex.buttonSmallBlue;
    if (!btnSmall) {
        static Texture sFallbackBtnSmall;
        if (sFallbackBtnSmall.GetWidth() == 0) sFallbackBtnSmall.LoadPNG("assets/button-small.png");
        btnSmall = &sFallbackBtnSmall;
    }
    if (!btnSmallBlue) {
        static Texture sFallbackBtnSmallBlue;
        if (sFallbackBtnSmallBlue.GetWidth() == 0) sFallbackBtnSmallBlue.LoadPNG("assets/button-small-blue.png");
        btnSmallBlue = &sFallbackBtnSmallBlue;
    }

    auto drawFooterTabBtn = [&](float bx, bool focused, Texture* icon, float iconW, float iconH, const char* label, bool iconShadow) {
        Texture* btnTex = focused ? (btnSmallBlue ? btnSmallBlue : btnSmall) : btnSmall;
        if (btnTex && btnTex->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(btnTex, bx, btnY, btnW, btnH,
                                         focused ? 0xFFFFFFFF : 0xFFD0D0D0);
        } else {
            Renderer2D::DrawGradientRect(bx, btnY, btnW, btnH,
                                         focused ? 0xFF4A423B : 0xFF342E2A,
                                         focused ? 0xFF302A25 : 0xFF24201C);
        }
        if (focused) {
            Renderer2D::DrawFilledRect(bx + 10.0f, btnY + btnH - 3.0f, btnW - 20.0f, 2.0f, 0xFF20D0FF);
        }
        float lw = font.GetTextWidth(label, 0.31f);
        bool hasIcon = (icon && icon->GetWidth() > 0);
        float totBtnW = hasIcon ? (iconW + 7.0f + lw) : lw;
        float lx = bx + (btnW - totBtnW) * 0.5f;
        if (hasIcon) {
            float iconY = btnY + (btnH - iconH) * 0.5f;
            if (iconShadow) {
                Renderer2D::DrawSpriteScreen(icon, lx + 1.0f, iconY + 1.0f, iconW, iconH, 0xAA000000);
            }
            Renderer2D::DrawSpriteScreen(icon, lx, iconY, iconW, iconH);
            lx += iconW + 7.0f;
        }
        font.DrawTextShadowed(label, lx, btnY + 8.0f, 0.31f,
                              focused ? 0xFF20D0FF : 0xFFFFFFFF, 0xCC000000, 1.3f);
    };

    drawFooterTabBtn(garX, (go.cursor == 1), tex.iconPrevious, 15.0f, 11.0f, "GARAGE", false);
    drawFooterTabBtn(retX, (go.cursor == 0), tex.iconRestart, 16.0f, 15.0f, "RETRY", true);
}

#endif // HCR_GAME_H

