#ifndef HCR_PLAYER_CAR_H
#define HCR_PLAYER_CAR_H

#include <Box2D/Box2D.h>
#include "core/GameConstants.h"
#include "graphics/Texture.h"
#include "graphics/Renderer2D.h"
#include "DriverRig.h"

struct BodyTransform {
    b2Vec2 position;
    float angle;
    BodyTransform() : position(0.0f, 0.0f), angle(0.0f) {}
    BodyTransform(const b2Vec2& p, float a) : position(p), angle(a) {}
};

struct VehicleConfig;
class Terrain;

class PlayerCar {
public:
    PlayerCar(b2World* world, const b2Vec2& startPos, int engineLvl, int suspLvl, int tireLvl, int awdLvl, const VehicleConfig* vConfig = NULL, const Terrain* terrain = NULL);
    ~PlayerCar();

    void CapturePreviousTransforms();
    void Update(float dt);
    void Render(float alpha = 1.0f);

    void Accelerate();
    void Decelerate();
    void Idle();
    void SetThruster(bool active) { mThrusterActive = active; }
    bool IsThrusterActive() const { return mThrusterActive; }

    b2Vec2 GetPosition() const;
    b2Vec2 GetInterpolatedPosition(float alpha) const;
    float GetAngle() const { return mChassis ? mChassis->GetAngle() : 0.0f; }
    float GetInterpolatedAngle(float alpha) const;
    float GetSpeedKmH() const;
    float GetHippieBoostMult() const { return mHippieBoostMult; }
    bool IsHippieBoostActive() const { return mHippieBoostActive; }
    float GetEngineRev() const { return mIsDieselTruck ? (mDieselEngineRev * 1.6f * (23.0f / 270.0f)) : (mIsRallyCar ? (mRallyRPM * 0.86f * (23.0f / 270.0f)) : mEngineRev); }
    float GetHUDRPM() const;
    float GetChassisSpeed() const { return mChassis ? mChassis->GetLinearVelocity().Length() : 0.0f; }
    float GetWheelRPM() const {
        float rw = mRearWheel ? fabsf(mRearWheel->GetAngularVelocity()) : 0.0f;
        float fw = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
        return (rw > fw) ? rw : fw;
    }
    float GetBoostGauge() const;
    float GetHudBoost() const { return mHudBoost; }
    float GetHudRPMRaw() const { return mHudRPM; }
    float GetDuneDragThrottleSmooth() const { return mDuneDragThrottleSmooth; }
    bool IsDieselTruck() const { return mIsDieselTruck; }
    float GetDieselTurbo() const { return mIsDieselTruck ? mDieselTurbo : 0.0f; }
    float GetDieselEngineRev() const { return mIsDieselTruck ? mDieselEngineRev : 0.0f; }
    float GetDieselThrottleSmooth() const { return mIsDieselTruck ? mDieselThrottleSmooth : 0.0f; }
    bool IsDieselEngineOn() const { return mIsDieselTruck && !mOutOfFuel && !mIsDead; }
    bool IsRallyCar() const { return mIsRallyCar; }
    float GetRallyBoost() const { return mIsRallyCar ? mRallyBoost : 0.0f; }
    float GetRallyRPM() const { return mIsRallyCar ? mRallyRPM : 0.0f; }
    bool IsRallyEngineOn() const { return mIsRallyCar && !mOutOfFuel && !mIsDead; }
    float GetElectricChargeRatio() const {
        if (!mIsElectric) return 0.0f;
        float r = mElectricBoost / 5.0f;
        return (r < 0.0f) ? 0.0f : ((r > 1.0f) ? 1.0f : r);
    }
    float GetElectricThrottleSmooth() const { return mIsElectric ? mElectricThrottleSmooth : 0.0f; }
    bool ConsumeElectricOverheatEvent();
    bool IsElectricCooldownActive() const { return mIsElectric && mElectricCooldownActive; }
    float GetElectricCooldownTimer() const { return mElectricCooldownTimer; }
    bool GetElectricPodWorldPos(int idx, b2Vec2* outPos) const {
        if (!mIsElectric || idx < 0 || idx >= 2 || !outPos) return false;
        const ElectricPart& p = mElectricParts[idx + 1];
        if (!p.body || p.detached) return false;
        *outPos = p.body->GetPosition();
        return true;
    }
    float GetEmergencySmoothedRPM() const { return mEmergencySmoothedRPM; }
    float GetEmergencySmoothedRPMTerm() const {
        float base = IsEmergencyLampIntact() ? 1.0f : 0.0f;
        float v = mEmergencySmoothedRPM - base;
        return (v > 0.0f) ? v : 0.0f;
    }
    float GetEmergencyThrottleSmooth() const { return mEmergencyThrottleSmooth; }
    float GetEmergencyThrottleHeldTime() const { return mEmergencyThrottleHeldTime; }
    bool IsEmergencyBrakingSkid() const { return mEmergencyBrakingSkid; }
    int GetAirFrames() const { return mAirFrames; }
    float GetRearWheelSlip() const;
    float GetFrontWheelSlip() const;
    float GetElectricWheelRPM() const {
        if (!mIsElectric) return 0.0f;
        float rw = mRearWheel ? fabsf(mRearWheel->GetAngularVelocity()) : 0.0f;
        float fw = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
        return (rw > fw) ? rw : fw;
    }
    void SetSirenActive(bool active) { mSirenActive = active; }
    bool IsSirenActive() const { return mSirenActive; }
    float GetFuel() const { return mFuel; }
    float GetMaxFuel() const { return mMaxFuel; }
    float GetFuelConsumptionMultiplier() const; // vtable[27]
    float GetFuelDrainFactor() const;           // vtable[20] (exact GameLayer::update fuel drain)
    const VehicleConfig* GetConfig() const { return mConfig; }
    int GetEngineLevel() const { return mEngineLevel; }
    void AddFuel(float amount);
    bool IsDead() const { return mIsDead; }
    bool IsDriverDead() const { return mIsDead; }
    bool IsOutOfFuel() const { return mOutOfFuel; }
    bool IsThrottleActive() const { return mThrottleActive; }
    bool IsBrakeActive() const { return mBrakeActive; }
    void Kill();
    void OnImpact(float normalImpulse, const b2Vec2& worldPoint);
    void OnBodyImpact(b2Body* body, float normalImpulse, const b2Vec2& worldPoint);
    bool GetExhaustWorldPos(b2Vec2* outPos) const;
    bool IsEmergencyLampIntact() const;
    int GetActiveDebrisCount() const;

    void SetTerrain(const Terrain* terrain) { mTerrain = terrain; }
    const Terrain* GetTerrain() const { return mTerrain; }

    bool IsInAir() const;
    bool IsRearWheelOnGround() const;
    bool IsFrontWheelOnGround() const;
    float GetAirTime() const { return mAirTime; }
    float GetWheelieTime() const { return mWheelieTime; }
    int PopFlips(); // Returns +N for backflips, -N for frontflips, 0 for none
    int PopAirTimeBonus(float* outSec = NULL, int* outTier = NULL, int* outJumpTotal = NULL, bool* outNewJump = NULL);
    int PopWheelieBonus(float* outSec = NULL);

    b2WheelJoint* GetRearJoint() const { return mRearJoint; }
    b2WheelJoint* GetFrontJoint() const { return mFrontJoint; }
    b2RevoluteJoint* GetNeckJoint() const { return mDriver.GetNeckJoint(); }
    b2RevoluteJoint* GetHipJoint() const { return mDriver.GetHipJoint(); }
    b2Body* GetDriverHeadBody() const { return mDriver.GetHeadBody(); }
    b2Body* GetDriverTorsoBody() const { return mDriver.GetTorsoBody(); }
    const DriverRig& GetDriverRig() const { return mDriver; }
    float GetRearSuspensionTranslation() const { return mRearJoint ? mRearJoint->GetJointTranslation() : 0.0f; }
    float GetFrontSuspensionTranslation() const { return mFrontJoint ? mFrontJoint->GetJointTranslation() : 0.0f; }

    b2Body* GetChassisBody() const { return mChassis; }
    b2Body* GetRearWheelBody() const { return mRearWheel; }
    b2Body* GetFrontWheelBody() const { return mFrontWheel; }
    int GetExtraWheelCount() const { return mExtraWheelCount; }
    const Texture& GetChassisTexture() const { return mTexChassis; }
    int GetPartCount() const { return mIsPoliceCar ? 5 : (mIsAmbulance ? 7 : (mIsElectric ? 3 : (mIsHippieVan ? 7 : mPartCount))); }
    bool GetPartMetrics(int idx, float* outW, float* outH, int* outTexW, int* outTexH) const {
        if (mIsPoliceCar) {
            if (idx < 0 || idx >= 5) return false;
            if (outW) *outW = mPoliceParts[idx].width;
            if (outH) *outH = mPoliceParts[idx].height;
            if (outTexW) *outTexW = mPoliceParts[idx].tex.GetWidth();
            if (outTexH) *outTexH = mPoliceParts[idx].tex.GetHeight();
            return true;
        }
        if (mIsAmbulance) {
            if (idx < 0 || idx >= 7) return false;
            if (outW) *outW = mAmbParts[idx].width;
            if (outH) *outH = mAmbParts[idx].height;
            if (outTexW) *outTexW = mAmbParts[idx].tex.GetWidth();
            if (outTexH) *outTexH = mAmbParts[idx].tex.GetHeight();
            return true;
        }
        if (mIsElectric) {
            if (idx < 0 || idx >= 3) return false;
            if (outW) *outW = mElectricParts[idx].width;
            if (outH) *outH = mElectricParts[idx].height;
            if (outTexW) *outTexW = mElectricParts[idx].tex.GetWidth();
            if (outTexH) *outTexH = mElectricParts[idx].tex.GetHeight();
            return true;
        }
        if (mIsHippieVan) {
            if (idx < 0 || idx >= 7) return false;
            if (outW) *outW = mHippieParts[idx].width;
            if (outH) *outH = mHippieParts[idx].height;
            if (outTexW) *outTexW = mHippieParts[idx].tex.GetWidth();
            if (outTexH) *outTexH = mHippieParts[idx].tex.GetHeight();
            return true;
        }
        if (idx < 0 || idx >= mPartCount) return false;
        if (outW) *outW = mParts[idx].width;
        if (outH) *outH = mParts[idx].height;
        if (outTexW) *outTexW = mParts[idx].tex.GetWidth();
        if (outTexH) *outTexH = mParts[idx].tex.GetHeight();
        return true;
    }
    void ForceDetachAllForTest() { DetachBreakableParts(); }
#ifdef HCR_HEADLESS_SNAPSHOT
    void SetHideFrontAttachments(bool hide) { mHideFrontAttachments = hide; }
    void SetPatientCutaway(bool cutaway) { mPatientCutaway = cutaway; }
    b2Body* GetAmbPatientBody(int idx) const { return (idx >= 0 && idx < 5) ? mAmbPatient[idx].body : NULL; }
#endif
    float GetAirPitchTorque() const;
    float GetDownforce() const;

    bool IsBurningInLava() const {
        return (mLavaFireCounter[0] > 0 || mLavaFireCounter[1] > 0 ||
                mLavaFireCounter[3] > 0 || mLavaFireCounter[4] > 0);
    }
    bool IsHippieVan() const { return mIsHippieVan; }
    bool IsHippieRepairSmoking() const { return mHippieRepairSmoking; }
    bool GetHippieGrilleWorldPos(b2Vec2* outPos) const;
    uint8_t GetHippieTireStage(int wheelIdx) const { return (wheelIdx >= 0 && wheelIdx < 2) ? mHippieTireStage[wheelIdx] : 0; }
    float GetHippieTireHP(int wheelIdx) const { return (wheelIdx >= 0 && wheelIdx < 2) ? mHippieTireHP[wheelIdx] : 0.0f; }

private:
    b2World* mWorld;

    // Upgrades
    int mEngineLevel;
    int mSuspensionLevel;
    int mTireLevel;
    int mAWDLevel;

    // Box2D Bodies & Joints
    static const int MAX_EXTRA_WHEELS = 4;
    b2Body* mChassis;
    b2Body* mRearWheel;
    b2Body* mFrontWheel;
    b2Body* mExtraWheels[MAX_EXTRA_WHEELS];
    int mExtraWheelCount;

    BodyTransform mPrevChassis;
    BodyTransform mPrevRearWheel;
    BodyTransform mPrevFrontWheel;
    BodyTransform mPrevExtraWheels[MAX_EXTRA_WHEELS];

    b2WheelJoint* mRearJoint;
    b2WheelJoint* mFrontJoint;
    b2WheelJoint* mExtraJoints[MAX_EXTRA_WHEELS];
    bool mExtraWheelDriven[MAX_EXTRA_WHEELS];
    float mBaseChassisLinearDamping;
    float mBaseChassisAngularDamping;
    DriverRig mDriver;

    // State
    const VehicleConfig* mConfig;
    const Terrain* mTerrain;
    float mFuel;
    float mMaxFuel;
    float mEngineRev;
    float mHudRPM;
    float mHudBoost;
    bool mIsDead;
    bool mOutOfFuel;
    bool mThrottleActive;
    bool mBrakeActive;
    bool mThrusterActive;

    // Dynamic smoothing and stunt tracking
    float mAirTime;
    float mRaceTime;
    int mAirFrames;
    float mAirRotation;
    float mLastAngle;
    int mFlipsCount;

    bool mPrevInAir;
    int mLastAirTimeStep;
    int mAirTimeJumpBonus;
    int mPendingAirTimeBonus;
    int mPendingAirTimeTier;
    int mPendingAirTimeTotal;
    bool mPendingAirTimeNewJump;
    float mPendingAirTimeSeconds;

    float mWheelieTime;
    int mPendingWheelieBonus;
    float mPendingWheelieTime;

#define MAX_CAR_PARTS 14
#define MAX_DEBRIS_BODIES 6

    enum RenderLayer {
        LAYER_BEHIND_CHASSIS = 0,
        LAYER_FRONT_CHASSIS = 1,
        LAYER_OVER_WHEELS = 2
    };

    struct CarAttachment {
        Texture tex;
        Texture altTex;
        bool useAltTex;
        float localX;
        float localY;
        float width;
        float height;
        bool behindChassis;
        int layer;
        bool breakable;
        bool isWing;
        bool isLamp;
        bool detached;
        int debrisSlot;
        b2Vec2 prevPos;
        b2Vec2 worldPos;
        b2Vec2 worldVel;
        float prevAngle;
        float angle;
        float angularVel;
    };

    struct DebrisSlot {
        b2Body* body;
        BodyTransform prev;
        int partIndex;
        bool active;
    };

    void InitAttachments();
    void InitDebrisPool();
    void AddAttachment(const char* texPath, float lx, float ly, float w, float h, bool behindChassis, bool breakable, int layer = -1, bool isWing = false, const char* altTexPath = NULL, bool isLamp = false);
    void DetachPart(int partIndex, const b2Vec2& impulseDir, float extraSpeed);
    void DetachBreakableParts();
    void ProcessPendingImpact();
    void RenderSuspension(float alpha, const b2Vec2& chassisPos, float chassisAngle, const b2Vec2& rearPos, const b2Vec2& frontPos, bool hasRear, bool hasFront);

    // Sprites
    Texture mTexChassis;
    Texture mTexTire;
    Texture mTexFrontTire;
    Texture mTexExtraDetail;
    Texture mTexExtraDetail2;
    Texture mTexScrewFrames[8];
    Texture mTexSuspStrut;
    Texture mTexSuspStrut2;

    CarAttachment mParts[MAX_CAR_PARTS];
    int mPartCount;
    DebrisSlot mDebris[MAX_DEBRIS_BODIES];
    int mNextDebrisCursor;

    // Impact & vehicle-specific visual/physics state
    bool mHasPendingImpact;
    float mPendingImpactImpulse;
    b2Vec2 mPendingImpactPoint;
    bool mRaceCarWingIntact;
    float mSpecialAnimPhase;
    float mAntennaSegAng[4];
    float mAntennaSegVel[4];
    b2Vec2 mPrevAntennaVel;
    float mAntennaAccSmooth;
    bool mHasBox2DAntenna;
    b2Body* mAntennaBodies[4];
    b2Joint* mAntennaJoints[8];
    BodyTransform mPrevAntenna[4];
    void InitBox2DAntenna(const b2Vec2& startPos, float anchorX, float baseY);

    b2Body* mScrewSubHull;
    BodyTransform mPrevScrewSubHull;
    b2Body* mScrewIdlers[2];
    b2Joint* mScrewIdlerJoints[2];
    b2Joint* mScrewIdlerDistJoints[4];
    b2Body* mScrewExhaust;
    b2Joint* mScrewExhaustJoints[2];
    BodyTransform mPrevScrewExhaust;
    Texture mTexScrewExhaust;
    Texture mTexScrewBg;
    Texture mTexScrewCover;

    struct HippiePart {
        b2Body* body;
        b2Joint* joint;
        Texture tex;
        float width;
        float height;
        bool isRoof;
        bool isCockpit;
        bool isLamp;
        bool pendingDetach;
        bool detached;
        float fadeTimer;
        b2Vec2 prevPos;
        float prevAngle;
        int crashSfx;
    };
    bool mIsHippieVan;
    float mHippieCrashTimer;
    bool mHippieBoostActive;
    float mHippieBoostTimer;
    float mHippieBoostCooldown;
    float mHippieBoostDuration;
    float mHippieBoostMult;
    float mHippieTireHP[2];           // 0 = rear, 1 = front (start 140.0f @ 0xedec9)
    uint8_t mHippieTireStage[2];      // 0 = full, 1 = tire2 (<84), 2 = tire3 (<42), 3 = blown (<=0)
    int mHippieDestroyedCount;        // +15 HP per destroyed tire on respawn (0xe8334)
    float mHippieRepairTimer;         // wait ~2.0s near rest to respawn blown tire
    bool mHippieRepairSmoking;        // smoke from rear radiator grille during repair (0xe936f)
    float mHippieTireHitCooldown[2];  // prevent single frame multi-contact burst
    Texture mTexHippieTire2;
    Texture mTexHippieTire3;
    HippiePart mHippieParts[7];

    void InitHippieParts(const b2Vec2& startPos);
    void UpdateHippieParts(float dt);
    void DetachHippiePart(int idx);
    void DamageHippieTire(int wheelIdx, float impulse);
    void BlowoutHippieTire(int wheelIdx);
    void RespawnHippieTire(int wheelIdx);
    void UpdateHippieTires(float dt);
    Texture* GetHippieWheelTexture(int wheelIdx);
    float GetHippieWheelRadiusScale(int wheelIdx) const;

    b2Body* mTractorExhaustBody;
    b2RevoluteJoint* mTractorExhaustJoint;
    Texture mTexTractorExhaust;
    b2Vec2 mPrevExhaustPos;
    float mPrevExhaustAngle;

    struct PolicePart {
        b2Body* body;
        b2Joint* joint;
        Texture tex;
        float width;
        float height;
        bool isHood;
        bool isRoof;
        bool isLamp;
        bool pendingDetach;
        bool detached;
        float fadeTimer;
        b2Vec2 prevPos;
        float prevAngle;
        int crashSfx;
    };
    bool mIsPoliceCar;
    float mPoliceTurbo;
    bool mSirenActive;
    float mPoliceLightPhase;
    bool mPoliceLightDirPos;
    float mPoliceCrashTimer;
    Texture mTexPoliceLight;
    PolicePart mPoliceParts[5];

    void InitPoliceParts(const b2Vec2& startPos);
    void UpdatePoliceParts(float dt);
    void DetachPolicePart(int idx);

    struct AmbPart {
        b2Body* body;
        b2Joint* joint;
        Texture tex;
        float width;
        float height;
        bool isBackDoor;
        bool isStretcher;
        bool isRoof;
        bool isLamp;
        bool doorOpened;
        bool pendingDetach;
        bool detached;
        float fadeTimer;
        b2Vec2 prevPos;
        float prevAngle;
        int crashSfx;
    };
    struct AmbPatientPart {
        b2Body* body;
        b2Joint* joint;
        b2Joint* distJoint;
        Texture tex;
        float width;
        float height;
        float drawAngleOffset;
        bool flipX;
        b2Vec2 prevPos;
        float prevAngle;
    };
    bool mIsAmbulance;
    float mAmbCrashTimer;
    AmbPart mAmbParts[7];
    AmbPatientPart mAmbPatient[5];

    void InitAmbulanceParts(const b2Vec2& startPos);
    void InitAmbulancePatient(const b2Vec2& chassisPos);
    void UpdateAmbulanceParts(float dt);
    void DetachAmbulancePart(int idx);

    struct ElectricPart {
        b2Body* body;
        b2Joint* joint;
        Texture tex;
        float width;
        float height;
        bool breakable;
        bool pendingDetach;
        bool detached;
        float fadeTimer;
        b2Vec2 prevPos;
        float prevAngle;
    };
    bool mIsElectric;
    float mElectricBoost;
    float mElectricOverheatTimer;
    bool mElectricOverheated;
    bool mElectricOverheatSfxPending;
    float mElectricThrottleSmooth;
    float mElectricCrashTimer;
    float mElectricTireRadius;
    float mElectricGlowPhase;
    int mElectricGlowAlpha;
    bool mElectricFlashActive;
    float mElectricFlashTimer;
    float mElectricFlashScale;
    float mElectricFlashAlpha;
    bool mElectricCooldownActive;
    float mElectricCooldownTimer;
    float mElectricGasOffTimer;
    ElectricPart mElectricParts[3];
    Texture mTexElectricGlowCore;
    Texture mTexElectricGlowSoft;

    void InitElectricParts(const b2Vec2& startPos);
    void UpdateElectricParts(float dt);
    void DetachElectricRoof();
    float mEmergencySmoothedRPM;
    float mEmergencyThrottleSmooth;
    float mEmergencyThrottleHeldTime;
    bool mEmergencyBrakingSkid;
    bool mIsDieselTruck;
    float mDieselTurbo;
    float mDieselEngineRev;
    float mDieselThrottleSmooth;
    bool mDieselEngineActive;
    bool mIsRallyCar;
    float mRallyBoost;
    float mRallyRPM;
    bool mRallyEngineActive;
    // Generic single secondary chassis attachment (bigfinger roll cage / dragster wing)
    b2Body* mAuxBody;
    b2Joint* mAuxJoint;
    Texture mTexAux;
    Texture mTexAuxDmg[2];
    Texture mTexDuneFlag;
    float mAuxW;
    float mAuxH;
    BodyTransform mPrevAux;
    float mBigFingerCageHealth;
    float mBigFingerCageMaxHealth;
    int mBigFingerCageStage;
    bool mBigFingerCageBroken;
    float mBigFingerCageFadeTimer;
    float mDuneDragThrottleSmooth;
    float mDuneGasHeldTime;
    float mDragsterWingFactor;
    float mDragsterRearSquish;
    float mOneWheelerTilt;
    bool mWasInLiquidPit;
    float mLiquidPitExitTimer;
    float mSplashSfxCooldown;
    float mBodyCrashSfxCooldown;
    int mLavaFireCounter[5];     // 1:1 libgame_x86.so @ 0xc358a..0xc3bca (Volcano lava fire intensity)
    float mLavaFireEmitAccum;
#ifdef HCR_HEADLESS_SNAPSHOT
    bool mHideFrontAttachments;
    bool mPatientCutaway;
#endif
};

#endif // HCR_PLAYER_CAR_H

