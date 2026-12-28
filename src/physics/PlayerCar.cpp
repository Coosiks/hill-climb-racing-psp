#include "PlayerCar.h"
#include "Terrain.h"
#include "core/Config.h"
#include "audio/AudioEngine.h"
#ifndef HCR_HEADLESS_SNAPSHOT
#include "graphics/ParticleSystem.h"
#endif
#include <math.h>
#include <string.h>

static inline float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float WrapAnglePi(float a) {
    a = fmodf(a + 3.14159265f, 6.2831853f);
    if (a < 0.0f) a += 6.2831853f;
    return a - 3.14159265f;
}

PlayerCar::PlayerCar(b2World* world, const b2Vec2& startPos, int engineLvl, int suspLvl, int tireLvl, int awdLvl, const VehicleConfig* vConfig, const Terrain* terrain)
    : mWorld(world), mEngineLevel(engineLvl), mSuspensionLevel(suspLvl),
      mTireLevel(tireLvl), mAWDLevel(awdLvl),
      mChassis(NULL), mRearWheel(NULL), mFrontWheel(NULL), mExtraWheelCount(0),
      mRearJoint(NULL), mFrontJoint(NULL),
      mBaseChassisLinearDamping(0.0f), mBaseChassisAngularDamping(0.0f),
      mConfig(vConfig ? vConfig : &Config::VehicleJeep),
      mTerrain(terrain),
      mFuel(Config::Physics.max_fuel), // Exact libgame_x86.so @ 0x7bb96: mFuel = 100.0f always; only vt[20] scales drain
      mMaxFuel(mFuel),
      mEngineRev(0.0f), mHudRPM((vConfig && strcmp(vConfig->id, "electric") == 0) ? 0.0f : 1.0f), mHudBoost(0.0f), mIsDead(false), mOutOfFuel(false),
      mThrottleActive(false), mBrakeActive(false), mThrusterActive(false),
      mAirTime(0.0f), mRaceTime(0.0f), mAirFrames(0), mAirRotation(0.0f), mLastAngle(0.0f), mFlipsCount(0),
      mPrevInAir(false), mLastAirTimeStep(0), mAirTimeJumpBonus(0),
      mPendingAirTimeBonus(0), mPendingAirTimeTier(0), mPendingAirTimeTotal(0),
      mPendingAirTimeNewJump(false), mPendingAirTimeSeconds(0.0f),
      mWheelieTime(0.0f), mPendingWheelieBonus(0), mPendingWheelieTime(0.0f),
      mPartCount(0), mNextDebrisCursor(0),
      mHasPendingImpact(false), mPendingImpactImpulse(0.0f), mPendingImpactPoint(0.0f, 0.0f),
      mRaceCarWingIntact(true),
      mSpecialAnimPhase(0.0f), mPrevAntennaVel(0.0f, 0.0f), mAntennaAccSmooth(0.0f),
      mHasBox2DAntenna(false),
      mScrewSubHull(NULL), mScrewExhaust(NULL),
      mIsHippieVan(false), mHippieCrashTimer(0.0f),
      mHippieBoostActive(false), mHippieBoostTimer(0.0f),
      mHippieBoostCooldown(10.0f), mHippieBoostDuration(3.0f), mHippieBoostMult(1.0f),
      mHippieDestroyedCount(0), mHippieRepairTimer(0.0f), mHippieRepairSmoking(false),
      mTractorExhaustBody(NULL), mTractorExhaustJoint(NULL),
      mPrevExhaustPos(0.0f, 0.0f), mPrevExhaustAngle(0.0f),
      mIsPoliceCar(false), mPoliceTurbo(0.0f), mSirenActive(false),
      mPoliceLightPhase(0.0f), mPoliceLightDirPos(true), mPoliceCrashTimer(0.0f),
      mIsAmbulance(false), mAmbCrashTimer(0.0f),
      mIsElectric(false), mElectricBoost(0.0f), mElectricOverheatTimer(0.0f), mElectricOverheated(false),
      mElectricOverheatSfxPending(false),
      mElectricThrottleSmooth(0.0f), mElectricCrashTimer(0.0f), mElectricTireRadius(0.50f),
      mElectricGlowPhase(0.0f), mElectricGlowAlpha(0),
      mElectricFlashActive(false), mElectricFlashTimer(0.0f),
      mElectricFlashScale(2.0f), mElectricFlashAlpha(0.0f),
      mElectricCooldownActive(false), mElectricCooldownTimer(0.0f), mElectricGasOffTimer(0.0f),
      mEmergencySmoothedRPM(1.0f), mEmergencyThrottleSmooth(0.0f),
      mEmergencyThrottleHeldTime(0.0f), mEmergencyBrakingSkid(false),
      mIsDieselTruck(false), mDieselTurbo(0.0f), mDieselEngineRev(1.0f),
      mDieselThrottleSmooth(0.0f), mDieselEngineActive(false),
      mIsRallyCar(false), mRallyBoost(0.0f), mRallyRPM(1.0f), mRallyEngineActive(false),
      mAuxBody(NULL), mAuxJoint(NULL), mAuxW(0.0f), mAuxH(0.0f),
      mBigFingerCageHealth(0.0f), mBigFingerCageMaxHealth(0.0f), mBigFingerCageStage(0), mBigFingerCageBroken(false),
      mBigFingerCageFadeTimer(0.0f),
      mDuneDragThrottleSmooth(0.0f), mDuneGasHeldTime(0.0f),
      mDragsterWingFactor(0.10f), mDragsterRearSquish(0.0f),
      mOneWheelerTilt(0.0f),
      mWasInLiquidPit(false),
      mLiquidPitExitTimer(0.0f),
      mSplashSfxCooldown(0.0f),
      mBodyCrashSfxCooldown(0.0f),
      mLavaFireEmitAccum(0.0f)
#ifdef HCR_HEADLESS_SNAPSHOT
      , mHideFrontAttachments(false)
      , mPatientCutaway(false)
#endif
{
    for (int i = 0; i < 5; ++i) mLavaFireCounter[i] = 0;

    for (int i = 0; i < 4; ++i) {
        mAntennaSegAng[i] = 0.0f;
        mAntennaSegVel[i] = 0.0f;
        mAntennaBodies[i] = NULL;
    }
    for (int i = 0; i < 8; ++i) {
        mAntennaJoints[i] = NULL;
    }
    for (int i = 0; i < 2; ++i) {
        mScrewIdlers[i] = NULL;
        mScrewIdlerJoints[i] = NULL;
        mScrewExhaustJoints[i] = NULL;
    }
    for (int i = 0; i < 4; ++i) {
        mScrewIdlerDistJoints[i] = NULL;
    }
    for (int i = 0; i < 2; ++i) {
        mHippieTireHP[i] = 140.0f;
        mHippieTireStage[i] = 0;
        mHippieTireHitCooldown[i] = 0.0f;
    }
    for (int i = 0; i < 7; ++i) {
        mHippieParts[i].body = NULL;
        mHippieParts[i].joint = NULL;
        mHippieParts[i].width = 0.0f;
        mHippieParts[i].height = 0.0f;
        mHippieParts[i].isRoof = false;
        mHippieParts[i].isCockpit = false;
        mHippieParts[i].isLamp = false;
        mHippieParts[i].pendingDetach = false;
        mHippieParts[i].detached = false;
        mHippieParts[i].fadeTimer = 0.0f;
        mHippieParts[i].prevPos.SetZero();
        mHippieParts[i].prevAngle = 0.0f;
        mHippieParts[i].crashSfx = SFX_CRASH2;
    }
    for (int i = 0; i < MAX_EXTRA_WHEELS; ++i) {
        mExtraWheels[i] = NULL;
        mExtraJoints[i] = NULL;
        mExtraWheelDriven[i] = false;
        mPrevExtraWheels[i].position.SetZero();
        mPrevExtraWheels[i].angle = 0.0f;
    }
    for (int i = 0; i < MAX_CAR_PARTS; ++i) {
        mParts[i].useAltTex = false;
        mParts[i].localX = 0.0f;
        mParts[i].localY = 0.0f;
        mParts[i].width = 0.0f;
        mParts[i].height = 0.0f;
        mParts[i].behindChassis = false;
        mParts[i].layer = LAYER_FRONT_CHASSIS;
        mParts[i].breakable = false;
        mParts[i].isWing = false;
        mParts[i].detached = false;
        mParts[i].debrisSlot = -1;
        mParts[i].prevPos.SetZero();
        mParts[i].worldPos.SetZero();
        mParts[i].worldVel.SetZero();
        mParts[i].prevAngle = 0.0f;
        mParts[i].angle = 0.0f;
        mParts[i].angularVel = 0.0f;
    }
    for (int i = 0; i < MAX_DEBRIS_BODIES; ++i) {
        mDebris[i].body = NULL;
        mDebris[i].partIndex = -1;
        mDebris[i].active = false;
    }
    for (int i = 0; i < 5; ++i) {
        mPoliceParts[i].body = NULL;
        mPoliceParts[i].joint = NULL;
        mPoliceParts[i].width = 0.0f;
        mPoliceParts[i].height = 0.0f;
        mPoliceParts[i].isHood = false;
        mPoliceParts[i].isRoof = false;
        mPoliceParts[i].isLamp = false;
        mPoliceParts[i].pendingDetach = false;
        mPoliceParts[i].detached = false;
        mPoliceParts[i].fadeTimer = 0.0f;
        mPoliceParts[i].prevPos.SetZero();
        mPoliceParts[i].prevAngle = 0.0f;
        mPoliceParts[i].crashSfx = SFX_CRASH2;
    }
    for (int i = 0; i < 7; ++i) {
        mAmbParts[i].body = NULL;
        mAmbParts[i].joint = NULL;
        mAmbParts[i].width = 0.0f;
        mAmbParts[i].height = 0.0f;
        mAmbParts[i].isBackDoor = false;
        mAmbParts[i].isStretcher = false;
        mAmbParts[i].isRoof = false;
        mAmbParts[i].isLamp = false;
        mAmbParts[i].doorOpened = false;
        mAmbParts[i].pendingDetach = false;
        mAmbParts[i].detached = false;
        mAmbParts[i].fadeTimer = 0.0f;
        mAmbParts[i].prevPos.SetZero();
        mAmbParts[i].prevAngle = 0.0f;
        mAmbParts[i].crashSfx = SFX_CRASH2;
    }
    for (int i = 0; i < 5; ++i) {
        mAmbPatient[i].body = NULL;
        mAmbPatient[i].joint = NULL;
        mAmbPatient[i].distJoint = NULL;
        mAmbPatient[i].width = 0.0f;
        mAmbPatient[i].height = 0.0f;
        mAmbPatient[i].drawAngleOffset = 0.0f;
        mAmbPatient[i].flipX = true;
        mAmbPatient[i].prevPos.SetZero();
        mAmbPatient[i].prevAngle = 0.0f;
    }
    mElectricBoost = 0.0f;
    mElectricThrottleSmooth = 0.0f;
    mElectricCrashTimer = 0.0f;
    mElectricOverheatSfxPending = false;
    mElectricTireRadius = 0.50f;
    for (int i = 0; i < 3; ++i) {
        mElectricParts[i].body = NULL;
        mElectricParts[i].joint = NULL;
        mElectricParts[i].width = 0.0f;
        mElectricParts[i].height = 0.0f;
        mElectricParts[i].breakable = false;
        mElectricParts[i].pendingDetach = false;
        mElectricParts[i].detached = false;
        mElectricParts[i].fadeTimer = 0.0f;
        mElectricParts[i].prevPos.SetZero();
        mElectricParts[i].prevAngle = 0.0f;
    }

    // Load textures
#if defined(__PSP__)
    u32 t0 = sceKernelGetSystemTimeLow();
#endif
    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "jeep";
    const int eng1  = (mEngineLevel < 1)     ? 1 : mEngineLevel;
    const int susp1 = (mSuspensionLevel < 1) ? 1 : mSuspensionLevel;
    const int tire1 = (mTireLevel < 1)       ? 1 : mTireLevel;
    const int awd1  = (mAWDLevel < 1)        ? 1 : mAWDLevel;
    mIsHippieVan = (strcmp(cid, "hippievan") == 0);
    mIsPoliceCar = (strcmp(cid, "policecar") == 0);
    mIsAmbulance = (strcmp(cid, "ambulance") == 0);
    mIsElectric = (strcmp(cid, "electric") == 0);
    mIsDieselTruck = (strcmp(cid, "dieseltruck") == 0);
    mIsRallyCar = (strcmp(cid, "rallycar") == 0);
    const char* bodyTex = (mConfig && mConfig->body_texture[0]) ? mConfig->body_texture : "assets/Car.png";
    const char* rearTireTex = (mConfig && mConfig->rear_wheel_texture[0]) ? mConfig->rear_wheel_texture :
                              ((mConfig && mConfig->wheel_texture[0]) ? mConfig->wheel_texture : "assets/Tire.png");
    const char* frontTireTex = (mConfig && mConfig->front_wheel_texture[0]) ? mConfig->front_wheel_texture :
                               ((mConfig && mConfig->wheel_texture[0]) ? mConfig->wheel_texture : "assets/Tire.png");

    mTexChassis.LoadPNG(bodyTex);
    mTexTire.LoadPNG(rearTireTex);
    mTexFrontTire.LoadPNG(frontTireTex);

    if (mIsHippieVan) {
        mTexHippieTire2.LoadPNG("assets/car-hippievan-tire2.png");
        mTexHippieTire3.LoadPNG("assets/car-hippievan-tire3.png");
    }

    if (mIsPoliceCar || mIsAmbulance) {
        mTexPoliceLight.LoadPNG("assets/car-police-light.png");
    }

    if (strcmp(cid, "screwfinger") == 0) {
        char fpath[64];
        for (int s = 0; s < 8; ++s) {
            snprintf(fpath, sizeof(fpath), "assets/screwfinger-screw-f%d.png", s);
            mTexScrewFrames[s].LoadPNG(fpath);
        }
        mTexScrewExhaust.LoadPNG("assets/car-screwfinger-exhaust.png");
        mTexScrewBg.LoadPNG("assets/screwfinger-drillcover_bg.png");
        mTexScrewCover.LoadPNG("assets/screwfinger-drillcover.png");
        mTexExtraDetail.LoadPNG("assets/antenna.png");
    } else if (strcmp(cid, "jeep") == 0 || strcmp(cid, "race_car") == 0 || strcmp(cid, "monster_truck") == 0 || strcmp(cid, "dunebuggy") == 0) {
        mTexExtraDetail.LoadPNG("assets/antenna.png");
        if (strcmp(cid, "dunebuggy") == 0) {
            mTexDuneFlag.LoadPNG("assets/flag.png");
        }
    }

    if (!mIsPoliceCar && !mIsAmbulance && !mIsElectric && !mIsDieselTruck && !mIsRallyCar) {
        InitAttachments();
    }
#if defined(__PSP__)
    u32 t1 = sceKernelGetSystemTimeLow();
    printf("[PERF_ASSETS] PlayerCar textures loaded in %u us (%.2f ms)\n", (unsigned int)(t1 - t0), (float)(t1 - t0) / 1000.0f);
#endif

    // 1. Create Chassis Body (polygon from mConfig)
    b2BodyDef bd;
    bd.type = b2_dynamicBody;
    bd.position = startPos;
    bd.linearDamping = 0.0f;
    bd.angularDamping = 0.0f;
    bd.bullet = false;
    mChassis = mWorld->CreateBody(&bd);

    int vertexCount = mConfig->chassis_vertex_count;
    if (vertexCount < 3) vertexCount = 3;
    if (vertexCount > 8) vertexCount = 8;
    b2Vec2 verts[8];
    for (int i = 0; i < vertexCount; ++i) {
        verts[i].Set(mConfig->chassis_vertices[i][0], mConfig->chassis_vertices[i][1]);
    }

    b2PolygonShape chassisShape;
    chassisShape.Set(verts, vertexCount);

    b2FixtureDef fd;
    fd.shape = &chassisShape;
    fd.density = mConfig->chassis_density;
    fd.friction = mConfig->chassis_friction;
    fd.restitution = mConfig->chassis_restitution;
    fd.filter.categoryBits = CAT_CHASSIS;
    fd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
    mChassis->CreateFixture(&fd);

    // 1:1 CoM & inertia: lower CoM without modifying md.I about origin (so I_cm adjusts identically to Box2D SetMassData in libgame.so)
    b2MassData md;
    mChassis->GetMassData(&md);
    b2Vec2 origCenter = md.center;
    float origI = md.I;
    float newComX = origCenter.x;
    float newComY = origCenter.y;
    if (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0 ||
        strcmp(cid, "jeep") == 0 || strcmp(cid, "race_car") == 0 || mIsRallyCar) {
        int dropLvl = (susp1 > 14 ? 14 : susp1) - 1;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
    } else if (strcmp(cid, "touristbus") == 0 || mIsPoliceCar || mIsDieselTruck || strcmp(cid, "dunebuggy") == 0 || strcmp(cid, "truck") == 0) {
        int dropLvl = (susp1 > 15 ? 15 : susp1) - 1;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
    } else if (strcmp(cid, "minibike") == 0) {
        int mbL = (susp1 > 15 ? 15 : susp1);
        newComX = origCenter.x - 0.025f + 0.005f * (float)mbL;
        newComY = origCenter.y - 0.025f * (float)(mbL - 1);
    } else if (strcmp(cid, "bigfinger") == 0) {
        int bfL = (susp1 > 18 ? 18 : susp1);
        newComX = origCenter.x + (0.30f / 18.0f) * (float)bfL;
        newComY = origCenter.y - (0.80f / 18.0f) * (float)bfL;
    } else if (strcmp(cid, "dragster") == 0) {
        int dgL = (awd1 > 18 ? 18 : awd1) - 1;
        newComY = origCenter.y - 0.035f * (float)dgL;
    } else if (mIsAmbulance) {
        int dropLvl = (susp1 > 16 ? 16 : susp1) - 1;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
    } else if (strcmp(cid, "monster_truck") == 0) {
        int dropLvl = (susp1 > 16 ? 16 : susp1) - 1;
        newComY = origCenter.y - 0.050f * (float)dropLvl;
    } else if (strcmp(cid, "hippievan") == 0) {
        newComY = origCenter.y - 0.90f;
    } else if (strcmp(cid, "onewheeler") == 0) {
        newComY = origCenter.y - 0.20f;
    } else if (strcmp(cid, "tractor") == 0) {
        int dropLvl = (awd1 > 15 ? 15 : awd1) - 1;
        newComY = origCenter.y - 0.035f * (float)dropLvl;
    } else if (strcmp(cid, "screwfinger") == 0) {
        int dropLvl = (susp1 > 15 ? 15 : susp1) - 1;
        newComY = origCenter.y - (0.99f / 14.0f) * (float)dropLvl;
    } else if (mIsElectric) {
        int maxEng = (eng1 > awd1) ? eng1 : awd1;
        int tier = (maxEng >= 18) ? 1 : 0;
        newComY = origCenter.y - 0.40f * (float)tier;
    }
    float electricComShiftX = (mIsElectric && ((eng1 > awd1 ? eng1 : awd1) >= 18)) ? 0.13f : 0.0f;
    md.center.Set(mIsAmbulance ? (newComX + 2.0f) : (newComX + electricComShiftX), newComY);
    md.I = origI;
    mChassis->SetMassData(&md);

    mBaseChassisLinearDamping = mChassis->GetLinearDamping();
    mBaseChassisAngularDamping = mChassis->GetAngularDamping();

    // 2. Create Wheels (1:1 libgame.so 1-based upgrade scaling)
    bool singleWheel = mConfig && fabsf(mConfig->front_wheel_offset[0] - mConfig->rear_wheel_offset[0]) < 0.05f;
    bool isScrewVeh = (mConfig && strcmp(cid, "screwfinger") == 0);
    bool isMotocrossVeh = (mConfig && (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0));
    bool isMinibikeVeh = (mConfig && strcmp(cid, "minibike") == 0);
    bool isTruckVeh = (mConfig && strcmp(cid, "truck") == 0);
    bool isBigFingerVeh = (mConfig && strcmp(cid, "bigfinger") == 0);
    bool isDragsterVeh = (mConfig && strcmp(cid, "dragster") == 0);
    bool isTractorVeh = (mConfig && strcmp(cid, "tractor") == 0);
    bool isHippieVeh = (mConfig && strcmp(cid, "hippievan") == 0);
    bool isJeepVeh = (mConfig && strcmp(cid, "jeep") == 0);
    bool isMonsterTruckVeh = (mConfig && strcmp(cid, "monster_truck") == 0);
    bool isRaceCarVeh = (mConfig && strcmp(cid, "race_car") == 0);
    bool isOneWheelerVeh = (mConfig && strcmp(cid, "onewheeler") == 0);

    int elecTire1 = (tire1 > 16) ? 16 : tire1;
    int elecMaxEng1 = (eng1 > awd1) ? eng1 : awd1;
    if (elecMaxEng1 > 18) elecMaxEng1 = 18;
    int maxTireCap = mConfig ? Config::GetVehicleMaxUpgradeLevel(mConfig, 2) : 20;
    int cappedTire1 = isDragsterVeh ? ((susp1 > 15) ? 15 : susp1) : ((tire1 > maxTireCap) ? maxTireCap : tire1);
    int screwTire1 = (tire1 > 15) ? 15 : tire1;
    float screwBaseFric = (0.50f / 1.20f) * powf(1.1812f, (float)screwTire1);
    float wheelFriction = mIsElectric
        ? (2.0f * (float)elecMaxEng1 / 18.0f)
        : (isHippieVeh
            ? 5.73338f
            : (isOneWheelerVeh
                ? (0.50f * powf(1.16f, (float)cappedTire1))
                : (isTractorVeh
                    ? (0.80f * powf(1.15f, (float)(susp1 > 15 ? 15 : susp1)))
                    : (mConfig->wheel_base_friction * powf(mConfig->upg_mult_tires, (float)cappedTire1)))));
    float rearFriction = isScrewVeh ? (screwBaseFric * 1.15f) : wheelFriction;
    float frontFriction = isScrewVeh ? (screwBaseFric * 0.90f) : wheelFriction;
    if (isMotocrossVeh || isMinibikeVeh) {
        frontFriction = 0.15f * wheelFriction;
    }

    mElectricTireRadius = 0.50f + 0.026f * (float)elecTire1;
    float screwRadius = 0.30f + 0.005f * (float)screwTire1;
    float rearRadius = mIsElectric ? mElectricTireRadius : (isScrewVeh ? screwRadius : ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius));
    float frontRadius = mIsElectric ? mElectricTireRadius : (isScrewVeh ? screwRadius : ((mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : mConfig->wheel_radius));

    b2CircleShape rearWheelShape;
    rearWheelShape.m_radius = rearRadius;

    b2FixtureDef rwfd;
    rwfd.shape = &rearWheelShape;
    rwfd.density = mIsElectric ? (0.15f - 0.006f * rearRadius) : mConfig->wheel_density;
    rwfd.friction = rearFriction;
    rwfd.restitution = isTractorVeh ? 0.0f : mConfig->wheel_restitution;
    rwfd.filter.categoryBits = CAT_WHEEL;
    rwfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
    if (isScrewVeh) rwfd.filter.groupIndex = -1;

    // Rear Wheel
    b2Vec2 rearPos = startPos + b2Vec2(mConfig->rear_wheel_offset[0], mConfig->rear_wheel_offset[1]);
    bd.position = rearPos;
    mRearWheel = mWorld->CreateBody(&bd);
    mRearWheel->CreateFixture(&rwfd);

    // Front Wheel
    b2Vec2 frontPos = startPos + b2Vec2(mConfig->front_wheel_offset[0], mConfig->front_wheel_offset[1]);
    if (!singleWheel) {
        b2CircleShape frontWheelShape;
        frontWheelShape.m_radius = frontRadius;

        b2FixtureDef fwfd;
        fwfd.shape = &frontWheelShape;
        fwfd.density = mIsElectric ? (0.15f - 0.006f * frontRadius) : ((isTractorVeh || isDragsterVeh) ? 0.50f : mConfig->wheel_density);
        fwfd.friction = frontFriction;
        fwfd.restitution = isTractorVeh ? 0.0f : mConfig->wheel_restitution;
        fwfd.filter.categoryBits = CAT_WHEEL;
        fwfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        if (isScrewVeh) fwfd.filter.groupIndex = -1;

        bd.position = frontPos;
        mFrontWheel = mWorld->CreateBody(&bd);
        mFrontWheel->CreateFixture(&fwfd);
    }

    // 2b. ScrewFinger 1:1 B1 auger sub-hull (-0.50m) + 2 upper idlers (-0.50m) + B10 exhaust (-1.60, +0.50)
    if (isScrewVeh && mChassis) {
        b2BodyDef sbd;
        sbd.type = b2_dynamicBody;
        sbd.position = startPos + b2Vec2(0.0f, -0.50f);
        mScrewSubHull = mWorld->CreateBody(&sbd);
        if (mScrewSubHull) {
            b2PolygonShape sbox;
            sbox.SetAsBox(2.0f, 0.25f);
            b2FixtureDef sfd;
            sfd.shape = &sbox;
            sfd.density = 0.20f;
            sfd.friction = 0.20f;
            sfd.restitution = 0.0f;
            sfd.filter.categoryBits = 2048;
            sfd.filter.maskBits = CAT_OBSTACLE;
            sfd.filter.groupIndex = -2;
            mPrevScrewSubHull.position = mScrewSubHull->GetPosition();
            mPrevScrewSubHull.angle = mScrewSubHull->GetAngle();
            mScrewSubHull->CreateFixture(&sfd);
        }

        int screwSusp1 = (susp1 > 15) ? 15 : susp1;
        if (mScrewSubHull) {
            b2MassData smd;
            mScrewSubHull->GetMassData(&smd);
            float origSubI = smd.I;
            smd.center.y = -(0.99f / 14.0f) * (float)(screwSusp1 - 1);
            smd.I = origSubI;
            mScrewSubHull->SetMassData(&smd);
        }
        float idlerX = 0.35f + 0.10f * (float)(screwSusp1 - 1);
        b2CircleShape idlerShape;
        idlerShape.m_radius = 0.25f;
        b2FixtureDef ifd;
        ifd.shape = &idlerShape;
        ifd.density = 0.20f;
        ifd.friction = 0.0f;
        ifd.restitution = 0.0f;
        ifd.filter.categoryBits = CAT_CHASSIS;
        ifd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;

        for (int ii = 0; ii < 2; ++ii) {
            float sx = (ii == 0) ? -idlerX : idlerX;
            b2BodyDef ibd;
            ibd.type = b2_dynamicBody;
            ibd.position = startPos + b2Vec2(sx, -0.50f);
            mScrewIdlers[ii] = mWorld->CreateBody(&ibd);
            if (mScrewIdlers[ii]) {
                ifd.filter.groupIndex = (ii == 0) ? -3 : -4;
                mScrewIdlers[ii]->CreateFixture(&ifd);

                b2WheelJointDef ijd;
                ijd.Initialize(mChassis, mScrewIdlers[ii], mScrewIdlers[ii]->GetPosition(), b2Vec2(0.0f, 1.0f));
                ijd.localAxisA.Set((ii == 0) ? 0.8f : -0.8f, 0.2f);
                ijd.enableMotor = false;
                ijd.maxMotorTorque = 500.0f;
                ijd.motorSpeed = 0.0f;
                ijd.frequencyHz = 10.0f;
                ijd.dampingRatio = 0.0f;
                mScrewIdlerJoints[ii] = mWorld->CreateJoint(&ijd);

                if (mScrewSubHull) {
                    const float anchorBs[2] = { sx - 0.25f, sx + 0.25f };
                    for (int di = 0; di < 2; ++di) {
                        b2DistanceJointDef djd;
                        djd.bodyA = mScrewIdlers[ii];
                        djd.bodyB = mScrewSubHull;
                        djd.localAnchorA.Set(0.0f, 0.0f);
                        djd.localAnchorB.Set(anchorBs[di], 0.0f);
                        djd.length = 0.25f;
                        djd.frequencyHz = 0.0f;
                        djd.dampingRatio = 0.0f;
                        djd.collideConnected = false;
                        mScrewIdlerDistJoints[ii * 2 + di] = mWorld->CreateJoint(&djd);
                    }
                }
            }
        }

        b2BodyDef ebd;
        ebd.type = b2_dynamicBody;
        ebd.position = startPos + b2Vec2(-1.60f, 0.50f);
        mScrewExhaust = mWorld->CreateBody(&ebd);
        if (mScrewExhaust) {
            b2PolygonShape ebox;
            ebox.SetAsBox(0.60f, 0.12f);
            b2FixtureDef efd;
            efd.shape = &ebox;
            efd.density = 0.10f;
            efd.friction = 0.20f;
            efd.restitution = 0.0f;
            efd.filter.categoryBits = 2048;
            efd.filter.maskBits = CAT_OBSTACLE;
            efd.filter.groupIndex = -1;
            mScrewExhaust->CreateFixture(&efd);

            b2DistanceJointDef edjd;
            edjd.bodyA = mChassis;
            edjd.bodyB = mScrewExhaust;
            edjd.localAnchorA.Set(-1.50f, 0.0f);
            edjd.localAnchorB.Set(-0.50f, 0.0f);
            edjd.length = 0.781025f;
            edjd.frequencyHz = 10.0f;
            edjd.dampingRatio = 0.0f;
            edjd.collideConnected = false;
            mScrewExhaustJoints[0] = mWorld->CreateJoint(&edjd);

            b2RevoluteJointDef erjd;
            erjd.bodyA = mChassis;
            erjd.bodyB = mScrewExhaust;
            erjd.localAnchorA.Set(-1.50f, 0.50f);
            erjd.localAnchorB.Set(0.50f, 0.0f);
            erjd.referenceAngle = 0.0f;
            erjd.enableLimit = true;
            erjd.lowerAngle = 0.0f;
            erjd.upperAngle = 0.0f;
            erjd.collideConnected = false;
            mScrewExhaustJoints[1] = mWorld->CreateJoint(&erjd);

            mPrevScrewExhaust.position = mScrewExhaust->GetPosition();
            mPrevScrewExhaust.angle = mScrewExhaust->GetAngle();
        }
    }

    // 3. Create Wheel Joints
    float springFreq = mIsElectric ? 8.0f : mConfig->base_spring_freq;
    if (isMinibikeVeh) {
        int mbSusp1 = (susp1 > 15) ? 15 : susp1;
        springFreq = 4.555f * powf(1.024497f, (float)(mbSusp1 - 1));
    }
    int maxSuspCap = mConfig ? Config::GetVehicleMaxUpgradeLevel(mConfig, 1) : 14;
    if (maxSuspCap < 1) maxSuspCap = 14;
    int cappedSusp1 = (susp1 > maxSuspCap) ? maxSuspCap : susp1;
    if (isRaceCarVeh || isMotocrossVeh || strcmp(cid, "quadbike") == 0 || isJeepVeh || mIsRallyCar) {
        if (cappedSusp1 > 14) cappedSusp1 = 14;
    }
    float springDamp = mIsElectric
        ? 2.0f
        : (isOneWheelerVeh
            ? (0.01f * powf(1.34f, (float)(susp1 > 14 ? 14 : susp1)))
            : (isScrewVeh
                ? 1.0f
                : (isBigFingerVeh
                    ? 0.30f
                    : (isDragsterVeh
                        ? 1.35f
                        : (isMinibikeVeh
                            ? (0.25f * powf(1.11f, (float)(susp1 > 15 ? 15 : susp1)))
                            : ((isHippieVeh || mIsAmbulance)
                                ? (0.20f * powf(1.103f, (float)cappedSusp1))
                                : (0.20f * powf(1.11f, (float)cappedSusp1))))))));
    b2Vec2 axis(0.0f, 1.0f);
    float initMotorCap = 500.0f;

    // Rear Wheel Joint (attached to mScrewSubHull on ScrewFinger; ScrewFinger distributes screwTire1-1 across front->rear->extra0 down to 5Hz)
    b2Body* wheelParent = (isScrewVeh && mScrewSubHull) ? mScrewSubHull : mChassis;
    float screwRearFreq = 10.0f, screwExtra0Freq = 10.0f, screwFrontFreq = 9.0f;
    if (isScrewVeh) {
        int pts = screwTire1 - 1;
        float dfFront = (pts > 4) ? 4.0f : (float)pts;
        screwFrontFreq = 9.0f - dfFront;
        pts -= 4; if (pts < 0) pts = 0;
        float dfRear = (pts > 5) ? 5.0f : (float)pts;
        screwRearFreq = 10.0f - dfRear;
        pts -= 5; if (pts < 0) pts = 0;
        float dfExtra0 = (pts > 5) ? 5.0f : (float)pts;
        screwExtra0Freq = 10.0f - dfExtra0;
    }
    b2WheelJointDef jd;
    b2Vec2 rearAxis = mIsElectric ? b2Vec2(0.30f, 1.0f) : (isBigFingerVeh ? b2Vec2(0.30f, 1.0f) : axis);
    jd.Initialize(wheelParent, mRearWheel, mRearWheel->GetPosition(), rearAxis);
    if (isScrewVeh) jd.localAxisA.Set(0.8f, 0.6f);
    jd.frequencyHz = isScrewVeh ? screwRearFreq : springFreq;
    jd.dampingRatio = springDamp;
    jd.maxMotorTorque = initMotorCap;
    jd.motorSpeed = 0.0f;
    jd.enableMotor = (mConfig->drive_type == 0 || mConfig->drive_type == 2);
    jd.enableLimit = false;
    mRearJoint = (b2WheelJoint*)mWorld->CreateJoint(&jd);

    // Front Wheel Joint
    if (mFrontWheel) {
        b2Vec2 frontAxis = axis;
        if (isMotocrossVeh) {
            frontAxis.Set(-0.45f, 1.0f);
            frontAxis.Normalize();
        } else if (isMinibikeVeh) {
            frontAxis.Set(-0.688749f, 0.724999f);
        } else if (mIsElectric || isBigFingerVeh) {
            frontAxis.Set(-0.30f, 1.0f);
        }
        jd.Initialize(wheelParent, mFrontWheel, mFrontWheel->GetPosition(), frontAxis);
        if (isScrewVeh) jd.localAxisA.Set(-0.8f, 0.2f);
        jd.frequencyHz = isScrewVeh ? screwFrontFreq : (isTractorVeh ? 5.0f : (isDragsterVeh ? 5.0f : springFreq));
        jd.dampingRatio = isTractorVeh ? 1.35f : springDamp;
        jd.maxMotorTorque = initMotorCap;
        jd.motorSpeed = 0.0f;
        jd.enableMotor = true;
        jd.enableLimit = false;
        mFrontJoint = (b2WheelJoint*)mWorld->CreateJoint(&jd);
    }

    // Extra multi-wheel / multi-axle roadwheels (ScrewFinger 6, Truck 3-axle)
    b2Vec2 extraPositions[MAX_EXTRA_WHEELS];
    int extraCount = 0;
    if (isScrewVeh && mFrontWheel) {
        extraCount = 4;
        for (int i = 0; i < extraCount; ++i) {
            float t = (float)(i + 1) / 5.0f;
            extraPositions[i] = (1.0f - t) * rearPos + t * frontPos;
        }
    } else if (isTruckVeh) {
        extraCount = 1;
        extraPositions[0] = startPos + b2Vec2(-2.65f, -1.25f);
    }

    mExtraWheelCount = extraCount;
    if (extraCount > 0) {
        b2CircleShape exShape;
        exShape.m_radius = rearRadius;
        b2FixtureDef ewfd;
        ewfd.shape = &exShape;
        ewfd.density = (isScrewVeh || isTruckVeh) ? mConfig->wheel_density : (mConfig->wheel_density * ((extraCount >= 4) ? 0.55f : 0.85f));
        ewfd.friction = rearFriction;
        ewfd.restitution = mConfig->wheel_restitution;
        ewfd.filter.categoryBits = CAT_WHEEL;
        ewfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        if (isScrewVeh) ewfd.filter.groupIndex = -1;

        for (int i = 0; i < extraCount; ++i) {
            bd.position = extraPositions[i];
            mExtraWheels[i] = mWorld->CreateBody(&bd);
            ewfd.friction = isScrewVeh ? (screwBaseFric * (1.15f - 0.05f * (float)(i + 1))) : rearFriction;
            mExtraWheels[i]->CreateFixture(&ewfd);

            jd.Initialize(wheelParent, mExtraWheels[i], mExtraWheels[i]->GetPosition(), axis);
            jd.frequencyHz = (isScrewVeh && i == 0) ? screwExtra0Freq : springFreq;
            jd.dampingRatio = springDamp;
            jd.maxMotorTorque = initMotorCap;
            jd.motorSpeed = 0.0f;
            jd.enableMotor = true;
            jd.enableLimit = false;
            mExtraJoints[i] = (b2WheelJoint*)mWorld->CreateJoint(&jd);
            mExtraWheelDriven[i] = true;
        }
    }

    // 4. Create Driver Rig & static pre-allocated DebrisPool (or 1:1 Box2D parts)
    mDriver.Init(mWorld, mChassis, mConfig, startPos);
    mDriver.SetNightMode(mTerrain && mTerrain->GetStageType() == STAGE_NIGHT);
    mDriver.SetHauntedMode(mTerrain && mTerrain->GetStageType() == STAGE_HAUNTED);
    if (mIsPoliceCar) {
        InitPoliceParts(startPos);
    } else if (mIsAmbulance) {
        InitAmbulanceParts(startPos);
        InitAmbulancePatient(startPos);
    } else if (mIsElectric) {
        InitElectricParts(startPos);
    } else if (mIsHippieVan) {
        InitHippieParts(startPos);
    } else if (!mIsDieselTruck && !mIsRallyCar) {
        bool hasBreakable = false;
        for (int i = 0; i < mPartCount; ++i) {
            if (mParts[i].breakable) { hasBreakable = true; break; }
        }
        if (hasBreakable) InitDebrisPool();
    }

    if (isMonsterTruckVeh || isRaceCarVeh) {
        InitBox2DAntenna(startPos, -1.00f, 0.00f);
    } else if (strcmp(cid, "dunebuggy") == 0) {
        InitBox2DAntenna(startPos, -1.08f, 0.50f);
    } else if (isScrewVeh) {
        InitBox2DAntenna(startPos, -1.55f, 0.325f);
    }

    if (isBigFingerVeh && mChassis && mWorld) {
        // 1:1 libgame.so PlayerCarBigMonster welded roll cage (B1)
        // 1:1 libgame.so PlayerCarBigFinger 3-stage breakable roll cage (0xd1e73, 0xd0272..0xd0416)
        mTexAux.LoadPNG("assets/car-bigfinger-cage0.png");
        mTexAuxDmg[0].LoadPNG("assets/car-bigfinger-cage1.png");
        mTexAuxDmg[1].LoadPNG("assets/car-bigfinger-cage2.png");
        int cageLvl = (mTireLevel < 1) ? 1 : ((mTireLevel > 10) ? 10 : mTireLevel);
        mBigFingerCageMaxHealth = 25.0f * (float)cageLvl;
        mBigFingerCageHealth = mBigFingerCageMaxHealth;
        mBigFingerCageStage = 0;
        mBigFingerCageBroken = false;
        mAuxW = 2.694737f;
        mAuxH = 2.694737f;
        b2BodyDef cbd;
        cbd.type = b2_dynamicBody;
        cbd.position = startPos + b2Vec2(-0.20f, 0.46f);
        mAuxBody = mWorld->CreateBody(&cbd);
        if (mAuxBody) {
            b2Vec2 cVerts[5] = {
                b2Vec2(-1.25f, -0.20f), b2Vec2(1.20f, -0.20f), b2Vec2(0.70f, 0.90f),
                b2Vec2(-0.40f, 1.25f),  b2Vec2(-0.84f, 1.05f)
            };
            b2PolygonShape cShape;
            cShape.Set(cVerts, 5);
            b2FixtureDef cfd;
            cfd.shape = &cShape;
            cfd.density = 0.10f;
            cfd.friction = 0.20f;
            cfd.restitution = 0.0f;
            cfd.filter.categoryBits = CAT_CHASSIS;
            cfd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            cfd.filter.groupIndex = -1;
            mAuxBody->CreateFixture(&cfd);
            b2WeldJointDef wjd;
            wjd.Initialize(mChassis, mAuxBody, mChassis->GetPosition());
            wjd.collideConnected = false;
            mAuxJoint = mWorld->CreateJoint(&wjd);
            mPrevAux.position = mAuxBody->GetPosition();
            mPrevAux.angle = mAuxBody->GetAngle();
        }
    } else if (isDragsterVeh && mChassis && mWorld) {
        // 1:1 libgame.so PlayerCarDragster rear wing (B1)
        mTexAux.LoadPNG("assets/car-dragster-wing.png");
        mAuxW = 2.815385f;
        mAuxH = 2.815385f;
        b2BodyDef wbd;
        wbd.type = b2_dynamicBody;
        wbd.position = startPos + b2Vec2(-3.0195f, 1.7385f);
        mAuxBody = mWorld->CreateBody(&wbd);
        if (mAuxBody) {
            b2PolygonShape wShape;
            wShape.SetAsBox(0.732f, 1.0065f, b2Vec2(-0.35f, 0.0f), 0.0f);
            b2FixtureDef wfd;
            wfd.shape = &wShape;
            wfd.density = 0.065f;
            wfd.friction = 0.20f;
            wfd.restitution = 0.0f;
            wfd.filter.categoryBits = CAT_CHASSIS;
            wfd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            wfd.filter.groupIndex = -1;
            mAuxBody->CreateFixture(&wfd);
            b2RevoluteJointDef rjd;
            rjd.bodyA = mChassis;
            rjd.bodyB = mAuxBody;
            rjd.localAnchorA.Set(-3.0195f, 0.7385f);
            rjd.localAnchorB.Set(0.0f, -1.0f);
            rjd.enableLimit = true;
            rjd.lowerAngle = 0.0f;
            rjd.upperAngle = 0.0f;
            rjd.collideConnected = false;
            mAuxJoint = mWorld->CreateJoint(&rjd);
            mPrevAux.position = mAuxBody->GetPosition();
            mPrevAux.angle = mAuxBody->GetAngle();
        }
    }

    mLastAngle = mChassis->GetAngle();
    if (isTractorVeh && mChassis && mWorld) {
        mTexTractorExhaust.LoadPNG("assets/car-tractor-exhaust.png");
        b2Vec2 cPos = mChassis->GetPosition();
        float cAng = mChassis->GetAngle();
        b2Rot cRot(cAng);
        b2BodyDef ebd;
        ebd.type = b2_dynamicBody;
        ebd.position = cPos + b2Mul(cRot, b2Vec2(1.281f, 1.9215f));
        ebd.angle = cAng;
        mTractorExhaustBody = mWorld->CreateBody(&ebd);
        if (mTractorExhaustBody) {
            b2PolygonShape ebox;
            ebox.SetAsBox(0.0915f, 0.68625f);
            b2FixtureDef efd;
            efd.shape = &ebox;
            efd.density = 0.65f;
            efd.friction = 0.20f;
            efd.restitution = 0.0f;
            efd.filter.categoryBits = CAT_CHASSIS;
            efd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            efd.filter.groupIndex = -1;
            mTractorExhaustBody->CreateFixture(&efd);

            b2RevoluteJointDef ejd;
            ejd.Initialize(mChassis, mTractorExhaustBody, cPos + b2Mul(cRot, b2Vec2(1.281f, 0.9215f)));
            ejd.collideConnected = false;
            ejd.enableLimit = true;
            ejd.lowerAngle = 0.0f;
            ejd.upperAngle = 0.0f;
            mTractorExhaustJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&ejd);
            mPrevExhaustPos = mTractorExhaustBody->GetPosition();
            mPrevExhaustAngle = mTractorExhaustBody->GetAngle();
        }
    }

    CapturePreviousTransforms();
}

struct VehiclePartSpec {
    const char* vehicleId;
    const char* texPath;
    const char* altTexPath;
    float lx, ly, w, h;
    int layer;
    bool breakable;
    bool isWing;
    bool isLamp;
};

void PlayerCar::InitAttachments() {
    static const VehiclePartSpec kPartSpecs[] = {
        // Exact 1:1 libgame_x86.so (0x12c5f3..0x12c696 / 0x12c9c0): (130,105) on 256x128 -> (+0.0523, +1.0719)m, 128*0.5/256*6.692572 = 1.6731m
        { "tractor",     "assets/car-tractor-steering-wheel.png",NULL,  0.0523f, 1.0719f, 1.6731f, 1.6731f, LAYER_BEHIND_CHASSIS, false, false, false },
        { "hippievan",   "assets/car-hippievan-mirror.png",      NULL,  2.105f,  0.960f, 0.341f, 0.776f, LAYER_FRONT_CHASSIS,  false, false, false }
    };
    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "";
    for (size_t i = 0; i < sizeof(kPartSpecs) / sizeof(kPartSpecs[0]); ++i) {
        if (strcmp(cid, kPartSpecs[i].vehicleId) == 0) {
            const VehiclePartSpec& s = kPartSpecs[i];
            AddAttachment(s.texPath, s.lx, s.ly, s.w, s.h,
                          s.layer == LAYER_BEHIND_CHASSIS, s.breakable, s.layer,
                          s.isWing, s.altTexPath, s.isLamp);
        }
    }
}

void PlayerCar::InitDebrisPool() {
    if (!mWorld) return;
    b2BodyDef bd;
    bd.type = b2_dynamicBody;
    bd.active = false;
    bd.angularDamping = 0.35f;
    b2PolygonShape box;
    box.SetAsBox(0.28f, 0.14f);
    b2FixtureDef fd;
    fd.shape = &box;
    fd.density = 0.75f;
    fd.friction = 0.65f;
    fd.restitution = 0.28f;
    fd.filter.categoryBits = CAT_DEBRIS;
    fd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;

    for (int i = 0; i < MAX_DEBRIS_BODIES; ++i) {
        mDebris[i].body = mWorld->CreateBody(&bd);
        if (mDebris[i].body) {
            mDebris[i].body->CreateFixture(&fd);
        }
        mDebris[i].partIndex = -1;
        mDebris[i].active = false;
    }
}

void PlayerCar::AddAttachment(const char* texPath, float lx, float ly, float w, float h, bool behindChassis, bool breakable, int layer, bool isWing, const char* altTexPath, bool isLamp) {
    if (mPartCount >= MAX_CAR_PARTS || !texPath) return;
    CarAttachment& p = mParts[mPartCount];
    if (!p.tex.LoadPNG(texPath)) {
        return;
    }
    if (altTexPath) {
        p.altTex.LoadPNG(altTexPath);
    }
    p.useAltTex = false;
    p.localX = lx;
    p.localY = ly;
    p.width = w;
    p.height = h;
    p.behindChassis = behindChassis;
    p.layer = (layer >= 0) ? layer : (behindChassis ? LAYER_BEHIND_CHASSIS : LAYER_FRONT_CHASSIS);
    p.breakable = breakable;
    p.isWing = isWing;
    p.isLamp = isLamp;
    p.detached = false;
    p.debrisSlot = -1;
    p.prevPos.SetZero();
    p.worldPos.SetZero();
    p.worldVel.SetZero();
    p.prevAngle = 0.0f;
    p.angle = 0.0f;
    p.angularVel = 0.0f;
    mPartCount++;
}

void PlayerCar::DetachPart(int partIndex, const b2Vec2& impulseDir, float extraSpeed) {
    if (partIndex < 0 || partIndex >= mPartCount || !mChassis) return;
    CarAttachment& p = mParts[partIndex];
    if (!p.breakable || p.detached) return;

    b2Vec2 cPos = mChassis->GetPosition();
    float cAng = mChassis->GetAngle();
    b2Vec2 cVel = mChassis->GetLinearVelocity();
    b2Rot cRot(cAng);
    b2Vec2 wPos = cPos + b2Mul(cRot, b2Vec2(p.localX, p.localY));
    float spread = ((partIndex % 2 == 0) ? 1.0f : -1.0f) * (1.2f + 0.45f * (float)(partIndex % 4));
    b2Vec2 launchVel(cVel.x + impulseDir.x * extraSpeed + spread * 0.5f,
                     cVel.y + 2.8f + extraSpeed * 0.6f + 0.4f * (float)(partIndex % 3));
    float angVel = spread * 2.8f;

    p.detached = true;
    if (p.altTex.GetWidth() > 0) p.useAltTex = true;
    p.worldPos = wPos;
    p.prevPos = wPos;
    p.angle = cAng;
    p.prevAngle = cAng;
    p.worldVel = launchVel;
    p.angularVel = angVel;

    // Bind to static preallocated Box2D debris body (0 heap allocs during gameplay!)
    int chosen = -1;
    for (int i = 0; i < MAX_DEBRIS_BODIES; ++i) {
        if (!mDebris[i].active && mDebris[i].body) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0 && mDebris[mNextDebrisCursor].body) {
        chosen = mNextDebrisCursor;
        int oldPart = mDebris[chosen].partIndex;
        if (oldPart >= 0 && oldPart < mPartCount) {
            mParts[oldPart].worldPos = mDebris[chosen].body->GetPosition();
            mParts[oldPart].prevPos = mDebris[chosen].prev.position;
            mParts[oldPart].angle = mDebris[chosen].body->GetAngle();
            mParts[oldPart].prevAngle = mDebris[chosen].prev.angle;
            mParts[oldPart].worldVel = mDebris[chosen].body->GetLinearVelocity();
            mParts[oldPart].angularVel = mDebris[chosen].body->GetAngularVelocity();
            mParts[oldPart].debrisSlot = -1;
        }
        mNextDebrisCursor = (mNextDebrisCursor + 1) % MAX_DEBRIS_BODIES;
    }
    if (chosen >= 0 && mDebris[chosen].body) {
        DebrisSlot& ds = mDebris[chosen];
        ds.active = true;
        ds.partIndex = partIndex;
        ds.prev.position = wPos;
        ds.prev.angle = cAng;
        ds.body->SetActive(false);
        if (b2Fixture* fix = ds.body->GetFixtureList()) {
            if (fix->GetType() == b2Shape::e_polygon) {
                b2PolygonShape* poly = (b2PolygonShape*)fix->GetShape();
                float hw = clampf(p.width * 0.35f, 0.20f, 1.05f);
                float hh = clampf(p.height * 0.35f, 0.12f, 0.50f);
                poly->SetAsBox(hw, hh);
                ds.body->ResetMassData();
            }
        }
        ds.body->SetTransform(wPos, cAng);
        ds.body->SetLinearVelocity(launchVel);
        ds.body->SetAngularVelocity(angVel);
        ds.body->SetActive(true);
        ds.body->SetAwake(true);
        p.debrisSlot = chosen;
    }
}

void PlayerCar::InitPoliceParts(const b2Vec2& startPos) {
    if (!mWorld || !mChassis) return;

    struct PartSpec {
        const char* texPath;
        float lx, ly, w, h;
        float density;
        bool isHood, isRoof, isLamp, bullet;
        int crashSfx;
    };
    const PartSpec specs[5] = {
        { "assets/car-policecar-hood.png",      2.37f, 0.65f, 2.41509f, 0.301887f, 0.55f, true,  false, false, true,  SFX_CRASH2 },
        { "assets/car-policecar-roof.png",     -0.40f, 0.96f, 3.93846f, 0.984615f, 0.15f, false, true,  false, true,  SFX_CRASH2 },
        { "assets/car-policecar-lamp.png",      0.00f, 1.53f, 0.492308f,0.492308f, 0.25f, false, false, true,  true,  SFX_CRASH2 },
        { "assets/car-policecar-frontdoor.png", 0.62f, 0.40f, 1.96923f, 1.96923f,  0.25f, false, false, false, false, SFX_CRASH  },
        { "assets/car-policecar-reardoor.png", -0.92f, 0.41f, 1.69231f, 1.69231f,  0.25f, false, false, false, false, SFX_CRASH2 }
    };

    for (int i = 0; i < 5; ++i) {
        PolicePart& p = mPoliceParts[i];
        p.tex.LoadPNG(specs[i].texPath);
        p.width = specs[i].w;
        p.height = specs[i].h;
        p.isHood = specs[i].isHood;
        p.isRoof = specs[i].isRoof;
        p.isLamp = specs[i].isLamp;
        p.pendingDetach = false;
        p.detached = false;
        p.fadeTimer = 0.0f;
        p.crashSfx = specs[i].crashSfx;

        b2BodyDef pbd;
        pbd.type = b2_dynamicBody;
        pbd.position = startPos + b2Vec2(specs[i].lx, specs[i].ly);
        pbd.bullet = specs[i].bullet;
        p.body = mWorld->CreateBody(&pbd);
        if (!p.body) continue;

        b2PolygonShape poly;
        if (i == 0) {
            poly.SetAsBox(0.90f, 0.02f);
        } else if (i == 1) {
            b2Vec2 rv[4] = { b2Vec2(-2.0f, -0.3f), b2Vec2(2.0f, -0.3f), b2Vec2(1.0f, 0.3f), b2Vec2(-1.0f, 0.3f) };
            poly.Set(rv, 4);
        } else if (i == 2) {
            poly.SetAsBox(0.20f, 0.20f);
        } else if (i == 3) {
            b2Vec2 fv[4] = { b2Vec2(-0.8f, -0.5f), b2Vec2(0.7f, -0.5f), b2Vec2(0.2f, 0.5f), b2Vec2(-0.8f, 0.5f) };
            poly.Set(fv, 4);
        } else {
            b2Vec2 bv[4] = { b2Vec2(-0.4f, -0.5f), b2Vec2(0.15f, -0.5f), b2Vec2(0.15f, 0.5f), b2Vec2(-0.4f, 0.5f) };
            poly.Set(bv, 4);
        }

        b2FixtureDef pfd;
        pfd.shape = &poly;
        pfd.density = specs[i].density;
        pfd.friction = 0.20f;
        pfd.restitution = 0.0f;
        pfd.filter.categoryBits = CAT_CHASSIS;
        pfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        p.body->CreateFixture(&pfd);

        p.prevPos = p.body->GetPosition();
        p.prevAngle = p.body->GetAngle();

        if (i == 0) {
            b2RevoluteJointDef rjd;
            rjd.Initialize(mChassis, p.body, startPos + b2Vec2(1.37f, 0.65f));
            rjd.collideConnected = false;
            rjd.enableLimit = true;
            rjd.lowerAngle = -0.03f;
            rjd.upperAngle = 0.03f;
            p.joint = mWorld->CreateJoint(&rjd);
        } else if (i == 2) {
            b2Body* roofBody = mPoliceParts[1].body ? mPoliceParts[1].body : mChassis;
            b2WeldJointDef wjd;
            wjd.Initialize(roofBody, p.body, mChassis->GetWorldCenter());
            wjd.collideConnected = false;
            p.joint = mWorld->CreateJoint(&wjd);
        } else {
            b2WeldJointDef wjd;
            wjd.Initialize(mChassis, p.body, mChassis->GetWorldCenter());
            wjd.collideConnected = false;
            p.joint = mWorld->CreateJoint(&wjd);
        }
    }
}

void PlayerCar::DetachPolicePart(int idx) {
    if (idx < 0 || idx >= 5) return;
    PolicePart& p = mPoliceParts[idx];
    if (p.detached) return;
    if (p.joint && mWorld) {
        mWorld->DestroyJoint(p.joint);
        p.joint = NULL;
    }
    p.detached = true;
    p.pendingDetach = false;
    p.fadeTimer = 6.0f;
    if (p.body) {
        for (b2Fixture* f = p.body->GetFixtureList(); f; f = f->GetNext()) {
            b2Filter flt = f->GetFilterData();
            flt.categoryBits = CAT_DEBRIS;
            flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            f->SetFilterData(flt);
        }
    }
    if (mPoliceCrashTimer <= 0.0f) {
        AudioEngine::PlaySFX((SoundEffect)p.crashSfx);
        mPoliceCrashTimer = 1.0f;
    }
}

void PlayerCar::UpdatePoliceParts(float dt) {
    if (!mIsPoliceCar || !mChassis || !mWorld) return;
    if (mPoliceCrashTimer > 0.0f) {
        mPoliceCrashTimer -= dt;
        if (mPoliceCrashTimer < 0.0f) mPoliceCrashTimer = 0.0f;
    }

    float invDt = (dt > 1e-4f) ? (1.0f / dt) : 60.0f;
    for (int i = 0; i < 5; ++i) {
        PolicePart& p = mPoliceParts[i];
        if (!p.body) continue;

        if (!p.detached && !p.pendingDetach && p.joint) {
            bool touchingTerrain = false;
            for (b2ContactEdge* ce = p.body->GetContactList(); ce; ce = ce->next) {
                if (ce->contact && ce->contact->IsTouching()) {
                    b2Fixture* fA = ce->contact->GetFixtureA();
                    b2Fixture* fB = ce->contact->GetFixtureB();
                    if (!fA->IsSensor() && !fB->IsSensor()) {
                        b2Fixture* other = (fA->GetBody() == p.body) ? fB : fA;
                        if ((other->GetFilterData().categoryBits & (CAT_TERRAIN | CAT_OBSTACLE)) != 0) {
                            touchingTerrain = true;
                            break;
                        }
                    }
                }
            }
            if (touchingTerrain && p.joint->GetReactionForce(invDt).Length() * dt > 0.5f) {
                p.pendingDetach = true;
            }
        }
    }

    if (mPoliceParts[1].pendingDetach || mPoliceParts[1].detached) {
        mPoliceParts[2].pendingDetach = true;
    }

    for (int i = 0; i < 5; ++i) {
        PolicePart& p = mPoliceParts[i];
        if (!p.body) continue;
        if (p.pendingDetach && !p.detached) {
            if (p.isHood && p.joint) {
                b2RevoluteJoint* rj = (b2RevoluteJoint*)p.joint;
                if (rj->GetReactionForce(invDt).Length() < 0.1f) {
                    rj->SetLimits(0.03f, 1.0f);
                }
                if (p.body->GetPosition().y - mChassis->GetPosition().y > 1.1f) {
                    DetachPolicePart(i);
                }
            } else {
                DetachPolicePart(i);
            }
        } else if (p.detached && p.fadeTimer > 0.0f) {
            p.fadeTimer -= dt;
            if (p.fadeTimer < 0.0f) p.fadeTimer = 0.0f;
        }
    }
}

void PlayerCar::InitAmbulanceParts(const b2Vec2& startPos) {
    if (!mChassis || !mWorld) return;
    struct PartSpec {
        const char* texPath;
        float lx, ly, w, h;
        float density;
        bool isBackDoor, isStretcher, isRoof, isLamp, bullet;
        int crashSfx;
    };
    const PartSpec specs[7] = {
        { "assets/car-ambulance-backdoor.png",   -3.20f,  0.30f, 0.290909f, 2.32727f,  0.40f, true,  false, false, false, true,  SFX_CRASH  },
        { "assets/car-ambulance-stretcher.png",  -2.00f,  0.00f, 2.56f,     1.28f,     0.25f, false, true,  false, false, true,  SFX_CRASH2 },
        { "assets/car-ambulance-roof.png",       -0.574f, 0.956f, 2.98716f, 1.49358f,  0.15f, false, false, true,  false, true,  SFX_CRASH2 },
        { "assets/car-ambulance-cockpit.png",     1.77f,  0.74f, 1.77778f,  0.888889f, 0.15f, false, false, false, false, true,  SFX_CRASH2 },
        { "assets/car-ambulance-lamp.png",        0.20f,  1.73f, 0.426667f, 0.426667f, 0.25f, false, false, false, true,  true,  SFX_CRASH  },
        { "assets/car-ambulance-frontdoor.png",   1.53f, -0.24f, 1.16364f,  2.32727f,  0.25f, false, false, false, false, false, SFX_CRASH  },
        { "assets/car-ambulance-middledoor.png", -2.52f,  0.28f, 0.914286f, 1.82857f,  0.25f, false, false, false, false, true,  SFX_CRASH2 }
    };

    for (int i = 0; i < 7; ++i) {
        AmbPart& p = mAmbParts[i];
        p.tex.LoadPNG(specs[i].texPath);
        p.width = specs[i].w;
        p.height = specs[i].h;
        p.isBackDoor = specs[i].isBackDoor;
        p.isStretcher = specs[i].isStretcher;
        p.isRoof = specs[i].isRoof;
        p.isLamp = specs[i].isLamp;
        p.doorOpened = false;
        p.pendingDetach = false;
        p.detached = false;
        p.fadeTimer = 0.0f;
        p.crashSfx = specs[i].crashSfx;

        b2BodyDef pbd;
        pbd.type = b2_dynamicBody;
        pbd.position = startPos + b2Vec2(specs[i].lx, specs[i].ly);
        pbd.bullet = specs[i].bullet;
        p.body = mWorld->CreateBody(&pbd);
        if (!p.body) continue;

        b2PolygonShape poly;
        if (i == 0) {
            poly.SetAsBox(0.05f, 1.0f, b2Vec2(0.0f, 0.3f), 0.0f);
        } else if (i == 1) {
            poly.SetAsBox(1.0f, 0.2f);
        } else if (i == 2) {
            poly.SetAsBox(1.5f, 0.5f);
        } else if (i == 3) {
            b2Vec2 cv[4] = { b2Vec2(-0.8f, -0.4f), b2Vec2(0.8f, -0.4f), b2Vec2(0.8f, 0.4f), b2Vec2(-0.8f, 0.4f) };
            poly.Set(cv, 4);
        } else if (i == 4) {
            poly.SetAsBox(0.2f, 0.2f);
        } else if (i == 5) {
            b2Vec2 fv[4] = { b2Vec2(-0.5f, -0.3f), b2Vec2(0.4f, -0.3f), b2Vec2(0.4f, 0.9f), b2Vec2(-0.5f, 0.9f) };
            poly.Set(fv, 4);
        } else {
            b2Vec2 mv[4] = { b2Vec2(-0.4f, -0.6f), b2Vec2(0.4f, -0.6f), b2Vec2(0.4f, 0.6f), b2Vec2(-0.4f, 0.6f) };
            poly.Set(mv, 4);
        }

        b2FixtureDef pfd;
        pfd.shape = &poly;
        pfd.density = specs[i].density;
        pfd.friction = 0.20f;
        pfd.restitution = 0.0f;
        pfd.filter.categoryBits = (i == 0) ? CAT_DEBRIS : CAT_CHASSIS;
        if (i == 0) {
            pfd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE | CAT_CHASSIS | CAT_DRIVER | CAT_TORSO;
        } else if (i == 1) {
            pfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE | CAT_DRIVER | CAT_DEBRIS;
        } else {
            pfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        }
        p.body->CreateFixture(&pfd);

        if (i == 1) {
            b2PolygonShape restPoly;
            restPoly.SetAsBox(0.3f, 0.1f, b2Vec2(0.85f, 0.3f), 0.7f);
            b2FixtureDef rfd;
            rfd.shape = &restPoly;
            rfd.density = specs[i].density;
            rfd.friction = 0.20f;
            rfd.restitution = 0.0f;
            rfd.filter.categoryBits = CAT_CHASSIS;
            rfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE | CAT_DRIVER | CAT_DEBRIS;
            p.body->CreateFixture(&rfd);
        }

        p.prevPos = p.body->GetPosition();
        p.prevAngle = p.body->GetAngle();

        if (i == 0) {
            b2RevoluteJointDef rjd;
            rjd.Initialize(mChassis, p.body, startPos + b2Vec2(-3.20f, 1.15f));
            rjd.collideConnected = false;
            rjd.enableLimit = true;
            rjd.lowerAngle = 0.0f;
            rjd.upperAngle = 0.0f;
            p.joint = mWorld->CreateJoint(&rjd);
        } else if (i == 1) {
            b2PrismaticJointDef pjd;
            pjd.Initialize(mChassis, p.body, startPos + b2Vec2(-2.00f, 1.15f), b2Vec2(1.0f, 0.0f));
            pjd.collideConnected = false;
            pjd.enableLimit = true;
            pjd.lowerTranslation = 0.0f;
            pjd.upperTranslation = 0.0f;
            pjd.enableMotor = true;
            pjd.maxMotorForce = 4.0f;
            pjd.motorSpeed = 0.5f;
            p.joint = mWorld->CreateJoint(&pjd);
        } else if (i == 4) {
            b2Body* roofBody = mAmbParts[2].body ? mAmbParts[2].body : mChassis;
            b2WeldJointDef wjd;
            wjd.Initialize(roofBody, p.body, mChassis->GetWorldCenter());
            wjd.collideConnected = false;
            p.joint = mWorld->CreateJoint(&wjd);
        } else {
            b2WeldJointDef wjd;
            wjd.Initialize(mChassis, p.body, mChassis->GetWorldCenter());
            wjd.collideConnected = false;
            p.joint = mWorld->CreateJoint(&wjd);
        }
    }
}

void PlayerCar::InitAmbulancePatient(const b2Vec2& startPos) {
    if (!mChassis || !mWorld) return;
    const float kPi = 3.14159265f;
    b2Body* stretcherBody = mAmbParts[1].body ? mAmbParts[1].body : mChassis;
    b2Vec2 patientOrigin = startPos + b2Vec2(-1.90f, 0.40f);

    struct PatSpec {
        const char* texPath;
        float lx, ly, ang;
        float w, h, drawAngOff;
    };
    const PatSpec pspecs[5] = {
        { "assets/passenger4-torso.png",           0.00f,  0.00f, kPi * 0.5f, 0.48f, 0.76f, kPi },
        { "assets/passanger4-head.png",            0.50f,  0.00f, kPi,        0.64f, 0.64f, kPi },
        { "assets/passenger-lower-torso-cast.png",-0.70f, -0.10f, 0.0872665f, 1.00f, 1.00f, 0.0f },
        { "assets/passenger4-arm.png",             0.00f,  0.00f, kPi,        0.36f, 1.08f, 0.0f },
        { "assets/passenger-hand-cast.png",       -0.75f,  0.25f, kPi,        0.60f, 1.08f, 0.0f }
    };

    for (int i = 0; i < 5; ++i) {
        AmbPatientPart& pt = mAmbPatient[i];
        pt.tex.LoadPNG(pspecs[i].texPath);
        pt.width = pspecs[i].w;
        pt.height = pspecs[i].h;
        pt.drawAngleOffset = pspecs[i].drawAngOff;
        pt.flipX = true;

        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position = patientOrigin + b2Vec2(pspecs[i].lx, pspecs[i].ly);
        bd.angle = pspecs[i].ang;
        pt.body = mWorld->CreateBody(&bd);
        if (!pt.body) continue;

        b2FixtureDef fd;
        fd.density = 0.01f;
        fd.friction = 0.5f;
        fd.restitution = 0.0f;
        fd.filter.categoryBits = (i <= 1) ? CAT_DRIVER : CAT_TORSO;
        fd.filter.maskBits = (i <= 1) ? (CAT_TERRAIN | CAT_OBSTACLE | CAT_CHASSIS | CAT_DEBRIS)
                                      : (CAT_TERRAIN | CAT_OBSTACLE | CAT_DEBRIS);

        if (i == 1) {
            b2CircleShape cs;
            cs.m_radius = 0.22f;
            fd.shape = &cs;
            pt.body->CreateFixture(&fd);
        } else {
            b2PolygonShape ps;
            if (i == 0) ps.SetAsBox(0.20f, 0.20f);
            else if (i == 2) ps.SetAsBox(0.175f, 0.325f);
            else if (i == 3) ps.SetAsBox(0.10f, 0.225f);
            else ps.SetAsBox(0.10f, 0.30f);
            fd.shape = &ps;
            pt.body->CreateFixture(&fd);
        }

        pt.prevPos = pt.body->GetPosition();
        pt.prevAngle = pt.body->GetAngle();
    }

    if (mAmbPatient[0].body) {
        b2RevoluteJointDef rjd;
        rjd.Initialize(stretcherBody, mAmbPatient[0].body, patientOrigin);
        rjd.localAnchorB.Set(0.0f, 0.20f);
        rjd.referenceAngle = kPi;
        rjd.enableLimit = false;
        rjd.lowerAngle = -0.30f;
        rjd.upperAngle = 0.30f;
        rjd.collideConnected = false;
        mAmbPatient[0].joint = mWorld->CreateJoint(&rjd);

        b2DistanceJointDef djd;
        djd.Initialize(stretcherBody, mAmbPatient[0].body,
                       stretcherBody->GetWorldPoint(b2Vec2(-0.15f, -0.20f)),
                       mAmbPatient[0].body->GetWorldPoint(b2Vec2(-0.15f, 0.20f)));
        djd.frequencyHz = 10.1f;
        djd.dampingRatio = 10.0f;
        djd.collideConnected = false;
        mAmbPatient[0].distJoint = mWorld->CreateJoint(&djd);
    }
    if (mAmbPatient[1].body && mAmbPatient[0].body) {
        b2RevoluteJointDef rjd;
        rjd.bodyA = mAmbPatient[0].body;
        rjd.bodyB = mAmbPatient[1].body;
        rjd.localAnchorA.Set(0.0f, -0.20f);
        rjd.localAnchorB.Set(0.0f, 0.20f);
        rjd.referenceAngle = 0.0f;
        rjd.enableLimit = false;
        rjd.lowerAngle = -0.30f;
        rjd.upperAngle = 0.30f;
        rjd.collideConnected = false;
        mAmbPatient[1].joint = mWorld->CreateJoint(&rjd);

        b2DistanceJointDef djd;
        b2Vec2 neckAnchor = mAmbPatient[1].body->GetWorldPoint(b2Vec2(-0.15f, 0.20f));
        djd.Initialize(mAmbPatient[0].body, mAmbPatient[1].body, neckAnchor, neckAnchor);
        djd.frequencyHz = 10.1f;
        djd.dampingRatio = 10.0f;
        djd.collideConnected = false;
        mAmbPatient[1].distJoint = mWorld->CreateJoint(&djd);
    }
    if (mAmbPatient[2].body && mAmbPatient[0].body) {
        b2RevoluteJointDef rjd;
        rjd.bodyA = mAmbPatient[0].body;
        rjd.bodyB = mAmbPatient[2].body;
        rjd.localAnchorA.Set(0.0f, 0.40f);
        rjd.localAnchorB.Set(0.0f, 0.325f);
        rjd.referenceAngle = -kPi;
        rjd.enableLimit = true;
        rjd.lowerAngle = -0.174533f;
        rjd.upperAngle = 0.174533f;
        rjd.collideConnected = false;
        mAmbPatient[2].joint = mWorld->CreateJoint(&rjd);
    }
    if (mAmbPatient[3].body && mAmbPatient[0].body) {
        b2RevoluteJointDef rjd;
        rjd.bodyA = mAmbPatient[0].body;
        rjd.bodyB = mAmbPatient[3].body;
        rjd.localAnchorA.Set(-0.10f, -0.125f);
        rjd.localAnchorB.Set(0.0f, 0.225f);
        rjd.referenceAngle = 0.0f;
        rjd.enableLimit = true;
        rjd.lowerAngle = 1.5708f;
        rjd.upperAngle = kPi;
        rjd.collideConnected = false;
        mAmbPatient[3].joint = mWorld->CreateJoint(&rjd);
    }
    if (mAmbPatient[4].body && mAmbPatient[3].body) {
        b2RevoluteJointDef rjd;
        rjd.bodyA = mAmbPatient[3].body;
        rjd.bodyB = mAmbPatient[4].body;
        rjd.localAnchorA.Set(0.0f, -0.30f);
        rjd.localAnchorB.Set(0.0f, 0.30f);
        rjd.referenceAngle = 0.0f;
        rjd.enableLimit = true;
        rjd.lowerAngle = -1.5708f;
        rjd.upperAngle = 0.0f;
        rjd.collideConnected = false;
        mAmbPatient[4].joint = mWorld->CreateJoint(&rjd);
    }
}

void PlayerCar::DetachAmbulancePart(int idx) {
    if (idx < 0 || idx >= 7) return;
    AmbPart& p = mAmbParts[idx];
    if (p.detached) return;
    if (p.joint && mWorld) {
        mWorld->DestroyJoint(p.joint);
        p.joint = NULL;
    }
    p.detached = true;
    p.pendingDetach = false;
    p.fadeTimer = 6.0f;
    if (p.body) {
        for (b2Fixture* f = p.body->GetFixtureList(); f; f = f->GetNext()) {
            b2Filter flt = f->GetFilterData();
            if (p.isBackDoor) {
                flt.categoryBits = CAT_DEBRIS;
                flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE | CAT_CHASSIS | CAT_DRIVER | CAT_TORSO;
            } else if (p.isStretcher) {
                flt.categoryBits = CAT_CHASSIS;
                flt.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE | CAT_DRIVER | CAT_DEBRIS;
            } else {
                flt.categoryBits = CAT_DEBRIS;
                flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            }
            f->SetFilterData(flt);
        }
    }
    if (idx == 0 && mAmbParts[1].joint) {
        b2PrismaticJoint* sj = (b2PrismaticJoint*)mAmbParts[1].joint;
        sj->SetLimits(-1.0f, 0.0f);
        sj->SetMotorSpeed(-1.2f);
        sj->SetMaxMotorForce(2.0f);
    }
    if (mAmbCrashTimer <= 0.0f) {
        AudioEngine::PlaySFX((SoundEffect)p.crashSfx);
        mAmbCrashTimer = 1.0f;
    }
}

void PlayerCar::UpdateAmbulanceParts(float dt) {
    if (!mIsAmbulance || !mChassis || !mWorld) return;
    if (mAmbCrashTimer > 0.0f) {
        mAmbCrashTimer -= dt;
        if (mAmbCrashTimer < 0.0f) mAmbCrashTimer = 0.0f;
    }

    float invDt = (dt > 1e-4f) ? (1.0f / dt) : 60.0f;
    for (int i = 0; i < 7; ++i) {
        AmbPart& p = mAmbParts[i];
        if (!p.body || p.isStretcher) continue;

        if (!p.detached && !p.pendingDetach && p.joint) {
            bool touchingTerrain = false;
            for (b2ContactEdge* ce = p.body->GetContactList(); ce; ce = ce->next) {
                if (ce->contact && ce->contact->IsTouching()) {
                    b2Fixture* fA = ce->contact->GetFixtureA();
                    b2Fixture* fB = ce->contact->GetFixtureB();
                    if (!fA->IsSensor() && !fB->IsSensor()) {
                        b2Fixture* other = (fA->GetBody() == p.body) ? fB : fA;
                        if ((other->GetFilterData().categoryBits & (CAT_TERRAIN | CAT_OBSTACLE)) != 0) {
                            touchingTerrain = true;
                            break;
                        }
                    }
                }
            }
            if (touchingTerrain && p.joint->GetReactionForce(invDt).Length() * dt > 0.5f) {
                p.pendingDetach = true;
            }
        }
    }

    if (mAmbParts[2].pendingDetach || mAmbParts[2].detached) {
        mAmbParts[4].pendingDetach = true;
    }

    for (int i = 0; i < 7; ++i) {
        AmbPart& p = mAmbParts[i];
        if (!p.body || p.isStretcher) continue;
        if (p.isBackDoor && p.doorOpened && !p.detached && p.joint) {
            if (p.body->GetAngle() - mChassis->GetAngle() < -1.6f) {
                DetachAmbulancePart(i);
                continue;
            }
        }
        if (p.pendingDetach && !p.detached) {
            if (p.isBackDoor && p.joint && !p.doorOpened) {
                b2RevoluteJoint* rj = (b2RevoluteJoint*)p.joint;
                if (rj->GetJointAngle() > -0.5f) {
                    rj->SetLimits(-1.5f, 0.0f);
                    p.doorOpened = true;
                    p.pendingDetach = false;
                    if (mAmbParts[1].joint) {
                        b2PrismaticJoint* sj = (b2PrismaticJoint*)mAmbParts[1].joint;
                        sj->SetLimits(-1.0f, 0.0f);
                        sj->SetMotorSpeed(-1.2f);
                        sj->SetMaxMotorForce(2.0f);
                    }
                    if (mAmbCrashTimer <= 0.0f) {
                        AudioEngine::PlaySFX((SoundEffect)p.crashSfx);
                        mAmbCrashTimer = 1.0f;
                    }
                } else {
                    DetachAmbulancePart(i);
                }
            } else {
                DetachAmbulancePart(i);
            }
        } else if (p.detached && p.fadeTimer > 0.0f) {
            p.fadeTimer -= dt;
            if (p.fadeTimer < 0.0f) p.fadeTimer = 0.0f;
        }
    }
}

void PlayerCar::InitElectricParts(const b2Vec2& startPos) {
    if (!mIsElectric || !mChassis || !mWorld) return;
    mTexElectricGlowCore.LoadPNG("assets/circle-64.png");
    mTexElectricGlowSoft.LoadPNG("assets/circle-64-soft.png");
    int rearEngLvl = (mEngineLevel > 18) ? 18 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
    int frontEngLvl = (mAWDLevel > 18) ? 18 : ((mAWDLevel < 0) ? 0 : mAWDLevel);

    // [0] Breakable Roof: (-0.60, +0.80) relative to mChassis, 5-vert poly (1:1 libgame.so 0xde1ed)
    {
        ElectricPart& p = mElectricParts[0];
        p.tex.LoadPNG("assets/car-electric-roof.png");
        p.width = 2.84444f;
        p.height = 1.42222f;
        p.breakable = true;
        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position = startPos + b2Vec2(-0.60f, 0.80f);
        p.body = mWorld->CreateBody(&bd);
        if (p.body) {
            b2Vec2 rverts[5];
            rverts[0].Set(-0.8f, -0.6f);
            rverts[1].Set( 1.5f, -0.6f);
            rverts[2].Set( 0.9f,  0.1f);
            rverts[3].Set(-0.3f,  0.4f);
            rverts[4].Set(-0.65f, 0.4f);
            b2PolygonShape rshape;
            rshape.Set(rverts, 5);
            b2FixtureDef rfd;
            rfd.shape = &rshape;
            rfd.density = 0.1f;
            rfd.friction = 0.2f;
            rfd.restitution = 0.0f;
            rfd.filter.categoryBits = CAT_CHASSIS;
            rfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
            p.body->CreateFixture(&rfd);
            b2WeldJointDef wjd;
            wjd.Initialize(mChassis, p.body, p.body->GetPosition());
            wjd.collideConnected = false;
            p.joint = mWorld->CreateJoint(&wjd);
            p.prevPos = p.body->GetPosition();
            p.prevAngle = p.body->GetAngle();
        }
    }

    // [1] Rear Engine Pod & [2] Front Engine Pod (1:1 libgame.so 0xde418..0xde91a)
    for (int idx = 1; idx <= 2; ++idx) {
        ElectricPart& p = mElectricParts[idx];
        int lvl = (idx == 1) ? rearEngLvl : frontEngLvl;
        p.tex.LoadPNG("assets/car-electric-engine.png");
        float sz = 128.0f / (220.0f - 4.8f * (float)lvl);
        p.width = sz;
        p.height = sz;
        p.breakable = false;
        float xOff = (idx == 1) ? (-1.30f - 0.004f * (float)lvl) : (1.30f + 0.004f * (float)lvl);
        float yOff = -0.45f + 0.01f * (float)lvl;
        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position = startPos + b2Vec2(xOff, yOff);
        p.body = mWorld->CreateBody(&bd);
        if (p.body) {
            b2PolygonShape eshape;
            float hx = 0.50f + 0.01f * (float)lvl;
            float hy = 0.20f + 0.01f * (float)lvl;
            eshape.SetAsBox(hx, hy);
            b2FixtureDef efd;
            efd.shape = &eshape;
            efd.density = 0.1f + 0.05f * (float)lvl;
            efd.friction = 0.2f;
            efd.restitution = 0.0f;
            efd.filter.categoryBits = CAT_CHASSIS;
            efd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            p.body->CreateFixture(&efd);
            b2WeldJointDef wjd;
            wjd.Initialize(mChassis, p.body, p.body->GetPosition());
            wjd.collideConnected = false;
            p.joint = mWorld->CreateJoint(&wjd);
            p.prevPos = p.body->GetPosition();
            p.prevAngle = p.body->GetAngle();
        }
    }
}

void PlayerCar::DetachElectricRoof() {
    ElectricPart& p = mElectricParts[0];
    if (!p.body || p.detached) return;
    p.pendingDetach = false;
    p.detached = true;
    p.fadeTimer = 6.0f;
    if (p.joint && mWorld) {
        mWorld->DestroyJoint(p.joint);
        p.joint = NULL;
    }
    b2Vec2 cVel = mChassis ? mChassis->GetLinearVelocity() : b2Vec2(0.0f, 0.0f);
    p.body->SetLinearVelocity(cVel + b2Vec2(-0.5f, 2.2f));
    p.body->SetAngularVelocity(2.5f);
    if (mElectricCrashTimer <= 0.0f) {
        AudioEngine::PlaySFX(SFX_CRASH2);
        mElectricCrashTimer = 1.0f;
    }
}

void PlayerCar::UpdateElectricParts(float dt) {
    if (!mIsElectric || !mChassis || !mWorld) return;
    if (mElectricCrashTimer > 0.0f) {
        mElectricCrashTimer -= dt;
        if (mElectricCrashTimer < 0.0f) mElectricCrashTimer = 0.0f;
    }
    ElectricPart& roof = mElectricParts[0];
    if (roof.body) {
        if (!roof.detached && !roof.pendingDetach && roof.joint) {
            bool touchingTerrain = false;
            for (b2ContactEdge* ce = roof.body->GetContactList(); ce; ce = ce->next) {
                if (ce->contact && ce->contact->IsTouching()) {
                    b2Fixture* fA = ce->contact->GetFixtureA();
                    b2Fixture* fB = ce->contact->GetFixtureB();
                    if (!fA->IsSensor() && !fB->IsSensor()) {
                        b2Fixture* other = (fA->GetBody() == roof.body) ? fB : fA;
                        if ((other->GetFilterData().categoryBits & (CAT_TERRAIN | CAT_OBSTACLE)) != 0) {
                            touchingTerrain = true;
                            break;
                        }
                    }
                }
            }
            float invDt = (dt > 1e-4f) ? (1.0f / dt) : 60.0f;
            if (touchingTerrain && roof.joint->GetReactionForce(invDt).Length() * dt > 0.5f) {
                roof.pendingDetach = true;
            }
        }
        if (roof.pendingDetach && !roof.detached) {
            DetachElectricRoof();
        } else if (roof.detached && roof.fadeTimer > 0.0f) {
            roof.fadeTimer -= dt;
            if (roof.fadeTimer < 0.0f) roof.fadeTimer = 0.0f;
        }
    }
}

void PlayerCar::InitBox2DAntenna(const b2Vec2& startPos, float anchorX, float baseY) {
    if (!mWorld || !mChassis) return;
    const float kPi = 3.14159265f;
    mHasBox2DAntenna = true;

    b2PolygonShape segBox;
    segBox.SetAsBox(0.0125f, 0.175f);
    b2FixtureDef fd;
    fd.shape = &segBox;
    fd.density = 0.01f;
    fd.friction = 0.50f;
    fd.restitution = 0.0f;
    fd.filter.categoryBits = 16;
    fd.filter.maskBits = 262;

    for (int s = 0; s < 4; ++s) {
        b2BodyDef abd;
        abd.type = b2_dynamicBody;
        abd.position = startPos + b2Vec2(anchorX, baseY + 0.35f * (float)(s + 1));
        abd.angle = kPi;
        mAntennaBodies[s] = mWorld->CreateBody(&abd);
        if (!mAntennaBodies[s]) continue;
        mAntennaBodies[s]->CreateFixture(&fd);
        mPrevAntenna[s].position = mAntennaBodies[s]->GetPosition();
        mPrevAntenna[s].angle = mAntennaBodies[s]->GetAngle();

        b2RevoluteJointDef rjd;
        b2DistanceJointDef djd;
        if (s == 0) {
            rjd.bodyA = mChassis;
            rjd.bodyB = mAntennaBodies[0];
            rjd.localAnchorA.Set(anchorX, baseY + 0.175f);
            rjd.localAnchorB.Set(0.0f, 0.175f);
            rjd.referenceAngle = kPi;

            djd.bodyA = mChassis;
            djd.bodyB = mAntennaBodies[0];
            djd.localAnchorA.Set(anchorX + 0.10f, baseY + 0.175f);
            djd.localAnchorB.Set(-0.10f, 0.175f);
        } else {
            rjd.bodyA = mAntennaBodies[s - 1];
            rjd.bodyB = mAntennaBodies[s];
            rjd.localAnchorA.Set(0.0f, -0.175f);
            rjd.localAnchorB.Set(0.0f, 0.175f);
            rjd.referenceAngle = 0.0f;

            djd.bodyA = mAntennaBodies[s - 1];
            djd.bodyB = mAntennaBodies[s];
            djd.localAnchorA.Set(-0.10f, -0.175f);
            djd.localAnchorB.Set(-0.10f, 0.175f);
        }
        rjd.collideConnected = false;
        rjd.enableLimit = true;
        rjd.lowerAngle = -0.10f;
        rjd.upperAngle =  0.10f;
        mAntennaJoints[s * 2] = mWorld->CreateJoint(&rjd);

        djd.length = 0.0f;
        djd.frequencyHz = 6.1f;
        djd.dampingRatio = 0.1f;
        djd.collideConnected = false;
        mAntennaJoints[s * 2 + 1] = mWorld->CreateJoint(&djd);
    }
}

void PlayerCar::InitHippieParts(const b2Vec2& startPos) {
    if (!mWorld || !mChassis) return;
    struct HippieSpec {
        const char* texPath;
        float lx, ly, w, h;
        bool isRoof, isCockpit, isLamp;
    };
    const HippieSpec specs[7] = {
        { "assets/car-hippievan-roof.png",       -0.810f,  1.460f, 4.071f, 1.153f, true,  false, false }, // B3
        { "assets/car-hippievan-cockpit.png",     1.850f,  1.415f, 1.588f, 1.188f, false, true,  false }, // B4
        { "assets/car-hippievan-frontdoor.png",   1.895f,  0.510f, 1.412f, 2.430f, false, false, false }, // B5
        { "assets/car-hippievan-leftdoor.png",   -0.185f,  0.455f, 0.856f, 2.531f, false, false, false }, // B6
        { "assets/car-hippievan-rightdoor.png",   0.680f,  0.455f, 0.879f, 2.531f, false, false, false }, // B7
        { "assets/car-hippievan-lamp.png",        2.870f, -0.090f, 0.294f, 0.671f, false, false, true  }, // B8
        { "assets/car-hippievan-frontpiece.png",  1.900f,  2.010f, 0.776f, 0.494f, false, false, false }  // B9
    };

    for (int i = 0; i < 7; ++i) {
        HippiePart& p = mHippieParts[i];
        p.tex.LoadPNG(specs[i].texPath);
        p.width = specs[i].w;
        p.height = specs[i].h;
        p.isRoof = specs[i].isRoof;
        p.isCockpit = specs[i].isCockpit;
        p.isLamp = specs[i].isLamp;
        p.pendingDetach = false;
        p.detached = false;
        p.fadeTimer = 0.0f;
        p.crashSfx = (i == 0 || i == 1 || i == 6) ? SFX_CRASH2 : SFX_CRASH;

        b2BodyDef pbd;
        pbd.type = b2_dynamicBody;
        pbd.position = startPos + b2Vec2(specs[i].lx, specs[i].ly);
        p.body = mWorld->CreateBody(&pbd);
        if (!p.body) continue;

        b2PolygonShape poly;
        if (i == 0) {
            poly.SetAsBox(2.0f, 0.4f);
        } else if (i == 1) {
            b2Vec2 cv[4] = { b2Vec2(-0.7f, -0.4f), b2Vec2(0.7f, -0.4f), b2Vec2(0.3f, 0.24f), b2Vec2(-0.7f, 0.4f) };
            poly.Set(cv, 4);
        } else if (i == 2) {
            b2Vec2 dv[4] = { b2Vec2(-0.5f, -0.3f), b2Vec2(0.4f, -0.3f), b2Vec2(0.2f, 0.9f), b2Vec2(-0.5f, 0.9f) };
            poly.Set(dv, 4);
        } else if (i == 3 || i == 4) {
            poly.SetAsBox(0.5f, 1.0f, b2Vec2(0.0f, 0.2f), 0.0f);
        } else {
            poly.SetAsBox(0.1f, 0.1f);
        }

        b2FixtureDef pfd;
        pfd.shape = &poly;
        pfd.density = 0.05f;
        pfd.friction = 0.20f;
        pfd.restitution = 0.0f;
        pfd.filter.categoryBits = CAT_CHASSIS;
        pfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        p.body->CreateFixture(&pfd);

        p.prevPos = p.body->GetPosition();
        p.prevAngle = p.body->GetAngle();

        b2WeldJointDef wjd;
        if (i <= 4) {
            wjd.Initialize(mChassis, p.body, p.body->GetPosition());
        } else if (i == 5) {
            wjd.Initialize(p.body, mChassis, p.body->GetPosition());
        } else {
            b2Body* cockpitBody = mHippieParts[1].body ? mHippieParts[1].body : mChassis;
            wjd.Initialize(p.body, cockpitBody, p.body->GetPosition());
        }
        wjd.collideConnected = false;
        p.joint = mWorld->CreateJoint(&wjd);
    }
}

void PlayerCar::DetachHippiePart(int idx) {
    if (idx < 0 || idx >= 7) return;
    HippiePart& p = mHippieParts[idx];
    if (p.detached) return;
    if (p.joint && mWorld) {
        mWorld->DestroyJoint(p.joint);
        p.joint = NULL;
    }
    p.detached = true;
    p.pendingDetach = false;
    p.fadeTimer = 6.0f;
    if (p.body) {
        for (b2Fixture* f = p.body->GetFixtureList(); f; f = f->GetNext()) {
            b2Filter flt = f->GetFilterData();
            flt.categoryBits = CAT_DEBRIS;
            flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            f->SetFilterData(flt);
        }
    }
    if (mHippieCrashTimer <= 0.0f) {
        AudioEngine::PlaySFX((SoundEffect)p.crashSfx);
        mHippieCrashTimer = 1.0f;
    }
}

void PlayerCar::UpdateHippieParts(float dt) {
    if (!mIsHippieVan || !mChassis || !mWorld) return;
    if (mHippieCrashTimer > 0.0f) {
        mHippieCrashTimer -= dt;
        if (mHippieCrashTimer < 0.0f) mHippieCrashTimer = 0.0f;
    }

    float invDt = (dt > 1e-4f) ? (1.0f / dt) : 60.0f;
    for (int i = 0; i < 7; ++i) {
        HippiePart& p = mHippieParts[i];
        if (!p.body) continue;
        if (!p.detached && !p.pendingDetach && p.joint) {
            bool touchingTerrain = false;
            for (b2ContactEdge* ce = p.body->GetContactList(); ce; ce = ce->next) {
                if (ce->contact && ce->contact->IsTouching()) {
                    b2Fixture* fA = ce->contact->GetFixtureA();
                    b2Fixture* fB = ce->contact->GetFixtureB();
                    if (!fA->IsSensor() && !fB->IsSensor()) {
                        b2Fixture* other = (fA->GetBody() == p.body) ? fB : fA;
                        if ((other->GetFilterData().categoryBits & (CAT_TERRAIN | CAT_OBSTACLE)) != 0) {
                            touchingTerrain = true;
                            break;
                        }
                    }
                }
            }
            if (touchingTerrain && p.joint->GetReactionForce(invDt).Length() * dt > 0.5f) {
                p.pendingDetach = true;
            }
        }
    }

    if (mHippieParts[1].pendingDetach || mHippieParts[1].detached) {
        mHippieParts[6].pendingDetach = true;
    }

    for (int i = 0; i < 7; ++i) {
        HippiePart& p = mHippieParts[i];
        if (!p.body) continue;
        if (p.pendingDetach && !p.detached) {
            DetachHippiePart(i);
        } else if (p.detached && p.fadeTimer > 0.0f) {
            p.fadeTimer -= dt;
            if (p.fadeTimer < 0.0f) p.fadeTimer = 0.0f;
        }
    }
}

bool PlayerCar::GetHippieGrilleWorldPos(b2Vec2* outPos) const {
    if (!mIsHippieVan || !mChassis || !outPos) return false;
    // Exact center of rear louver stripes on car-hippievan-chassis.png (511x178 -> 6.012x2.094m, x=26..89 y=24..76)
    *outPos = mChassis->GetWorldPoint(b2Vec2(-2.330f, 0.459f));
    return true;
}

Texture* PlayerCar::GetHippieWheelTexture(int wheelIdx) {
    if (wheelIdx == 0 || wheelIdx == 1) {
        if (mHippieTireStage[wheelIdx] == 1 && mTexHippieTire2.GetWidth() > 0) return &mTexHippieTire2;
        if (mHippieTireStage[wheelIdx] == 2 && mTexHippieTire3.GetWidth() > 0) return &mTexHippieTire3;
    }
    return (wheelIdx == 1) ? &mTexFrontTire : &mTexTire;
}

float PlayerCar::GetHippieWheelRadiusScale(int wheelIdx) const {
    if (wheelIdx < 0 || wheelIdx > 1) return 1.0f;
    if (mHippieTireStage[wheelIdx] == 1) return 0.92f;
    if (mHippieTireStage[wheelIdx] == 2) return 0.85f;
    return 1.0f;
}

void PlayerCar::DamageHippieTire(int wheelIdx, float impulse) {
    if (!mIsHippieVan || wheelIdx < 0 || wheelIdx > 1) return;
    if (impulse <= 3.5f || mHippieTireStage[wheelIdx] >= 3 || mHippieTireHitCooldown[wheelIdx] > 0.0f) return;

    mHippieTireHitCooldown[wheelIdx] = 0.12f;
    mHippieTireHP[wheelIdx] -= impulse;

    if (mHippieTireHP[wheelIdx] <= 0.0f) {
        BlowoutHippieTire(wheelIdx);
        return;
    }

    b2Body* wb = (wheelIdx == 0) ? mRearWheel : mFrontWheel;
    float baseR = (wheelIdx == 0)
        ? ((mConfig && mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : (mConfig ? mConfig->wheel_radius : 0.54f))
        : ((mConfig && mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : (mConfig ? mConfig->wheel_radius : 0.54f));

    if (mHippieTireHP[wheelIdx] < 42.0f && mHippieTireStage[wheelIdx] < 2) {
        mHippieTireStage[wheelIdx] = 2;
        if (wb && wb->GetFixtureList() && wb->GetFixtureList()->GetShape()) {
            wb->GetFixtureList()->GetShape()->m_radius = baseR * 0.85f;
            wb->ResetMassData();
        }
        AudioEngine::PlaySFX(SFX_CRASH);
    } else if (mHippieTireHP[wheelIdx] < 84.0f && mHippieTireStage[wheelIdx] < 1) {
        mHippieTireStage[wheelIdx] = 1;
        if (wb && wb->GetFixtureList() && wb->GetFixtureList()->GetShape()) {
            wb->GetFixtureList()->GetShape()->m_radius = baseR * 0.92f;
            wb->ResetMassData();
        }
        AudioEngine::PlaySFX(SFX_CRASH);
    }
}

void PlayerCar::BlowoutHippieTire(int wheelIdx) {
    if (!mWorld || (wheelIdx != 0 && wheelIdx != 1)) return;
    b2WheelJoint*& wj = (wheelIdx == 0) ? mRearJoint : mFrontJoint;
    b2Body*& wb = (wheelIdx == 0) ? mRearWheel : mFrontWheel;

    b2Vec2 popPos = mChassis ? mChassis->GetPosition() : b2Vec2(0.0f, 0.0f);
    b2Vec2 popVel(0.0f, 0.0f);
    if (wb) {
        popPos = wb->GetPosition();
        popVel = wb->GetLinearVelocity();
    }

    if (wj) {
        mWorld->DestroyJoint(wj);
        wj = NULL;
    }
    if (wb) {
        mWorld->DestroyBody(wb);
        wb = NULL;
    }

    mHippieTireStage[wheelIdx] = 3;
    mHippieTireHP[wheelIdx] = 0.0f;
    mHippieDestroyedCount++;
    AudioEngine::PlaySFX(SFX_CRASH);

#ifndef HCR_HEADLESS_SNAPSHOT
    for (int p = 0; p < 10; ++p) {
        float ang = (float)p * 0.6283185f;
        float spd = 1.6f + 0.35f * (float)(p % 4);
        uint32_t col = (p & 1) ? 0xD0404040u : 0xB8909090u;
        ParticleSystem::SpawnParticle(
            popPos.x, popPos.y,
            popVel.x * 0.3f + cosf(ang) * spd,
            popVel.y * 0.3f + sinf(ang) * spd + 1.2f,
            0.45f + 0.08f * (float)(p % 3),
            0.22f, 0.58f,
            col, PARTICLE_EXHAUST, PTEX_SMOKE, -0.10f
        );
    }
#endif
}

void PlayerCar::RespawnHippieTire(int wheelIdx) {
    if (!mWorld || !mChassis || !mConfig || (wheelIdx != 0 && wheelIdx != 1)) return;
    b2Body*& wb = (wheelIdx == 0) ? mRearWheel : mFrontWheel;
    b2WheelJoint*& wj = (wheelIdx == 0) ? mRearJoint : mFrontJoint;
    if (wb || wj) return;

    float baseR = (wheelIdx == 0)
        ? ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius)
        : ((mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : mConfig->wheel_radius);
    b2Vec2 offset = (wheelIdx == 0)
        ? b2Vec2(mConfig->rear_wheel_offset[0], mConfig->rear_wheel_offset[1])
        : b2Vec2(mConfig->front_wheel_offset[0], mConfig->front_wheel_offset[1]);

    b2Vec2 cPos = mChassis->GetPosition();
    float cAng = mChassis->GetAngle();
    b2Vec2 wheelPos = cPos + b2Mul(b2Rot(cAng), offset);
    if (mTerrain) {
        float gy = mTerrain->GetBridgeOrTerrainHeightAtX(wheelPos.x);
        float pen = gy - (wheelPos.y - baseR);
        if (pen > -0.05f) {
            float lift = (pen > 0.0f) ? (pen + 0.15f) : 0.25f;
            if (lift > 0.65f) lift = 0.65f;
            mChassis->SetTransform(b2Vec2(cPos.x, cPos.y + lift), cAng);
            cPos = mChassis->GetPosition();
            wheelPos = cPos + b2Mul(b2Rot(cAng), offset);
        }
    }

    b2BodyDef bd;
    bd.type = b2_dynamicBody;
    bd.position = wheelPos;
    bd.linearDamping = 0.0f;
    bd.angularDamping = 0.0f;
    bd.bullet = false;
    wb = mWorld->CreateBody(&bd);
    if (!wb) return;

    b2CircleShape wShape;
    wShape.m_radius = baseR;
    b2FixtureDef wfd;
    wfd.shape = &wShape;
    wfd.density = mConfig->wheel_density; // 0.20f
    wfd.friction = 5.73338f;              // exact Hippie Van wheelFriction
    wfd.restitution = 0.0f;
    wfd.filter.categoryBits = CAT_WHEEL;
    wfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
    wb->CreateFixture(&wfd);

    int maxSuspCap = Config::GetVehicleMaxUpgradeLevel(mConfig, 1);
    if (maxSuspCap < 1) maxSuspCap = 15;
    int susp1 = (mSuspensionLevel < 1) ? 1 : mSuspensionLevel;
    int cappedSusp1 = (susp1 > maxSuspCap) ? maxSuspCap : susp1;
    float springFreq = mConfig->base_spring_freq;
    float springDamp = 0.20f * powf(1.103f, (float)cappedSusp1);

    b2WheelJointDef jd;
    jd.Initialize(mChassis, wb, wb->GetPosition(), b2Vec2(0.0f, 1.0f));
    jd.frequencyHz = springFreq;
    jd.dampingRatio = springDamp;
    jd.maxMotorTorque = 500.0f;
    jd.motorSpeed = 0.0f;
    jd.enableMotor = true;
    jd.enableLimit = false;
    wj = (b2WheelJoint*)mWorld->CreateJoint(&jd);

    if (wheelIdx == 0) {
        mPrevRearWheel.position = wb->GetPosition();
        mPrevRearWheel.angle = wb->GetAngle();
    } else {
        mPrevFrontWheel.position = wb->GetPosition();
        mPrevFrontWheel.angle = wb->GetAngle();
    }

    mHippieTireStage[wheelIdx] = 0;
    mHippieTireHP[wheelIdx] = 140.0f + 15.0f * (float)mHippieDestroyedCount;
    mHippieTireHitCooldown[wheelIdx] = 0.25f;
}

void PlayerCar::UpdateHippieTires(float dt) {
    if (!mIsHippieVan || !mChassis || !mWorld) return;
    for (int i = 0; i < 2; ++i) {
        if (mHippieTireHitCooldown[i] > 0.0f) {
            mHippieTireHitCooldown[i] -= dt;
            if (mHippieTireHitCooldown[i] < 0.0f) mHippieTireHitCooldown[i] = 0.0f;
        }
    }

    bool missingAny = (mHippieTireStage[0] >= 3 || mHippieTireStage[1] >= 3);
    if (missingAny && !mIsDead) {
        b2Vec2 vel = mChassis->GetLinearVelocity();
        if (fabsf(vel.x) < 1.2f && fabsf(vel.y) < 1.2f) {
            mHippieRepairSmoking = true;
            mHippieRepairTimer += dt;
            if (mHippieRepairTimer >= 2.0f) {
                if (mHippieTireStage[0] >= 3) RespawnHippieTire(0);
                if (mHippieTireStage[1] >= 3) RespawnHippieTire(1);
                mHippieRepairTimer = 0.0f;
                mHippieRepairSmoking = false;
            }
        } else {
            mHippieRepairSmoking = false;
            mHippieRepairTimer = 0.0f;
        }
    } else {
        mHippieRepairSmoking = false;
        mHippieRepairTimer = 0.0f;
    }
}

void PlayerCar::DetachBreakableParts() {
    if (!mChassis) return;
    if (mIsPoliceCar) {
        for (int i = 0; i < 5; ++i) {
            DetachPolicePart(i);
        }
        return;
    }
    if (mIsAmbulance) {
        for (int i = 0; i < 7; ++i) {
            if (!mAmbParts[i].isStretcher) DetachAmbulancePart(i);
        }
        return;
    }
    if (mIsElectric) {
        DetachElectricRoof();
        return;
    }
    if (mIsHippieVan) {
        for (int i = 0; i < 7; ++i) {
            DetachHippiePart(i);
        }
        return;
    }
    for (int i = 0; i < mPartCount; ++i) {
        if (mParts[i].breakable && !mParts[i].detached) {
            DetachPart(i, b2Vec2((i % 2 == 0) ? 0.4f : -0.4f, 1.0f), 1.8f);
        }
    }
}

void PlayerCar::OnImpact(float normalImpulse, const b2Vec2& worldPoint) {
    float minImp = (mIsPoliceCar || mIsAmbulance || mIsElectric || mIsHippieVan) ? 0.5f : 5.5f;
    if (normalImpulse <= minImp) return;
    if (!mHasPendingImpact || normalImpulse > mPendingImpactImpulse) {
        mHasPendingImpact = true;
        mPendingImpactImpulse = normalImpulse;
        mPendingImpactPoint = worldPoint;
    }
}

void PlayerCar::OnBodyImpact(b2Body* body, float normalImpulse, const b2Vec2& worldPoint) {
    (void)worldPoint;
    if (mIsHippieVan && body && normalImpulse > 3.5f) {
        if (body == mRearWheel) {
            DamageHippieTire(0, normalImpulse);
            return;
        }
        if (body == mFrontWheel) {
            DamageHippieTire(1, normalImpulse);
            return;
        }
    }
    if (!mConfig || strcmp(mConfig->id, "bigfinger") != 0 || !mAuxBody || body != mAuxBody) return;
    if (mBigFingerCageHealth <= 0.0f) return;
    // Exact 1:1 libgame_x86.so PlayerCarBigFinger cage damage (0xd0272..0xd0444):
    // Raw normal impulse subtracted directly against mAuxBody; no artificial threshold!
    mBigFingerCageHealth -= normalImpulse;
    if (mBigFingerCageHealth < 0.0f) {
        // 0xd02c6: detach/fade handled in Update() (0xd227a..0xd23bd)
        return;
    }
    if (mBigFingerCageHealth < 0.40f * mBigFingerCageMaxHealth && mBigFingerCageStage != 2) {
        mBigFingerCageStage = 2;
        if (mBodyCrashSfxCooldown <= 0.0f && normalImpulse >= 3.5f) {
            AudioEngine::PlaySFX(SFX_CRASH2);
            mBodyCrashSfxCooldown = 0.28f;
        }
    } else if (mBigFingerCageHealth < 0.80f * mBigFingerCageMaxHealth && mBigFingerCageStage != 1) {
        mBigFingerCageStage = 1;
        if (mBodyCrashSfxCooldown <= 0.0f && normalImpulse >= 3.5f) {
            AudioEngine::PlaySFX(SFX_CRASH);
            mBodyCrashSfxCooldown = 0.28f;
        }
    }
}

void PlayerCar::ProcessPendingImpact() {
    if (!mHasPendingImpact || !mChassis) return;
    float imp = mPendingImpactImpulse;
    b2Vec2 pt = mPendingImpactPoint;
    mHasPendingImpact = false;
    mPendingImpactImpulse = 0.0f;

    if (mConfig && strcmp(mConfig->id, "bigfinger") == 0) {
        // BigFinger cage damage is handled exclusively via OnBodyImpact(mAuxBody, ...) 1:1 with libgame_x86.so!
        return;
    }

    if (mIsPoliceCar) {
        if (imp > 0.5f) {
            int bestIdx = -1;
            float bestDistSq = 1e9f;
            for (int i = 0; i < 5; ++i) {
                if (mPoliceParts[i].detached || mPoliceParts[i].pendingDetach || !mPoliceParts[i].body) continue;
                float d2 = b2DistanceSquared(mPoliceParts[i].body->GetPosition(), pt);
                if (d2 < bestDistSq) {
                    bestDistSq = d2;
                    bestIdx = i;
                }
            }
            if (bestIdx >= 0 && bestDistSq < 12.0f) {
                mPoliceParts[bestIdx].pendingDetach = true;
            }
        }
        return;
    }
    if (mIsAmbulance) {
        if (imp > 0.5f) {
            int bestIdx = -1;
            float bestDistSq = 1e9f;
            for (int i = 0; i < 7; ++i) {
                if (mAmbParts[i].isStretcher || mAmbParts[i].detached || mAmbParts[i].pendingDetach || !mAmbParts[i].body) continue;
                float d2 = b2DistanceSquared(mAmbParts[i].body->GetPosition(), pt);
                if (d2 < bestDistSq) {
                    bestDistSq = d2;
                    bestIdx = i;
                }
            }
            if (bestIdx >= 0 && bestDistSq < 12.0f) {
                mAmbParts[bestIdx].pendingDetach = true;
            }
        }
        return;
    }
    if (mIsElectric) {
        if (imp > 0.5f && mElectricParts[0].body && !mElectricParts[0].detached && !mElectricParts[0].pendingDetach) {
            if (b2DistanceSquared(mElectricParts[0].body->GetPosition(), pt) < 12.0f) {
                mElectricParts[0].pendingDetach = true;
            }
        }
        return;
    }
    if (mIsHippieVan) {
        if (imp > 0.5f) {
            int bestIdx = -1;
            float bestDistSq = 1e9f;
            for (int i = 0; i < 7; ++i) {
                if (mHippieParts[i].detached || mHippieParts[i].pendingDetach || !mHippieParts[i].body) continue;
                float d2 = b2DistanceSquared(mHippieParts[i].body->GetPosition(), pt);
                if (d2 < bestDistSq) {
                    bestDistSq = d2;
                    bestIdx = i;
                }
            }
            if (bestIdx >= 0 && bestDistSq < 12.0f) {
                mHippieParts[bestIdx].pendingDetach = true;
            }
        }
        return;
    }

    b2Vec2 cPos = mChassis->GetPosition();
    float cAng = mChassis->GetAngle();
    b2Rot cRot(cAng);

    // Tourist Bus upper/roof impact breaks passenger necks
    if (mConfig && strcmp(mConfig->id, "touristbus") == 0 && imp >= 10.5f) {
        b2Vec2 localPt = b2MulT(cRot, pt - cPos);
        if (localPt.y > 0.25f) {
            mDriver.BreakPassengerNecks();
        }
    }

    float minDetachImp = (mConfig && strcmp(mConfig->id, "hippievan") == 0) ? 12.5f : 7.5f;
    int maxToDetach = (imp >= 14.0f) ? 2 : (imp >= minDetachImp ? 1 : 0);
    for (int k = 0; k < maxToDetach; ++k) {
        int bestIdx = -1;
        float bestDistSq = 1e9f;
        for (int i = 0; i < mPartCount; ++i) {
            if (!mParts[i].breakable || mParts[i].detached) continue;
            b2Vec2 wp = cPos + b2Mul(cRot, b2Vec2(mParts[i].localX, mParts[i].localY));
            float d2 = b2DistanceSquared(wp, pt);
            if (d2 < bestDistSq) {
                bestDistSq = d2;
                bestIdx = i;
            }
        }
        if (bestIdx >= 0 && bestDistSq < 12.0f) {
            b2Vec2 dir = cPos - pt;
            if (dir.LengthSquared() < 0.01f) dir.Set(0.0f, 1.0f);
            else dir.Normalize();
            DetachPart(bestIdx, dir, 1.5f);
        }
    }
}

int PlayerCar::GetActiveDebrisCount() const {
    int count = 0;
    for (int i = 0; i < MAX_DEBRIS_BODIES; ++i) {
        if (mDebris[i].active) count++;
    }
    return count;
}

void PlayerCar::CapturePreviousTransforms() {
    if (mChassis) {
        mPrevChassis.position = mChassis->GetPosition();
        mPrevChassis.angle = mChassis->GetAngle();
    }
    if (mRearWheel) {
        mPrevRearWheel.position = mRearWheel->GetPosition();
        mPrevRearWheel.angle = mRearWheel->GetAngle();
    }
    for (int i = 0; i < mExtraWheelCount; ++i) {
        if (mExtraWheels[i]) {
            mPrevExtraWheels[i].position = mExtraWheels[i]->GetPosition();
            mPrevExtraWheels[i].angle = mExtraWheels[i]->GetAngle();
        }
    }
    if (mFrontWheel) {
        mPrevFrontWheel.position = mFrontWheel->GetPosition();
        mPrevFrontWheel.angle = mFrontWheel->GetAngle();
    }
    mDriver.CapturePreviousTransforms();
    for (int i = 0; i < MAX_DEBRIS_BODIES; ++i) {
        if (mDebris[i].active && mDebris[i].body) {
            mDebris[i].prev.position = mDebris[i].body->GetPosition();
            mDebris[i].prev.angle = mDebris[i].body->GetAngle();
        }
    }
    for (int i = 0; i < mPartCount; ++i) {
        if (mParts[i].detached && mParts[i].debrisSlot < 0) {
            mParts[i].prevPos = mParts[i].worldPos;
            mParts[i].prevAngle = mParts[i].angle;
        }
    }
    if (mTractorExhaustBody) {
        mPrevExhaustPos = mTractorExhaustBody->GetPosition();
        mPrevExhaustAngle = mTractorExhaustBody->GetAngle();
    }
    if (mIsPoliceCar) {
        for (int i = 0; i < 5; ++i) {
            if (mPoliceParts[i].body) {
                mPoliceParts[i].prevPos = mPoliceParts[i].body->GetPosition();
                mPoliceParts[i].prevAngle = mPoliceParts[i].body->GetAngle();
            }
        }
    }
    if (mIsAmbulance) {
        for (int i = 0; i < 7; ++i) {
            if (mAmbParts[i].body) {
                mAmbParts[i].prevPos = mAmbParts[i].body->GetPosition();
                mAmbParts[i].prevAngle = mAmbParts[i].body->GetAngle();
            }
        }
        for (int i = 0; i < 5; ++i) {
            if (mAmbPatient[i].body) {
                mAmbPatient[i].prevPos = mAmbPatient[i].body->GetPosition();
                mAmbPatient[i].prevAngle = mAmbPatient[i].body->GetAngle();
            }
        }
    }
    if (mIsElectric) {
        for (int i = 0; i < 3; ++i) {
            if (mElectricParts[i].body) {
                mElectricParts[i].prevPos = mElectricParts[i].body->GetPosition();
                mElectricParts[i].prevAngle = mElectricParts[i].body->GetAngle();
            }
        }
    }
    if (mIsHippieVan) {
        for (int i = 0; i < 7; ++i) {
            if (mHippieParts[i].body) {
                mHippieParts[i].prevPos = mHippieParts[i].body->GetPosition();
                mHippieParts[i].prevAngle = mHippieParts[i].body->GetAngle();
            }
        }
    }
    if (mHasBox2DAntenna) {
        for (int i = 0; i < 4; ++i) {
            if (mAntennaBodies[i]) {
                mPrevAntenna[i].position = mAntennaBodies[i]->GetPosition();
                mPrevAntenna[i].angle = mAntennaBodies[i]->GetAngle();
            }
        }
    }
    if (mScrewSubHull) {
        mPrevScrewSubHull.position = mScrewSubHull->GetPosition();
        mPrevScrewSubHull.angle = mScrewSubHull->GetAngle();
    }
    if (mScrewExhaust) {
        mPrevScrewExhaust.position = mScrewExhaust->GetPosition();
        mPrevScrewExhaust.angle = mScrewExhaust->GetAngle();
    }
    if (mAuxBody) {
        mPrevAux.position = mAuxBody->GetPosition();
        mPrevAux.angle = mAuxBody->GetAngle();
    }
}

PlayerCar::~PlayerCar() {
    mDriver.Destroy();
    if (mWorld) {
        if (mAuxJoint) { mWorld->DestroyJoint(mAuxJoint); mAuxJoint = NULL; }
        if (mAuxBody)  { mWorld->DestroyBody(mAuxBody);   mAuxBody = NULL; }
    }
    if (mHasBox2DAntenna && mWorld) {
        for (int i = 0; i < 8; ++i) {
            if (mAntennaJoints[i]) {
                mWorld->DestroyJoint(mAntennaJoints[i]);
                mAntennaJoints[i] = NULL;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (mAntennaBodies[i]) {
                mWorld->DestroyBody(mAntennaBodies[i]);
                mAntennaBodies[i] = NULL;
            }
        }
    }
    if (mIsHippieVan && mWorld) {
        for (int i = 0; i < 7; ++i) {
            if (mHippieParts[i].joint) {
                mWorld->DestroyJoint(mHippieParts[i].joint);
                mHippieParts[i].joint = NULL;
            }
        }
        for (int i = 0; i < 7; ++i) {
            if (mHippieParts[i].body) {
                mWorld->DestroyBody(mHippieParts[i].body);
                mHippieParts[i].body = NULL;
            }
        }
    }
    if (mIsPoliceCar && mWorld) {
        for (int i = 0; i < 5; ++i) {
            if (mPoliceParts[i].joint) {
                mWorld->DestroyJoint(mPoliceParts[i].joint);
                mPoliceParts[i].joint = NULL;
            }
        }
        for (int i = 0; i < 5; ++i) {
            if (mPoliceParts[i].body) {
                mWorld->DestroyBody(mPoliceParts[i].body);
                mPoliceParts[i].body = NULL;
            }
        }
    }
    if (mIsAmbulance && mWorld) {
        for (int i = 0; i < 5; ++i) {
            if (mAmbPatient[i].distJoint) {
                mWorld->DestroyJoint(mAmbPatient[i].distJoint);
                mAmbPatient[i].distJoint = NULL;
            }
            if (mAmbPatient[i].joint) {
                mWorld->DestroyJoint(mAmbPatient[i].joint);
                mAmbPatient[i].joint = NULL;
            }
        }
        for (int i = 0; i < 5; ++i) {
            if (mAmbPatient[i].body) {
                mWorld->DestroyBody(mAmbPatient[i].body);
                mAmbPatient[i].body = NULL;
            }
        }
        for (int i = 0; i < 7; ++i) {
            if (mAmbParts[i].joint) {
                mWorld->DestroyJoint(mAmbParts[i].joint);
                mAmbParts[i].joint = NULL;
            }
        }
        for (int i = 0; i < 7; ++i) {
            if (mAmbParts[i].body) {
                mWorld->DestroyBody(mAmbParts[i].body);
                mAmbParts[i].body = NULL;
            }
        }
    }
    if (mIsElectric && mWorld) {
        for (int i = 0; i < 3; ++i) {
            if (mElectricParts[i].joint) {
                mWorld->DestroyJoint(mElectricParts[i].joint);
                mElectricParts[i].joint = NULL;
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (mElectricParts[i].body) {
                mWorld->DestroyBody(mElectricParts[i].body);
                mElectricParts[i].body = NULL;
            }
        }
    }
    if (mTractorExhaustJoint && mWorld) {
        mWorld->DestroyJoint(mTractorExhaustJoint);
        mTractorExhaustJoint = NULL;
    }
    if (mTractorExhaustBody && mWorld) {
        mWorld->DestroyBody(mTractorExhaustBody);
        mTractorExhaustBody = NULL;
    }
    for (int i = 0; i < MAX_DEBRIS_BODIES; ++i) {
        if (mDebris[i].body && mWorld) {
            mWorld->DestroyBody(mDebris[i].body);
            mDebris[i].body = NULL;
        }
    }
    if (mFrontJoint) {
        mWorld->DestroyJoint(mFrontJoint);
        mFrontJoint = NULL;
    }
    for (int i = 0; i < mExtraWheelCount; ++i) {
        if (mExtraJoints[i]) {
            mWorld->DestroyJoint(mExtraJoints[i]);
            mExtraJoints[i] = NULL;
        }
    }
    if (mRearJoint) {
        mWorld->DestroyJoint(mRearJoint);
        mRearJoint = NULL;
    }
    if (mWorld) {
        for (int i = 0; i < 4; ++i) {
            if (mScrewIdlerDistJoints[i]) {
                mWorld->DestroyJoint(mScrewIdlerDistJoints[i]);
                mScrewIdlerDistJoints[i] = NULL;
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (mScrewIdlerJoints[i]) {
                mWorld->DestroyJoint(mScrewIdlerJoints[i]);
                mScrewIdlerJoints[i] = NULL;
            }
            if (mScrewExhaustJoints[i]) {
                mWorld->DestroyJoint(mScrewExhaustJoints[i]);
                mScrewExhaustJoints[i] = NULL;
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (mScrewIdlers[i]) {
                mWorld->DestroyBody(mScrewIdlers[i]);
                mScrewIdlers[i] = NULL;
            }
        }
        if (mScrewExhaust) {
            mWorld->DestroyBody(mScrewExhaust);
            mScrewExhaust = NULL;
        }
    }
    if (mFrontWheel) mWorld->DestroyBody(mFrontWheel);
    for (int i = 0; i < mExtraWheelCount; ++i) {
        if (mExtraWheels[i]) {
            mWorld->DestroyBody(mExtraWheels[i]);
            mExtraWheels[i] = NULL;
        }
    }
    if (mRearWheel) mWorld->DestroyBody(mRearWheel);
    if (mScrewSubHull && mWorld) {
        mWorld->DestroyBody(mScrewSubHull);
        mScrewSubHull = NULL;
    }
    if (mChassis) mWorld->DestroyBody(mChassis);
}

b2Vec2 PlayerCar::GetPosition() const {
    if (mChassis) return mChassis->GetPosition();
    return b2Vec2(0.0f, 0.0f);
}

b2Vec2 PlayerCar::GetInterpolatedPosition(float alpha) const {
    if (!mChassis) return b2Vec2(0.0f, 0.0f);
    b2Vec2 curPos = mChassis->GetPosition();
    return b2Vec2(
        (1.0f - alpha) * mPrevChassis.position.x + alpha * curPos.x,
        (1.0f - alpha) * mPrevChassis.position.y + alpha * curPos.y
    );
}

float PlayerCar::GetSpeedKmH() const {
    if (mChassis) {
        float speedMs = mChassis->GetLinearVelocity().Length();
        return speedMs * 3.6f;
    }
    return 0.0f;
}

void PlayerCar::Kill() {
    if (!mIsDead) {
        mIsDead = true;
        if (mIsPoliceCar) {
            mSirenActive = false;
        }
        DetachBreakableParts();
        b2Vec2 cVel = mChassis ? mChassis->GetLinearVelocity() : b2Vec2(0.0f, 0.0f);
        mDriver.Kill(cVel);
    }
}

float PlayerCar::GetHUDRPM() const {
    float raw = 0.0f;
    if (mIsDieselTruck) {
        raw = mDieselEngineRev * 1.6f;
    } else if (mIsRallyCar) {
        raw = mRallyRPM * 0.86f;
    } else if (mIsPoliceCar || mIsAmbulance) {
        raw = mEmergencySmoothedRPM * 1.6f;
    } else if (mIsElectric) {
        raw = mHudRPM * 0.6f;
    } else if (mConfig) {
        const char* id = mConfig->id;
        if (strcmp(id, "monster_truck") == 0) raw = mHudRPM * 1.65f;
        else if (strcmp(id, "race_car") == 0 || strcmp(id, "dunebuggy") == 0 || strcmp(id, "bigfinger") == 0) raw = mHudRPM * 1.09f;
        else if (strcmp(id, "quadbike") == 0) raw = mHudRPM * 1.2f;
        else if (strcmp(id, "tractor") == 0 || strcmp(id, "hippievan") == 0 || strcmp(id, "touristbus") == 0 || strcmp(id, "truck") == 0) raw = mHudRPM * 1.6f;
        else if (strcmp(id, "minibike") == 0) raw = mHudRPM * 0.90f;
        else if (strcmp(id, "dragster") == 0) raw = mHudRPM * 1.40f;
        else if (strcmp(id, "screwfinger") == 0) {
            // 1:1 libgame_x86.so PlayerCarScrewFinger::vt[18] (0x115250..0x1152b8):
            // double(clamp(mHudRPM, 0, 100)) * 1.25 * 3.3 - 3.0  (note: SUBTRACT 3.0!)
            float c = clampf(mHudRPM, 0.0f, 100.0f);
            raw = (float)((double)c * 1.25 * 3.299999952316284 - 3.0);
        } else {
            raw = mHudRPM;
        }
    }
    float norm = raw * (23.0f / 270.0f);
    return (norm < 0.0f) ? 0.0f : ((norm > 1.0f) ? 1.0f : norm);
}

float PlayerCar::GetBoostGauge() const {
    if (mIsPoliceCar)   return clampf((0.755f * mPoliceTurbo) * (87.0f / 270.0f), 0.0f, 1.0f);
    if (mIsDieselTruck) return clampf((0.755f * mDieselTurbo) * (87.0f / 270.0f), 0.0f, 1.0f);
    if (mIsRallyCar)    return clampf(mRallyBoost * (87.0f / 270.0f), 0.0f, 1.0f);
    if (mIsElectric)    return clampf((mElectricBoost * 0.56f) * (87.0f / 270.0f), 0.0f, 1.0f);
    const char* id = (mConfig && mConfig->id[0]) ? mConfig->id : "jeep";
    float mult = 1.0f;
    if (strcmp(id, "monster_truck") == 0) mult = 0.87f;
    else if (strcmp(id, "race_car") == 0) mult = 1.16f;
    else if (strcmp(id, "tractor") == 0) mult = 0.67f;
    else if (strcmp(id, "hippievan") == 0 || strcmp(id, "touristbus") == 0 || strcmp(id, "ambulance") == 0 || strcmp(id, "truck") == 0) mult = 0.755f;
    else if (strcmp(id, "quadbike") == 0) mult = 1.15f;
    else if (strcmp(id, "dunebuggy") == 0 || strcmp(id, "bigfinger") == 0) mult = 0.66f;
    else if (strcmp(id, "minibike") == 0) mult = 0.90f;
    else if (strcmp(id, "dragster") == 0) mult = 0.125f;
    else if (strcmp(id, "onewheeler") == 0) return 0.0f;
    else if (strcmp(id, "screwfinger") == 0) mult = 0.44f;
    return clampf((mHudBoost * mult) * (87.0f / 270.0f), 0.0f, 1.0f);
}

bool PlayerCar::GetExhaustWorldPos(b2Vec2* outPos) const {
    if (!mChassis || !outPos) return false;
    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "";
    b2Vec2 local(-1.35f, -0.25f);
    if (strcmp(cid, "tractor") == 0) {
        if (mTractorExhaustBody && mTractorExhaustJoint) {
            *outPos = mTractorExhaustBody->GetWorldPoint(b2Vec2(0.0f, 0.72f));
            return true;
        }
        *outPos = mChassis->GetWorldPoint(b2Vec2(1.281f, 0.95f));
        return true;
    }
    else if (strcmp(cid, "motocross") == 0) local.Set(-0.88f, 0.06f);
    else if (strcmp(cid, "quadbike") == 0) local.Set(-1.10f, 0.16f);
    else if (strcmp(cid, "screwfinger") == 0) {
        if (mScrewExhaust) {
            // Exact open mouth center measured from 128x128 car-screwfinger-exhaust.png (x=5, y=44.5 -> +0.195m)
            *outPos = mScrewExhaust->GetWorldPoint(b2Vec2(-0.64f, 0.195f));
            return true;
        }
        local.Set(-2.24f, 0.695f);
    }
    else if (mIsDieselTruck) local.Set(-0.881720f, 0.989247f);
    else if (strcmp(cid, "truck") == 0) local.Set(-0.02f, 2.58f);
    else if (strcmp(cid, "touristbus") == 0) local.Set(-3.10f, -0.55f);
    else if (strcmp(cid, "minibike") == 0) local.Set(-1.08f, -0.08f);
    else if (strcmp(cid, "dragster") == 0) local.Set(-3.16f, 1.72f);
    else if (mConfig) local.Set(mConfig->rear_wheel_offset[0] - 0.25f, mConfig->rear_wheel_offset[1] + 0.22f);

    b2Rot rot(mChassis->GetAngle());
    *outPos = mChassis->GetPosition() + b2Mul(rot, local);
    return true;
}

int PlayerCar::PopFlips() {
    int f = mFlipsCount;
    mFlipsCount = 0;
    return f;
}

int PlayerCar::PopAirTimeBonus(float* outSec, int* outTier, int* outJumpTotal, bool* outNewJump) {
    int b = mPendingAirTimeBonus;
    if (outSec) *outSec = mPendingAirTimeSeconds;
    if (outTier) *outTier = mPendingAirTimeTier;
    if (outJumpTotal) *outJumpTotal = mPendingAirTimeTotal;
    if (outNewJump) *outNewJump = mPendingAirTimeNewJump;
    mPendingAirTimeBonus = 0;
    mPendingAirTimeSeconds = 0.0f;
    mPendingAirTimeNewJump = false;
    return b;
}

int PlayerCar::PopWheelieBonus(float* outSec) {
    int b = mPendingWheelieBonus;
    if (outSec) *outSec = mPendingWheelieTime;
    mPendingWheelieBonus = 0;
    mPendingWheelieTime = 0.0f;
    return b;
}

static bool IsGroundContact(b2ContactEdge* ce, b2Body* wheel) {
    if (!ce || !ce->contact || !ce->contact->IsTouching()) return false;
    b2Fixture* fA = ce->contact->GetFixtureA();
    b2Fixture* fB = ce->contact->GetFixtureB();
    if (fA->IsSensor() || fB->IsSensor()) return false;

    b2Fixture* other = (fA->GetBody() == wheel) ? fB : fA;
    return (other->GetFilterData().categoryBits & (CAT_TERRAIN | CAT_OBSTACLE)) != 0;
}

static bool IsWheelOnGround(b2Body* wheel) {
    if (!wheel) return false;
    for (b2ContactEdge* ce = wheel->GetContactList(); ce; ce = ce->next) {
        if (IsGroundContact(ce, wheel)) return true;
    }
    return false;
}

bool PlayerCar::IsRearWheelOnGround() const {
    return IsWheelOnGround(mRearWheel);
}

bool PlayerCar::IsFrontWheelOnGround() const {
    return IsWheelOnGround(mFrontWheel);
}

bool PlayerCar::IsInAir() const {
    if (IsRearWheelOnGround() || IsFrontWheelOnGround()) return false;
    for (int i = 0; i < mExtraWheelCount; ++i) {
        if (IsWheelOnGround(mExtraWheels[i])) return false;
    }
    return true;
}

void PlayerCar::Accelerate() {
    if (mIsDead || mOutOfFuel) { Idle(); return; }
    mThrottleActive = true;
    mBrakeActive = false;
}

void PlayerCar::Decelerate() {
    if (mIsDead || mOutOfFuel) { Idle(); return; }
    mBrakeActive = true;
    mThrottleActive = false;
}

void PlayerCar::Idle() {
    mThrottleActive = false;
    mBrakeActive = false;
}

void PlayerCar::AddFuel(float amount) {
    mFuel += amount;
    if (mFuel > mMaxFuel) mFuel = mMaxFuel;
    mOutOfFuel = false;
}

float PlayerCar::GetFuelConsumptionMultiplier() const {
    if (!mConfig) return 1.0f;
    const char* cid = mConfig->id;
    // Exact 1:1 PlayerCar::GetFuelMultiplier (vtable[27]) values from libgame.so v1.30.0
    if (strcmp(cid, "jeep") == 0)          return 0.85f;
    if (strcmp(cid, "motocross") == 0)     return 1.20f;
    if (strcmp(cid, "monster_truck") == 0) return 0.45f;
    if (strcmp(cid, "race_car") == 0)      return 0.95f;
    if (strcmp(cid, "tractor") == 0)       return 0.75f;
    if (strcmp(cid, "hippievan") == 0)     return 0.35f;
    if (strcmp(cid, "quadbike") == 0)      return 1.00f;
    if (strcmp(cid, "touristbus") == 0)    return 0.35f;
    if (strcmp(cid, "onewheeler") == 0)    return 0.70f;
    if (strcmp(cid, "screwfinger") == 0)   return 0.60f;
    if (mIsPoliceCar)                      return 0.35f;
    if (mIsAmbulance)                      return 0.35f;
    if (mIsElectric)                       return 0.50f;
    if (mIsDieselTruck)                    return 0.65f;
    if (mIsRallyCar)                       return 0.85f;
    if (strcmp(cid, "dunebuggy") == 0)     return 0.95f;
    if (strcmp(cid, "truck") == 0)         return 0.35f;
    if (strcmp(cid, "minibike") == 0)      return 1.20f;
    if (strcmp(cid, "bigfinger") == 0)     return 0.50f;
    if (strcmp(cid, "dragster") == 0)      return 2.75f;
    return 1.0f;
}

float PlayerCar::GetFuelDrainFactor() const {
    if (!mConfig) return 1.0f;
    const char* cid = mConfig->id;
    // Exact 1:1 PlayerCar vtable[20] fuel drain factor called in GameLayer::update (0x7f4cd: mFuel -= dt * 2.5 * vt[20]())
    if (strcmp(cid, "tractor") == 0)     return 1.20f - 0.70f * (float)(mTireLevel - 1) / 19.0f;
    if (strcmp(cid, "hippievan") == 0)   return (1.50f - 1.05f * (float)mAWDLevel / 20.0f) * mHippieBoostMult;
    if (strcmp(cid, "touristbus") == 0)  return 1.50f - 1.10f * (float)mAWDLevel / 26.0f;
    if (strcmp(cid, "onewheeler") == 0)  return 1.50f - 1.20f * (float)mAWDLevel / 26.0f;
    if (strcmp(cid, "screwfinger") == 0) return 1.54f - 0.90f * (float)mAWDLevel / 21.0f;
    if (mIsPoliceCar)                    return 1.50f - 1.10f * (float)mAWDLevel / 26.0f;
    if (mIsAmbulance)                    return 1.50f - 0.92f * (float)mAWDLevel / 25.0f;
    if (mIsElectric)                     return 1.00f - 0.35f * (float)mSuspensionLevel / 21.0f;
    if (mIsDieselTruck)                  return 1.50f - 0.90f * (float)mAWDLevel / 21.0f;
    if (strcmp(cid, "dunebuggy") == 0)   return 1.65f - 0.90f * (float)mAWDLevel / 21.0f;
    if (strcmp(cid, "truck") == 0)       return 1.50f - 1.10f * (float)mAWDLevel / 26.0f;
    if (strcmp(cid, "minibike") == 0)    return 1.20f - 0.03f * (float)mAWDLevel;
    if (strcmp(cid, "bigfinger") == 0)   return 1.65f - 0.90f * (float)mAWDLevel / 21.0f;
    if (strcmp(cid, "dragster") == 0)    return 1.40f - 0.70f * (float)(mTireLevel - 1) / 19.0f;
    // jeep, motocross, monster_truck, race_car, quadbike, rallycar -> default 0xc3196 (1.0f)
    return 1.0f;
}

void PlayerCar::Update(float dt) {
    ProcessPendingImpact();
    UpdatePoliceParts(dt);
    UpdateAmbulanceParts(dt);
    UpdateElectricParts(dt);
    UpdateHippieParts(dt);
    UpdateHippieTires(dt);

    if ((mIsPoliceCar || mIsAmbulance) && mSirenActive && !mIsDead && IsEmergencyLampIntact()) {
        mPoliceLightPhase += (mPoliceLightDirPos ? 11.6f : -11.6f) * dt;
        if (mPoliceLightPhase > 1.0f) {
            mPoliceLightDirPos = false;
        } else if (mPoliceLightPhase < -1.0f) {
            mPoliceLightDirPos = true;
        }
    } else if (!mSirenActive || mIsDead) {
        mPoliceLightPhase = 0.0f;
    }

    // Update detached breakable sprites (Box2D debris pool slots or ballistic fallback)
    float detachGravY = mWorld ? mWorld->GetGravity().y : -10.0f;
    for (int i = 0; i < mPartCount; ++i) {
        if (mParts[i].detached) {
            if (mParts[i].debrisSlot < 0) {
                mParts[i].worldVel.y += detachGravY * dt;
                mParts[i].worldPos += dt * mParts[i].worldVel;
                mParts[i].angle += mParts[i].angularVel * dt;
            }
        }
    }

    if (mTractorExhaustJoint && mWorld) {
        float ang = mTractorExhaustJoint->GetJointAngle();
        if (ang < -0.30f || ang > 0.30f) {
            mWorld->DestroyJoint(mTractorExhaustJoint);
            mTractorExhaustJoint = NULL;
            AudioEngine::PlaySFX(SFX_CRASH);
        } else {
            float lo = mTractorExhaustJoint->GetLowerLimit();
            float hi = mTractorExhaustJoint->GetUpperLimit();
            if (ang < 0.0f) lo = fminf(lo, ang);
            else hi = fmaxf(hi, ang);
            mTractorExhaustJoint->SetLimits(lo, hi);
        }
    }

    // Special animations & vehicle-specific dynamics
    mSpecialAnimPhase += dt * (4.0f + 16.0f * mEngineRev);
    if (!mHasBox2DAntenna && mConfig && strcmp(mConfig->id, "jeep") == 0 && mChassis) {
        b2Vec2 curV = mChassis->GetLinearVelocity();
        b2Vec2 worldAcc = (dt > 1e-4f) ? (1.0f / dt) * (curV - mPrevAntennaVel) : b2Vec2(0.0f, 0.0f);
        mPrevAntennaVel = curV;
        float cAng = mChassis->GetAngle();
        b2Rot cRot(cAng);
        b2Vec2 localAcc = b2MulT(cRot, worldAcc);
        mAntennaAccSmooth += (localAcc.x - mAntennaAccSmooth) * fminf(1.0f, dt * 12.0f);
        float gravY = mWorld ? mWorld->GetGravity().y : -10.0f;
        float gravTilt = sinf(cAng) * gravY * 0.45f; // tilts antenna slightly with slope
        float cAngVel = mChassis->GetAngularVelocity();
        for (int s = 0; s < 4; ++s) {
            float prevAng = (s == 0) ? 0.0f : mAntennaSegAng[s - 1];
            float prevVel = (s == 0) ? 0.0f : mAntennaSegVel[s - 1];
            float rel = mAntennaSegAng[s] - prevAng;
            float relVel = mAntennaSegVel[s] - prevVel;
            float weight = 0.65f + 0.35f * (float)s;
            float extDrive = clampf((-mAntennaAccSmooth * 1.15f - cAngVel * 2.2f + gravTilt) * weight, -28.0f, 28.0f);
            float kStiff = 58.0f - 8.0f * (float)s;
            float cDamp = 2.4f;
            float nextPull = (s < 3) ? ((mAntennaSegAng[s + 1] - mAntennaSegAng[s]) * 24.0f) : 0.0f;
            float acc = -kStiff * rel - cDamp * relVel + nextPull + extDrive;
            mAntennaSegVel[s] += acc * dt;
            float nextAng = mAntennaSegAng[s] + mAntennaSegVel[s] * dt;
            float nextRel = nextAng - prevAng;
            if (nextRel > 0.32f) {
                nextAng = prevAng + 0.32f;
                if (mAntennaSegVel[s] > prevVel) mAntennaSegVel[s] = prevVel;
            } else if (nextRel < -0.32f) {
                nextAng = prevAng - 0.32f;
                if (mAntennaSegVel[s] < prevVel) mAntennaSegVel[s] = prevVel;
            }
            mAntennaSegAng[s] = nextAng;
        }
    }
    mDriver.Update(dt, mThrottleActive && !mOutOfFuel, mBrakeActive && !mOutOfFuel, mTerrain);

    if (mIsDead) {
        mEngineRev = 0.0f;
        if (mRearJoint) mRearJoint->EnableMotor(false);
        if (mFrontJoint) mFrontJoint->EnableMotor(false);
        for (int i = 0; i < mExtraWheelCount; ++i) {
            if (mExtraJoints[i]) mExtraJoints[i]->EnableMotor(false);
        }
        return;
    }

    // 1. Original mTurbo ramp (libgame.so [esi+0xf4])
    if (mIsElectric) {
        int frontEngLvl = (mAWDLevel > 18) ? 18 : ((mAWDLevel < 0) ? 0 : mAWDLevel);
        const float maxBoost = 5.0f;
        int rateLvl = (frontEngLvl > 1) ? (frontEngLvl - 1) : 0;
        float boostRate = 0.8f * powf(1.08f, (float)rateLvl);
        if (!mElectricFlashActive && !mElectricCooldownActive) {
            if (mElectricBoost >= maxBoost) {
                mElectricGlowPhase += dt;
                int a = (int)(245.0f + 10.0f * sinf(20.0f * mElectricGlowPhase));
                if (a < 0) a = 0;
                if (a > 255) a = 255;
                mElectricGlowAlpha = a;
            } else {
                mElectricGlowPhase = 0.0f;
                int a = (int)(50.0f * mElectricBoost);
                if (a < 0) a = 0;
                if (a > 255) a = 255;
                mElectricGlowAlpha = a;
            }
        } else {
            mElectricGlowAlpha = 0;
        }

        if (mThrottleActive && !mOutOfFuel && !mElectricOverheated && !mElectricCooldownActive) {
            mElectricGasOffTimer = 0.0f;
            mElectricBoost = clampf(mElectricBoost + ((0.75f * mElectricBoost + 0.35f) * boostRate) * dt, 0.0f, maxBoost);
            if (mElectricBoost >= maxBoost) {
                mElectricOverheatTimer += dt * 1.6f;
                if (mElectricOverheatTimer >= 5.0f) {
                    int triggerAlpha = (int)(245.0f + 10.0f * sinf(20.0f * mElectricGlowPhase));
                    if (triggerAlpha < 0) triggerAlpha = 0;
                    if (triggerAlpha > 255) triggerAlpha = 255;
                    mElectricBoost = 0.0f;
                    mElectricOverheatTimer = 0.0f;
                    if (!mElectricOverheated) {
                        mElectricOverheatSfxPending = true;
                    }
                    mElectricOverheated = true;
                    mElectricFlashActive = true;
                    mElectricFlashTimer = 0.0f;
                    mElectricFlashScale = 2.0f;
                    mElectricFlashAlpha = (float)triggerAlpha;
                    mElectricCooldownActive = true;
                    mElectricCooldownTimer = 0.0f;
                    mElectricGlowAlpha = 0;
                }
            }
        } else {
            mElectricGasOffTimer += dt;
            float decayRate = (mElectricGasOffTimer < 0.35f) ? 1.2f : 2.8f;
            mElectricBoost = clampf(mElectricBoost - decayRate * dt, 0.0f, maxBoost);
            mElectricOverheatTimer = clampf(mElectricOverheatTimer - dt * 2.0f, 0.0f, 5.0f);
        }

        if (mElectricFlashActive) {
            mElectricFlashTimer += dt;
            mElectricFlashScale += 150.0f * dt;
            mElectricFlashAlpha -= 1200.0f * dt;
            if (mElectricFlashTimer >= 0.2f || mElectricFlashAlpha <= 0.0f) {
                mElectricFlashActive = false;
                mElectricFlashTimer = 0.0f;
                mElectricFlashAlpha = 0.0f;
            }
        }
        if (mElectricCooldownActive) {
            mElectricCooldownTimer += dt;
            if (mElectricCooldownTimer >= 5.0f) {
                mElectricCooldownActive = false;
                mElectricCooldownTimer = 0.0f;
                mElectricOverheated = false;
            }
        }
    } else if (mIsPoliceCar) {
        int engLvl = (mEngineLevel > 15) ? 15 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        float maxPolTurbo = 0.5f * powf(1.15f, (float)engLvl);
        int rateLvl = (engLvl > 1) ? (engLvl - 1) : 0;
        float polTurboRate = 0.3f * powf(1.10f, (float)rateLvl);
        if (mThrottleActive && !mOutOfFuel) {
            mPoliceTurbo = clampf(mPoliceTurbo + (0.75f * mPoliceTurbo + 0.35f) * polTurboRate * dt, 0.0f, maxPolTurbo);
        } else {
            mPoliceTurbo = clampf(mPoliceTurbo - (0.05f + 1.45f * mPoliceTurbo) * dt, 0.0f, maxPolTurbo);
        }
    } else if (mIsDieselTruck) {
        int engLvl = (mEngineLevel > 15) ? 15 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        float maxDieselTurbo = 0.5f * powf(1.15f, (float)engLvl);
        float dieselTurboRate = 0.5f * powf(1.10f, (float)engLvl);
        if (mDieselEngineActive && !mOutOfFuel && !mIsDead) {
            mDieselTurbo = clampf(mDieselTurbo + (0.35f + 0.75f * mDieselTurbo) * dieselTurboRate * dt, 0.0f, maxDieselTurbo);
        } else {
            mDieselTurbo = clampf(mDieselTurbo - (0.75f * mDieselTurbo + 0.01f) * dt, 0.0f, maxDieselTurbo);
        }
    } else if (mIsRallyCar) {
        int engLvl = (mEngineLevel > 13) ? 13 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        float accelCap = 0.5f * powf(1.15f, (float)engLvl);
        float buildRate = 2.5f * powf(1.10f, (float)engLvl);
        if (mRallyEngineActive && !mOutOfFuel && !mIsDead) {
            mRallyBoost = clampf(mRallyBoost + (0.35f + 0.75f * mRallyBoost) * buildRate * dt, 0.0f, accelCap);
        } else {
            mRallyBoost = clampf(mRallyBoost - (1.0f + 4.0f * mRallyBoost) * dt, 0.0f, accelCap);
        }
    }

    // 2. Air time and contacts check (hoverGrounded excludes flat hovercraft glide from free AIR TIME coins - BUG-046)
    bool singleWheel = mConfig && fabsf(mConfig->front_wheel_offset[0] - mConfig->rear_wheel_offset[0]) < 0.05f;
    bool chassisOnGround = false;
    if (mChassis) {
        for (b2ContactEdge* ce = mChassis->GetContactList(); ce; ce = ce->next) {
            if (IsGroundContact(ce, mChassis)) { chassisOnGround = true; break; }
        }
    }
    if (!mIsDead) {
        mRaceTime += dt;
    }
    bool inAir = IsInAir();
    if (inAir && !chassisOnGround) {
        mAirFrames++;
    } else {
        mAirFrames = 0;
    }
    if (inAir) {
        mAirTime += dt;
        // Exact libgame_x86.so @ 0x7f6b9..0x7f920: live AIR TIME ticks every 0.2s after 0.75s (once raceTime >= 3.0s)
        const float thr = (Config::Physics.air_time_threshold > 0.0f) ? Config::Physics.air_time_threshold : 0.75f;
        if (!mIsDead && mRaceTime >= 3.0f && mAirTime >= thr) {
            int step = (int)floorf((mAirTime - thr) * 5.0f + 1.0f);
            if (step > mLastAirTimeStep) {
                for (int s = mLastAirTimeStep + 1; s <= step; ++s) {
                    int add = 25;
                    int tier = 1;
                    if (s >= 9) { add = 500; tier = 3; }
                    else if (s >= 5) { add = 100; tier = 2; }
                    mAirTimeJumpBonus += add;
                    mPendingAirTimeBonus += add;
                    mPendingAirTimeTier = tier;
                    mPendingAirTimeTotal = mAirTimeJumpBonus;
                    mPendingAirTimeSeconds = mAirTime;
                }
                if (mLastAirTimeStep == 0) {
                    mPendingAirTimeNewJump = true;
                }
                mLastAirTimeStep = step;
            }
        }
    } else {
        mAirTime = 0.0f;
        mLastAirTimeStep = 0;
        mAirTimeJumpBonus = 0;
        mAirRotation = 0.0f;
    }
    mPrevInAir = inAir;

    // Track flips in air (and continue tracking tumbling rotation after mIsDead for NECK FLIP @ 0xc6966..0xc6973)
    float angle = mChassis->GetAngle();
    if (mAirTime > 0.08f || mIsDead) {
        float deltaAngle = angle - mLastAngle;
        while (deltaAngle > 3.14159265f)  deltaAngle -= 6.2831853f;
        while (deltaAngle < -3.14159265f) deltaAngle += 6.2831853f;

        mAirRotation += deltaAngle;

        // Backflip (counter-clockwise in Box2D, positive rotation)
        if (mAirRotation >= 6.2831853f * 0.92f) {
            mFlipsCount++;
            mAirRotation -= 6.2831853f;
        }
        // Frontflip (clockwise in Box2D, negative rotation)
        else if (mAirRotation <= -6.2831853f * 0.92f) {
            mFlipsCount--;
            mAirRotation += 6.2831853f;
        }
    }
    mLastAngle = angle;

    // WHEELIE bonus removed: [NOT FOUND IN BINARY] in libgame_x86.so v1.30.0
    mWheelieTime = 0.0f;
    mPendingWheelieBonus = 0;
    mPendingWheelieTime = 0.0f;

    // 3. 1:1 Motor & Wheel Physics Actuation (aligned with libgame.so v1.30.0)
    const int eng1  = (mEngineLevel < 1) ? 1 : mEngineLevel;
    const int tire1 = (mTireLevel < 1)   ? 1 : mTireLevel;
    const int awd1  = (mAWDLevel < 1)    ? 1 : mAWDLevel;
    float maxSpeed = (mConfig && strcmp(mConfig->id, "screwfinger") == 0)
        ? (27.249f * powf(1.048706f, (float)eng1) - 0.60f * (float)(tire1 - 1))
        : (mConfig->base_motor_speed * powf(mConfig->upg_mult_engine, (float)eng1));
    float engineTorque = mConfig->base_motor_torque;
    float awdFactor = (mConfig->fourth_upgrade_type == 0) ? clampf((float)(awd1 - 1) / 18.0f, 0.0f, 0.50f) : 0.50f;
    bool isTractorVeh = (mConfig && strcmp(mConfig->id, "tractor") == 0);
    bool isHippieVeh  = (mConfig && strcmp(mConfig->id, "hippievan") == 0);
    bool isTouristBusVeh = (mConfig && strcmp(mConfig->id, "touristbus") == 0);
    bool isOneWheelerVeh = (mConfig && strcmp(mConfig->id, "onewheeler") == 0);
    // Raw mBoost ([esi+0xf4]) per libgame_x86.so (already clamped to [0, maxB] in Update)
    float rawBoost = mHudBoost;
    float airTorque = GetAirPitchTorque();

    bool isMotocrossVeh = (mConfig && strcmp(mConfig->id, "motocross") == 0);
    bool isQuadVeh = (mConfig && strcmp(mConfig->id, "quadbike") == 0);
    bool isBikeQuad = isMotocrossVeh || isQuadVeh;
    if (mIsPoliceCar) {
        int engLvl = (eng1 > 15) ? 15 : eng1;
        maxSpeed = 21.0f * powf(1.05f, (float)engLvl);
        engineTorque = 20.0f;
        if (mThrottleActive && !mOutOfFuel) {
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(maxSpeed - wFront, 0.0f, 1.0f);
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            float rearTrq = engineTorque * 0.5f * rearRatio * (0.25f + 2.0f * mPoliceTurbo) * airMult;
            float frontTrq = engineTorque * 0.5f * frontRatio * (0.50f + 2.0f * mPoliceTurbo) * airMult;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTrq);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) {
                mFrontJoint->SetMotorSpeed(-maxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTrq);
                mFrontJoint->EnableMotor(true);
            }
            if (mAirFrames > 5 && mChassis) {
                float airScale = clampf(1.0f - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
                mChassis->ApplyTorque(100.0f * airScale, true);
            }
        } else if (mBrakeActive && !mOutOfFuel) {
            float vx = mChassis->GetLinearVelocity().x;
            if (vx > 2.5f) {
                float brkTrq = (mAirFrames <= 5) ? 20.0f : 1.0f;
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->SetMaxMotorTorque(brkTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brkTrq);
                    mFrontJoint->EnableMotor(true);
                }
            } else {
                float wRear = fabsf(mRearWheel->GetAngularVelocity());
                float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
                float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
                float frontRatio = powf(clampf(maxSpeed - wFront, 0.0f, 1.0f), 4.05f);
                float rearTrq = engineTorque * 0.5f * rearRatio * (0.3f + 0.7f * mPoliceTurbo);
                float frontTrq = engineTorque * 0.5f * frontRatio * (0.5f + 0.5f * mPoliceTurbo);
                mRearJoint->SetMotorSpeed(maxSpeed);
                mRearJoint->SetMaxMotorTorque(rearTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(maxSpeed);
                    mFrontJoint->SetMaxMotorTorque(frontTrq);
                    mFrontJoint->EnableMotor(true);
                }
            }
            if (mAirFrames > 4 && mChassis) {
                float airScale = clampf(-1.0f - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(100.0f * airScale, true);
            }
        } else {
            mRearJoint->EnableMotor(false);
            if (mFrontJoint) {
                mFrontJoint->EnableMotor(false);
            }
        }
    } else if (mIsAmbulance) {
        int engLvl = (eng1 > 16) ? 16 : eng1;
        maxSpeed = 23.0f * powf(1.046f, (float)engLvl);
        engineTorque = 22.0f;
        if (mThrottleActive && !mOutOfFuel) {
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(maxSpeed - wFront, 0.0f, 1.0f);
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            float rearTrq = engineTorque * 0.5f * rearRatio * (0.25f + 2.0f * rawBoost) * airMult;
            float frontTrq = engineTorque * 0.5f * frontRatio * (0.50f + 2.0f * rawBoost) * airMult;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTrq);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) {
                mFrontJoint->SetMotorSpeed(-maxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTrq);
                mFrontJoint->EnableMotor(true);
            }
            if (mAirFrames > 5 && mChassis) {
                float airScale = clampf(1.0f - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
                mChassis->ApplyTorque(90.0f * airScale, true);
            }
        } else if (mBrakeActive && !mOutOfFuel) {
            float vx = mChassis->GetLinearVelocity().x;
            if (vx > 2.5f) {
                float brkTrq = (mAirFrames <= 5) ? 20.0f : 1.0f;
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->SetMaxMotorTorque(brkTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brkTrq);
                    mFrontJoint->EnableMotor(true);
                }
            } else {
                float wRear = fabsf(mRearWheel->GetAngularVelocity());
                float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
                float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
                float frontRatio = powf(clampf(maxSpeed - wFront, 0.0f, 1.0f), 4.05f);
                float rearTrq = engineTorque * 0.5f * rearRatio * (0.30f + 0.70f * rawBoost);
                float frontTrq = engineTorque * 0.5f * frontRatio * (0.50f + 0.50f * rawBoost);
                mRearJoint->SetMotorSpeed(maxSpeed);
                mRearJoint->SetMaxMotorTorque(rearTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(maxSpeed);
                    mFrontJoint->SetMaxMotorTorque(frontTrq);
                    mFrontJoint->EnableMotor(true);
                }
            }
            if (mAirFrames > 5 && mChassis) {
                float airScale = clampf(-1.0f - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(90.0f * airScale, true);
            }
        } else {
            mRearJoint->EnableMotor(false);
            if (mFrontJoint) {
                mFrontJoint->EnableMotor(false);
            }
        }
    } else if (mIsDieselTruck) {
        int engLvl = (eng1 > 15) ? 15 : eng1;
        maxSpeed = 17.0f * powf(1.05f, (float)engLvl);
        engineTorque = 20.0f;
        if (mThrottleActive && !mOutOfFuel) {
            mDieselEngineActive = true;
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(maxSpeed - wFront, 0.0f, 1.0f);
            float airMult = (mAirFrames > 0) ? 0.25f : 1.0f;
            float turboMult = 0.5f + 1.35f * mDieselTurbo;
            float rearTrq = engineTorque * 0.5f * rearRatio * turboMult * airMult;
            float frontTrq = engineTorque * 0.5f * frontRatio * turboMult * airMult;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTrq);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) {
                mFrontJoint->SetMotorSpeed(-maxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTrq);
                mFrontJoint->EnableMotor(true);
            }
            if (mAirFrames > 5 && mChassis) {
                float airScale = clampf(1.0f - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
                mChassis->ApplyTorque(45.0f * airScale, true);
            }
        } else if (mBrakeActive && !mOutOfFuel) {
            if (mAirFrames > 0 && mChassis) {
                float airScale = clampf(-1.0f - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(45.0f * airScale, true);
            }
            float vx = mChassis->GetLinearVelocity().x;
            if (vx > 2.5f) {
                mDieselEngineActive = false;
                float brkTrq = (mAirFrames <= 5) ? 20.0f : 1.0f;
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->SetMaxMotorTorque(brkTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brkTrq);
                    mFrontJoint->EnableMotor(true);
                }
            } else {
                mDieselEngineActive = true;
                float wRear = fabsf(mRearWheel->GetAngularVelocity());
                float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
                float rearRatio = powf(clampf(maxSpeed - wRear, 0.0f, 1.0f), 4.05f);
                float frontRatio = powf(clampf(maxSpeed - wFront, 0.0f, 1.0f), 4.05f);
                float revTurboMult = 0.5f + 0.5f * mDieselTurbo;
                float rearTrq = engineTorque * 0.5f * rearRatio * revTurboMult;
                float frontTrq = engineTorque * 0.5f * frontRatio * revTurboMult;
                mRearJoint->SetMotorSpeed(maxSpeed);
                mRearJoint->SetMaxMotorTorque(rearTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(maxSpeed);
                    mFrontJoint->SetMaxMotorTorque(frontTrq);
                    mFrontJoint->EnableMotor(true);
                }
            }
        } else {
            mDieselEngineActive = false;
            mRearJoint->EnableMotor(false);
            if (mFrontJoint) {
                mFrontJoint->EnableMotor(false);
            }
        }
    } else if (mIsRallyCar) {
        int engLvl = (eng1 > 13) ? 13 : eng1;
        maxSpeed = 33.0f * powf(1.05f, (float)engLvl);
        engineTorque = 20.0f;
        if (mThrottleActive && !mOutOfFuel) {
            mRallyEngineActive = true;
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(maxSpeed - wFront, 0.0f, 1.0f);
            float airMult = (mAirFrames > 0) ? 0.25f : 1.0f;
            float boostMult = (mRallyBoost + 0.5f) * airMult;
            float rearTrq = engineTorque * 0.5f * rearRatio * boostMult;
            float frontTrq = engineTorque * 0.5f * frontRatio * boostMult;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTrq);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) {
                mFrontJoint->SetMotorSpeed(-maxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTrq);
                mFrontJoint->EnableMotor(true);
            }
            if (mAirFrames > 5 && mChassis) {
                float airScale = clampf(1.0f - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
                mChassis->ApplyTorque(30.0f * airScale, true);
            }
        } else if (mBrakeActive && !mOutOfFuel) {
            if (mAirFrames > 0 && mChassis) {
                float airScale = clampf(-1.0f - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(30.0f * airScale, true);
            }
            float vx = mChassis->GetLinearVelocity().x;
            if (vx > 2.5f) {
                mRallyEngineActive = false;
                float brkTrq = (mAirFrames <= 5) ? 20.0f : 1.0f;
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->SetMaxMotorTorque(brkTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brkTrq);
                    mFrontJoint->EnableMotor(true);
                }
            } else {
                mRallyEngineActive = true;
                float wRear = fabsf(mRearWheel->GetAngularVelocity());
                float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
                float rearRatio = powf(clampf(maxSpeed - wRear, 0.0f, 1.0f), 4.05f);
                float frontRatio = powf(clampf(maxSpeed - wFront, 0.0f, 1.0f), 4.05f);
                float revBoostMult = 0.5f + 0.5f * mRallyBoost;
                float rearTrq = engineTorque * 0.5f * rearRatio * revBoostMult;
                float frontTrq = engineTorque * 0.5f * frontRatio * revBoostMult;
                mRearJoint->SetMotorSpeed(maxSpeed);
                mRearJoint->SetMaxMotorTorque(rearTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(maxSpeed);
                    mFrontJoint->SetMaxMotorTorque(frontTrq);
                    mFrontJoint->EnableMotor(true);
                }
            }
        } else {
            mRallyEngineActive = false;
            mRearJoint->EnableMotor(false);
            if (mFrontJoint) {
                mFrontJoint->EnableMotor(false);
            }
        }
    } else if (mIsElectric) {
        int rearEngLvl = (eng1 > 18) ? 18 : eng1;
        int frontEngLvl = (awd1 > 18) ? 18 : awd1;
        int tiresLvl = (tire1 > 16) ? 16 : tire1;
        float tNorm = clampf(1.0f - (float)tiresLvl / 18.0f, 0.0f, 1.0f);
        float tireBonus = 20.0f * (1.0f - cosf(tNorm * 1.5707963268f));
        float rearMaxSpeed = 4.0f * powf(1.11f, (float)rearEngLvl) + tireBonus;
        float frontMaxSpeed = 4.0f * powf(1.11f, (float)frontEngLvl) + tireBonus;
        maxSpeed = (rearMaxSpeed > frontMaxSpeed) ? rearMaxSpeed : frontMaxSpeed;
        engineTorque = 50.0f;
        if (mThrottleActive && !mOutOfFuel) {
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(rearMaxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(frontMaxSpeed - wFront, 0.0f, 1.0f);
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            float rearTrq = engineTorque * 0.5f * rearRatio * (0.5f + mElectricBoost) * airMult;
            float frontTrq = engineTorque * 0.5f * frontRatio * (0.5f + mElectricBoost) * airMult;
            mRearJoint->SetMotorSpeed(-rearMaxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTrq);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) {
                mFrontJoint->SetMotorSpeed(-frontMaxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTrq);
                mFrontJoint->EnableMotor(true);
            }
            if (mAirFrames <= 5 && mElectricBoost >= 5.0f && mChassis) {
                float cAng = mChassis->GetAngle();
                b2Vec2 fwd(cosf(cAng), sinf(cAng));
                mChassis->ApplyForceToCenter(10.0f * fwd, true);
            }
            if (mAirFrames > 5 && mChassis) {
                float airScale = clampf((float)(mAirFrames - 5) * 0.0625f, 0.0f, 1.0f) *
                                 clampf(1.0f - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
                mChassis->ApplyTorque(210.0f * airScale, true);
            }
        } else if (mBrakeActive && !mOutOfFuel) {
            float vx = mChassis->GetLinearVelocity().x;
            if (vx > 2.5f) {
                float brkTrq = (mAirFrames <= 5) ? 50.0f : 2.5f;
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->SetMaxMotorTorque(brkTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brkTrq);
                    mFrontJoint->EnableMotor(true);
                }
            } else {
                float wRear = fabsf(mRearWheel->GetAngularVelocity());
                float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
                float rearRatio = powf(clampf(rearMaxSpeed - wRear, 0.0f, 1.0f), 4.05f);
                float frontRatio = powf(clampf(frontMaxSpeed - wFront, 0.0f, 1.0f), 4.05f);
                float rearTrq = engineTorque * 0.25f * rearRatio;
                float frontTrq = engineTorque * 0.25f * frontRatio;
                mRearJoint->SetMotorSpeed(rearMaxSpeed);
                mRearJoint->SetMaxMotorTorque(rearTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(frontMaxSpeed);
                    mFrontJoint->SetMaxMotorTorque(frontTrq);
                    mFrontJoint->EnableMotor(true);
                }
            }
            if (mAirFrames > 4 && mChassis) {
                float airScale = clampf((float)(mAirFrames - 4) * 0.0625f, 0.0f, 1.0f) *
                                 clampf(-1.0f - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(210.0f * airScale, true);
            }
        } else {
            mRearJoint->EnableMotor(false);
            if (mFrontJoint) {
                mFrontJoint->EnableMotor(false);
            }
        }
    } else if (mThrottleActive && !mOutOfFuel) {
        if (isBikeQuad) {
            float rearOmega = fabsf(mRearWheel->GetAngularVelocity());
            float rearRatio = clampf(maxSpeed - rearOmega, 0.0f, 1.0f);
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            float rearTorque = engineTorque * rearRatio * (0.5f + rawBoost) * airMult;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTorque);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) {
                float frontOmega = fabsf(mFrontWheel->GetAngularVelocity());
                float frontRatio = clampf(maxSpeed - frontOmega, 0.0f, 1.0f);
                float frontTorque = (mConfig->drive_type == 2) ? (engineTorque * (0.5f + rawBoost) * awdFactor * frontRatio * airMult) : 0.0f;
                if (mConfig->drive_type == 2) {
                    mRearJoint->SetMaxMotorTorque(engineTorque * (0.5f + rawBoost) * (1.0f - awdFactor) * rearRatio * airMult);
                }
                mFrontJoint->SetMotorSpeed(-maxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTorque);
                mFrontJoint->EnableMotor(true);
            }
        } else if (isHippieVeh || isTouristBusVeh) {
            float hvBoostMult = isHippieVeh ? mHippieBoostMult : 1.0f;
            float hvMaxSpeed = maxSpeed * hvBoostMult;
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            if (mRearJoint && mRearWheel) {
                float rearOmega = fabsf(mRearWheel->GetAngularVelocity());
                float rearRatio = clampf(hvMaxSpeed - rearOmega, 0.0f, 1.0f);
                mRearJoint->SetMotorSpeed(-hvMaxSpeed);
                mRearJoint->SetMaxMotorTorque(engineTorque * hvBoostMult * 0.5f * (0.25f + 2.0f * rawBoost) * rearRatio * airMult);
                mRearJoint->EnableMotor(true);
            }
            if (mFrontJoint && mFrontWheel) {
                float frontOmega = fabsf(mFrontWheel->GetAngularVelocity());
                float frontRatio = clampf(hvMaxSpeed - frontOmega, 0.0f, 1.0f);
                mFrontJoint->SetMotorSpeed(-hvMaxSpeed);
                mFrontJoint->SetMaxMotorTorque(engineTorque * hvBoostMult * 0.5f * (0.50f + 2.0f * rawBoost) * frontRatio * airMult);
                mFrontJoint->EnableMotor(true);
            }
        } else if (strcmp(mConfig->id, "screwfinger") == 0 && mExtraWheelCount > 0) {
            // 1:1 libgame.so screwfinger::UpdateGas (0x1155ba):
            //   base = (1.0f - 0.50f) * 6.0f * ratio * (boost / maxBoost) * (boost + 0.5f)
            //   bias = 2.0f * ((k + 1) / 6.0f)
            //   if (mAirFrames > 0) torque *= 0.25f;
            int sfEng = (eng1 > 18) ? 18 : eng1;
            float sfMaxBoost = 0.87f * powf(1.14f, (float)sfEng);
            float sfBoostFrac = (sfMaxBoost > 1e-6f) ? (mHudBoost / sfMaxBoost) : 0.0f;
            float sfBoostTerm = 3.0f * sfBoostFrac * (mHudBoost + 0.5f);
            float sfAirMult = (mAirFrames > 0) ? 0.25f : 1.0f;

            float rearRatio = clampf(maxSpeed - fabsf(mRearWheel->GetAngularVelocity()), 0.0f, 1.0f);
            float rearTrq = (sfBoostTerm * rearRatio + 2.0f * (1.0f / 6.0f)) * sfAirMult;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTrq);
            mRearJoint->EnableMotor(true);
            for (int i = 0; i < mExtraWheelCount; ++i) {
                if (!mExtraJoints[i] || !mExtraWheels[i]) continue;
                float exRatio = clampf(maxSpeed - fabsf(mExtraWheels[i]->GetAngularVelocity()), 0.0f, 1.0f);
                float frac = (float)(i + 2) / 6.0f;
                float exTrq = (sfBoostTerm * exRatio + 2.0f * frac) * sfAirMult;
                mExtraJoints[i]->SetMotorSpeed(-maxSpeed);
                mExtraJoints[i]->SetMaxMotorTorque(exTrq);
                mExtraJoints[i]->EnableMotor(true);
            }
            if (mFrontJoint && mFrontWheel) {
                float frontRatio = clampf(maxSpeed - fabsf(mFrontWheel->GetAngularVelocity()), 0.0f, 1.0f);
                float frontTrq = (sfBoostTerm * frontRatio + 2.0f) * sfAirMult;
                mFrontJoint->SetMotorSpeed(-maxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTrq);
                mFrontJoint->EnableMotor(true);
            }
        } else if (isOneWheelerVeh) {
            // Exact 1:1 libgame_x86.so PlayerCarOneWheeler::UpdateGas (0x105f98):
            // Does NOT drive wheel motor directly; gyro/lean Update() (0x106b35) drives wheel when mAirFrames <= 9.
            mRearJoint->EnableMotor(false);
        } else if (singleWheel || !mFrontJoint) {
            float rearOmega = fabsf(mRearWheel->GetAngularVelocity());
            float rearRatio = clampf(maxSpeed - rearOmega, 0.0f, 1.0f);
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(0.5f * engineTorque * rearRatio * airMult);
            mRearJoint->EnableMotor(true);
        } else {
            // Standard 2-wheel cars (Jeep, MonsterTruck, RaceCar, Tractor): always set motorSpeed on both wheel joints
            // Exact 1:1 libgame_x86.so Dragster::accelerate (0xd8d0c..0xd8d53): airMult drops at mAirFrames > 0
            bool isDragsterCar = (strcmp(mConfig->id, "dragster") == 0);
            float airMult = isDragsterCar ? ((mAirFrames > 0) ? 0.25f : 1.0f)
                : ((mAirFrames > 5) ? ((strcmp(mConfig->id, "minibike") == 0) ? 0.20f : 0.25f) : 1.0f);
            float rearOmega = fabsf(mRearWheel->GetAngularVelocity());
            float frontOmega = fabsf(mFrontWheel->GetAngularVelocity());
            float rearRatio = clampf(maxSpeed - rearOmega, 0.0f, 1.0f);
            float frontMaxSpeed = isTractorVeh ? (maxSpeed * 2.31915f) : ((strcmp(mConfig->id, "dragster") == 0) ? (maxSpeed * (1.20f / 0.47f)) : maxSpeed);
            float frontRatio = clampf(frontMaxSpeed - frontOmega, 0.0f, 1.0f);
            float rearShare = (mConfig->drive_type == 2) ? (1.0f - awdFactor) : (mConfig->drive_type == 0 ? 1.0f : 0.0f);
            float frontShare = (mConfig->drive_type == 2) ? awdFactor : (mConfig->drive_type == 1 ? 1.0f : 0.0f);
            if (isTractorVeh) {
                rearShare = 0.50f;
                frontShare = 0.50f;
            } else if (strcmp(mConfig->id, "minibike") == 0) {
                rearShare = 0.60f;
                frontShare = 0.40f;
            } else if (strcmp(mConfig->id, "truck") == 0) {
                rearShare = 0.25f;
                frontShare = 0.50f;
            }
            float gasBoostMultRear = isTractorVeh ? (1.0f + rawBoost)
                : ((strcmp(mConfig->id, "truck") == 0) ? (0.50f + 2.0f * rawBoost)
                : ((strcmp(mConfig->id, "dragster") == 0) ? (1.0f + rawBoost) : (0.5f + rawBoost)));
            float gasBoostMultFront = gasBoostMultRear;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(engineTorque * gasBoostMultRear * rearShare * rearRatio * airMult);
            mRearJoint->EnableMotor(true);

            mFrontJoint->SetMotorSpeed(-frontMaxSpeed);
            mFrontJoint->SetMaxMotorTorque(engineTorque * gasBoostMultFront * frontShare * frontRatio * airMult);
            mFrontJoint->EnableMotor(true);
            for (int i = 0; i < mExtraWheelCount; ++i) {
                if (mExtraJoints[i] && mExtraWheels[i]) {
                    float exRatio = clampf(maxSpeed - fabsf(mExtraWheels[i]->GetAngularVelocity()), 0.0f, 1.0f);
                    mExtraJoints[i]->SetMotorSpeed(-maxSpeed);
                    mExtraJoints[i]->SetMaxMotorTorque(engineTorque * gasBoostMultRear * rearShare * exRatio * airMult);
                    mExtraJoints[i]->EnableMotor(true);
                }
            }
        }

        // Air control: exact libgame.so UpdateGas air pitch equations
        if (isBikeQuad && mChassis) {
            float airFactor = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
            float airControl = isMotocrossVeh ? (0.80f * powf(1.15f, (float)(awd1 - 1))) : 1.3992f;
            float targetOmega = airFactor * airControl;
            float err = clampf(targetOmega - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
            if (mAirFrames > 5) {
                mChassis->ApplyTorque(20.0f * targetOmega * err, true);
            }
        } else if (isOneWheelerVeh && mChassis) {
            // Exact 1:1 libgame_x86.so PlayerCarOneWheeler::UpdateGas (0x105fea..0x1060a4):
            // ramps smoothly over frames 20..30 (airFactor) & 5..20 (targetOmega ramp)
            if (mAirFrames > 20) {
                float airFactor = clampf(((float)mAirFrames - 20.0f) / 10.0f, 0.0f, 1.0f);
                float ramp = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
                float targetOmega = 5.0f * ramp;
                float err = clampf(targetOmega - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
                mChassis->ApplyTorque(-airFactor * targetOmega * 20.0f * err, true);
            }
        } else if (mAirFrames > 5 && mChassis) {
            float err = clampf(1.0f - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
            mChassis->ApplyTorque(airTorque * err, true);
        }
    } else if (mBrakeActive && !mOutOfFuel) {
        if (isOneWheelerVeh) {
            // Exact 1:1 libgame_x86.so PlayerCarOneWheeler::UpdateBrake (0x1060b8..0x10622d)
            float vx = mChassis->GetLinearVelocity().x;
            if (vx > 2.5f) {
                mRearJoint->SetMaxMotorTorque((mAirFrames <= 5) ? 10.0f : 0.5f);
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->EnableMotor(true);
            } else {
                mRearJoint->EnableMotor(false);
            }
            if (mChassis && mAirFrames > 10) {
                float ramp = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
                float targetOmega = -5.0f * ramp;
                float err = clampf(targetOmega - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(targetOmega * 20.0f * err, true);
            }
        } else if (isBikeQuad) {
            float forwardSpeed = mChassis->GetLinearVelocity().x;
            if (forwardSpeed > 2.5f) {
                float brkTrq = (mAirFrames <= 5) ? 20.0f : 1.0f;
                mRearJoint->SetMotorSpeed(0.0f);
                mRearJoint->SetMaxMotorTorque(brkTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brkTrq);
                    mFrontJoint->EnableMotor(true);
                }
            } else {
                float rearOmega = fabsf(mRearWheel->GetAngularVelocity());
                float rearRatio = powf(clampf(maxSpeed - rearOmega, 0.0f, 1.0f), 4.05f);
                float revTrq = engineTorque * (0.5f + 0.5f * rawBoost) * rearRatio;
                mRearJoint->SetMotorSpeed(maxSpeed);
                mRearJoint->SetMaxMotorTorque(revTrq * ((mConfig->drive_type == 2) ? (1.0f - awdFactor) : 1.0f));
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) {
                    float frontOmega = fabsf(mFrontWheel->GetAngularVelocity());
                    float frontRatio = powf(clampf(maxSpeed - frontOmega, 0.0f, 1.0f), 4.05f);
                    mFrontJoint->SetMotorSpeed(maxSpeed);
                    mFrontJoint->SetMaxMotorTorque(revTrq * ((mConfig->drive_type == 2) ? awdFactor * (frontRatio / (rearRatio + 1e-6f)) : 0.0f));
                    mFrontJoint->EnableMotor(true);
                }
            }
            if (mAirFrames > 5 && mChassis) {
                float airFactor = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
                float airControl = isMotocrossVeh ? (0.80f * powf(1.15f, (float)(awd1 - 1))) : 1.3992f;
                float targetOmega = airFactor * airControl;
                float err = clampf(-targetOmega - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(20.0f * targetOmega * err, true);
            }
        } else {
            float forwardSpeed = mChassis->GetLinearVelocity().x;
            if (forwardSpeed > 2.5f) {
                float brakeTorque = (mAirFrames <= 5) ? 20.0f : 1.0f;
                if (strcmp(mConfig->id, "screwfinger") == 0 && mExtraWheelCount > 0) {
                    // 1:1 libgame.so screwfinger::UpdateBrake (0x115454)
                    mRearJoint->SetMotorSpeed(0.0f);
                    mRearJoint->SetMaxMotorTorque((brakeTorque + 2.0f * (1.0f / 6.0f)) * 0.5f);
                    mRearJoint->EnableMotor(true);
                    for (int i = 0; i < mExtraWheelCount; ++i) {
                        if (mExtraJoints[i]) {
                            float frac = (float)(i + 2) / 6.0f;
                            mExtraJoints[i]->SetMotorSpeed(0.0f);
                            mExtraJoints[i]->SetMaxMotorTorque((brakeTorque + 2.0f * frac) * 0.5f);
                            mExtraJoints[i]->EnableMotor(true);
                        }
                    }
                    if (mFrontJoint) {
                        mFrontJoint->SetMotorSpeed(0.0f);
                        mFrontJoint->SetMaxMotorTorque((brakeTorque + 2.0f) * 0.5f);
                        mFrontJoint->EnableMotor(true);
                    }
                } else {
                    if (mRearJoint) {
                        mRearJoint->SetMotorSpeed(0.0f);
                        mRearJoint->SetMaxMotorTorque(brakeTorque);
                        mRearJoint->EnableMotor(true);
                    }
                    for (int i = 0; i < mExtraWheelCount; ++i) {
                        if (mExtraJoints[i]) {
                            mExtraJoints[i]->SetMotorSpeed(0.0f);
                            mExtraJoints[i]->SetMaxMotorTorque(brakeTorque);
                            mExtraJoints[i]->EnableMotor(true);
                        }
                    }
                    if (mFrontJoint) {
                        mFrontJoint->SetMotorSpeed(0.0f);
                        mFrontJoint->SetMaxMotorTorque(brakeTorque);
                        mFrontJoint->EnableMotor(true);
                    }
                }
            } else {
                float rearOmega = mRearWheel ? fabsf(mRearWheel->GetAngularVelocity()) : 0.0f;
                float rearRatio = powf(clampf(maxSpeed - rearOmega, 0.0f, 1.0f), 4.05f);
                if (isHippieVeh || isTouristBusVeh) {
                    if (mRearJoint && mRearWheel) {
                        mRearJoint->SetMotorSpeed(maxSpeed);
                        mRearJoint->SetMaxMotorTorque(engineTorque * 0.5f * (0.30f + 0.70f * rawBoost) * rearRatio);
                        mRearJoint->EnableMotor(true);
                    }
                    if (mFrontJoint && mFrontWheel) {
                        float frontOmega = fabsf(mFrontWheel->GetAngularVelocity());
                        float frontRatio = powf(clampf(maxSpeed - frontOmega, 0.0f, 1.0f), 4.05f);
                        mFrontJoint->SetMotorSpeed(maxSpeed);
                        mFrontJoint->SetMaxMotorTorque(engineTorque * 0.5f * (0.50f + 0.50f * rawBoost) * frontRatio);
                        mFrontJoint->EnableMotor(true);
                    }
                } else if (strcmp(mConfig->id, "screwfinger") == 0 && mExtraWheelCount > 0) {
                    // 1:1 libgame.so ScrewFinger 6-roller reverse torque ramp: 0.75f + (k+1)/6
                    mRearJoint->SetMotorSpeed(maxSpeed);
                    mRearJoint->SetMaxMotorTorque((0.75f + 1.0f / 6.0f) * rearRatio);
                    mRearJoint->EnableMotor(true);
                    for (int i = 0; i < mExtraWheelCount; ++i) {
                        if (mExtraJoints[i] && mExtraWheels[i]) {
                            float exRatio = powf(clampf(maxSpeed - fabsf(mExtraWheels[i]->GetAngularVelocity()), 0.0f, 1.0f), 4.05f);
                            mExtraJoints[i]->SetMotorSpeed(maxSpeed);
                            mExtraJoints[i]->SetMaxMotorTorque((0.75f + (float)(i + 2) / 6.0f) * exRatio);
                            mExtraJoints[i]->EnableMotor(true);
                        }
                    }
                    if (mFrontJoint && mFrontWheel) {
                        float frontRatio = powf(clampf(maxSpeed - fabsf(mFrontWheel->GetAngularVelocity()), 0.0f, 1.0f), 4.05f);
                        mFrontJoint->SetMotorSpeed(maxSpeed);
                        mFrontJoint->SetMaxMotorTorque(1.75f * frontRatio);
                        mFrontJoint->EnableMotor(true);
                    }
                } else if (singleWheel || !mFrontJoint) {
                    mRearJoint->SetMotorSpeed(maxSpeed);
                    mRearJoint->SetMaxMotorTorque(engineTorque * 0.5f * rearRatio);
                    mRearJoint->EnableMotor(true);
                } else {
                    float frontMaxSpeed = isTractorVeh ? (maxSpeed * 2.31915f) : ((strcmp(mConfig->id, "dragster") == 0) ? (maxSpeed * (1.20f / 0.47f)) : maxSpeed);
                    float frontOmega = fabsf(mFrontWheel->GetAngularVelocity());
                    float frontRatio = powf(clampf(frontMaxSpeed - frontOmega, 0.0f, 1.0f), 4.05f);
                    float rearShare = (mConfig->drive_type == 2) ? (1.0f - awdFactor) : (mConfig->drive_type == 0 ? 1.0f : 0.0f);
                    float frontShare = (mConfig->drive_type == 2) ? awdFactor : (mConfig->drive_type == 1 ? 1.0f : 0.0f);
                    if (isTractorVeh) { rearShare = 0.50f; frontShare = 0.50f; }
                    else if (strcmp(mConfig->id, "minibike") == 0) {
                        float mbAir = (mAirFrames > 5) ? 0.15f : 1.0f;
                        rearShare = 0.60f * mbAir;
                        frontShare = 0.40f * mbAir;
                    }
                    else if (strcmp(mConfig->id, "truck") == 0) { rearShare = 0.30f; frontShare = 0.50f; }
                    else if (strcmp(mConfig->id, "dragster") == 0) { rearShare = 0.50f; frontShare = 0.0f; }
                    float revBoostMult = (strcmp(mConfig->id, "dragster") == 0) ? (1.0f + rawBoost) : (0.5f + 0.5f * rawBoost);
                    mRearJoint->SetMotorSpeed(maxSpeed);
                    mRearJoint->SetMaxMotorTorque(engineTorque * revBoostMult * rearShare * rearRatio);
                    mRearJoint->EnableMotor(true);
                    for (int i = 0; i < mExtraWheelCount; ++i) {
                        if (mExtraJoints[i] && mExtraWheels[i]) {
                            float exRatio = powf(clampf(maxSpeed - fabsf(mExtraWheels[i]->GetAngularVelocity()), 0.0f, 1.0f), 4.05f);
                            mExtraJoints[i]->SetMotorSpeed(maxSpeed);
                            mExtraJoints[i]->SetMaxMotorTorque(engineTorque * revBoostMult * rearShare * exRatio);
                            mExtraJoints[i]->EnableMotor(true);
                        }
                    }
                    mFrontJoint->SetMotorSpeed(frontMaxSpeed);
                    mFrontJoint->SetMaxMotorTorque(engineTorque * revBoostMult * frontShare * frontRatio);
                    mFrontJoint->EnableMotor(true);
                }
            }

            if (isOneWheelerVeh && mChassis) {
                // Exact 1:1 libgame_x86.so PlayerCarOneWheeler::UpdateBrake (0x1060da..0x106189)
                if (mAirFrames > 10) {
                    float ramp = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
                    float targetOmega = -5.0f * ramp;
                    float err = clampf(targetOmega - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                    mChassis->ApplyTorque(targetOmega * 20.0f * err, true);
                }
            } else if (mAirFrames > 5 && mChassis) {
                float err = clampf(-1.0f - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(airTorque * err, true);
            }
        }
    } else {
        // Coasting / Idle: disable motor so wheels rotate completely freely down hills
        if (mRearJoint) mRearJoint->EnableMotor(false);
        if (mFrontJoint) {
            mFrontJoint->EnableMotor(false);
        }
        for (int i = 0; i < mExtraWheelCount; ++i) {
            if (mExtraJoints[i]) mExtraJoints[i]->EnableMotor(false);
        }
    }

    // 4. Fuel consumption (1:1 HCR 1.30.0 GameLayer::update 0x7f4cd: mFuel -= dt * 2.5 * vt[20]())
    if (mFuel > 0.0f) {
        float drain = 2.5f * GetFuelDrainFactor();
        mFuel -= drain * dt;
        if (mFuel <= 0.0f) {
            mFuel = 0.0f;
            mOutOfFuel = true;
        }
    } else {
        mOutOfFuel = true;
    }

    // 5. Engine rev & electric throttle modulation for sound/RPM dial
    float targetRev = 0.0f;
    if (mThrottleActive && !mOutOfFuel) {
        b2Body* revWheel = mRearWheel ? mRearWheel : (mIsHippieVan ? mFrontWheel : NULL);
        float speed = revWheel ? (fabsf(revWheel->GetAngularVelocity()) / maxSpeed) : 0.0f;
        if (speed > 1.0f) speed = 1.0f;
        targetRev = 0.35f + speed * 0.65f;
    } else if (mBrakeActive && !mOutOfFuel) {
        targetRev = 0.25f;
    }
    mEngineRev += (targetRev - mEngineRev) * 10.0f * dt;
    if ((mRearWheel || (mIsHippieVan && mFrontWheel)) && !mIsPoliceCar && !mIsAmbulance && !mIsDieselTruck && !mIsRallyCar) {
        bool engineOn = !mOutOfFuel && !mIsDead;
        float idle = mIsElectric ? 0.0f : (engineOn ? 1.0f : 0.0f);
        bool active = (mThrottleActive || mBrakeActive) && engineOn;
        if (active) {
            float div = 5.0f;
            float rpmOmega = mRearWheel ? mRearWheel->GetAngularVelocity() : (mFrontWheel ? mFrontWheel->GetAngularVelocity() : 0.0f);
            if (mConfig) {
                if (strcmp(mConfig->id, "screwfinger") == 0) {
                    div = 15.0f;
                    // 1:1 libgame_x86.so [esi+0x280] (0x11500f..0x115051): avg omega of 4 inner rollers
                    if (mExtraWheelCount > 0) {
                        float sum = 0.0f;
                        int cnt = 0;
                        for (int i = 0; i < mExtraWheelCount; ++i) {
                            if (mExtraWheels[i]) {
                                sum += mExtraWheels[i]->GetAngularVelocity();
                                ++cnt;
                            }
                        }
                        if (cnt > 0) rpmOmega = sum / (float)cnt;
                    }
                } else if (strcmp(mConfig->id, "hippievan") == 0 || strcmp(mConfig->id, "touristbus") == 0) {
                    div = 10.0f;
                }
            }
            float target = idle + fabsf(rpmOmega) / div;
            mHudRPM += clampf(6.0f * dt, 0.0f, 1.0f) * (target - mHudRPM);
        } else {
            mHudRPM += clampf(3.0f * dt, 0.0f, 1.0f) * (idle - mHudRPM);
        }
    }
    if (mIsHippieVan) {
        // 1:1 libgame.so PlayerCarHippieVan automatic periodic boost (0x0e7990..0x0e7ab9)
        if (!mIsDead && !mOutOfFuel) {
            mHippieBoostTimer += dt;
            if (!mHippieBoostActive && mHippieBoostTimer > mHippieBoostCooldown && mAirFrames == 0) {
                mHippieBoostActive = true;
                mHippieBoostTimer = 0.0f;
                // 1:1 libgame_x86.so PlayerCarHippieVan (0x0e79d8..0x0e7a02)
                AudioEngine::PlaySFXVolPitch(SFX_STEAM_RELEASE, 1.0f, 1.0f);
            } else if (mHippieBoostActive && mHippieBoostTimer > mHippieBoostDuration) {
                mHippieBoostActive = false;
                mHippieBoostTimer = 0.0f;
                mHippieBoostCooldown = 10.0f + (float)(rand() % 6);
                mHippieBoostDuration = 3.0f + 0.5f * (float)(rand() % 3);
            }
        } else {
            mHippieBoostActive = false;
        }
        int hvBoostLvl = (mTireLevel < 1) ? 1 : ((mTireLevel > 10) ? 10 : mTireLevel);
        mHippieBoostMult = mHippieBoostActive ? (1.0f + 0.04f * (float)hvBoostLvl) : 1.0f;
    }
    if (!mIsPoliceCar && !mIsElectric && !mIsDieselTruck && !mIsRallyCar) {
        const char* id = (mConfig && mConfig->id[0]) ? mConfig->id : "jeep";
        if (strcmp(id, "onewheeler") == 0) {
            mHudBoost = 0.0f;
        } else {
            float eng = (float)mEngineLevel;
            float maxB = 0.5f * powf(1.15f, eng);
            float rate = 1.0f * powf(1.10f, eng);
            float mBoostK = 0.75f;
            bool slowDecay = false;
            if (strcmp(id, "motocross") == 0 || strcmp(id, "quadbike") == 0) {
                rate = 2.0f * powf(1.10f, eng);
            } else if (strcmp(id, "monster_truck") == 0 || strcmp(id, "race_car") == 0) {
                rate = 2.5f * powf(1.10f, eng);
            } else if (strcmp(id, "tractor") == 0) {
                rate = 0.3f * powf(1.10f, eng + 1.0f);
                slowDecay = true;
            } else if (strcmp(id, "hippievan") == 0 || strcmp(id, "touristbus") == 0 || strcmp(id, "ambulance") == 0) {
                rate = 0.3f * powf(1.10f, eng);
                slowDecay = true;
            } else if (strcmp(id, "screwfinger") == 0) {
                maxB = 0.87f * powf(1.14f, eng);
                rate = 1.33f * powf(1.10f, (eng > 1.0f) ? (eng - 1.0f) : 0.0f);
                mBoostK = 0.25f;
            } else if (strcmp(id, "minibike") == 0) {
                // 1:1 libgame_x86.so PlayerCarMiniBike (0xff756..0xff7bb): maxB=0.50, rate=0.60
                maxB = 0.50f;
                rate = 0.60f;
            } else if (strcmp(id, "dragster") == 0) {
                // 1:1 libgame_x86.so PlayerCarDragster (0xda274..0xda2e3, 0xdaac5..0xdab25)
                maxB = 1.5f * powf(1.15f, eng);
                rate = 1.2f * powf(1.10f, eng);
            }
            bool gasActive = (mThrottleActive || mBrakeActive) && !mOutOfFuel && !mIsDead;
            // Exact 1:1 libgame_x86.so turbo-flutter.ogg on all 7 vehicles that use it (NO upgrade gate;
            // triggers on gas release when mBoost > 0.6f && gasHeldTime > 0.25f)
            bool hasFlutter = (strcmp(id, "dunebuggy") == 0 || strcmp(id, "bigfinger") == 0 ||
                               strcmp(id, "screwfinger") == 0 || strcmp(id, "monster_truck") == 0 ||
                               strcmp(id, "jeep") == 0 || strcmp(id, "motocross") == 0 ||
                               strcmp(id, "quadbike") == 0);
            if (strcmp(id, "dunebuggy") == 0) {
                if (gasActive) {
                    mDuneDragThrottleSmooth = clampf(mDuneDragThrottleSmooth + 10.0f * dt, 0.0f, 1.0f);
                } else {
                    mDuneDragThrottleSmooth = clampf(mDuneDragThrottleSmooth - 10.0f * dt, 0.0f, 1.0f);
                }
            } else if (strcmp(id, "dragster") == 0) {
                if (gasActive) {
                    mDuneDragThrottleSmooth = clampf(mDuneDragThrottleSmooth + 10.0f * dt, 0.0f, 1.0f);
                    mDragsterWingFactor = 1.0f;
                } else {
                    mDuneDragThrottleSmooth = clampf(mDuneDragThrottleSmooth - 10.0f * dt, 0.0f, 1.0f);
                    mDragsterWingFactor = clampf(mDragsterWingFactor - 30.0f * dt, 0.05f, 1.0f);
                }
            }
            if (hasFlutter) {
                if (gasActive) {
                    mDuneGasHeldTime += dt;
                } else {
                    if (mHudBoost > 0.6f && mDuneGasHeldTime > 0.25f) {
                        float c = clampf((mHudBoost - 0.3f) / 1.5f, 0.0f, 1.0f);
                        float vol = 0.0f;
                        float pitch = 2.0f;
                        if (strcmp(id, "dunebuggy") == 0 || strcmp(id, "bigfinger") == 0) {
                            vol = c * 1.1f * 0.2f * 0.4f; // 0x0dbf50 / 0x0d2541 (max 0.088)
                        } else if (strcmp(id, "screwfinger") == 0) {
                            vol = c * 1.1f * 0.45f * 0.5f; // 0x1180ec (max 0.2475)
                        } else if (strcmp(id, "monster_truck") == 0) {
                            vol = c * 1.1f * 0.6f * 0.5f; // 0x10093f (max 0.330)
                        } else if (strcmp(id, "jeep") == 0) {
                            vol = c * 1.1f * 0.4f; // 0x0f559d (max 0.440)
                            pitch = 2.0f - (mHudBoost - 0.8f) * 0.3f;
                        } else { // motocross (0x0d36ce) / quadbike (0x10e4ca)
                            vol = c * 0.6f; // max 0.600
                        }
                        AudioEngine::PlaySFXVolPitch(SFX_TURBO_FLUTTER, vol, pitch);
                    }
                    mDuneGasHeldTime = 0.0f;
                }
            }
            if (gasActive) {
                float boostBase = (strcmp(id, "dragster") == 0) ? 1.65f : 0.35f; // 0xdaad1: dragster uses 1.65f!
                mHudBoost = clampf(mHudBoost + (boostBase + mBoostK * mHudBoost) * rate * dt, 0.0f, maxB);
            } else if (slowDecay) {
                mHudBoost = clampf(mHudBoost - (0.05f + 1.45f * mHudBoost) * dt, 0.0f, maxB);
            } else if (strcmp(id, "dragster") == 0) {
                // 1:1 libgame_x86.so dragster boost decay (0xdaf4..0xdb1c)
                mHudBoost = clampf(mHudBoost - (0.15f + 4.5f * mHudBoost) * dt, 0.0f, maxB);
            } else {
                mHudBoost = clampf(mHudBoost - (1.0f + 4.0f * mHudBoost) * dt, 0.0f, maxB);
            }
        }
    }
    if (mIsElectric) {
        float targetThrottle = (mThrottleActive && !mOutOfFuel) ? 1.0f : 0.0f;
        mElectricThrottleSmooth += (targetThrottle - mElectricThrottleSmooth) * fminf(1.0f, 10.0f * dt);
    }
    if ((mIsPoliceCar || mIsAmbulance) && mChassis && mRearWheel) {
        float baseOffset = IsEmergencyLampIntact() ? 1.0f : 0.0f;
        if (mThrottleActive && !mOutOfFuel) {
            float rw = fabsf(mRearWheel->GetAngularVelocity()) / 10.0f;
            float fw = mFrontWheel ? (fabsf(mFrontWheel->GetAngularVelocity()) / 10.0f) : 0.0f;
            float wMax = (rw > fw) ? rw : fw;
            mEmergencySmoothedRPM += ((baseOffset + wMax) - mEmergencySmoothedRPM) * fminf(1.0f, 6.0f * dt);
            mEmergencyThrottleSmooth = clampf(mEmergencyThrottleSmooth + 10.0f * dt, 0.0f, 1.0f);
            mEmergencyThrottleHeldTime += dt;
        } else {
            mEmergencySmoothedRPM += (baseOffset - mEmergencySmoothedRPM) * fminf(1.0f, 3.0f * dt);
            mEmergencyThrottleSmooth = clampf(mEmergencyThrottleSmooth - 10.0f * dt, 0.0f, 1.0f);
            mEmergencyThrottleHeldTime = 0.0f;
        }
        float vx = mChassis->GetLinearVelocity().x;
        mEmergencyBrakingSkid = (mBrakeActive && !mOutOfFuel && mAirFrames <= 4 && vx > 2.5f);
    }
    if (mIsDieselTruck && mRearWheel) {
        bool engineOn = !mOutOfFuel && !mIsDead;
        float base = engineOn ? 1.0f : 0.0f;
        if (mDieselEngineActive && engineOn) {
            mDieselThrottleSmooth = clampf(mDieselThrottleSmooth + 10.0f * dt, 0.0f, 1.0f);
            float targetRev = base + fabsf(mRearWheel->GetAngularVelocity()) / 5.0f;
            mDieselEngineRev += (targetRev - mDieselEngineRev) * fminf(1.0f, 6.0f * dt);
        } else {
            mDieselThrottleSmooth = clampf(mDieselThrottleSmooth - 10.0f * dt, 0.0f, 1.0f);
            mDieselEngineRev += (base - mDieselEngineRev) * fminf(1.0f, 3.0f * dt);
        }
        mEngineRev = mDieselEngineRev * 1.6f;
    }
    if (mIsRallyCar && mRearWheel) {
        bool engineOn = !mOutOfFuel && !mIsDead;
        float base = engineOn ? 1.0f : 0.0f;
        if (mRallyEngineActive && engineOn) {
            float targetRev = base + fabsf(mRearWheel->GetAngularVelocity()) / 5.0f;
            mRallyRPM += (targetRev - mRallyRPM) * fminf(1.0f, 6.0f * dt);
        } else {
            mRallyRPM += (base - mRallyRPM) * fminf(1.0f, 3.0f * dt);
        }
        mEngineRev = mRallyRPM * 0.86f;
    }
    if (mChassis && mConfig && !mIsDead) {
        if (strcmp(mConfig->id, "minibike") == 0) {
            // 1:1 libgame_x86.so PlayerCarMiniBike::update() (0xffdc2..0xffe39):
            // Hard angular velocity clamp [-1.5, +1.5] prevents instant backflips on gas!
            float w = mChassis->GetAngularVelocity();
            if (w > 1.5f)  mChassis->SetAngularVelocity(1.5f);
            if (w < -1.5f) mChassis->SetAngularVelocity(-1.5f);
        } else if (strcmp(mConfig->id, "dragster") == 0) {
            // Exact 1:1 libgame_x86.so PlayerCarDragster wing detach (0xda428..0xda494, called at 0xda6cd)
            if (mAuxJoint && mWorld) {
                float jAng = ((b2RevoluteJoint*)mAuxJoint)->GetJointAngle();
                if (jAng < -0.3f || jAng > 0.3f) {
                    mWorld->DestroyJoint(mAuxJoint);
                    mAuxJoint = NULL;
                }
            }
            // Exact 1:1 libgame_x86.so PlayerCarDragster aerodynamic downforce (0xda743 checks mAuxJoint != NULL!)
            if (mAuxJoint) {
                b2Vec2 v = mChassis->GetLinearVelocity();
                float speed = v.Length();
                float cAng = mChassis->GetAngle();
                if (speed > 1.19209e-7f) {
                    b2Vec2 velN = (1.0f / speed) * v;
                    float fwdDot = velN.x * cosf(cAng) + velN.y * sinf(cAng);
                    float speedTerm = clampf(speed - 3.0f, 0.0f, 150.0f);
                    float angleTerm = clampf((fwdDot - 0.75f) * 3.0f, 0.0f, 1.0f);
                    int stab1 = (mAWDLevel < 1) ? 1 : ((mAWDLevel > 18) ? 18 : mAWDLevel);
                    float scalar = 7.0f * (float)stab1 / 15.0f;
                    float forceMag = angleTerm * speedTerm * scalar;
                    if (forceMag > 0.0f) {
                        b2Vec2 downForce(sinf(cAng) * forceMag, -cosf(cAng) * forceMag);
                        b2Vec2 appPt = mChassis->GetWorldPoint(b2Vec2((1.0f - mDragsterWingFactor) * (-0.45f), 0.0f));
                        mChassis->ApplyForce(downForce, appPt, true);
                    }
                }
            }
            // Lightweight visual squish drive signal (0 extra bodies, 0 allocations)
            float targetSquish = (mRearWheel && mAirFrames <= 2) ? (mThrottleActive ? 0.085f : 0.035f) : 0.0f;
            mDragsterRearSquish += (targetSquish - mDragsterRearSquish) * fminf(1.0f, 14.0f * dt);
        } else if (strcmp(mConfig->id, "tractor") == 0) {
            // Same zero-extra-body visual tire squish/bulge signal as dragster
            float targetSquish = (mRearWheel && mAirFrames <= 2) ? (mThrottleActive ? 0.075f : 0.030f) : 0.0f;
            mDragsterRearSquish += (targetSquish - mDragsterRearSquish) * fminf(1.0f, 14.0f * dt);
        } else if (strcmp(mConfig->id, "bigfinger") == 0) {
            // Exact 1:1 libgame_x86.so PlayerCarBigFinger downforce (0xd2a5a..0xd2b2e)
            b2Vec2 v = mChassis->GetLinearVelocity();
            float speed = v.Length();
            if (speed > 1.19209e-7f) {
                float cAng = mChassis->GetAngle();
                b2Vec2 velN = (1.0f / speed) * v;
                float fwdDot = velN.x * cosf(cAng) + velN.y * sinf(cAng);
                float angleTerm = clampf((fwdDot - 0.75f) * 3.0f, 0.0f, 1.0f);
                int stab1 = (mSuspensionLevel < 1) ? 1 : ((mSuspensionLevel > 18) ? 18 : mSuspensionLevel);
                float df = angleTerm * (1.75f * (float)stab1 / 18.0f);
                if (df > 0.0f) {
                    mChassis->ApplyForceToCenter(b2Vec2(sinf(cAng) * df, -cosf(cAng) * df), true);
                }
            }
            // Exact 1:1 libgame_x86.so BigFinger roll cage detach & 6s fade (0xd227a..0xd23bd)
            if (mAuxBody && mBigFingerCageHealth < 0.0f) {
                if (!mBigFingerCageBroken) {
                    mBigFingerCageBroken = true;
                    if (mAuxJoint && mWorld) {
                        mWorld->DestroyJoint(mAuxJoint);
                        mAuxJoint = NULL;
                    }
                    b2Fixture* fx = mAuxBody->GetFixtureList();
                    if (fx) {
                        b2Filter filt = fx->GetFilterData();
                        filt.groupIndex = 0;
                        fx->SetFilterData(filt);
                    }
                    mBigFingerCageFadeTimer = 6.0f;
                    AudioEngine::PlaySFX(SFX_CRASH2);
                } else {
                    mBigFingerCageFadeTimer -= dt;
                    if (mBigFingerCageFadeTimer <= 0.0f && mWorld) {
                        mWorld->DestroyBody(mAuxBody);
                        mAuxBody = NULL;
                    }
                }
            }
        }
    }

    float atmoDensity = 1.0f;
    if (mTerrain) {
        StageType st = mTerrain->GetStageType();
        if (st == STAGE_MOON) atmoDensity = 0.05f;
        else if (st == STAGE_MARS) atmoDensity = 0.30f;
    }

    // 6. Downforce actuation (fourth_upgrade_type == 3, acts along chassis local -Y and scales with atmosphere)
    if (mConfig->fourth_upgrade_type == 3 && mChassis && atmoDensity > 0.0f) {
        float downforce = GetDownforce() * atmoDensity;
        if (downforce > 0.0f) {
            float angle = mChassis->GetAngle();
            b2Vec2 localDown(sinf(angle) * downforce, -cosf(angle) * downforce);
            mChassis->ApplyForceToCenter(localDown, true);
        }
    }

    // 7. Aerodynamic Air Drag (T-117)
    if (mChassis && Config::Physics.air_drag_coeff > 0.0f && atmoDensity > 0.0f) {
        b2Vec2 v = mChassis->GetLinearVelocity();
        float speed = v.Length();
        if (speed > 0.01f) {
            float dragMag = Config::Physics.air_drag_coeff * atmoDensity * speed * speed;
            float maxDrag = mChassis->GetMass() * 100.0f;
            if (dragMag > maxDrag) dragMag = maxDrag;

            b2Vec2 dragForce = (-dragMag / speed) * v;
            mChassis->ApplyForceToCenter(dragForce, true);
        }
    }

    // Single-wheel gyro self-balancing & exact 1:1 libgame_x86.so OneWheeler update (0x106982..0x106c09)
    if (isOneWheelerVeh && mChassis) {
        if (!mIsDead && !mOutOfFuel && mThrottleActive) {
            mOneWheelerTilt = clampf(mOneWheelerTilt + 0.06f, -1.0f, 1.0f);
        } else if (!mIsDead && !mOutOfFuel && mBrakeActive) {
            mOneWheelerTilt = clampf(mOneWheelerTilt - 0.06f, -1.0f, 1.0f);
        } else {
            // Smooth idle decay toward 0
            if (fabsf(mOneWheelerTilt) <= 0.06f) {
                mOneWheelerTilt = 0.0f;
            } else {
                mOneWheelerTilt += (mOneWheelerTilt > 0.0f) ? -0.06f : 0.06f;
            }
        }
        // Exact 0x106bde..0x106c01: driver actively leans forward/back on gas/brake!
        mDriver.SetOneWheelerTilt(mOneWheelerTilt);
        // Exact 0x106c06..0x106c09: mChassis->m_angularDamping = 52.0f (prevents runaway air flips & centrifugal wheel fling!)
        mChassis->SetAngularDamping(52.0f);

        if (!mIsDead && mAirFrames <= 9 && mRearJoint) {
            float cAng = WrapAnglePi(mChassis->GetAngle());
            float targetAng = WrapAnglePi(cAng + 20.0f * mOneWheelerTilt * 0.0174532925f);
            // Exact 0x106af0..0x106b30: [esi+0x230]=10.0 * 0.9 * -80.0 = -720.0
            mChassis->ApplyTorque(-720.0f * targetAng, true);
            // Exact 0x106b35..0x106bd9: Segway tilt-driven motor with exact eng1 upgrade scaling!
            float throttle = clampf((-cAng * 57.2957795f) / 50.0f, -1.0f, 1.0f);
            float owMaxSpeed = 25.0f * powf(1.067f, (float)eng1);
            float owMaxTorque = 5.0f * powf(1.106f, (float)eng1);
            mRearJoint->SetMaxMotorTorque(owMaxTorque);
            mRearJoint->SetMotorSpeed((!mOutOfFuel && mFuel > 0.0f) ? (-owMaxSpeed * throttle) : 0.0f);
            mRearJoint->EnableMotor(true);
        }
    } else if (singleWheel && mChassis && !mIsDead && mAirTime <= 0.08f) {
        float cAng = mChassis->GetAngle();
        while (cAng > 3.14159265f)  cAng -= 6.2831853f;
        while (cAng < -3.14159265f) cAng += 6.2831853f;
        float kP = 34.0f + 1.5f * (float)mAWDLevel;
        float kD = 10.0f + 0.5f * (float)mAWDLevel;
        mChassis->ApplyTorque(-cAng * kP - mChassis->GetAngularVelocity() * kD, true);
    }

    // 8. Viscous Mud Damping (1:1 HCR 1.30.0 libgame.so 0x0c4a87..0x0c4bbe: chassis-only damping, zero wheel kill)
    if (mBodyCrashSfxCooldown > 0.0f) {
        mBodyCrashSfxCooldown -= dt;
        if (mBodyCrashSfxCooldown < 0.0f) mBodyCrashSfxCooldown = 0.0f;
    }
    if (mSplashSfxCooldown > 0.0f) {
        mSplashSfxCooldown -= dt;
        if (mSplashSfxCooldown < 0.0f) mSplashSfxCooldown = 0.0f;
    }
    if (mChassis && mTerrain && mTerrain->GetStageConfig() && mTerrain->GetStageConfig()->has_mud_pools != 0) {
        // 1:1 libgame_x86.so @ 0xc4a87..0xc4bbe & 0xc3206/0xc3218:
        // per-vehicle mPitDamping ([esi+0xd4], default 4.0f), strictly 2 main wheels (rear & front),
        // submerged below pool surface (analog of 0x200 liquid contact fixture), direct chassis damping write.
        float pitDamping = (mConfig && mConfig->pit_damping > 0.0f) ? mConfig->pit_damping : 4.0f;
        if (pitDamping > 0.0f) {
            float rearRadius = mIsElectric ? mElectricTireRadius : ((mConfig && mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : (mConfig ? mConfig->wheel_radius : 0.40f));
            float frontRadius = mIsElectric ? mElectricTireRadius : ((mConfig && mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : (mConfig ? mConfig->wheel_radius : 0.40f));
            int wheelsInMud = 0;
            bool rearInMud = false;
            bool frontInMud = false;
            if (mRearWheel) {
                b2Vec2 wp = mRearWheel->GetPosition();
                // Exact 0xc2463..0xc2590 sensor top edge: (y0 - 0.25f) == (GetPoolSurfaceY(x) - 0.13f)
                if (mTerrain->IsInMudZone(wp.x) && (wp.y - rearRadius) < (mTerrain->GetPoolSurfaceY(wp.x) - 0.13f)) {
                    ++wheelsInMud;
                    rearInMud = true;
                }
            }
            if (mFrontWheel) {
                b2Vec2 wp = mFrontWheel->GetPosition();
                if (mTerrain->IsInMudZone(wp.x) && (wp.y - frontRadius) < (mTerrain->GetPoolSurfaceY(wp.x) - 0.13f)) {
                    ++wheelsInMud;
                    frontInMud = true;
                }
            }
            // 1:1 libgame_x86.so @ 0xc46ee -> Vehicle::vt[0xc4] (0xc358a..0xc3bca):
            // Volcano lava ignition counters, fire particles, and accelerated fuel drain (-0.02f/frame per chassis emitter)
            if (mTerrain->GetStageType() == STAGE_VOLCANO) {
                int* c = mLavaFireCounter;
                if (rearInMud || frontInMud) {
                    if ((c[4] > 10 || c[0] > 10) && c[3] < 100) ++c[3];
                    if (c[3] > 10 && c[1] < 100) ++c[1];
                    if (c[1] > 10 && c[2] < 100) ++c[2];
                    if ((rearInMud  || c[2] > 10) && c[4] < 100) ++c[4]; // 0xc3613: rear -> [4]
                    if ((frontInMud || c[2] > 10) && c[0] < 100) ++c[0]; // 0xc362f: front -> [0]
                } else {
                    for (int fi = 0; fi < 5; ++fi) {
                        if (c[fi] > 0) --c[fi];
                    }
                }
                int activeChassisFire = 0;
                if (c[0] > 0) ++activeChassisFire;
                if (c[1] > 0) ++activeChassisFire;
                if (c[3] > 0) ++activeChassisFire;
                if (c[4] > 0) ++activeChassisFire;
                if (activeChassisFire > 0 && mFuel > 0.0f) {
                    mFuel -= 0.02f * (float)activeChassisFire * (dt * 60.0f);
                    if (mFuel <= 0.0f) {
                        mFuel = 0.0f;
                        mOutOfFuel = true;
                    }
                }
#ifndef HCR_HEADLESS_SNAPSHOT
                if (activeChassisFire > 0 || c[2] > 0) {
                    mLavaFireEmitAccum += dt;
                    if (mLavaFireEmitAccum >= 0.06f) {
                        mLavaFireEmitAccum = 0.0f;
                        b2Vec2 cpos = mChassis->GetPosition();
                        b2Rot crot(mChassis->GetAngle());
                        b2Vec2 cvel = mChassis->GetLinearVelocity();
                        const b2Vec2 offsets[5] = {
                            b2Vec2(-0.85f, -0.10f), // 0: rear
                            b2Vec2( 0.00f,  0.25f), // 1: mid chassis
                            b2Vec2(-0.10f,  0.95f), // 2: driver head area
                            b2Vec2( 0.35f,  0.05f), // 3: mid-front
                            b2Vec2( 0.85f, -0.10f)  // 4: front
                        };
                        for (int fi = 0; fi < 5; ++fi) {
                            if (c[fi] <= 0) continue;
                            float intensity = (c[fi] > 99) ? 1.0f : ((float)c[fi] / 100.0f);
                            uint8_t alpha = (uint8_t)(115 + (int)(130.0f * intensity));
                            uint32_t col = ((uint32_t)alpha << 24) | (fi == 1 ? 0x0000AAFFu : 0x002266FFu); // ABGR orange/yellow flame
                            b2Vec2 fp = cpos + b2Mul(crot, offsets[fi]);
                            float jx = (float)((((fi * 37) + c[fi] * 13) % 11) - 5) * 0.06f;
                            ParticleSystem::SpawnParticle(
                                fp.x + jx, fp.y,
                                cvel.x * 0.35f + jx * 2.0f,
                                1.8f + 0.9f * intensity,
                                0.30f + 0.16f * intensity,
                                0.32f + 0.18f * intensity,
                                0.66f + 0.24f * intensity,
                                col, PARTICLE_EXHAUST, PTEX_SMOKE, -0.35f
                            );
                        }
                    }
                } else {
                    mLavaFireEmitAccum = 0.0f;
                }
#endif
            }
            // 1:1 libgame_x86.so @ 0x7b1a8..0x7b1d2: play splash.ogg strictly once on pit entry
            // with 0.35s exit hysteresis & 0.60s cooldown to prevent micro-bounce retrigger spam
            if (wheelsInMud > 0) {
                mLiquidPitExitTimer = 0.0f;
                if (!mWasInLiquidPit) {
                    if (mSplashSfxCooldown <= 0.0f) {
                        AudioEngine::PlaySFX(SFX_SPLASH);
                        mSplashSfxCooldown = 0.60f;
                    }
                    mWasInLiquidPit = true;
                }
            } else if (mWasInLiquidPit) {
                mLiquidPitExitTimer += dt;
                if (mLiquidPitExitTimer >= 0.35f) {
                    mWasInLiquidPit = false;
                    mLiquidPitExitTimer = 0.0f;
                }
            }
            if (wheelsInMud == 0) {
                mChassis->SetLinearDamping(mBaseChassisLinearDamping);
                mChassis->SetAngularDamping(isOneWheelerVeh ? 52.0f : 0.0f);
            } else if (wheelsInMud == 1) {
                mChassis->SetLinearDamping(0.5f * pitDamping);
                // 1:1 0xc4afb..0xc4b88: single wheel in liquid does NOT modify angular damping
            } else {
                mChassis->SetLinearDamping(pitDamping);
                mChassis->SetAngularDamping(isOneWheelerVeh ? 52.0f : pitDamping);
            }
        }
    }
}

float PlayerCar::GetAirPitchTorque() const {
    if (!mConfig) return 20.0f;
    const int awd1 = (mAWDLevel < 1) ? 1 : mAWDLevel;
    if (strcmp(mConfig->id, "motocross") == 0) {
        float t = 0.80f * powf(1.15f, (float)(awd1 - 1));
        return mConfig->air_pitch_torque * t * (t < 1.0f ? t : 1.0f);
    }
    if (strcmp(mConfig->id, "quadbike") == 0) {
        return mConfig->air_pitch_torque * 1.3992f;
    }
    if (strcmp(mConfig->id, "onewheeler") == 0) {
        return -100.0f;
    }
    return mConfig->air_pitch_torque;
}

bool PlayerCar::IsEmergencyLampIntact() const {
    if (mIsPoliceCar) {
        return !mPoliceParts[2].detached;
    }
    if (mIsAmbulance) {
        return !mAmbParts[4].detached;
    }
    if (mIsHippieVan) {
        return !mHippieParts[5].detached;
    }
    for (int i = 0; i < mPartCount; ++i) {
        if (mParts[i].isLamp && mParts[i].detached) {
            return false;
        }
    }
    return true;
}

float PlayerCar::GetDownforce() const {
    if (!mConfig || mConfig->fourth_upgrade_type != 3 || !mChassis || !mRaceCarWingIntact) return 0.0f;
    for (int i = 0; i < mPartCount; ++i) {
        if (mParts[i].isWing && mParts[i].detached) return 0.0f;
    }
    if (strcmp(mConfig->id, "rallycar") == 0) {
        b2Vec2 vel = mChassis->GetLinearVelocity();
        float speed = vel.Length();
        if (speed <= 3.0f) return 0.0f;
        float ang = mChassis->GetAngle();
        b2Vec2 fwd(cosf(ang), sinf(ang));
        float align = clampf((b2Dot((1.0f / speed) * vel, fwd) - 0.75f) * 3.0f, 0.0f, 1.0f);
        int dfLvl = (mAWDLevel > 10) ? 10 : ((mAWDLevel < 0) ? 0 : mAWDLevel);
        float downforceCoeff = 0.25f + ((float)dfLvl / 10.0f) * 3.0f;
        return clampf(speed - 3.0f, 0.0f, 150.0f) * align * downforceCoeff;
    }
    if (strcmp(mConfig->id, "race_car") == 0) {
        b2Vec2 vel = mChassis->GetLinearVelocity();
        float speed = vel.Length();
        if (speed <= 3.0f) return 0.0f;
        float ang = mChassis->GetAngle();
        b2Vec2 fwd(cosf(ang), sinf(ang));
        float align = clampf((b2Dot((1.0f / speed) * vel, fwd) - 0.75f) * 3.0f, 0.0f, 1.0f);
        float downforceScalar = 0.25f + ((float)mAWDLevel / 10.0f) * 4.0f;
        return clampf(speed - 3.0f, 0.0f, 150.0f) * align * downforceScalar;
    }
    float vx = mChassis->GetLinearVelocity().x;
    float coeff = mConfig->downforce_coeff * (1.0f + 0.10f * (float)mAWDLevel);
    float force = coeff * vx * vx;
    float maxForce = (mConfig->downforce_max > 0.0f) ? mConfig->downforce_max : 150.0f;
    if (force > maxForce) force = maxForce;
    return force;
}

static inline float LerpAngle(float prevAngle, float curAngle, float alpha) {
    float diff = curAngle - prevAngle;
    while (diff > 3.14159265f)  diff -= 6.2831853f;
    while (diff < -3.14159265f) diff += 6.2831853f;
    return prevAngle + diff * alpha;
}

float PlayerCar::GetInterpolatedAngle(float alpha) const {
    if (!mChassis) return 0.0f;
    return LerpAngle(mPrevChassis.angle, mChassis->GetAngle(), alpha);
}

void PlayerCar::RenderSuspension(float alpha, const b2Vec2& chassisPos, float chassisAngle,
                                  const b2Vec2& rearPos, const b2Vec2& frontPos, bool hasRear, bool hasFront) {
    (void)alpha; (void)chassisPos; (void)chassisAngle;
    (void)rearPos; (void)frontPos; (void)hasRear; (void)hasFront;
}

static void DrawElectricWheelGlowBack(Texture* coreTex, const b2Vec2& pos, float radius, int alphaInt) {
    if (!coreTex || coreTex->GetWidth() <= 0 || alphaInt <= 0) return;
    uint32_t a = (alphaInt > 255) ? 255u : (uint32_t)alphaInt;
    float diameter = 2.15f * radius;
    // ABGR (0xAABBGGRR): RGB (50, 200, 255) = 0x00FFC832u
    Renderer2D::DrawSprite(coreTex, pos.x, pos.y, diameter, diameter, 0.0f, (a << 24) | 0x00FFC832u);
}

static void DrawElectricWheelGlowFront(Texture* softTex, const b2Vec2& pos, float radius,
                                       float charge, int alphaInt,
                                       bool flashActive, float flashScale, float flashAlpha) {
    if (!softTex || softTex->GetWidth() <= 0) return;
    if (flashActive && flashAlpha > 1.0f) {
        uint32_t a = (flashAlpha > 255.0f) ? 255u : (uint32_t)flashAlpha;
        float size = (flashScale * 0.5f) * (2.15f * radius);
        Renderer2D::SetAdditiveBlend(true);
        Renderer2D::DrawSprite(softTex, pos.x, pos.y, size, size, 0.0f, (a << 24) | 0x00FFC832u);
        Renderer2D::SetAdditiveBlend(false);
    } else if (alphaInt > 0) {
        uint32_t a = (uint32_t)(0.6f * (float)alphaInt);
        if (a > 255u) a = 255u;
        float c = (charge < 0.0f) ? 0.0f : ((charge > 1.0f) ? 1.0f : charge);
        float size = (0.5f + 0.5f * c) * (2.15f * radius);
        Renderer2D::SetAdditiveBlend(true);
        Renderer2D::DrawSprite(softTex, pos.x, pos.y, size, size, 0.0f, (a << 24) | 0x00FFC832u);
        Renderer2D::SetAdditiveBlend(false);
    }
}

void PlayerCar::Render(float alpha) {
    if (!mChassis) return;

    const unsigned int prevSpriteTint = Renderer2D::GetSpriteTint();
    if (mTerrain && mTerrain->GetStageType() == STAGE_NIGHT) {
        // Exact libgame_x86.so vt[0x0e0] (20/20 calls): tint entire vehicle & driver RGB {0x64,0x64,0x64}
        Renderer2D::SetSpriteTint(0xFF646464u);
    }

    b2Vec2 curChassisPos = mChassis->GetPosition();
    float curChassisAngle = mChassis->GetAngle();
    b2Vec2 chassisPos = (1.0f - alpha) * mPrevChassis.position + alpha * curChassisPos;
    float chassisAngle = LerpAngle(mPrevChassis.angle, curChassisAngle, alpha);
    b2Rot chassisRot(chassisAngle);

    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "";
    bool isScrew = (strcmp(cid, "screwfinger") == 0);
    bool isJeep = (strcmp(cid, "jeep") == 0);
    bool singleWheel = mConfig && fabsf(mConfig->front_wheel_offset[0] - mConfig->rear_wheel_offset[0]) < 0.05f;

    b2Vec2 rearPos = mRearWheel ? ((1.0f - alpha) * mPrevRearWheel.position + alpha * mRearWheel->GetPosition()) : chassisPos;
    float rearAngle = mRearWheel ? LerpAngle(mPrevRearWheel.angle, mRearWheel->GetAngle(), alpha) : 0.0f;
    b2Vec2 frontPos = mFrontWheel ? ((1.0f - alpha) * mPrevFrontWheel.position + alpha * mFrontWheel->GetPosition()) : chassisPos;
    float frontAngle = mFrontWheel ? LerpAngle(mPrevFrontWheel.angle, mFrontWheel->GetAngle(), alpha) : 0.0f;
    b2Vec2 extraPos[MAX_EXTRA_WHEELS];
    float extraAngle[MAX_EXTRA_WHEELS];
    for (int i = 0; i < mExtraWheelCount; ++i) {
        if (mExtraWheels[i]) {
            extraPos[i] = (1.0f - alpha) * mPrevExtraWheels[i].position + alpha * mExtraWheels[i]->GetPosition();
            extraAngle[i] = LerpAngle(mPrevExtraWheels[i].angle, mExtraWheels[i]->GetAngle(), alpha);
        } else {
            extraPos[i] = rearPos;
            extraAngle[i] = rearAngle;
        }
    }

    // 1. Background vehicle parts (behind driver & chassis)
    for (int i = 0; i < mPartCount; ++i) {
        CarAttachment& p = mParts[i];
        Texture* drawTex = (p.useAltTex && p.altTex.GetWidth() > 0) ? &p.altTex : &p.tex;
        if (!p.detached && p.layer == LAYER_BEHIND_CHASSIS && drawTex->GetWidth() > 0) {
            b2Vec2 partWorld = chassisPos + b2Mul(chassisRot, b2Vec2(p.localX, p.localY));
            Renderer2D::DrawSprite(drawTex, partWorld.x, partWorld.y, p.width, p.height, chassisAngle);
        }
    }

    // 1a. Suspension struts behind chassis arches
    RenderSuspension(alpha, chassisPos, chassisAngle, rearPos, frontPos,
                     mRearWheel != NULL, mFrontWheel != NULL && !singleWheel);

    bool isHippie = (strcmp(cid, "hippievan") == 0);

    // 2c. Flexible 4-segment whip antenna BEHIND chassis (Box2D on Monster Truck, Race Car, Screw Finger, Dune Buggy; procedural on Jeep)
    if (mHasBox2DAntenna && mAntennaBodies[0] && mTexExtraDetail.GetWidth() > 0) {
        const float kPi = 3.14159265f;
        for (int s = 0; s < 4; ++s) {
            if (!mAntennaBodies[s]) continue;
            b2Vec2 segPos = (1.0f - alpha) * mPrevAntenna[s].position + alpha * mAntennaBodies[s]->GetPosition();
            float segAng = LerpAngle(mPrevAntenna[s].angle, mAntennaBodies[s]->GetAngle(), alpha) - kPi;
            if (s == 3 && mTexDuneFlag.GetWidth() > 0) {
                // 1:1 libgame_x86.so dunebuggy flag centered directly on body 6 (flagpole bar sits at x=0 center of flag.png)
                Renderer2D::DrawSprite(&mTexDuneFlag, segPos.x, segPos.y, 1.0f, 0.5f, segAng);
            } else {
                Renderer2D::DrawSprite(&mTexExtraDetail, segPos.x, segPos.y, 0.15f, 0.385f, segAng);
            }
        }
    } else if (isJeep && mTexExtraDetail.GetWidth() > 0) {
        b2Vec2 anchorLocal(-1.00f, 0.175f);
        b2Vec2 curBase = chassisPos + b2Mul(chassisRot, anchorLocal);
        for (int s = 0; s < 4; ++s) {
            float segAng = chassisAngle + mAntennaSegAng[s];
            b2Vec2 tip = curBase + b2Vec2(-sinf(segAng) * 0.35f, cosf(segAng) * 0.35f);
            b2Vec2 center = 0.5f * (curBase + tip);
            Renderer2D::DrawSprite(&mTexExtraDetail, center.x, center.y, 0.15f, 0.385f, segAng);
            curBase = tip;
        }
    }

    if (mAuxBody && mTexAux.GetWidth() > 0) {
        b2Vec2 aPos = (1.0f - alpha) * mPrevAux.position + alpha * mAuxBody->GetPosition();
        float aAng = LerpAngle(mPrevAux.angle, mAuxBody->GetAngle(), alpha);
        Texture* drawAux = &mTexAux;
        unsigned int auxCol = 0xFFFFFFFFu;
        if (strcmp(cid, "bigfinger") == 0) {
            if (mBigFingerCageStage == 1 && mTexAuxDmg[0].GetWidth() > 0) drawAux = &mTexAuxDmg[0];
            else if (mBigFingerCageStage >= 2 && mTexAuxDmg[1].GetWidth() > 0) drawAux = &mTexAuxDmg[1];
            if (mBigFingerCageBroken && mBigFingerCageFadeTimer < 2.0f) {
                float fade = clampf(mBigFingerCageFadeTimer * 0.5f, 0.0f, 1.0f);
                auxCol = ((unsigned int)(fade * 255.0f) << 24) | 0x00FFFFFFu;
            }
        }
        Renderer2D::DrawSprite(drawAux, aPos.x, aPos.y, mAuxW, mAuxH, aAng, auxCol);
    }

    if (mTractorExhaustBody && mTexTractorExhaust.GetWidth() > 0) {
        b2Vec2 ePos = (1.0f - alpha) * mPrevExhaustPos + alpha * mTractorExhaustBody->GetPosition();
        float eAng = LerpAngle(mPrevExhaustAngle, mTractorExhaustBody->GetAngle(), alpha);
        Renderer2D::DrawSprite(&mTexTractorExhaust, ePos.x, ePos.y, 0.836571f, 1.67314f, eAng);
    }

    // 2d. Wheels tucked behind cutout wheel arches (Hippie Van, Jeep, Tourist Bus, Ambulance, Police Car)
    bool wheelsBehindChassis = isHippie || isJeep || (strcmp(cid, "touristbus") == 0) || (strcmp(cid, "minibike") == 0) || mIsAmbulance || mIsPoliceCar || mIsRallyCar;
    if (wheelsBehindChassis && (!mConfig || mConfig->hide_wheels == 0)) {
        if (mRearWheel) {
            float rearRadius = mIsElectric ? mElectricTireRadius : ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius);
            if (isHippie) rearRadius *= GetHippieWheelRadiusScale(0);
            float diameter = rearRadius * 2.15f;
            Texture* rearTex = isHippie ? GetHippieWheelTexture(0) : &mTexTire;
            Renderer2D::DrawSprite(rearTex, rearPos.x, rearPos.y, diameter, diameter, rearAngle);
        }
        if (mFrontWheel && !singleWheel) {
            float frontRadius = mIsElectric ? mElectricTireRadius : ((mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : mConfig->wheel_radius);
            if (isHippie) frontRadius *= GetHippieWheelRadiusScale(1);
            float diameter = frontRadius * 2.15f;
            Texture* frontTex = isHippie ? GetHippieWheelTexture(1) : &mTexFrontTire;
            Renderer2D::DrawSprite(frontTex, frontPos.x, frontPos.y, diameter, diameter, frontAngle);
        }
    }

    // 3. Interior driver & passengers (z=0 behind chassis z=1) -> Chassis Sprite -> Foreground parts
#ifdef HCR_HEADLESS_SNAPSHOT
    if (!mPatientCutaway)
#endif
    {
        mDriver.Render(alpha, chassisPos, chassisAngle, false, true);
        mDriver.Render(alpha, chassisPos, chassisAngle, false, false);
    }
    if (mIsAmbulance) {
        // Patient inside rear compartment (z=0 behind stretcher straps/rail z=1, 1:1 CreatePatient order)
        const int patOrder[5] = { 1, 0, 2, 3, 4 };
        for (int k = 0; k < 5; ++k) {
            AmbPatientPart& pt = mAmbPatient[patOrder[k]];
            if (pt.body && pt.tex.GetWidth() > 0) {
                b2Vec2 pPos = (1.0f - alpha) * pt.prevPos + alpha * pt.body->GetPosition();
                float pAng = LerpAngle(pt.prevAngle, pt.body->GetAngle(), alpha) + pt.drawAngleOffset;
                float drawW = pt.flipX ? -pt.width : pt.width;
                Renderer2D::DrawSprite(&pt.tex, pPos.x, pPos.y, drawW, pt.height, pAng);
            }
        }
        if (mAmbParts[1].body && mAmbParts[1].tex.GetWidth() > 0) {
            b2Vec2 sPos = (1.0f - alpha) * mAmbParts[1].prevPos + alpha * mAmbParts[1].body->GetPosition();
            float sAng = LerpAngle(mAmbParts[1].prevAngle, mAmbParts[1].body->GetAngle(), alpha);
            Renderer2D::DrawSprite(&mAmbParts[1].tex, sPos.x, sPos.y, mAmbParts[1].width, mAmbParts[1].height, sAng);
        }
    }

    if (mIsElectric) {
        ElectricPart& p = mElectricParts[0];
        if (!p.detached && p.body && p.tex.GetWidth() > 0) {
            b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
            float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
            b2Vec2 drawPos = pPos + b2Mul(b2Rot(pAng), b2Vec2(0.444444f, -0.111111f));
            Renderer2D::DrawSprite(&p.tex, drawPos.x, drawPos.y, p.width, p.height, pAng);
        }
    }

    float sprW = (mConfig->sprite_width > 0.0f) ? mConfig->sprite_width : 3.40f;
    float sprH = (mConfig->sprite_height > 0.0f) ? mConfig->sprite_height : 1.45f;
    float ox = mConfig ? mConfig->sprite_offset_x : 0.0f;
    float oy = mConfig ? mConfig->sprite_offset_y : 0.0f;
    b2Vec2 spriteOffsetLocal(ox, oy);
    b2Vec2 spriteWorld = chassisPos + b2Mul(chassisRot, spriteOffsetLocal);
#ifdef HCR_HEADLESS_SNAPSHOT
    if (!mPatientCutaway)
#endif
    {
        Renderer2D::DrawSprite(&mTexChassis, spriteWorld.x, spriteWorld.y, sprW, sprH, chassisAngle);
    }

    // 4. Foreground vehicle parts (doors, roofs, wings, lamps)
#ifdef HCR_HEADLESS_SNAPSHOT
    if (!mHideFrontAttachments && !mPatientCutaway)
#endif
    {
        if (mIsPoliceCar) {
            for (int i = 0; i < 5; ++i) {
                PolicePart& p = mPoliceParts[i];
                if (!p.detached && p.body && p.tex.GetWidth() > 0) {
                    b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                    float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng);
                }
            }
            if (mSirenActive && !mIsDead && IsEmergencyLampIntact() && mTexPoliceLight.GetWidth() > 0) {
                float glowSize = 1.96923f * fabsf(1.2f * mPoliceLightPhase);
                if (glowSize > 0.005f) {
                    const float kPi = 3.14159265f;
                    bool redRight = (mPoliceLightPhase > 0.0f);
                    b2Vec2 lampAnchor = chassisPos + b2Mul(chassisRot, b2Vec2(-0.09231f, 1.63077f));
                    b2Vec2 centerOff = b2Mul(chassisRot, b2Vec2(redRight ? (0.5f * glowSize) : (-0.5f * glowSize), 0.0f));
                    b2Vec2 drawPos = lampAnchor + centerOff;
                    Renderer2D::DrawSprite(&mTexPoliceLight, drawPos.x, drawPos.y, glowSize, glowSize,
                                           redRight ? (chassisAngle + kPi) : chassisAngle, 0xC8FFFFFF);
                }
            }
        }
        if (mIsAmbulance) {
            for (int i = 0; i < 7; ++i) {
                AmbPart& p = mAmbParts[i];
                if (!p.isStretcher && !p.detached && p.body && p.tex.GetWidth() > 0) {
                    b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                    float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng);
                }
            }
            if (mSirenActive && !mIsDead && IsEmergencyLampIntact() && mTexPoliceLight.GetWidth() > 0) {
                float glowSize = 1.70667f * fabsf(1.2f * mPoliceLightPhase);
                if (glowSize > 0.005f) {
                    const float kPi = 3.14159265f;
                    bool redRight = (mPoliceLightPhase > 0.0f);
                    b2Vec2 lampAnchor = chassisPos + b2Mul(chassisRot, b2Vec2(0.10667f, 1.80f));
                    b2Vec2 centerOff = b2Mul(chassisRot, b2Vec2(redRight ? (0.5f * glowSize) : (-0.5f * glowSize), 0.0f));
                    b2Vec2 drawPos = lampAnchor + centerOff;
                    Renderer2D::DrawSprite(&mTexPoliceLight, drawPos.x, drawPos.y, glowSize, glowSize,
                                           redRight ? (chassisAngle + kPi) : chassisAngle, 0xC8FFFFFF);
                }
            }
        }
        if (mIsElectric) {
            for (int i = 1; i <= 2; ++i) {
                ElectricPart& p = mElectricParts[i];
                if (!p.detached && p.body && p.tex.GetWidth() > 0) {
                    b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                    float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng);
                }
            }
        }
        if (mIsHippieVan) {
            for (int i = 0; i < 7; ++i) {
                HippiePart& p = mHippieParts[i];
                if (!p.detached && p.body && p.tex.GetWidth() > 0) {
                    b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                    float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng);
                }
            }
        }
        for (int i = 0; i < mPartCount; ++i) {
            CarAttachment& p = mParts[i];
            Texture* drawTex = (p.useAltTex && p.altTex.GetWidth() > 0) ? &p.altTex : &p.tex;
            if (drawTex->GetWidth() <= 0) continue;
            if (!p.detached && p.layer == LAYER_FRONT_CHASSIS) {
                b2Vec2 partWorld = chassisPos + b2Mul(chassisRot, b2Vec2(p.localX, p.localY));
                Renderer2D::DrawSprite(drawTex, partWorld.x, partWorld.y, p.width, p.height, chassisAngle);
            }
        }
    }

    // 4b. ScrewFinger exhaust pipe (Z-order = 2 in libgame.so 0x117206: drawn IN FRONT of hull so curved elbow mounts visibly)
    if (isScrew && mScrewExhaust && mTexScrewExhaust.GetWidth() > 0) {
        b2Vec2 ePos = (1.0f - alpha) * mPrevScrewExhaust.position + alpha * mScrewExhaust->GetPosition();
        float eAng = LerpAngle(mPrevScrewExhaust.angle, mScrewExhaust->GetAngle(), alpha);
        Renderer2D::DrawSprite(&mTexScrewExhaust, ePos.x, ePos.y, 1.28f, 1.28f, eAng);
    }

    // 5. Rear & Front Wheels (Screwfinger ScrewVisual attached to B1 mScrewSubHull per libgame.so 0x118860..0x118a71 & 0x06cbd8)
    if (isScrew && mScrewSubHull) {
        b2Vec2 subPos = (1.0f - alpha) * mPrevScrewSubHull.position + alpha * mScrewSubHull->GetPosition();
        float subAng = LerpAngle(mPrevScrewSubHull.angle, mScrewSubHull->GetAngle(), alpha);
        b2Rot subRot(subAng);
        int screwTire1 = (mTireLevel < 1) ? 1 : ((mTireLevel > 15) ? 15 : mTireLevel);
        float screwScale = 1.0f + 0.125f * ((float)(screwTire1 - 1) / 14.0f);
        // Exact 1:1 libgame_x86.so (0x118860..0x118a08 + 0x06cbd8..0x06ce36) & assets/atlas/screwfinger.plist:
        //   placeholder = 5.688889 x 2.56m on B1 (y=-0.50m rel B0)
        //   screw_w = 0.85 * 5.688889 * (1.0 + 0.125 * (tire1 - 1) / 14)   [4.8356m L1 -> 5.4400m L15]
        //   screw-f0..7 (256x46), drillcover_bg (196x50), drillcover (189x51)
        const float screwW = 4.8356f * screwScale;
        const float screwH = screwW * (46.0f / 256.0f);
        const float bgW    = screwW * (196.0f / 256.0f);
        const float bgH    = screwW * (50.0f / 256.0f);
        const float covW   = screwW * (189.0f / 256.0f);
        const float covH   = screwW * (51.0f / 256.0f);
        // Relative to B1 (y=-0.50m rel B0): (0.2 - 0.5) * 2.56 = -0.768m (bottom -1.702m L1 vs roller -1.705m)
        // Cover/bg Y-offset from screw center: (c80ac - 0.50) * screwH = +0.15 * screwH
        const float screwOffY = -0.768f;
        const float coverOffY = screwOffY + 0.15f * screwH;
        if (mTexScrewBg.GetWidth() > 0) {
            b2Vec2 bgPos = subPos + b2Mul(subRot, b2Vec2(-0.15f, coverOffY));
            Renderer2D::DrawSprite(&mTexScrewBg, bgPos.x, bgPos.y, bgW, bgH, subAng);
        }
        int frame = ((int)floorf(-rearAngle * 4.5f)) & 7;
        if (mTexScrewFrames[frame].GetWidth() > 0) {
            b2Vec2 screwPos = subPos + b2Mul(subRot, b2Vec2(0.0f, screwOffY));
            Renderer2D::DrawSprite(&mTexScrewFrames[frame], screwPos.x, screwPos.y, screwW, screwH, subAng);
        }
        if (mTexScrewCover.GetWidth() > 0) {
            b2Vec2 covPos = subPos + b2Mul(subRot, b2Vec2(0.0f, coverOffY));
            Renderer2D::DrawSprite(&mTexScrewCover, covPos.x, covPos.y, covW, covH, subAng);
        }
    } else if (isScrew && mRearWheel && mFrontWheel) {
        b2Vec2 span = frontPos - rearPos;
        float trkAngle = atan2f(span.y, span.x);
        b2Rot trkRot(trkAngle);
        b2Vec2 mid = 0.5f * (rearPos + frontPos);
        if (mTexScrewBg.GetWidth() > 0) {
            b2Vec2 bgPos = mid + b2Mul(trkRot, b2Vec2(-0.22f, 0.16f));
            Renderer2D::DrawSprite(&mTexScrewBg, bgPos.x, bgPos.y, 3.48f, 0.89f, trkAngle);
        }
        int frame = ((int)floorf(-rearAngle * 4.5f)) & 7;
        if (mTexScrewFrames[frame].GetWidth() > 0) {
            b2Vec2 screwPos = mid + b2Mul(trkRot, b2Vec2(0.0f, -0.02f));
            Renderer2D::DrawSprite(&mTexScrewFrames[frame], screwPos.x, screwPos.y, 4.45f, 0.68f, trkAngle);
        }
        if (mTexScrewCover.GetWidth() > 0) {
            b2Vec2 covPos = mid + b2Mul(trkRot, b2Vec2(0.06f, 0.16f));
            Renderer2D::DrawSprite(&mTexScrewCover, covPos.x, covPos.y, 3.36f, 0.91f, trkAngle);
        }
    } else {
        bool isTractor = (strcmp(cid, "tractor") == 0);
        if (mRearWheel && !wheelsBehindChassis && (!mConfig || mConfig->hide_wheels == 0)) {
            float rearRadius = mIsElectric ? mElectricTireRadius : ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius);
            if (isTractor) {
                const float softR = 1.09f;
                float rimScale[16];
                for (int k = 0; k < 16; ++k) rimScale[k] = 1.0f;
                if (mTerrain) {
                    const float kStep = 6.283185307f / 16.0f;
                    bool compressed[16];
                    float squat = mDragsterRearSquish;
                    for (int k = 0; k < 16; ++k) {
                        compressed[k] = false;
                        float ak = rearAngle + (float)k * kStep;
                        float cs = cosf(ak), sn = sinf(ak);
                        float wx = rearPos.x + cs * softR;
                        float wy = rearPos.y + sn * softR;
                        float gy = mTerrain->GetBridgeOrTerrainHeightAtX(wx);
                        if (sn < -0.15f) {
                            float effGy = gy + squat * softR;
                            if (wy < effGy) {
                                float targetR = (effGy - rearPos.y) / sn;
                                float sc = clampf(targetR / softR, 0.76f, 1.0f);
                                rimScale[k] = sc;
                                if (sc < 0.985f) compressed[k] = true;
                            }
                        }
                    }
                    for (int k = 0; k < 16; ++k) {
                        if (compressed[k]) {
                            int prev = (k + 15) & 15;
                            int next = (k + 1) & 15;
                            if (!compressed[prev]) rimScale[prev] = clampf(rimScale[prev] + 0.04f, 0.76f, 1.06f);
                            if (!compressed[next]) rimScale[next] = clampf(rimScale[next] + 0.04f, 0.76f, 1.06f);
                        }
                    }
                }
                Renderer2D::DrawSoftWheel(&mTexTire, rearPos.x, rearPos.y, softR, rearAngle, rimScale);
            } else if (strcmp(cid, "dragster") == 0) {
                // Lightweight zero-extra-body deformable ("мятое") rear drag slick using single 16-tri batch
                const float softR = rearRadius * 1.075f;
                float rimScale[16];
                for (int k = 0; k < 16; ++k) rimScale[k] = 1.0f;
                if (mTerrain) {
                    const float kStep = 6.283185307f / 16.0f;
                    bool compressed[16];
                    float squat = mDragsterRearSquish;
                    for (int k = 0; k < 16; ++k) {
                        compressed[k] = false;
                        float ak = rearAngle + (float)k * kStep;
                        float cs = cosf(ak), sn = sinf(ak);
                        float wx = rearPos.x + cs * softR;
                        float wy = rearPos.y + sn * softR;
                        float gy = mTerrain->GetBridgeOrTerrainHeightAtX(wx);
                        if (sn < -0.15f) {
                            float effGy = gy + squat * softR;
                            if (wy < effGy) {
                                float targetR = (effGy - rearPos.y) / sn;
                                float sc = clampf(targetR / softR, 0.80f, 1.0f);
                                rimScale[k] = sc;
                                if (sc < 0.985f) compressed[k] = true;
                            }
                        }
                    }
                    // Subtle sidewall bulge next to flattened contact patch
                    for (int k = 0; k < 16; ++k) {
                        if (compressed[k]) {
                            int prev = (k + 15) & 15;
                            int next = (k + 1) & 15;
                            if (!compressed[prev]) rimScale[prev] = clampf(rimScale[prev] + 0.035f, 0.80f, 1.05f);
                            if (!compressed[next]) rimScale[next] = clampf(rimScale[next] + 0.035f, 0.80f, 1.05f);
                        }
                    }
                }
                Renderer2D::DrawSoftWheel(&mTexTire, rearPos.x, rearPos.y, softR, rearAngle, rimScale);
            } else {
                if (mIsElectric && !mElectricFlashActive && !mElectricCooldownActive) {
                    DrawElectricWheelGlowBack(&mTexElectricGlowCore, rearPos, rearRadius, mElectricGlowAlpha);
                }
                float diameter = rearRadius * 2.15f;
                Renderer2D::DrawSprite(&mTexTire, rearPos.x, rearPos.y, diameter, diameter, rearAngle);
                if (mIsElectric && (!mElectricCooldownActive || mElectricFlashActive)) {
                    DrawElectricWheelGlowFront(&mTexElectricGlowSoft, rearPos, rearRadius, GetElectricChargeRatio(),
                                               mElectricGlowAlpha, mElectricFlashActive, mElectricFlashScale, mElectricFlashAlpha);
                }
            }
        }

        if (!mConfig || mConfig->hide_wheels == 0) {
            float exRadius = (mRearWheel && mRearWheel->GetFixtureList() && mRearWheel->GetFixtureList()->GetShape())
                ? mRearWheel->GetFixtureList()->GetShape()->m_radius
                : ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius);
            float exDiam = exRadius * 2.15f;
            for (int i = 0; i < mExtraWheelCount; ++i) {
                if (mExtraWheels[i]) {
                    Renderer2D::DrawSprite(&mTexTire, extraPos[i].x, extraPos[i].y, exDiam, exDiam, extraAngle[i]);
                }
            }
        }

        if (mFrontWheel && !singleWheel && !wheelsBehindChassis && (!mConfig || mConfig->hide_wheels == 0)) {
            float frontRadius = mIsElectric ? mElectricTireRadius : ((mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : mConfig->wheel_radius);
            if (mIsElectric && !mElectricFlashActive && !mElectricCooldownActive) {
                DrawElectricWheelGlowBack(&mTexElectricGlowCore, frontPos, frontRadius, mElectricGlowAlpha);
            }
            float diameter = isTractor ? (frontRadius * 2.00f) : (frontRadius * 2.15f);
            Renderer2D::DrawSprite(&mTexFrontTire, frontPos.x, frontPos.y, diameter, diameter, frontAngle);
            if (mIsElectric && (!mElectricCooldownActive || mElectricFlashActive)) {
                DrawElectricWheelGlowFront(&mTexElectricGlowSoft, frontPos, frontRadius, GetElectricChargeRatio(),
                                           mElectricGlowAlpha, mElectricFlashActive, mElectricFlashScale, mElectricFlashAlpha);
            }
        }
    }

    // 6. Over-wheel fenders/arches, open-cockpit driver, and detached Box2D debris
    if (!isScrew) {
        for (int i = 0; i < mPartCount; ++i) {
            CarAttachment& p = mParts[i];
            Texture* drawTex = (p.useAltTex && p.altTex.GetWidth() > 0) ? &p.altTex : &p.tex;
            if (drawTex->GetWidth() <= 0) continue;
            if (!p.detached && p.layer == LAYER_OVER_WHEELS) {
                b2Vec2 partWorld = chassisPos + b2Mul(chassisRot, b2Vec2(p.localX, p.localY));
                Renderer2D::DrawSprite(drawTex, partWorld.x, partWorld.y, p.width, p.height, chassisAngle);
            }
        }
    }
#ifdef HCR_HEADLESS_SNAPSHOT
    if (!mPatientCutaway)
#endif
    {
        mDriver.Render(alpha, chassisPos, chassisAngle, true, false);
        mDriver.Render(alpha, chassisPos, chassisAngle, false, true, true);
    }
    if (mIsPoliceCar) {
        for (int i = 0; i < 5; ++i) {
            PolicePart& p = mPoliceParts[i];
            if (p.detached && p.fadeTimer > 0.0f && p.body && p.tex.GetWidth() > 0) {
                b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                float fade = (p.fadeTimer < 2.0f) ? clampf(p.fadeTimer * 0.5f, 0.0f, 1.0f) : 1.0f;
                unsigned int a = (unsigned int)(fade * 255.0f);
                unsigned int col = (a << 24) | 0x00FFFFFFu;
                Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng, col);
            }
        }
    }
    if (mIsAmbulance) {
        for (int i = 0; i < 7; ++i) {
            AmbPart& p = mAmbParts[i];
            if (p.detached && p.fadeTimer > 0.0f && p.body && p.tex.GetWidth() > 0) {
                b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                float fade = (p.fadeTimer < 2.0f) ? clampf(p.fadeTimer * 0.5f, 0.0f, 1.0f) : 1.0f;
                unsigned int a = (unsigned int)(fade * 255.0f);
                unsigned int col = (a << 24) | 0x00FFFFFFu;
                Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng, col);
            }
        }
    }
    if (mIsElectric) {
        ElectricPart& p = mElectricParts[0];
        if (p.detached && p.fadeTimer > 0.0f && p.body && p.tex.GetWidth() > 0) {
            b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
            float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
            b2Vec2 drawPos = pPos + b2Mul(b2Rot(pAng), b2Vec2(0.444444f, -0.111111f));
            float fade = (p.fadeTimer < 2.0f) ? clampf(p.fadeTimer * 0.5f, 0.0f, 1.0f) : 1.0f;
            unsigned int a = (unsigned int)(fade * 255.0f);
            unsigned int col = (a << 24) | 0x00FFFFFFu;
            Renderer2D::DrawSprite(&p.tex, drawPos.x, drawPos.y, p.width, p.height, pAng, col);
        }
    }
    if (mIsHippieVan) {
        for (int i = 0; i < 7; ++i) {
            HippiePart& p = mHippieParts[i];
            if (p.detached && p.fadeTimer > 0.0f && p.body && p.tex.GetWidth() > 0) {
                b2Vec2 pPos = (1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition();
                float pAng = LerpAngle(p.prevAngle, p.body->GetAngle(), alpha);
                float fade = (p.fadeTimer < 2.0f) ? clampf(p.fadeTimer * 0.5f, 0.0f, 1.0f) : 1.0f;
                unsigned int a = (unsigned int)(fade * 255.0f);
                unsigned int col = (a << 24) | 0x00FFFFFFu;
                Renderer2D::DrawSprite(&p.tex, pPos.x, pPos.y, p.width, p.height, pAng, col);
            }
        }
    }
    for (int i = 0; i < mPartCount; ++i) {
        CarAttachment& p = mParts[i];
        Texture* drawTex = (p.useAltTex && p.altTex.GetWidth() > 0) ? &p.altTex : &p.tex;
        if (p.detached && drawTex->GetWidth() > 0) {
            b2Vec2 pPos;
            float pAng;
            if (p.debrisSlot >= 0 && mDebris[p.debrisSlot].body) {
                const DebrisSlot& ds = mDebris[p.debrisSlot];
                pPos = (1.0f - alpha) * ds.prev.position + alpha * ds.body->GetPosition();
                pAng = LerpAngle(ds.prev.angle, ds.body->GetAngle(), alpha);
            } else {
                pPos = (1.0f - alpha) * p.prevPos + alpha * p.worldPos;
                pAng = LerpAngle(p.prevAngle, p.angle, alpha);
            }
            Renderer2D::DrawSprite(drawTex, pPos.x, pPos.y, p.width, p.height, pAng);
        }
    }
    Renderer2D::SetSpriteTint(prevSpriteTint);
}

bool PlayerCar::ConsumeElectricOverheatEvent() {
    bool pending = mElectricOverheatSfxPending;
    mElectricOverheatSfxPending = false;
    return pending;
}

static float ComputeWheelSignedSlip(b2Body* wheel, float radius) {
    if (!wheel || radius <= 0.0f) return 0.0f;
    b2Vec2 wv = wheel->GetLinearVelocity();
    float spd = wv.Length();
    float signedSpd = (wv.x > 0.0f) ? -spd : spd;
    float slip = wheel->GetAngularVelocity() * radius - signedSpd;
    if (slip < -6.0f) slip = -6.0f;
    if (slip > 6.0f) slip = 6.0f;
    return slip;
}

float PlayerCar::GetRearWheelSlip() const {
    float r = (mConfig && mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : (mConfig ? mConfig->wheel_radius : 0.40f);
    return ComputeWheelSignedSlip(mRearWheel, r);
}

float PlayerCar::GetFrontWheelSlip() const {
    float r = (mConfig && mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : (mConfig ? mConfig->wheel_radius : 0.40f);
    return ComputeWheelSignedSlip(mFrontWheel, r);
}
