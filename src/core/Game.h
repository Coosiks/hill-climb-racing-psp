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
    Texture* star;
    Texture* meterRpm;
    Texture* meterBoost;
    Texture* meterOverheatElectric;
    Texture* meterNeedle;
    Texture* pedalGas;
    Texture* pedalGasPressed;
    Texture* pedalBrake;
    Texture* pedalBrakePressed;
    Texture* uiRoundFill;
    Texture* uiRoundBorder;
};

struct HudState {
    float fuelPct;
    int distanceMeters;
    int bestMeters;
    int stageGoalDist;
    int stageGoalLevel;
    bool stageGoalCompleted;
    bool showPedals;
    int coins;
    float rpmSmooth;
    float boostSmooth;
    float hudTime;
    float lowFuelBeepTimer;
    bool burningInLava;
    bool brakePressed;
    bool gasPressed;
    float stuntTimer;
    const char* stuntName;
    int stuntCoins;
    float milestoneTimer;
    const char* milestoneLabel;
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
    Texture* uiIconCircle;
    Texture* uiPspIcons;
    Texture* uiRoundFill;
    Texture* uiRoundBorder;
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
    bool stageUnlockedList[20];

    const char* vehicleName;
    bool vehicleUnlocked;
    bool vehiclePrevUnlocked;
    bool vehicleNextUnlocked;
    int vehicleUnlockCost;
    int vehicleCount;
    int currentVehicle;
    bool vehicleUnlockedList[20];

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
    Texture* uiRoundFill;
    Texture* uiRoundBorder;
    Texture* uiPspIcons;
};

struct PauseState {
    int menuIndex;
    float musicVolume;
    float sfxVolume;
    bool showPedals;
    const char* stageName;
    int distanceMeters;
};

struct GameOverTextures {
    Texture* buttonBg;
    Texture* buttonSmall;
    Texture* buttonSmallBlue;
    Texture* iconRestart;
    Texture* iconPrevious;
    Texture* star;
    Texture* coinIcon;
    Texture* uiRoundFill;
    Texture* uiRoundBorder;
    Texture* uiPspIcons;
};

struct GameOverState {
    bool driverDown;
    bool isNewRecord;
    int distanceMeters;
    int bestMeters;
    int stageGoalDist;
    int stageGoalLevel;
    bool stageGoalCompleted;
    int distanceBonusPaid;
    int distanceBonusPending;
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
    void FlushPendingDistanceBonus();
    void UpdateGameOverBonusTick(float dt);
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
    int GetStageGoalLevel() const { return mStageGoalLevel; }
    int GetStageGoalDist() const { return mStageGoalDist; }
    int GetStageGoalReward() const { return mStageGoalReward; }
    bool IsStageGoalCompleted() const { return mStageGoalCompleted; }
    int GetDistanceBonusPaid() const { return mDistanceBonusPaid; }
    int GetDistanceBonusPending() const { return mDistanceBonusPending; }
    int GetStuntCountAirTime() const { return mStuntCountAirTime; }
    int GetStuntCountFlip() const { return mStuntCountFlip; }
    int GetStuntCountBackflip() const { return mStuntCountBackflip; }
    int GetStuntCountNeckFlip() const { return mStuntCountNeckFlip; }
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
    int mStageGoalLevel;
    int mStageGoalDist;
    int mStageGoalReward;
    bool mStageGoalCompleted;
    int mDistanceBonusPaid;
    int mDistanceBonusPending;
    float mGameOverBonusDelay;
    float mGameOverBonusTick;
    float mRaceTime;
    int mStuntCountAirTime;
    int mStuntCountFlip;
    int mStuntCountBackflip;
    int mStuntCountNeckFlip;
    bool mIsNewRecord;
    float mMaxDistance;
    bool mGameOverReasonDriverDown;
    bool mResultsCommitted;

    // Stunt & milestone banners (2-slot stack)
    float mStuntTimer;
    const char* mStuntName;
    int mStuntCoins;
    float mMilestoneTimer;
    char mMilestoneBannerBuf[40];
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
    Texture mTexUIIconCircle;
    Texture mTexUIPspIcons;
    Texture mTexUIRoundFill;
    Texture mTexUIRoundBorder;
    Texture mTexUIIconRestart;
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

namespace HcrUI {
    // Shared OPAQUE cool dark-slate UI palette (ABGR 0xAABBGGRR, little-endian: R low, B byte 2; B > G > R)
    static const unsigned int kUICardBg          = 0xFF2A2521u; // RGB(33, 37, 42)  - main card body & garage center
    static const unsigned int kUIPanelBg         = 0xFF38312Cu; // RGB(44, 49, 56)  - headers, footer, inactive buttons/tabs/OFF
    static const unsigned int kUIRecessedBg      = 0xFF1F1B17u; // RGB(23, 27, 31)  - tracks, LVL box, TOTAL EARNED
    static const unsigned int kUIBorderSteel     = 0xFF665D56u; // RGB(86, 93, 102) - crisp 1px steel border
    static const unsigned int kUIRowBg           = 0xFF2F2A25u; // RGB(37, 42, 47)  - unfocused setting row
    static const unsigned int kUIRowFocusBg      = 0xFF443D36u; // RGB(54, 61, 68)  - focused setting row / active TUNE card
    static const unsigned int kColCardFill       = kUICardBg;
    static const unsigned int kColCardBorder     = kUIBorderSteel;
    static const unsigned int kColTrackFill      = kUIRecessedBg;
    static const unsigned int kColTrackBorder    = kUIBorderSteel;
    static const unsigned int kColGreenFill      = 0xFF2E9E2Eu; // RGB(46, 158, 46) - EQUIPPED / START / ON
    static const unsigned int kColGreenBorder    = 0xFF68DC68u; // RGB(104, 220, 104)
    static const unsigned int kColBlueFill       = 0xFF7A4E24u; // RGB(36, 78, 122) - active blue tab/button
    static const unsigned int kColGold           = 0xFF38D8FFu; // RGB(255, 216, 56)
    static const unsigned int kColGoldBorder     = 0xFF38C8FFu; // RGB(255, 200, 56)
    static const unsigned int kColSlateFill      = kUIPanelBg;
    static const unsigned int kColSlateBorder    = kUIBorderSteel;
    static const unsigned int kColRowFill        = kUIRowBg;
    static const unsigned int kColRowFocusFill   = kUIRowFocusBg;
    static const unsigned int kColRowBorder      = 0xFF544C45u; // RGB(69, 76, 84)
    static const unsigned int kColSliderFill     = 0xFF9C6630u; // RGB(48, 102, 156)
    static const unsigned int kColHeaderRed      = 0xFF242498u; // RGB(152, 36, 36) - DRIVER DOWN
    static const unsigned int kColHeaderAmber    = 0xFF1A68B8u; // RGB(184, 104, 26) - OUT OF FUEL

    static inline void DrawRound9(Texture* t, float x, float y, float w, float h, float r, unsigned int col) {
        if (!t || t->GetWidth() <= 0) {
            Renderer2D::DrawFilledRect(x, y, w, h, col);
            return;
        }
        float c = r;
        if (c > w * 0.5f) c = w * 0.5f;
        if (c > h * 0.5f) c = h * 0.5f;
        const float u0 = 0.0f, u1 = 0.25f, u2 = 0.75f, u3 = 1.0f;
        const float v0 = 0.0f, v1 = 0.25f, v2 = 0.75f, v3 = 1.0f;
        float x0 = x, x1 = x + c, x2 = x + w - c, x3 = x + w;
        float y0 = y, y1 = y + c, y2 = y + h - c, y3 = y + h;
        Renderer2D::DrawQuad(t, x0, y0, x1, y1, u0, v0, u1, v1, col);
        Renderer2D::DrawQuad(t, x2, y0, x3, y1, u2, v0, u3, v1, col);
        Renderer2D::DrawQuad(t, x0, y2, x1, y3, u0, v2, u1, v3, col);
        Renderer2D::DrawQuad(t, x2, y2, x3, y3, u2, v2, u3, v3, col);
        if (x2 > x1) {
            Renderer2D::DrawQuad(t, x1, y0, x2, y1, u1, v0, u2, v1, col);
            Renderer2D::DrawQuad(t, x1, y2, x2, y3, u1, v2, u2, v3, col);
        }
        if (y2 > y1) {
            Renderer2D::DrawQuad(t, x0, y1, x1, y2, u0, v1, u1, v2, col);
            Renderer2D::DrawQuad(t, x2, y1, x3, y2, u2, v1, u3, v2, col);
        }
        if (x2 > x1 && y2 > y1) {
            Renderer2D::DrawQuad(t, x1, y1, x2, y2, u1, v1, u2, v2, col);
        }
    }

    static inline void DrawPspIcon(Texture* atlas, int slot, float x, float y, float size, unsigned int col = 0xFFFFFFFFu) {
        if (!atlas || atlas->GetWidth() <= 0) return;
        float u0 = (float)slot * 0.125f;
        float u1 = u0 + 0.125f;
        Renderer2D::DrawQuad(atlas, x, y, x + size, y + size, u0, 0.0f, u1, 1.0f, col);
    }

    static inline void DrawSolidCardHeader(Texture* fillTex, float cardX, float cardY, float cardW, float hdrH, float r, unsigned int col) {
        float x = cardX + 1.0f;
        float y = cardY + 1.0f;
        float w = cardW - 2.0f;
        float cr = r - 1.0f;
        if (cr < 1.0f) cr = 1.0f;
        if (cr > hdrH * 0.5f) cr = hdrH * 0.5f;
        // Rounded top half + flat bottom half of exact same solid color (zero seams, zero gradient!)
        DrawRound9(fillTex, x, y, w, hdrH, cr, col);
        Renderer2D::DrawFilledRect(x, y + cr, w, hdrH - cr, col);
    }
}

inline void Game::RenderHUDOverlay(const HudState& hud, Font& font, const HudTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // 1. Top-Left: Fuel Jerrycan (x=8..30) + 4px gap + Rounded Track (x=34..146, y=11..27)
    float fuelPct = hud.fuelPct;
    if (fuelPct < 0.0f) fuelPct = 0.0f;
    if (fuelPct > 1.0f) fuelPct = 1.0f;

    if (tex.fuelIcon && tex.fuelIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.fuelIcon, 8.0f, 8.0f, 22.0f, 22.0f);
    }

    const float trkX = 34.0f, trkY = 11.0f, trkW = 112.0f, trkH = 16.0f;
    HcrUI::DrawRound9(tex.uiRoundFill, trkX, trkY, trkW, trkH, 4.0f, HcrUI::kColTrackFill);

    bool lowFuel = (fuelPct < 0.15f);
    float pulse = 0.5f + 0.5f * sinf(hud.hudTime * 8.0f);
    uint32_t fuelColor = HcrUI::kColGreenFill;
    if (hud.burningInLava) {
        float lavaPulse = 0.5f + 0.5f * sinf(hud.hudTime * 6.0f);
        fuelColor = (lavaPulse > 0.45f) ? 0xFF2828FFu : 0xFF1818B0u;
    } else if (fuelPct <= 0.15f) {
        fuelColor = (pulse > 0.45f) ? 0xFF3030FFu : 0xFF2020B0u;
    } else if (fuelPct <= 0.50f) {
        fuelColor = 0xFF00B8FFu;
    }

    // Flat inner fill strictly inset by 2px so it never overflows track bounds at any %
    if (fuelPct > 0.0f) {
        float fillW = (trkW - 4.0f) * fuelPct;
        if (fillW > 0.0f) {
            Renderer2D::DrawFilledRect(trkX + 2.0f, trkY + 2.0f, fillW, trkH - 4.0f, fuelColor);
        }
    }
    HcrUI::DrawRound9(tex.uiRoundBorder, trkX, trkY, trkW, trkH, 4.0f, HcrUI::kColSlateBorder);

    // Coins directly underneath fuel bar
    if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.coinIcon, 10.0f, 34.0f, 18.0f, 18.0f);
    }
    char coinBuf[32];
    snprintf(coinBuf, sizeof(coinBuf), "%d", hud.coins);
    font.DrawTextShadowed(coinBuf, 33.0f, 34.0f, 0.34f, HcrUI::kColGold, 0xCC000000u, 1.4f);

    // 2. Top-Center: Clean Distance + Best Record (%dm / %dm goal format @ 0x7a295)
    char distBuf[40];
    if (hud.stageGoalDist > 0 && !hud.stageGoalCompleted) {
        snprintf(distBuf, sizeof(distBuf), "%dm / %dm", hud.distanceMeters, hud.stageGoalDist);
    } else {
        snprintf(distBuf, sizeof(distBuf), "%dm", hud.distanceMeters);
    }
    font.DrawTextCenteredShadowed(distBuf, 240.0f, 5.0f, 0.50f, 0xFFFFFFFFu, 0xCC000000u, 1.5f);

    if (hud.bestMeters > 0) {
        char bestBuf[32];
        snprintf(bestBuf, sizeof(bestBuf), "BEST %dm", hud.bestMeters);
        if (tex.star && tex.star->GetWidth() > 0) {
            float bw = font.GetTextWidth(bestBuf, 0.25f);
            float starSz = 12.0f;
            float totalW = starSz + 3.0f + bw;
            float sx = 240.0f - totalW * 0.5f;
            float sy = 33.5f;
            // 4-pass +-1px dark outline so gold star pops cleanly on bright Haunted/Desert skies
            Renderer2D::DrawSpriteScreen(tex.star, sx - 1.0f, sy, starSz, starSz, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, sx + 1.0f, sy, starSz, starSz, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, sx, sy - 1.0f, starSz, starSz, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, sx, sy + 1.0f, starSz, starSz, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, sx, sy, starSz, starSz, 0xFF20C8FFu);
            font.DrawTextShadowed(bestBuf, sx + starSz + 3.0f, 33.0f, 0.25f, HcrUI::kColGold, 0xCC000000u, 1.2f);
        } else {
            font.DrawTextCenteredShadowed(bestBuf, 240.0f, 33.0f, 0.25f, HcrUI::kColGold, 0xCC000000u, 1.2f);
        }
    }

    // 3. Top-Right: Solid rounded pause button (||) + compact START micro-label
    {
        const float px = 448.0f, py = 7.0f, ps = 24.0f;
        HcrUI::DrawRound9(tex.uiRoundFill, px, py, ps, ps, 5.0f, 0xDD38322Du);
        HcrUI::DrawRound9(tex.uiRoundBorder, px, py, ps, ps, 5.0f, HcrUI::kColSlateBorder);
        Renderer2D::DrawFilledRect(px + 6.5f, py + 6.0f, 4.0f, 12.0f, 0xFFFFFFFFu);
        Renderer2D::DrawFilledRect(px + 13.5f, py + 6.0f, 4.0f, 12.0f, 0xFFFFFFFFu);
        font.DrawTextCenteredShadowed("START", px + ps * 0.5f, py + ps + 2.0f, 0.145f, 0xDCE0E4E8u, 0xCC000000u, 0.9f);
    }

    // 4. Event Pill (Slot 1) & Stunt Text (Slot 2) with crisp spacing
    bool hasMilestone = (hud.milestoneTimer > 0.0f && hud.milestoneCoins > 0);
    bool hasStunt = (hud.stuntTimer > 0.0f && hud.stuntName);
    bool hasBanner = hasMilestone || hasStunt;
    float bannerY = 56.0f;

    if (hasMilestone) {
        float fade = (hud.milestoneTimer < 0.35f) ? (hud.milestoneTimer / 0.35f) : 1.0f;
        if (fade < 0.0f) fade = 0.0f;
        unsigned int a = (unsigned int)(fade * 255.0f);
        unsigned int sa = (unsigned int)(fade * 204.0f);
        char mBuf[48];
        if (hud.milestoneLabel && hud.milestoneLabel[0] != '\0') {
            snprintf(mBuf, sizeof(mBuf), "%s +%d", hud.milestoneLabel, hud.milestoneCoins);
        } else {
            snprintf(mBuf, sizeof(mBuf), "LEVEL BONUS +%d", hud.milestoneCoins);
        }
        float mw = font.GetTextWidth(mBuf, 0.25f) + 18.0f;
        if (mw < 120.0f) mw = 120.0f;
        if (mw > 280.0f) mw = 280.0f;
        float mx = 240.0f - mw * 0.5f;
        uint32_t pillFill = (a << 24) | (HcrUI::kColGreenFill & 0x00FFFFFFu);
        uint32_t pillRim  = (a << 24) | (HcrUI::kColGreenBorder & 0x00FFFFFFu);
        uint32_t whiteA   = (a << 24) | 0x00FFFFFFu;
        uint32_t shdA     = (sa << 24);
        HcrUI::DrawRound9(tex.uiRoundFill, mx, bannerY, mw, 22.0f, 5.0f, pillFill);
        HcrUI::DrawRound9(tex.uiRoundBorder, mx, bannerY, mw, 22.0f, 5.0f, pillRim);
        font.DrawTextCenteredShadowed(mBuf, 240.0f, bannerY + 4.5f, 0.25f, whiteA, shdA, 1.1f);
        bannerY += 30.0f; // 8px air gap to Slot 2
    }

    if (hasStunt) {
        float fade = (hud.stuntTimer < 0.35f) ? (hud.stuntTimer / 0.35f) : 1.0f;
        if (fade < 0.0f) fade = 0.0f;
        unsigned int a = (unsigned int)(fade * 255.0f);
        unsigned int sa = (unsigned int)(fade * 204.0f);
        uint32_t goldA = (a << 24) | (HcrUI::kColGold & 0x00FFFFFFu);
        uint32_t whiteA = (a << 24) | 0x00FFFFFFu;
        uint32_t shdA = (sa << 24);

        font.DrawTextCenteredShadowed(hud.stuntName, 240.0f, bannerY, 0.42f, goldA, shdA, 1.4f);
        char cBuf[32];
        snprintf(cBuf, sizeof(cBuf), "+%d COINS", hud.stuntCoins);
        // +25px vertical pitch gives crisp 5-6px gap below title glyphs
        font.DrawTextCenteredShadowed(cBuf, 240.0f, bannerY + 25.0f, 0.28f, whiteA, shdA, 1.3f);
    }

    // Low-Fuel Warning: Icon ONLY (centered upper-middle if no banner, else below coins)
    if (lowFuel && tex.fuelWarning && tex.fuelWarning->GetWidth() > 0) {
        unsigned int warnAlpha = (unsigned int)(140.0f + 115.0f * pulse);
        if (warnAlpha > 255) warnAlpha = 255;
        uint32_t warnTint = (warnAlpha << 24) | 0x00FFFFFFu;
        float warnScale = 1.0f + 0.06f * pulse;
        float ww = 48.0f * warnScale;
        float wh = 48.0f * warnScale;
        float cx = hasBanner ? 34.0f : 240.0f;
        float cy = hasBanner ? 84.0f : 86.0f;
        Renderer2D::DrawSpriteScreen(tex.fuelWarning, cx - ww * 0.5f, cy - wh * 0.5f, ww, wh, warnTint);
    }

    // 5. Bottom-Center: Iconic Analog RPM & Boost Dials (58x58 each, NO gray backing brick!)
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
            float p = 0.5f + 0.5f * sinf(hud.hudTime * 14.0f);
            unsigned int r = (unsigned int)(100.0f + 155.0f * p);
            unsigned int g = (unsigned int)(210.0f + 45.0f * p);
            badgeCol = 0xFF000000u | (0xFFu << 16) | (g << 8) | r;
        }
        Renderer2D::DrawSpriteScreen(tex.meterOverheatElectric, 264.0f, 243.5f, 18.0f, 18.0f, badgeCol);
    }
    if (tex.meterNeedle && tex.meterNeedle->GetWidth() > 0) {
        float boostAngle = (-135.0f + 270.0f * boostVal) * kDegToRad;
        Renderer2D::DrawSpriteScreenRotated(tex.meterNeedle, 273.0f, 237.0f, 9.0f, 34.0f, 0.5f, 0.8125f, boostAngle);
    }

    // 6. Bottom-Left & Bottom-Right: Pedals (hidden when HUD PEDALS is OFF in Pause)
    if (hud.showPedals) {
        unsigned int brakeColor = hud.brakePressed ? 0xFFFFFFFFu : 0xD8FFFFFFu;
        Texture* brakeTex = (hud.brakePressed && tex.pedalBrakePressed && tex.pedalBrakePressed->GetWidth() > 0)
                                ? tex.pedalBrakePressed : tex.pedalBrake;
        if (brakeTex && brakeTex->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(brakeTex, 12.0f, 206.0f, 66.0f, 58.0f, brakeColor);
        }

        unsigned int gasColor = hud.gasPressed ? 0xFFFFFFFFu : 0xD8FFFFFFu;
        Texture* gasTex = (hud.gasPressed && tex.pedalGasPressed && tex.pedalGasPressed->GetWidth() > 0)
                              ? tex.pedalGasPressed : tex.pedalGas;
        if (gasTex && gasTex->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(gasTex, 402.0f, 206.0f, 66.0f, 58.0f, gasColor);
        }
    }
}

inline void Game::RenderGarageOverlay(const GarageState& g, Font& font, const GarageTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // Helper: draw 9-slice antialiased rounded rect (fill or outline) from 32x32 4x-supersampled textures
    auto drawRound9 = [](Texture* t, float x, float y, float w, float h, float r, unsigned int col) {
        if (!t || t->GetWidth() <= 0) {
            Renderer2D::DrawFilledRect(x, y, w, h, col);
            return;
        }
        float c = r;
        if (c > w * 0.5f) c = w * 0.5f;
        if (c > h * 0.5f) c = h * 0.5f;
        const float u0 = 0.0f, u1 = 0.25f, u2 = 0.75f, u3 = 1.0f;
        const float v0 = 0.0f, v1 = 0.25f, v2 = 0.75f, v3 = 1.0f;
        float x0 = x, x1 = x + c, x2 = x + w - c, x3 = x + w;
        float y0 = y, y1 = y + c, y2 = y + h - c, y3 = y + h;
        // 4 corners
        Renderer2D::DrawQuad(t, x0, y0, x1, y1, u0, v0, u1, v1, col);
        Renderer2D::DrawQuad(t, x2, y0, x3, y1, u2, v0, u3, v1, col);
        Renderer2D::DrawQuad(t, x0, y2, x1, y3, u0, v2, u1, v3, col);
        Renderer2D::DrawQuad(t, x2, y2, x3, y3, u2, v2, u3, v3, col);
        // 4 edges + center
        if (x2 > x1) {
            Renderer2D::DrawQuad(t, x1, y0, x2, y1, u1, v0, u2, v1, col);
            Renderer2D::DrawQuad(t, x1, y2, x2, y3, u1, v2, u2, v3, col);
        }
        if (y2 > y1) {
            Renderer2D::DrawQuad(t, x0, y1, x1, y2, u0, v1, u1, v2, col);
            Renderer2D::DrawQuad(t, x2, y1, x3, y2, u2, v1, u3, v2, col);
        }
        if (x2 > x1 && y2 > y1) {
            Renderer2D::DrawQuad(t, x1, y1, x2, y2, u1, v1, u2, v2, col);
        }
    };

    // Helper: draw one 32x32 slot from the 256x32 ui-psp-icons atlas (0=Cross, 1=Circle, 2=D-Pad, 3=L, 4=R)
    auto drawPspIcon = [&](int slot, float x, float y, float size, unsigned int col = 0xFFFFFFFFu) {
        if (!tex.uiPspIcons || tex.uiPspIcons->GetWidth() <= 0) return;
        float u0 = (float)slot * 0.125f;
        float u1 = u0 + 0.125f;
        Renderer2D::DrawQuad(tex.uiPspIcons, x, y, x + size, y + size, u0, 0.0f, u1, 1.0f, col);
    };

    // Helper: draw clean solid rounded tab pill (NO 3-band strips, NO floating underline)
    auto drawTabPill = [&](float x, float y, float w, float h, bool active, const char* label, int badgeSlot, bool badgeRight) {
        unsigned int fillCol   = active ? HcrUI::kColBlueFill : HcrUI::kColSlateFill;
        unsigned int borderCol = active ? HcrUI::kColGoldBorder : HcrUI::kColSlateBorder;
        drawRound9(tex.uiRoundFill, x + 1.0f, y + 2.0f, w, h, 7.0f, 0x55000000u);
        drawRound9(tex.uiRoundFill, x, y, w, h, 7.0f, fillCol);
        drawRound9(tex.uiRoundBorder, x, y, w, h, 7.0f, borderCol);
        if (badgeSlot >= 0) {
            float sz = 16.0f;
            float bx = badgeRight ? (x + w - sz - 5.0f) : (x + 5.0f);
            float by = y + (h - sz) * 0.5f;
            drawPspIcon(badgeSlot, bx, by, sz, 0xFFE8EEF4u);
        }
        float textCenterX = x + w * 0.5f;
        if (badgeSlot >= 0) textCenterX += (badgeRight ? -6.0f : 6.0f);
        unsigned int textCol = active ? HcrUI::kColGold : 0xFFE8E2DCu;
        font.DrawTextCenteredShadowed(label, textCenterX, y + 6.5f, 0.28f, textCol, 0xCC000000u, 1.1f);
    };

    // Helper: draw supersampled PSP button icon + vertically centered label
    auto drawHintRow = [&](int slot, float x, float y, const char* label) {
        drawPspIcon(slot, x, y, 14.0f);
        font.DrawTextShadowed(label, x + 17.5f, y + 2.5f, 0.19f, 0xFFE2DCD6u, 0xCC000000u, 0.9f);
    };

    // =========================================================================
    // 1. Clean 3-Zone Cool Slate Backdrop (opaque, matches PAUSED & Game Over)
    // =========================================================================
    // Center Zone (y = 40..226)
    Renderer2D::DrawFilledRect(0.0f, 40.0f, (float)PSP_SCREEN_WIDTH, 186.0f, HcrUI::kUICardBg);

    // Header Zone (y = 0..40)
    Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, 40.0f, HcrUI::kUIPanelBg);
    Renderer2D::DrawFilledRect(0.0f, 39.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0xFF0E0B09u);
    Renderer2D::DrawFilledRect(0.0f, 40.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0x1AFFFFFFu);

    // Footer Zone (y = 226..272) — unified across ALL 3 tabs
    Renderer2D::DrawFilledRect(0.0f, 226.0f, (float)PSP_SCREEN_WIDTH, 46.0f, HcrUI::kUIPanelBg);
    Renderer2D::DrawFilledRect(0.0f, 226.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0xFF0E0B09u);
    Renderer2D::DrawFilledRect(0.0f, 227.0f, (float)PSP_SCREEN_WIDTH, 1.0f, 0x1AFFFFFFu);

    // =========================================================================
    // 2. Top Navigation Bar: [L] STAGE | VEHICLE | TUNE [R]  +  Coins
    // =========================================================================
    const char* tabNames[3] = { "STAGE", "VEHICLE", "TUNE" };
    for (int t = 0; t < 3; ++t) {
        float px = 10.0f + t * 106.0f;
        int badgeSlot = (t == 0) ? 3 : ((t == 2) ? 4 : -1);
        drawTabPill(px, 6.0f, 98.0f, 28.0f, (t == g.garageTab), tabNames[t], badgeSlot, (t == 2));
    }

    char strBuf[64];
    snprintf(strBuf, sizeof(strBuf), "%lld", (long long)g.coins);
    float coinTextW = font.GetTextWidth(strBuf, 0.34f);
    float coinTextX = (float)PSP_SCREEN_WIDTH - 14.0f - coinTextW;
    if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.coinIcon, coinTextX - 24.0f, 10.0f, 20.0f, 20.0f);
    }
    font.DrawTextShadowed(strBuf, coinTextX, 10.5f, 0.34f, 0xFF20D6FFu, 0xCC000000u, 1.3f);

    // =========================================================================
    // 3. Center Area
    // =========================================================================
    if (g.garageTab == 0 || g.garageTab == 1) {
        bool isStageTab = (g.garageTab == 0);
        Texture* prevTex = isStageTab ? tex.stageCarousel[0] : tex.vehicleCarousel[0];
        Texture* selTex  = isStageTab ? tex.stageCarousel[1] : tex.vehicleCarousel[1];
        Texture* nextTex = isStageTab ? tex.stageCarousel[2] : tex.vehicleCarousel[2];

        bool prevUnlocked = isStageTab ? g.stagePrevUnlocked : g.vehiclePrevUnlocked;
        bool selUnlocked  = isStageTab ? g.stageUnlocked     : g.vehicleUnlocked;
        bool nextUnlocked = isStageTab ? g.stageNextUnlocked : g.vehicleNextUnlocked;

        // Side Neighbor Cards (x=12 and x=366, y=82..140, 102x58, dimmed with crisp rounded border)
        const float sideXs[2] = { 12.0f, 366.0f };
        Texture* sideTexs[2] = { prevTex, nextTex };
        bool sideUnlocked[2] = { prevUnlocked, nextUnlocked };
        for (int s = 0; s < 2; ++s) {
            float sx = sideXs[s];
            drawRound9(tex.uiRoundFill, sx + 2.0f, 84.0f, 102.0f, 58.0f, 5.0f, 0x55000000u);
            drawRound9(tex.uiRoundFill, sx, 82.0f, 102.0f, 58.0f, 5.0f, 0xFF1A1511u);
            if (sideTexs[s] && sideTexs[s]->GetWidth() > 0) {
                uint32_t tint = sideUnlocked[s] ? 0x99C0C8D0u : 0x66777777u;
                Renderer2D::DrawSpriteScreen(sideTexs[s], sx + 2.0f, 86.0f, 98.0f, 49.0f, tint);
            }
            if (!sideUnlocked[s] && tex.iconLock && tex.iconLock->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.iconLock, sx + 40.0f, 100.0f, 22.0f, 22.0f, 0xCCFFFFFFu);
            }
            drawRound9(tex.uiRoundBorder, sx, 82.0f, 102.0f, 58.0f, 5.0f, 0xFF5D534Au);
        }

        // Center Active Card (x=146..334, y=48..184, 188x136, smooth rounded gold frame)
        const float cardX = 146.0f, cardY = 48.0f, cardW = 188.0f, cardH = 136.0f;
        drawRound9(tex.uiRoundFill, cardX + 2.0f, cardY + 3.0f, cardW, cardH, 6.0f, 0x70000000u);
        if (selUnlocked) {
            drawRound9(tex.uiRoundBorder, cardX - 1.0f, cardY - 1.0f, cardW + 2.0f, cardH + 2.0f, 7.0f, 0x4420C0FFu);
        }
        drawRound9(tex.uiRoundFill, cardX, cardY, cardW, cardH, 6.0f, 0xFF1D1814u);

        // Artwork (184x92 exact 2:1 at x=148, y=50..142)
        if (selTex && selTex->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(selTex, cardX + 2.0f, cardY + 2.0f, 184.0f, 92.0f,
                                         selUnlocked ? 0xFFFFFFFFu : 0xFF787878u);
        } else {
            Renderer2D::DrawFilledRect(cardX + 2.0f, cardY + 2.0f, 184.0f, 92.0f, 0xFF15120Fu);
        }
        if (!selUnlocked && tex.iconLock && tex.iconLock->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.iconLock, 222.0f, 78.0f, 36.0f, 36.0f);
        }

        // Dark bottom info strip (x=148..332, y=142..182, h=40)
        Renderer2D::DrawGradientRect(cardX + 2.0f, cardY + 94.0f, 184.0f, 38.0f,
                                     0xFF2B241Eu, 0xFF1D1814u);
        Renderer2D::DrawFilledRect(cardX + 2.0f, cardY + 94.0f, 184.0f, 1.0f, 0x44FFFFFFu);

        // Crisp rounded border drawn on top so artwork corners clip cleanly
        unsigned int rimCol = selUnlocked ? 0xFF40B8F0u : 0xFF706860u;
        drawRound9(tex.uiRoundBorder, cardX, cardY, cardW, cardH, 6.0f, rimCol);

        const char* title = isStageTab ? (g.stageName ? g.stageName : "") : (g.vehicleName ? g.vehicleName : "");
        float titleScale = 0.30f;
        float titleW = font.GetTextWidth(title, titleScale);
        if (titleW > 172.0f && titleW > 0.0f) titleScale *= (172.0f / titleW);
        font.DrawTextCenteredShadowed(title, 240.0f, cardY + 97.5f, titleScale, 0xFFFFFFFFu, 0xCC000000u, 1.1f);

        if (isStageTab) {
            if (g.stageUnlocked) {
                snprintf(strBuf, sizeof(strBuf), "BEST %dm", g.stageBestMeters);
                float tw = font.GetTextWidth(strBuf, 0.22f);
                float totalW = 13.0f + 4.0f + tw;
                float sx = 240.0f - totalW * 0.5f;
                if (tex.star && tex.star->GetWidth() > 0) {
                    // Golden star matching BEST text & coin icon (ABGR: 0xFF20C8FF)
                    Renderer2D::DrawSpriteScreen(tex.star, sx, cardY + 116.5f, 13.0f, 13.0f, 0xFF20C8FFu);
                }
                font.DrawTextShadowed(strBuf, sx + 17.0f, cardY + 117.5f, 0.22f, 0xFF20D6FFu, 0xCC000000u, 1.0f);
            } else {
                snprintf(strBuf, sizeof(strBuf), "%d", g.stageUnlockCost);
                float tw = font.GetTextWidth(strBuf, 0.22f);
                float totalW = 12.0f + 4.0f + tw;
                float sx = 240.0f - totalW * 0.5f;
                uint32_t col = (g.coins >= g.stageUnlockCost) ? 0xFF20D6FFu : 0xFF5555E8u;
                if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, cardY + 117.0f, 12.0f, 12.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 16.0f, cardY + 117.5f, 0.22f, col, 0xCC000000u, 1.0f);
            }
        } else {
            if (g.vehicleUnlocked) {
                drawRound9(tex.uiRoundFill, 198.0f, cardY + 116.0f, 84.0f, 14.0f, 4.0f, 0xFF2E9E2Eu);
                drawRound9(tex.uiRoundBorder, 198.0f, cardY + 116.0f, 84.0f, 14.0f, 4.0f, 0xFF68DC68u);
                font.DrawTextCenteredShadowed("EQUIPPED", 240.0f, cardY + 118.0f, 0.19f, 0xFFFFFFFFu, 0xAA000000u, 0.9f);
            } else {
                snprintf(strBuf, sizeof(strBuf), "%d", g.vehicleUnlockCost);
                float tw = font.GetTextWidth(strBuf, 0.22f);
                float totalW = 12.0f + 4.0f + tw;
                float sx = 240.0f - totalW * 0.5f;
                uint32_t col = (g.coins >= g.vehicleUnlockCost) ? 0xFF20D6FFu : 0xFF5555E8u;
                if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, cardY + 117.0f, 12.0f, 12.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 16.0f, cardY + 117.5f, 0.22f, col, 0xCC000000u, 1.0f);
            }
        }

        // Smooth rounded arrow buttons with 5px air gap from side cards (114) and center card (146)
        const float arrowXs[2] = { 119.0f, 339.0f };
        Texture* arrowTexs[2] = { tex.iconPrevious, tex.iconNext };
        for (int a = 0; a < 2; ++a) {
            float ax = arrowXs[a];
            drawRound9(tex.uiRoundFill, ax + 1.0f, 102.0f, 22.0f, 22.0f, 5.0f, 0x55000000u);
            drawRound9(tex.uiRoundFill, ax, 100.0f, 22.0f, 22.0f, 5.0f, 0xFF2E2722u);
            drawRound9(tex.uiRoundBorder, ax, 100.0f, 22.0f, 22.0f, 5.0f, 0xFF6A6056u);
            if (arrowTexs[a] && arrowTexs[a]->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(arrowTexs[a], ax + 4.0f, 105.5f, 14.0f, 11.0f);
            }
        }

        // 20 Pagination Dots (centered on 480px at y = 189, 6x6 px, 12px pitch -> x = 123..357)
        int dotCount = isStageTab ? g.stageCount : g.vehicleCount;
        if (dotCount > 20) dotCount = 20;
        int activeIdx = isStageTab ? g.currentStage : g.currentVehicle;
        if (dotCount > 0) {
            float totalDotsW = (float)(dotCount - 1) * 12.0f + 6.0f;
            float dotStartX = 240.0f - totalDotsW * 0.5f;
            for (int d = 0; d < dotCount; ++d) {
                bool isUnl = isStageTab ? g.stageUnlockedList[d] : g.vehicleUnlockedList[d];
                uint32_t dotCol = (d == activeIdx) ? 0xFF00D7FFu : (isUnl ? 0xFF6E6258u : 0xFF342E28u);
                drawRound9(tex.uiRoundFill, dotStartX + d * 12.0f, 189.0f, 6.0f, 6.0f, 2.0f, dotCol);
            }
        }

        // VEHICLE Tab Only: 4 Compact Mini Upgrade Bars (66x20 pills, unclipped 14x14 icons)
        if (!isStageTab) {
            const float mw = 66.0f, mh = 20.0f, gap = 6.0f;
            float totalW = 4.0f * mw + 3.0f * gap;
            float startX = 240.0f - totalW * 0.5f;
            for (int i = 0; i < 4; ++i) {
                float mx = startX + i * (mw + gap);
                float my = 200.0f;
                drawRound9(tex.uiRoundFill, mx, my, mw, mh, 4.0f, 0xFF191512u);
                drawRound9(tex.uiRoundBorder, mx, my, mw, mh, 4.0f, 0xFF4D443Cu);
                if (tex.upgIcons[i] && tex.upgIcons[i]->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.upgIcons[i], mx + 4.0f, my + 3.0f, 14.0f, 14.0f, 0xFFE8E4E0u);
                }
                int slotMax = (g.maxUpgradeLevels[i] > 0) ? g.maxUpgradeLevels[i] : g.maxUpgradeLevel;
                float pct = (slotMax > 0) ? ((float)g.upgradeLevels[i] / (float)slotMax) : 0.0f;
                if (pct < 0.0f) pct = 0.0f;
                if (pct > 1.0f) pct = 1.0f;
                float bx = mx + 22.0f, by = my + 7.0f, bw = 38.0f, bh = 6.0f;
                drawRound9(tex.uiRoundFill, bx, by, bw, bh, 2.0f, 0xFF2D2722u);
                if (pct > 0.0f) {
                    float fw = (bw - 2.0f) * pct;
                    if (fw < 2.0f) fw = 2.0f;
                    drawRound9(tex.uiRoundFill, bx + 1.0f, by + 1.0f, fw, bh - 2.0f, 1.5f, 0xFF3CE04Cu);
                }
            }
        }
    } else {
        // =====================================================================
        // Tab 2: TUNE (4 Equal Smooth-Rounded Vertical Cards, 4x108px, 10px gap)
        // =====================================================================
        const float cy = 50.0f, cw = 108.0f, ch = 166.0f;

        for (int i = 0; i < 4; ++i) {
            float cx = 9.0f + i * 118.0f; // 9, 127, 245, 363 -> right edge 471 (9px margin)
            bool focused = (i == g.selectedUpgradeSlot);

            // Soft drop shadow / double warm gold glow on active card
            if (focused) {
                drawRound9(tex.uiRoundBorder, cx - 2.0f, cy - 2.0f, cw + 4.0f, ch + 4.0f, 8.5f, 0x3820C0FFu);
                drawRound9(tex.uiRoundBorder, cx - 1.0f, cy - 1.0f, cw + 2.0f, ch + 2.0f, 7.5f, 0x7738D0FFu);
            } else {
                drawRound9(tex.uiRoundFill, cx + 2.0f, cy + 3.0f, cw, ch, 7.0f, 0x55000000u);
            }

            // Solid matte graphite card fill (NO 3-band strips)
            unsigned int cardFill = focused ? HcrUI::kColRowFocusFill : HcrUI::kColSlateFill;
            drawRound9(tex.uiRoundFill, cx, cy, cw, ch, 7.0f, cardFill);
            drawRound9(tex.uiRoundBorder, cx, cy, cw, ch, 7.0f, focused ? HcrUI::kColGoldBorder : HcrUI::kColSlateBorder);

            // 1. Upgrade Name (auto-scaled so long names fit cleanly)
            const char* uName = g.upgradeNames[i] ? g.upgradeNames[i] : "";
            float uScale = 0.25f;
            float uW = font.GetTextWidth(uName, uScale);
            if (uW > 94.0f && uW > 0.0f) uScale *= (94.0f / uW);
            font.DrawTextCenteredShadowed(uName, cx + cw * 0.5f, cy + 9.0f, uScale,
                                          focused ? 0xFF30D8FFu : 0xFFF2EDE8u, 0xCC000000u, 1.1f);

            // 2. Smooth 4x-Supersampled Recessed Circular Pedestal + Clean White/Silver Icon
            float icx = cx + cw * 0.5f;
            float icy = cy + 60.0f;
            if (tex.uiIconCircle && tex.uiIconCircle->GetWidth() > 0) {
                if (focused) {
                    // Subtle warm golden rim glow behind pedestal
                    Renderer2D::DrawSpriteScreen(tex.uiIconCircle, icx - 32.0f, icy - 32.0f, 64.0f, 64.0f, 0x6630C8FFu);
                    Renderer2D::DrawSpriteScreen(tex.uiIconCircle, icx - 30.0f, icy - 30.0f, 60.0f, 60.0f, 0xFFE8F4FFu);
                } else {
                    Renderer2D::DrawSpriteScreen(tex.uiIconCircle, icx - 30.0f, icy - 30.0f, 60.0f, 60.0f, 0xFFFFFFFFu);
                }
            }
            if (tex.upgIcons[i] && tex.upgIcons[i]->GetWidth() > 0) {
                Renderer2D::DrawSpriteScreen(tex.upgIcons[i], icx - 21.0f, icy - 21.0f, 42.0f, 42.0f,
                                             focused ? 0xFFFFFFFFu : 0xFFE6E2DEu);
            }

            // 3. Smooth Rounded Recessed Level Box + Segmented Green Progress Bar
            float bx = cx + 8.0f, by = cy + 98.0f, bw = 92.0f, bh = 31.0f;
            drawRound9(tex.uiRoundFill, bx, by, bw, bh, 5.0f, HcrUI::kUIRecessedBg);
            drawRound9(tex.uiRoundBorder, bx, by, bw, bh, 5.0f, HcrUI::kUIBorderSteel);
            int slotMax = (g.maxUpgradeLevels[i] > 0) ? g.maxUpgradeLevels[i] : g.maxUpgradeLevel;
            snprintf(strBuf, sizeof(strBuf), "LVL %d/%d", g.upgradeLevels[i], slotMax);
            font.DrawTextCenteredShadowed(strBuf, cx + cw * 0.5f, by + 3.5f, 0.23f, 0xFFFFFFFFu, 0xCC000000u, 1.0f);

            int segCount = (slotMax > 12) ? 12 : ((slotMax > 0) ? slotMax : 10);
            int filledSegs = (slotMax > 0) ? ((g.upgradeLevels[i] * segCount + (slotMax - 1) / 2) / slotMax) : 0;
            if (g.upgradeLevels[i] >= slotMax) filledSegs = segCount;
            if (filledSegs > segCount) filledSegs = segCount;
            if (filledSegs < 0) filledSegs = 0;

            float barX = bx + 6.0f, barY = by + 20.0f, barW = 80.0f, barH = 6.0f;
            float segGap = 1.0f;
            float segW = (barW - segGap * (float)(segCount - 1)) / (float)segCount;
            for (int s = 0; s < segCount; ++s) {
                float sx = barX + (float)s * (segW + segGap);
                unsigned int segCol = (s < filledSegs) ? 0xFF3CE04Cu : 0xFF2D2722u;
                Renderer2D::DrawFilledRect(sx, barY, segW, barH, segCol);
            }

            // 4. Bottom Price / MAX / LOCKED
            float py = cy + 138.0f;
            if (!g.vehicleUnlocked) {
                font.DrawTextCenteredShadowed("LOCKED", cx + cw * 0.5f, py + 1.0f, 0.26f, 0xFF5A5AE8u, 0xCC000000u, 1.1f);
            } else if (g.upgradeLevels[i] >= slotMax) {
                font.DrawTextCenteredShadowed("MAX", cx + cw * 0.5f, py, 0.30f, 0xFF42E050u, 0xCC000000u, 1.2f);
            } else {
                int cost = g.upgradeCosts[i];
                snprintf(strBuf, sizeof(strBuf), "%d", cost);
                float tw = font.GetTextWidth(strBuf, 0.26f);
                float totalW = 14.0f + 4.0f + tw;
                float sx = cx + (cw - totalW) * 0.5f;
                uint32_t cCol = (g.coins >= cost) ? 0xFF20D6FFu : 0xFF5A5AE8u;
                if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
                    Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, py + 1.0f, 14.0f, 14.0f);
                }
                font.DrawTextShadowed(strBuf, sx + 18.0f, py + 1.0f, 0.26f, cCol, 0xCC000000u, 1.1f);
            }
        }
    }

    // =========================================================================
    // 4. Unified Symmetric Bottom Footer (y = 226..272) on ALL 3 Tabs
    // =========================================================================
    // 4a. Left Contextual Mini-Card (STAGE -> VEHICLE, VEHICLE -> STAGE, TUNE -> VEHICLE)
    const bool showVehicleMini = (g.garageTab == 0 || g.garageTab == 2);
    Texture* miniTex = showVehicleMini ? tex.vehicleCarousel[1] : tex.stageCarousel[1];
    const char* miniRawName = showVehicleMini ? (g.vehicleName ? g.vehicleName : "") : (g.stageName ? g.stageName : "");
    char miniLabel[64];
    snprintf(miniLabel, sizeof(miniLabel), "%s: %s", showVehicleMini ? "VEHICLE" : "STAGE", miniRawName);

    drawRound9(tex.uiRoundFill, 10.0f, 230.0f, 82.0f, 39.0f, 4.0f, 0xFF1A1511u);
    if (miniTex && miniTex->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(miniTex, 12.0f, 231.0f, 78.0f, 37.0f);
    }
    Renderer2D::DrawFilledRect(11.0f, 256.0f, 80.0f, 12.0f, 0xC8000000u);
    drawRound9(tex.uiRoundBorder, 10.0f, 230.0f, 82.0f, 39.0f, 4.0f, 0xFF60564Eu);
    {
        float nameScale = 0.16f;
        float maxTextW = 82.0f - 8.0f; // 4px horizontal padding on each side
        float nw = font.GetTextWidth(miniLabel, nameScale);
        if (nw > maxTextW && nw > 0.0f) nameScale *= (maxTextW / nw);
        font.DrawTextCenteredShadowed(miniLabel, 51.0f, 257.5f, nameScale, 0xFFFFFFFFu, 0xCC000000u, 0.8f);
    }

    // 4b. Center Solid Green START Button (exact EQUIPPED matte style, NO 3-band strips)
    const float btnX = 166.0f, btnY = 231.0f, btnW = 148.0f, btnH = 36.0f;
    auto drawStartBtn = [&]() {
        drawRound9(tex.uiRoundFill, btnX + 1.0f, btnY + 2.0f, btnW, btnH, 7.0f, 0x55000000u);
        drawRound9(tex.uiRoundFill, btnX, btnY, btnW, btnH, 7.0f, HcrUI::kColGreenFill);
        drawRound9(tex.uiRoundBorder, btnX, btnY, btnW, btnH, 7.0f, HcrUI::kColGreenBorder);
        float tw = font.GetTextWidth("START", 0.34f);
        float totalW = 18.0f + 6.0f + tw;
        float sx = btnX + (btnW - totalW) * 0.5f;
        if (tex.iconStart && tex.iconStart->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.iconStart, sx, btnY + 11.0f, 18.0f, 14.0f, 0xFFFFFFFFu);
        }
        font.DrawTextShadowed("START", sx + 24.0f, btnY + 8.0f, 0.34f, 0xFFFFFFFFu, 0xCC000000u, 1.4f);
    };

    auto drawUnlockBtn = [&](int cost) {
        bool canAfford = (g.coins >= cost);
        unsigned int rim = canAfford ? 0xFF40B8F0u : 0xFF5A5270u;
        drawRound9(tex.uiRoundFill, btnX + 1.0f, btnY + 2.0f, btnW, btnH, 7.0f, 0x66000000u);
        drawRound9(tex.uiRoundFill, btnX, btnY, btnW, btnH, 7.0f, canAfford ? 0xFF342B1Eu : 0xFF231C2Eu);
        drawRound9(tex.uiRoundBorder, btnX, btnY, btnW, btnH, 7.0f, rim);
        snprintf(strBuf, sizeof(strBuf), "UNLOCK %d", cost);
        float sc = 0.25f;
        float tw = font.GetTextWidth(strBuf, sc);
        if (tw > btnW - 28.0f && tw > 0.0f) { sc *= (btnW - 28.0f) / tw; tw = btnW - 28.0f; }
        float totalW = 14.0f + 5.0f + tw;
        float sx = btnX + (btnW - totalW) * 0.5f;
        if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.coinIcon, sx, btnY + 11.0f, 14.0f, 14.0f);
        }
        font.DrawTextShadowed(strBuf, sx + 19.0f, btnY + 10.5f, sc, canAfford ? 0xFF20D6FFu : 0xFF8888E8u, 0xCC000000u, 1.1f);
    };

    if (g.garageTab == 0) {
        if (g.stageUnlocked) drawStartBtn();
        else drawUnlockBtn(g.stageUnlockCost);
    } else if (g.garageTab == 1) {
        if (g.vehicleUnlocked) drawStartBtn();
        else drawUnlockBtn(g.vehicleUnlockCost);
    } else {
        if (g.canStartRace) {
            drawStartBtn();
        } else {
            drawRound9(tex.uiRoundFill, btnX, btnY, btnW, btnH, 7.0f, 0xFF231C2Eu);
            drawRound9(tex.uiRoundBorder, btnX, btnY, btnW, btnH, 7.0f, 0xFF5A5270u);
            font.DrawTextCenteredShadowed("LOCKED", btnX + btnW * 0.5f, btnY + 9.0f, 0.30f, 0xFF8888E8u, 0xCC000000u, 1.2f);
        }
    }

    // 4c. Right Supersampled PSP Control Hints (strictly real Game.cpp:817-935 bindings!)
    if (g.garageTab == 0) {
        drawHintRow(0, 344.0f, 233.0f, g.stageUnlocked ? "START" : "BUY");
        drawHintRow(2, 344.0f, 250.0f, "CHOOSE STAGE");
    } else if (g.garageTab == 1) {
        drawHintRow(0, 344.0f, 233.0f, g.vehicleUnlocked ? "TUNE" : "BUY");
        drawHintRow(2, 344.0f, 250.0f, "CHOOSE CAR");
    } else {
        drawHintRow(0, 344.0f, 233.0f, "UPGRADE");
        drawHintRow(2, 344.0f, 250.0f, "SELECT");
    }
}

inline void Game::RenderPauseOverlay(const PauseState& p, Font& font, const PauseTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // Dim frozen race frame underneath
    Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, 0xB8000000u);

    // Solid dark graphite rounded modal card (w=288, h=244, x=96, y=14)
    const float cardX = 96.0f;
    const float cardY = 14.0f;
    const float cardW = 288.0f;
    const float cardH = 244.0f;

    HcrUI::DrawRound9(tex.uiRoundFill, cardX + 2.0f, cardY + 3.0f, cardW, cardH, 8.0f, 0x70000000u);
    HcrUI::DrawRound9(tex.uiRoundFill, cardX, cardY, cardW, cardH, 8.0f, HcrUI::kUICardBg);
    HcrUI::DrawSolidCardHeader(tex.uiRoundFill, cardX, cardY, cardW, 37.0f, 8.0f, HcrUI::kUIPanelBg);
    Renderer2D::DrawFilledRect(cardX + 1.0f, cardY + 38.0f, cardW - 2.0f, 1.0f, 0xFF0E0C0Au);
    HcrUI::DrawRound9(tex.uiRoundBorder, cardX, cardY, cardW, cardH, 8.0f, HcrUI::kUIBorderSteel);

    font.DrawTextCenteredShadowed("PAUSED", 240.0f, cardY + 5.5f, 0.35f, 0xFFFFFFFFu, 0xCC000000u, 1.3f);
    char subBuf[64];
    snprintf(subBuf, sizeof(subBuf), "%s  -  %dm", (p.stageName && p.stageName[0]) ? p.stageName : "", p.distanceMeters);
    font.DrawTextCenteredShadowed(subBuf, 240.0f, cardY + 24.5f, 0.185f, 0xFFA4A8ACu, 0xCC000000u, 0.9f);

    const float rowX = cardX + 20.0f; // 116
    const float rowW = cardW - 40.0f; // 248

    // Rows 0..2: RESUME, RESTART, GARAGE (solid fill + thin rounded border, zero 3-band!)
    const char* actionLabels[3] = { "RESUME", "RESTART", "GARAGE" };
    Texture* actionIcons[3] = { tex.iconStart, tex.iconRestart, tex.iconPrevious };
    const float iconWs[3] = { 13.0f, 14.0f, 14.0f };
    const float iconHs[3] = { 10.0f, 13.0f, 10.0f };

    for (int i = 0; i < 3; ++i) {
        float ry = 59.0f + (float)i * 28.0f;
        const float rh = 24.0f;
        bool focused = (p.menuIndex == i);

        unsigned int fillCol   = focused ? HcrUI::kColBlueFill : HcrUI::kColSlateFill;
        unsigned int borderCol = focused ? HcrUI::kColGoldBorder : HcrUI::kColSlateBorder;
        unsigned int textCol   = focused ? HcrUI::kColGold : 0xFFFFFFFFu;

        HcrUI::DrawRound9(tex.uiRoundFill, rowX, ry, rowW, rh, 6.0f, fillCol);
        HcrUI::DrawRound9(tex.uiRoundBorder, rowX, ry, rowW, rh, 6.0f, borderCol);

        const float textScale = 0.27f;
        float tw = font.GetTextWidth(actionLabels[i], textScale);
        float iw = iconWs[i];
        float ih = iconHs[i];
        bool hasIcon = (actionIcons[i] && actionIcons[i]->GetWidth() > 0);
        float totalW = hasIcon ? (iw + 7.0f + tw) : tw;
        float sx = rowX + (rowW - totalW) * 0.5f;
        if (hasIcon) {
            Renderer2D::DrawSpriteScreen(actionIcons[i], sx, ry + (rh - ih) * 0.5f, iw, ih, 0xFFFFFFFFu);
            sx += iw + 7.0f;
        }
        font.DrawTextShadowed(actionLabels[i], sx, ry + 5.0f, textScale, textCol, 0xCC000000u, 1.1f);
    }

    // Thin divider separating actions from settings
    Renderer2D::DrawFilledRect(rowX, 141.0f, rowW, 1.0f, 0x24FFFFFFu);

    // Rows 3..4: MUSIC, SFX sliders (solid rounded focus row + flat DrawFilledRect slider bar)
    const char* volLabels[2] = { "MUSIC", "SFX" };
    float vols[2] = { p.musicVolume, p.sfxVolume };
    Texture* volIconsOn[2] = { tex.btnMusicEnabled, tex.btnSoundEnabled };
    Texture* volIconsOff[2] = { tex.btnMusicDisabled, tex.btnSoundDisabled };

    for (int v = 0; v < 2; ++v) {
        int rowIdx = 3 + v;
        float ry = 146.0f + (float)v * 28.0f;
        const float rh = 24.0f;
        bool focused = (p.menuIndex == rowIdx);

        float vol = vols[v];
        if (vol < 0.0f) vol = 0.0f;
        if (vol > 1.0f) vol = 1.0f;

        HcrUI::DrawRound9(tex.uiRoundFill, rowX, ry, rowW, rh, 5.0f,
                          focused ? HcrUI::kColRowFocusFill : HcrUI::kColRowFill);
        HcrUI::DrawRound9(tex.uiRoundBorder, rowX, ry, rowW, rh, 5.0f,
                          focused ? HcrUI::kColGoldBorder : HcrUI::kColRowBorder);

        Texture* vIcon = (vol > 0.01f) ? volIconsOn[v] : volIconsOff[v];
        if (vIcon && vIcon->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(vIcon, rowX + 6.0f, ry + 3.0f, 18.0f, 18.0f, 0xFFFFFFFFu);
        }

        font.DrawTextShadowed(volLabels[v], rowX + 29.0f, ry + 6.0f, 0.22f,
                              focused ? HcrUI::kColGold : 0xFFE2DCD6u, 0xCC000000u, 1.0f);

        // Flat slider track strictly inside height bounds
        const float slX = rowX + 86.0f;
        const float slY = ry + 8.5f;
        const float slW = 104.0f;
        const float slH = 7.0f;
        Renderer2D::DrawFilledRect(slX, slY, slW, slH, HcrUI::kColTrackFill);
        if (vol > 0.0f) {
            Renderer2D::DrawFilledRect(slX + 1.0f, slY + 1.0f, (slW - 2.0f) * vol, slH - 2.0f, HcrUI::kColSliderFill);
        }
        // Subtle 1px track border
        Renderer2D::DrawFilledRect(slX, slY, slW, 1.0f, HcrUI::kColTrackBorder);
        Renderer2D::DrawFilledRect(slX, slY + slH - 1.0f, slW, 1.0f, HcrUI::kColTrackBorder);
        // Clean compact thumb
        float tx = slX + (slW - 6.0f) * vol;
        HcrUI::DrawRound9(tex.uiRoundFill, tx, ry + 6.0f, 6.0f, 12.0f, 2.0f, focused ? HcrUI::kColGold : 0xFFFFFFFFu);

        char pctBuf[16];
        snprintf(pctBuf, sizeof(pctBuf), "%d%%", (int)(vol * 100.0f + 0.5f));
        float pctW = font.GetTextWidth(pctBuf, 0.21f);
        font.DrawTextShadowed(pctBuf, rowX + rowW - 8.0f - pctW, ry + 6.5f, 0.21f,
                              focused ? 0xFFFFFFFFu : 0xFFC8C2BCu, 0xCC000000u, 0.9f);
    }

    // Row 5: HUD PEDALS (matching height/padding + solid EQUIPPED-green ON / dark-gray OFF pill)
    {
        float ry = 202.0f;
        const float rh = 24.0f;
        bool focused = (p.menuIndex == 5);
        HcrUI::DrawRound9(tex.uiRoundFill, rowX, ry, rowW, rh, 5.0f,
                          focused ? HcrUI::kColRowFocusFill : HcrUI::kColRowFill);
        HcrUI::DrawRound9(tex.uiRoundBorder, rowX, ry, rowW, rh, 5.0f,
                          focused ? HcrUI::kColGoldBorder : HcrUI::kColRowBorder);
        font.DrawTextShadowed("HUD PEDALS", rowX + 29.0f, ry + 6.0f, 0.22f,
                              focused ? HcrUI::kColGold : 0xFFE2DCD6u, 0xCC000000u, 1.0f);

        const float pillW = 46.0f, pillH = 16.0f;
        const float pillX = rowX + rowW - 8.0f - pillW;
        const float pillY = ry + 4.0f;
        unsigned int pillFill = p.showPedals ? HcrUI::kColGreenFill : HcrUI::kColSlateFill;
        unsigned int pillRim  = p.showPedals ? HcrUI::kColGreenBorder : HcrUI::kColSlateBorder;
        HcrUI::DrawRound9(tex.uiRoundFill, pillX, pillY, pillW, pillH, 4.0f, pillFill);
        HcrUI::DrawRound9(tex.uiRoundBorder, pillX, pillY, pillW, pillH, 4.0f, pillRim);
        font.DrawTextCenteredShadowed(p.showPedals ? "ON" : "OFF", pillX + pillW * 0.5f, pillY + 2.5f,
                                      0.20f, 0xFFFFFFFFu, 0xAA000000u, 0.9f);
    }

    // Bottom inline PSP control hints centered inside card (matches UpdatePause bindings)
    {
        const float hy = 235.0f;
        const float iconSz = 13.0f;
        const float sc = 0.175f;
        const char* hLabels[3] = { "SELECT", "RESUME", "ADJUST" };
        const int hSlots[3] = { 0, 1, 2 }; // Cross, Circle, D-Pad
        float widths[3];
        float totalW = 0.0f;
        for (int i = 0; i < 3; ++i) {
            widths[i] = iconSz + 4.0f + font.GetTextWidth(hLabels[i], sc);
            totalW += widths[i];
        }
        totalW += 24.0f; // 12px gaps
        float hx = 240.0f - totalW * 0.5f;
        for (int i = 0; i < 3; ++i) {
            HcrUI::DrawPspIcon(tex.uiPspIcons, hSlots[i], hx, hy, iconSz);
            font.DrawTextShadowed(hLabels[i], hx + iconSz + 4.0f, hy + 2.0f, sc, 0xFFDAD4CEu, 0xCC000000u, 0.9f);
            hx += widths[i] + 12.0f;
        }
    }
}

inline void Game::RenderGameOverOverlay(const GameOverState& go, Font& font, const GameOverTextures& tex) {
    Renderer2D::SetupScreenSpace();

    // Dim frozen race frame underneath
    Renderer2D::DrawFilledRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, 0xB8000000u);

    // Solid dark graphite rounded card (w=352, h=232, x=64, y=20)
    const float cardX = 64.0f;
    const float cardY = 20.0f;
    const float cardW = 352.0f;
    const float cardH = 232.0f;

    HcrUI::DrawRound9(tex.uiRoundFill, cardX + 2.0f, cardY + 3.0f, cardW, cardH, 8.0f, 0x70000000u);
    HcrUI::DrawRound9(tex.uiRoundFill, cardX, cardY, cardW, cardH, 8.0f, HcrUI::kColCardFill);

    // Solid header flush with top edge of card (NO gradient, NO top highlight strip!)
    const float hdrH = 34.0f;
    const uint32_t hdrCol = go.driverDown ? HcrUI::kColHeaderRed : HcrUI::kColHeaderAmber;
    HcrUI::DrawSolidCardHeader(tex.uiRoundFill, cardX, cardY, cardW, hdrH, 8.0f, hdrCol);
    Renderer2D::DrawFilledRect(cardX + 1.0f, cardY + hdrH + 1.0f, cardW - 2.0f, 1.0f, 0xFF0E0C0Au);

    // Clean 1px steel outer border drawn on top so header corners match card rounding
    HcrUI::DrawRound9(tex.uiRoundBorder, cardX, cardY, cardW, cardH, 8.0f, HcrUI::kColCardBorder);

    const char* titleText = go.driverDown ? "DRIVER DOWN" : "OUT OF FUEL";
    if (go.isNewRecord) {
        font.DrawTextShadowed(titleText, cardX + 16.0f, cardY + 8.5f, 0.36f, 0xFFFFFFFFu, 0xCC000000u, 1.3f);

        const char* recLabel = "NEW RECORD!";
        float recW = font.GetTextWidth(recLabel, 0.20f);
        float badgeW = 13.0f + 4.0f + recW + 10.0f;
        float badgeH = 20.0f;
        float badgeX = cardX + cardW - 12.0f - badgeW;
        float badgeY = cardY + 8.0f;
        HcrUI::DrawRound9(tex.uiRoundFill, badgeX, badgeY, badgeW, badgeH, 5.0f, 0xFF282420u);
        HcrUI::DrawRound9(tex.uiRoundBorder, badgeX, badgeY, badgeW, badgeH, 5.0f, HcrUI::kColGoldBorder);
        if (tex.star && tex.star->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.star, badgeX + 5.0f, badgeY + 3.5f, 13.0f, 13.0f, HcrUI::kColGold);
        }
        font.DrawTextShadowed(recLabel, badgeX + 21.0f, badgeY + 4.5f, 0.20f, HcrUI::kColGold, 0xCC000000u, 1.0f);
    } else {
        font.DrawTextCenteredShadowed(titleText, 240.0f, cardY + 8.0f, 0.38f, 0xFFFFFFFFu, 0xCC000000u, 1.3f);
    }

    const float tblX = cardX + 18.0f; // 82
    const float tblW = cardW - 36.0f; // 316
    const float tblR = tblX + tblW;   // 398
    const float valRightX = cardX + cardW - 20.0f;   // 396
    // Measured "+999999" @0.29=28.7px, @0.24=23.8px -> coinCenterX = 396 - 44 = 352 (~7.3px gap at 6 digits)
    const float coinCenterX = valRightX - 44.0f;
    char buf[64];

    // Row 0: DISTANCE | <Dist>m  ★ BEST <Best>m
    {
        float ry = 63.0f;
        font.DrawTextShadowed("DISTANCE", tblX, ry + 1.0f, 0.24f, 0xFFD8D2CCu, 0xCC000000u, 1.0f);
        snprintf(buf, sizeof(buf), "BEST %dm", go.bestMeters);
        float bestW = font.GetTextWidth(buf, 0.21f);
        float bestX = tblR - bestW;
        font.DrawTextShadowed(buf, bestX, ry + 2.5f, 0.21f, HcrUI::kColGold, 0xCC000000u, 1.0f);
        float starX = bestX - 15.0f;
        if (tex.star && tex.star->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.star, starX - 1.0f, ry + 1.5f, 12.0f, 12.0f, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, starX + 1.0f, ry + 1.5f, 12.0f, 12.0f, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, starX, ry + 0.5f, 12.0f, 12.0f, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, starX, ry + 2.5f, 12.0f, 12.0f, 0xEE000000u);
            Renderer2D::DrawSpriteScreen(tex.star, starX, ry + 1.5f, 12.0f, 12.0f, HcrUI::kColGold);
        }
        snprintf(buf, sizeof(buf), "%dm", go.distanceMeters);
        float distW = font.GetTextWidth(buf, 0.25f);
        font.DrawTextShadowed(buf, starX - 10.0f - distW, ry, 0.25f, 0xFFFFFFFFu, 0xCC000000u, 1.1f);
    }

    // Row 1: Full-width NEXT BONUS block with FLAT progress bar (no puffed drawRound9 pill!)
    if (go.stageGoalDist > 0) {
        if (go.stageGoalCompleted) {
            snprintf(buf, sizeof(buf), "LEVEL %d COMPLETE!", go.stageGoalLevel + 1);
            font.DrawTextShadowed(buf, tblX, 82.0f, 0.20f, HcrUI::kColGreenBorder, 0xCC000000u, 0.9f);
        } else {
            snprintf(buf, sizeof(buf), "NEXT BONUS: %dm", go.stageGoalDist);
            font.DrawTextShadowed(buf, tblX, 82.0f, 0.20f, 0xFFC8C2BCu, 0xCC000000u, 0.9f);
        }
        snprintf(buf, sizeof(buf), "%d / %dm", go.distanceMeters, go.stageGoalDist);
        float gw = font.GetTextWidth(buf, 0.20f);
        font.DrawTextShadowed(buf, tblR - gw, 82.0f, 0.20f,
                              go.stageGoalCompleted ? HcrUI::kColGreenBorder : 0xFFE8E2DCu, 0xCC000000u, 0.9f);

        const float pbX = tblX, pbY = 96.0f, pbW = tblW, pbH = 7.0f;
        float pct = (float)go.distanceMeters / (float)go.stageGoalDist;
        if (pct < 0.0f) pct = 0.0f;
        if (pct > 1.0f) pct = 1.0f;
        Renderer2D::DrawFilledRect(pbX, pbY, pbW, pbH, HcrUI::kUIRecessedBg);
        if (pct > 0.0f) {
            float fw = (pbW - 2.0f) * pct;
            Renderer2D::DrawFilledRect(pbX + 1.0f, pbY + 1.0f, fw, pbH - 2.0f,
                                       go.stageGoalCompleted ? HcrUI::kColGreenFill : HcrUI::kColGold);
        }
        Renderer2D::DrawFilledRect(pbX, pbY, pbW, 1.0f, HcrUI::kUIBorderSteel);
        Renderer2D::DrawFilledRect(pbX, pbY + pbH - 1.0f, pbW, 1.0f, HcrUI::kUIBorderSteel);
        Renderer2D::DrawFilledRect(pbX, pbY, 1.0f, pbH, HcrUI::kUIBorderSteel);
        Renderer2D::DrawFilledRect(pbX + pbW - 1.0f, pbY, 1.0f, pbH, HcrUI::kUIBorderSteel);
    }

    Renderer2D::DrawFilledRect(tblX, 110.0f, tblW, 1.0f, 0x24FFFFFFu);

    // Rows 2..4: Coins breakdown — single aligned coin column next to right-aligned values
    const char* bonusLabels[3] = { "COINS COLLECTED", "STUNT BONUS", "DISTANCE BONUS" };
    const int bonusVals[3] = { go.coinsCollected, go.stuntBonus, go.distanceBonus };
    const uint32_t bonusCols[3] = { 0xFFFFFFFFu, HcrUI::kColGreenBorder, 0xFFE8E2DCu };

    for (int i = 0; i < 3; ++i) {
        float ry = 115.0f + (float)i * 18.0f;
        font.DrawTextShadowed(bonusLabels[i], tblX, ry + 1.0f, 0.23f, 0xFFD0CAC4u, 0xCC000000u, 1.0f);
        if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
            Renderer2D::DrawSpriteScreen(tex.coinIcon, coinCenterX - 6.5f, ry + 1.0f, 13.0f, 13.0f);
        }
        snprintf(buf, sizeof(buf), "+%d", bonusVals[i]);
        float vw = font.GetTextWidth(buf, 0.24f);
        font.DrawTextShadowed(buf, valRightX - vw, ry, 0.24f, bonusCols[i], 0xCC000000u, 1.0f);
    }

    // Highlighted TOTAL EARNED strip (coin centered on exact same coinCenterX!)
    const float sumY = 171.0f;
    Renderer2D::DrawFilledRect(tblX - 4.0f, sumY, tblW + 8.0f, 22.0f, HcrUI::kUIRecessedBg);
    Renderer2D::DrawFilledRect(tblX - 4.0f, sumY, tblW + 8.0f, 1.0f, HcrUI::kUIBorderSteel);
    font.DrawTextShadowed("TOTAL EARNED", tblX, sumY + 4.0f, 0.25f, 0xFFFFFFFFu, 0xCC000000u, 1.1f);

    int totalEarned = go.coinsCollected + go.stuntBonus + go.distanceBonus;
    if (tex.coinIcon && tex.coinIcon->GetWidth() > 0) {
        Renderer2D::DrawSpriteScreen(tex.coinIcon, coinCenterX - 8.0f, sumY + 3.0f, 16.0f, 16.0f);
    }
    snprintf(buf, sizeof(buf), "+%d", totalEarned);
    float totW = font.GetTextWidth(buf, 0.29f);
    font.DrawTextShadowed(buf, valRightX - totW, sumY + 2.5f, 0.29f, HcrUI::kColGold, 0xCC000000u, 1.2f);

    // Bottom Action Buttons: GARAGE | RETRY (solid fill ONLY, NO stripes, NO floating bar!)
    const float btnY = 199.0f;
    const float btnH = 28.0f;
    const float btnW = 150.0f;
    const float btnGap = 16.0f;
    const float garX = tblX;               // 82
    const float retX = tblX + btnW + btnGap; // 248

    auto drawSolidActionBtn = [&](float bx, bool focused, Texture* icon, float iconW, float iconH, const char* label) {
        unsigned int fillCol   = focused ? HcrUI::kColBlueFill : HcrUI::kColSlateFill;
        unsigned int borderCol = focused ? HcrUI::kColGoldBorder : HcrUI::kColSlateBorder;
        unsigned int textCol   = focused ? HcrUI::kColGold : 0xFFFFFFFFu;
        HcrUI::DrawRound9(tex.uiRoundFill, bx, btnY, btnW, btnH, 6.0f, fillCol);
        HcrUI::DrawRound9(tex.uiRoundBorder, bx, btnY, btnW, btnH, 6.0f, borderCol);

        float lw = font.GetTextWidth(label, 0.28f);
        bool hasIcon = (icon && icon->GetWidth() > 0);
        float totBtnW = hasIcon ? (iconW + 7.0f + lw) : lw;
        float lx = bx + (btnW - totBtnW) * 0.5f;
        if (hasIcon) {
            // Pure white icon on both blue RETRY and dark GARAGE buttons for crisp contrast
            Renderer2D::DrawSpriteScreen(icon, lx, btnY + (btnH - iconH) * 0.5f, iconW, iconH, 0xFFFFFFFFu);
            lx += iconW + 7.0f;
        }
        font.DrawTextShadowed(label, lx, btnY + 6.0f, 0.28f, textCol, 0xCC000000u, 1.1f);
    };

    drawSolidActionBtn(garX, (go.cursor == 1), tex.iconPrevious, 14.0f, 10.0f, "GARAGE");
    drawSolidActionBtn(retX, (go.cursor == 0), tex.iconRestart, 15.0f, 14.0f, "RETRY");

    // Bottom centered PSP hints (× RETRY   ○ GARAGE)
    {
        const float hy = 233.0f;
        const float iconSz = 13.0f;
        const float sc = 0.175f;
        const float wRetry = iconSz + 4.0f + font.GetTextWidth("RETRY", sc);
        const float wGar   = iconSz + 4.0f + font.GetTextWidth("GARAGE", sc);
        const float totalW = wRetry + 16.0f + wGar;
        float hx = 240.0f - totalW * 0.5f;
        HcrUI::DrawPspIcon(tex.uiPspIcons, 0, hx, hy, iconSz);
        font.DrawTextShadowed("RETRY", hx + iconSz + 4.0f, hy + 2.0f, sc, 0xFFDAD4CEu, 0xCC000000u, 0.9f);
        hx += wRetry + 16.0f;
        HcrUI::DrawPspIcon(tex.uiPspIcons, 1, hx, hy, iconSz);
        font.DrawTextShadowed("GARAGE", hx + iconSz + 4.0f, hy + 2.0f, sc, 0xFFDAD4CEu, 0xCC000000u, 0.9f);
    }
}

#endif // HCR_GAME_H

