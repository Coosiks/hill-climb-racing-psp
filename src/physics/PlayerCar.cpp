#include "PlayerCar.h"
#include "Terrain.h"
#include "core/Config.h"
#include "audio/AudioEngine.h"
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
      mConfig(vConfig ? vConfig : &Config::VehicleJeep),
      mTerrain(terrain),
      mFuel(Config::Physics.max_fuel * (mConfig->fourth_upgrade_type == 1
              ? powf(mConfig->upg_mult_fuel, (float)awdLvl) : 1.0f)),
      mMaxFuel(mFuel),
      mEngineRev(0.0f), mIsDead(false), mOutOfFuel(false),
      mThrottleActive(false), mBrakeActive(false), mThrusterActive(false),
      mTurbo(0.0f), mAirTime(0.0f), mAirFrames(0), mAirRotation(0.0f), mLastAngle(0.0f), mFlipsCount(0),
      mPrevInAir(false), mPendingAirTimeBonus(0), mPendingAirTimeSeconds(0.0f),
      mWheelieTime(0.0f), mPendingWheelieBonus(0), mPendingWheelieTime(0.0f),
      mPartCount(0), mNextDebrisCursor(0),
      mHasPendingImpact(false), mPendingImpactImpulse(0.0f), mPendingImpactPoint(0.0f, 0.0f),
      mRaceCarWingIntact(true),
      mSpecialAnimPhase(0.0f), mPrevAntennaVel(0.0f, 0.0f), mAntennaAccSmooth(0.0f),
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
      mElectricCooldownActive(false), mElectricCooldownTimer(0.0f),
      mBaseChassisLinearDamping(0.0f), mBaseChassisAngularDamping(0.0f),
      mEmergencySmoothedRPM(1.0f), mEmergencyThrottleSmooth(0.0f),
      mEmergencyThrottleHeldTime(0.0f), mEmergencyBrakingSkid(false),
      mIsDieselTruck(false), mDieselTurbo(0.0f), mDieselEngineRev(1.0f),
      mDieselThrottleSmooth(0.0f), mDieselEngineActive(false)
#ifdef HCR_HEADLESS_SNAPSHOT
      , mHideFrontAttachments(false)
      , mPatientCutaway(false)
#endif
{

    for (int i = 0; i < 4; ++i) {
        mAntennaSegAng[i] = 0.0f;
        mAntennaSegVel[i] = 0.0f;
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
    mIsPoliceCar = (strcmp(cid, "policecar") == 0);
    mIsAmbulance = (strcmp(cid, "ambulance") == 0);
    mIsElectric = (strcmp(cid, "electric") == 0);
    mIsDieselTruck = (strcmp(cid, "dieseltruck") == 0);
    const char* bodyTex = (mConfig && mConfig->body_texture[0]) ? mConfig->body_texture : "assets/Car.png";
    const char* rearTireTex = (mConfig && mConfig->rear_wheel_texture[0]) ? mConfig->rear_wheel_texture :
                              ((mConfig && mConfig->wheel_texture[0]) ? mConfig->wheel_texture : "assets/Tire.png");
    const char* frontTireTex = (mConfig && mConfig->front_wheel_texture[0]) ? mConfig->front_wheel_texture :
                               ((mConfig && mConfig->wheel_texture[0]) ? mConfig->wheel_texture : "assets/Tire.png");

    mTexChassis.LoadPNG(bodyTex);
    mTexTire.LoadPNG(rearTireTex);
    mTexFrontTire.LoadPNG(frontTireTex);

    if (mIsPoliceCar || mIsAmbulance) {
        mTexPoliceLight.LoadPNG("assets/car-police-light.png");
    }

    if (strcmp(cid, "screwfinger") == 0) {
        char fpath[64];
        for (int s = 0; s < 8; ++s) {
            snprintf(fpath, sizeof(fpath), "assets/screwfinger-screw-f%d.png", s);
            mTexScrewFrames[s].LoadPNG(fpath);
        }
        mTexExtraDetail.LoadPNG("assets/antenna.png");
    } else if (strcmp(cid, "jeep") == 0 || strcmp(cid, "race_car") == 0 || strcmp(cid, "monster_truck") == 0) {
        mTexExtraDetail.LoadPNG("assets/antenna.png");
    }

    if (!mIsPoliceCar && !mIsAmbulance && !mIsElectric && !mIsDieselTruck) {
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
    if (mIsPoliceCar || mIsAmbulance || mIsDieselTruck) {
        bd.linearDamping = 0.0f;
        bd.angularDamping = 0.0f;
        bd.bullet = !mIsDieselTruck;
    } else if (mIsElectric) {
        bd.angularDamping = 2.0f;
    }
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

    // Derive CoM & inertia from polygon geometry and lower CoM dynamically with suspension upgrades (v1.30.0 parity)
    b2MassData md;
    mChassis->GetMassData(&md);
    b2Vec2 origCenter = md.center;
    float I_cm = md.I - md.mass * b2Dot(origCenter, origCenter);
    float minInertia = (strcmp(cid, "motocross") == 0) ? 0.30f : 1.20f;
    if (I_cm < minInertia) I_cm = minInertia;
    float newComY = origCenter.y;
    if (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0) {
        int dropLvl = (mSuspensionLevel > 1) ? (mSuspensionLevel - 1) : 0;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
        float minWheelY = fminf(mConfig->rear_wheel_offset[1], mConfig->front_wheel_offset[1]);
        if (newComY < minWheelY + 0.15f) newComY = minWheelY + 0.15f;
    } else if (strcmp(cid, "touristbus") == 0) {
        int dropLvl = (mSuspensionLevel > 1) ? (mSuspensionLevel - 1) : 0;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
    } else if (strcmp(cid, "jeep") == 0) {
        int dropLvl = (mSuspensionLevel > 1) ? (mSuspensionLevel - 1) : 0;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
    } else if (strcmp(cid, "race_car") == 0) {
        int dropLvl = (mSuspensionLevel > 1) ? (mSuspensionLevel - 1) : 0;
        newComY = origCenter.y - 0.045f * (float)dropLvl;
    } else if (strcmp(cid, "monster_truck") == 0) {
        int dropLvl = (mSuspensionLevel > 1) ? (mSuspensionLevel - 1) : 0;
        newComY = origCenter.y - 0.05f * (float)dropLvl;
        float minWheelY = fminf(mConfig->rear_wheel_offset[1], mConfig->front_wheel_offset[1]);
        if (newComY < minWheelY + 0.05f) newComY = minWheelY + 0.05f;
    } else if (strcmp(cid, "hippievan") == 0) {
        newComY = origCenter.y - 0.90f;
    } else if (strcmp(cid, "tractor") == 0) {
        int dropLvl = (mAWDLevel > 1) ? (mAWDLevel - 1) : 0;
        newComY = origCenter.y - 0.035f * (float)dropLvl;
    } else if (mIsPoliceCar) {
        int cappedSusp = (mSuspensionLevel > 15) ? 15 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel);
        newComY = origCenter.y - 0.045f * (float)cappedSusp;
    } else if (mIsAmbulance) {
        int cappedSusp = (mSuspensionLevel > 16) ? 16 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel);
        newComY = origCenter.y - 0.045f * (float)cappedSusp;
    } else if (mIsDieselTruck) {
        int cappedSusp = (mSuspensionLevel > 15) ? 15 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel);
        newComY = origCenter.y - 0.045f * (float)cappedSusp;
    } else if (mIsElectric) {
        int maxEng = (mEngineLevel > mAWDLevel) ? mEngineLevel : mAWDLevel;
        int tier = (maxEng >= 18) ? 1 : 0;
        newComY = origCenter.y - 0.40f * (float)tier;
    } else {
        float comDropPerLvl = 0.015f;
        int cappedCoMLvl = (mSuspensionLevel > 15) ? 15 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel);
        float comDrop = fminf(0.10f + (float)cappedCoMLvl * comDropPerLvl, 0.30f);
        float minWheelY = fminf(mConfig->rear_wheel_offset[1], mConfig->front_wheel_offset[1]);
        newComY = origCenter.y - comDrop;
        if (newComY < minWheelY + 0.15f) newComY = minWheelY + 0.15f;
    }
    float electricComShiftX = (mIsElectric && ((mEngineLevel > mAWDLevel ? mEngineLevel : mAWDLevel) >= 18)) ? 0.13f : 0.0f;
    md.center.Set(mIsAmbulance ? (origCenter.x + 2.0f) : (origCenter.x + electricComShiftX), newComY);
    md.I = I_cm + md.mass * b2Dot(md.center, md.center);
    mChassis->SetMassData(&md);

    // 4th Upgrade: STABILITY (type 4) - increases base chassis angular damping
    if (mConfig && mConfig->fourth_upgrade_type == 4) {
        mChassis->SetAngularDamping(0.8f + 0.25f * (float)mAWDLevel);
    }
    mBaseChassisLinearDamping = mChassis->GetLinearDamping();
    mBaseChassisAngularDamping = mChassis->GetAngularDamping();

    // 2. Create Wheels (offsets and properties from mConfig)
    bool singleWheel = mConfig && fabsf(mConfig->front_wheel_offset[0] - mConfig->rear_wheel_offset[0]) < 0.05f;
    bool isScrewVeh = (mConfig && strcmp(cid, "screwfinger") == 0);
    bool isMotocrossVeh = (mConfig && (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0));
    bool isTractorVeh = (mConfig && strcmp(cid, "tractor") == 0);
    bool isTouristBusVeh = (mConfig && strcmp(cid, "touristbus") == 0);
    bool isHippieVeh = (mConfig && strcmp(cid, "hippievan") == 0);
    bool isJeepVeh = (mConfig && strcmp(cid, "jeep") == 0);
    bool isMonsterTruckVeh = (mConfig && strcmp(cid, "monster_truck") == 0);
    bool isRaceCarVeh = (mConfig && strcmp(cid, "race_car") == 0);

    float wheelFriction = mIsElectric
        ? fmaxf(0.50f, 2.0f * (float)((mTireLevel > mEngineLevel) ? mTireLevel : mEngineLevel) / 18.0f)
        : (isMotocrossVeh
        ? (1.85f * powf(1.115f, (float)mTireLevel))
        : (isTouristBusVeh
            ? (0.75f * powf(1.115f, (float)mTireLevel))
            : (isTractorVeh
                ? (0.80f * powf(1.15f, (float)mTireLevel))
                : (isJeepVeh
                    ? (0.50f * powf(1.115f, (float)mTireLevel))
                    : (isMonsterTruckVeh
                        ? (0.65f * powf(1.115f, (float)mTireLevel))
                        : (isRaceCarVeh
                            ? (1.25f * powf(1.115f, (float)mTireLevel))
                            : (mConfig->wheel_base_friction * powf(mConfig->upg_mult_tires, mTireLevel))))))));
    float rearFriction = wheelFriction;
    float frontFriction = wheelFriction;
    if (isMotocrossVeh) {
        frontFriction = 0.15f * wheelFriction;
    }

    int elecTireLvl = (mTireLevel > 16) ? 16 : ((mTireLevel < 0) ? 0 : mTireLevel);
    mElectricTireRadius = 0.50f + 0.026f * (float)elecTireLvl;
    float rearRadius = mIsElectric ? mElectricTireRadius : ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius);
    float frontRadius = mIsElectric ? mElectricTireRadius : ((mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : mConfig->wheel_radius);

    b2CircleShape rearWheelShape;
    rearWheelShape.m_radius = rearRadius;

    b2FixtureDef rwfd;
    rwfd.shape = &rearWheelShape;
    rwfd.density = mIsElectric ? (0.15f - 0.006f * rearRadius) : (isTractorVeh ? 0.60f : mConfig->wheel_density);
    rwfd.friction = rearFriction;
    rwfd.restitution = isTractorVeh ? 0.0f : mConfig->wheel_restitution;
    rwfd.filter.categoryBits = CAT_WHEEL;
    // Hidden hovercraft wheels act as zero-friction circular hull bumpers against terrain peaks
    rwfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;

    // Rear Wheel
    if (mIsPoliceCar || mIsAmbulance) {
        bd.bullet = false;
    }
    b2Vec2 rearPos = startPos + b2Vec2(mConfig->rear_wheel_offset[0], mConfig->rear_wheel_offset[1]);
    bd.position = rearPos;
    mRearWheel = mWorld->CreateBody(&bd);
    mRearWheel->CreateFixture(&rwfd);

    // Front Wheel (skip duplicate overlapping wheel body on single-wheel vehicles like OneWheeler)
    b2Vec2 frontPos = startPos + b2Vec2(mConfig->front_wheel_offset[0], mConfig->front_wheel_offset[1]);
    if (!singleWheel) {
        b2CircleShape frontWheelShape;
        frontWheelShape.m_radius = frontRadius;

        b2FixtureDef fwfd;
        fwfd.shape = &frontWheelShape;
        fwfd.density = mIsElectric ? (0.15f - 0.006f * frontRadius) : (isTractorVeh ? 0.50f : mConfig->wheel_density);
        fwfd.friction = frontFriction;
        fwfd.restitution = isTractorVeh ? 0.0f : mConfig->wheel_restitution;
        fwfd.filter.categoryBits = CAT_WHEEL;
        fwfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;

        bd.position = frontPos;
        mFrontWheel = mWorld->CreateBody(&bd);
        mFrontWheel->CreateFixture(&fwfd);
    }

    // 3. Create Wheel Joints (soft bouncy stock lvl 0, progressively firmer up to lvl 15)
    int cappedFreqLvl = (mSuspensionLevel > 15) ? 15 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel);
    float springFreq = mIsElectric
        ? 8.0f
        : (mIsDieselTruck
        ? 3.0f
        : (mIsAmbulance
        ? 4.50f
        : (mIsPoliceCar
        ? 3.50f
        : ((strcmp(cid, "motocross") == 0)
        ? 3.5f
        : ((strcmp(cid, "quadbike") == 0)
            ? 3.25f
            : (isTouristBusVeh
                ? 5.0f
                : (isHippieVeh || isRaceCarVeh
                    ? 5.50f
                    : ((isJeepVeh || isMonsterTruckVeh)
                        ? 3.0f
                        : (mConfig->base_spring_freq * (1.0f + 0.022f * (float)cappedFreqLvl))))))))));
    int cappedDampLvl = (mSuspensionLevel > 14) ? 14 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel);
    float dampMult = (strcmp(cid, "onewheeler") == 0) ? 1.15f : 1.11f;
    float springDamp = mIsElectric
        ? 2.0f
        : (mIsDieselTruck
        ? (0.20f * powf(1.11f, (float)((mSuspensionLevel > 15) ? 15 : ((mSuspensionLevel > 0) ? mSuspensionLevel : 0))))
        : (mIsAmbulance
        ? (0.20f * powf(1.103f, (float)((mSuspensionLevel > 16) ? 16 : ((mSuspensionLevel > 0) ? mSuspensionLevel : 0))))
        : (mIsPoliceCar
        ? (0.20f * powf(1.11f, (float)((mSuspensionLevel > 15) ? 15 : ((mSuspensionLevel > 0) ? mSuspensionLevel : 0))))
        : (isHippieVeh
        ? (0.20f * powf(1.103f, (float)((mSuspensionLevel > 20) ? 20 : ((mSuspensionLevel < 0) ? 0 : mSuspensionLevel))))
        : ((isMonsterTruckVeh || isRaceCarVeh)
            ? (0.20f * powf(1.11f, (float)((mSuspensionLevel > 0) ? mSuspensionLevel : 0)))
            : ((strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0 || isTouristBusVeh || isJeepVeh)
                ? (0.2f * powf(1.11f, (float)cappedDampLvl))
                : fminf(mConfig->base_spring_damp * powf(dampMult, (float)cappedDampLvl), 0.78f)))))));
    b2Vec2 axis(0.0f, 1.0f); // Upwards
    bool bigTravel  = (strcmp(cid, "monster_truck") == 0);
    bool bikeTravel = (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0);
    bool busTravel  = (strcmp(cid, "touristbus") == 0);
    bool lowSlung   = (strcmp(cid, "race_car") == 0);
    bool screwTravel = isScrewVeh;
    float lowerLim = bigTravel ? -0.38f : (bikeTravel ? -0.22f : (busTravel ? -0.22f : (lowSlung ? -0.28f : (screwTravel ? -0.50f : -0.38f))));
    float upperLim = bigTravel ?  0.58f : (bikeTravel ?  0.34f : (busTravel ?  0.34f : (lowSlung ?  0.34f : (screwTravel ?  0.50f :  0.52f))));

    float initMotorCap = (mIsPoliceCar || mIsAmbulance || mIsElectric || mIsDieselTruck) ? 500.0f : ((mConfig->base_motor_torque > 0.0f) ? (mConfig->base_motor_torque * 2.0f) : 20.0f);

    // Rear Wheel Joint
    b2WheelJointDef jd;
    b2Vec2 rearAxis = mIsElectric ? b2Vec2(0.30f, 1.0f) : axis;
    rearAxis.Normalize();
    jd.Initialize(mChassis, mRearWheel, mRearWheel->GetPosition(), rearAxis);
    jd.frequencyHz = isTractorVeh ? 6.0f : springFreq;
    jd.dampingRatio = isTractorVeh ? 0.50f : springDamp;
    jd.maxMotorTorque = initMotorCap;
    jd.motorSpeed = 0.0f;
    jd.enableMotor = (mConfig->drive_type == 0 || mConfig->drive_type == 2);
    jd.enableLimit = !(isTouristBusVeh || isHippieVeh || isTractorVeh || mIsPoliceCar || mIsAmbulance || mIsElectric || mIsDieselTruck);
    jd.lowerTranslation = lowerLim;
    jd.upperTranslation = upperLim;
    mRearJoint = (b2WheelJoint*)mWorld->CreateJoint(&jd);

    // Front Wheel Joint
    if (mFrontWheel) {
        b2Vec2 frontAxis = axis;
        if (isMotocrossVeh) {
            frontAxis.Set(-0.45f, 1.0f);
            frontAxis.Normalize();
        } else if (mIsElectric) {
            frontAxis.Set(-0.30f, 1.0f);
            frontAxis.Normalize();
        }
        jd.Initialize(mChassis, mFrontWheel, mFrontWheel->GetPosition(), frontAxis);
        jd.frequencyHz = isTractorVeh ? 5.0f : springFreq;
        jd.dampingRatio = isTractorVeh ? 1.35f : springDamp;
        jd.maxMotorTorque = initMotorCap;
        jd.motorSpeed = 0.0f;
        bool frontMotor = mIsElectric || (mConfig->drive_type == 1) || (mConfig->drive_type == 2 && (mConfig->fourth_upgrade_type != 0 || mAWDLevel > 0));
        jd.enableMotor = frontMotor;
        jd.enableLimit = !(isTouristBusVeh || isHippieVeh || isTractorVeh || mIsPoliceCar || mIsAmbulance || mIsElectric || mIsDieselTruck);
        jd.lowerTranslation = lowerLim;
        jd.upperTranslation = upperLim;
        mFrontJoint = (b2WheelJoint*)mWorld->CreateJoint(&jd);
    }

    // Extra multi-wheel / multi-axle roadwheels (ScrewFinger 6)
    b2Vec2 extraPositions[MAX_EXTRA_WHEELS];
    int extraCount = 0;
    if (isScrewVeh && mFrontWheel) {
        extraCount = 4;
        for (int i = 0; i < extraCount; ++i) {
            float t = (float)(i + 1) / 5.0f;
            extraPositions[i] = (1.0f - t) * rearPos + t * frontPos;
        }
    }

    mExtraWheelCount = extraCount;
    if (extraCount > 0) {
        b2CircleShape exShape;
        exShape.m_radius = rearRadius;
        b2FixtureDef ewfd;
        ewfd.shape = &exShape;
        ewfd.density = mConfig->wheel_density * ((extraCount >= 4) ? 0.55f : 0.85f);
        ewfd.friction = rearFriction;
        ewfd.restitution = mConfig->wheel_restitution;
        ewfd.filter.categoryBits = CAT_WHEEL;
        ewfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;

        for (int i = 0; i < extraCount; ++i) {
            bd.position = extraPositions[i];
            mExtraWheels[i] = mWorld->CreateBody(&bd);
            mExtraWheels[i]->CreateFixture(&ewfd);

            jd.Initialize(mChassis, mExtraWheels[i], mExtraWheels[i]->GetPosition(), axis);
            jd.frequencyHz = springFreq;
            jd.dampingRatio = springDamp;
            jd.maxMotorTorque = initMotorCap;
            jd.motorSpeed = 0.0f;
            jd.enableMotor = true;
            jd.enableLimit = true;
            jd.lowerTranslation = lowerLim;
            jd.upperTranslation = upperLim;
            mExtraJoints[i] = (b2WheelJoint*)mWorld->CreateJoint(&jd);
            mExtraWheelDriven[i] = true;
        }
    }

    // 4. Create Driver Rig & static pre-allocated DebrisPool (or PoliceCar 5 real Box2D parts)
    mDriver.Init(mWorld, mChassis, mConfig, startPos);
    if (mIsPoliceCar) {
        InitPoliceParts(startPos);
    } else if (mIsAmbulance) {
        InitAmbulanceParts(startPos);
        InitAmbulancePatient(startPos);
    } else if (mIsElectric) {
        InitElectricParts(startPos);
    } else if (!mIsDieselTruck) {
        InitDebrisPool();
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
        { "screwfinger", "assets/car-screwfinger-exhaust.png",   NULL, -1.98f,  0.32f, 0.96f, 0.96f, LAYER_FRONT_CHASSIS,  false, false, false },
        { "screwfinger", "assets/screwfinger-drillcover_bg.png", NULL, -0.22f, -0.74f, 3.48f, 0.89f, LAYER_OVER_WHEELS,    false, false, false },
        { "screwfinger", "assets/screwfinger-drillcover.png",    NULL,  0.06f, -0.74f, 3.36f, 0.91f, LAYER_OVER_WHEELS,    true,  false, false },
        { "tractor",     "assets/car-tractor-steering-wheel.png",NULL, -0.0977f, 1.0719f, 0.8366f, 0.8366f, LAYER_BEHIND_CHASSIS, false, false, false },
        { "hippievan",   "assets/car-hippievan-cockpit.png",     NULL,  1.850f,  1.415f, 1.588f, 1.188f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-roof.png",        NULL, -0.810f,  1.460f, 4.071f, 1.153f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-frontpiece.png",  NULL,  1.900f,  2.010f, 0.776f, 0.494f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-frontdoor.png",   NULL,  1.895f,  0.510f, 1.412f, 2.430f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-mirror.png",      NULL,  2.105f,  0.960f, 0.341f, 0.776f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-leftdoor.png",    NULL, -0.185f,  0.455f, 0.856f, 2.531f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-rightdoor.png",   NULL,  0.680f,  0.455f, 0.879f, 2.531f, LAYER_FRONT_CHASSIS,  true,  false, false },
        { "hippievan",   "assets/car-hippievan-lamp.png",        NULL,  2.870f, -0.090f, 0.294f, 0.671f, LAYER_FRONT_CHASSIS,  true,  false, true  }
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
    for (int i = 0; i < mPartCount; ++i) {
        if (mParts[i].breakable && !mParts[i].detached) {
            DetachPart(i, b2Vec2((i % 2 == 0) ? 0.4f : -0.4f, 1.0f), 1.8f);
        }
    }
}

void PlayerCar::OnImpact(float normalImpulse, const b2Vec2& worldPoint) {
    float minImp = (mIsPoliceCar || mIsAmbulance || mIsElectric) ? 0.5f : 5.5f;
    if (normalImpulse <= minImp) return;
    if (!mHasPendingImpact || normalImpulse > mPendingImpactImpulse) {
        mHasPendingImpact = true;
        mPendingImpactImpulse = normalImpulse;
        mPendingImpactPoint = worldPoint;
    }
}

void PlayerCar::ProcessPendingImpact() {
    if (!mHasPendingImpact || !mChassis) return;
    float imp = mPendingImpactImpulse;
    b2Vec2 pt = mPendingImpactPoint;
    mHasPendingImpact = false;
    mPendingImpactImpulse = 0.0f;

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
}

PlayerCar::~PlayerCar() {
    mDriver.Destroy();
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
    if (mFrontWheel) mWorld->DestroyBody(mFrontWheel);
    for (int i = 0; i < mExtraWheelCount; ++i) {
        if (mExtraWheels[i]) {
            mWorld->DestroyBody(mExtraWheels[i]);
            mExtraWheels[i] = NULL;
        }
    }
    if (mRearWheel) mWorld->DestroyBody(mRearWheel);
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
    else if (strcmp(cid, "screwfinger") == 0) local.Set(-2.38f, 0.42f);
    else if (mIsDieselTruck) local.Set(-0.881720f, 0.989247f);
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

int PlayerCar::PopAirTimeBonus(float* outSec) {
    int b = mPendingAirTimeBonus;
    if (outSec) *outSec = mPendingAirTimeSeconds;
    mPendingAirTimeBonus = 0;
    mPendingAirTimeSeconds = 0.0f;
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
    int lvl = mAWDLevel;
    if (lvl < 0) lvl = 0;

    float mult = 1.0f;
    if (strcmp(cid, "touristbus") == 0) {
        if (lvl > 25) lvl = 25;
        mult = 1.5f - (float)lvl * (1.1f / 26.0f);
    } else if (strcmp(cid, "hippievan") == 0) {
        if (lvl > 20) lvl = 20;
        mult = 1.5f - (float)lvl * (1.05f / 20.0f);
    } else if (strcmp(cid, "onewheeler") == 0) {
        if (lvl > 20) lvl = 20;
        mult = 1.5f - (float)lvl * (1.2f / 26.0f);
    } else if (strcmp(cid, "tractor") == 0) {
        if (lvl > 19) lvl = 19;
        mult = 1.2f - (float)lvl * (0.7f / 19.0f);
    } else if (strcmp(cid, "screwfinger") == 0) {
        if (lvl > 20) lvl = 20;
        mult = 1.54f - (float)lvl * (0.9f / 21.0f);
    } else if (mIsPoliceCar) {
        if (lvl > 20) lvl = 20;
        mult = 1.5f - (float)lvl * (1.1f / 26.0f);
    } else if (mIsAmbulance) {
        if (lvl > 25) lvl = 25;
        mult = 1.5f - (float)lvl * (0.92f / 25.0f);
    } else if (mIsDieselTruck) {
        if (lvl > 20) lvl = 20;
        mult = 1.5f - (float)lvl * (0.9f / 21.0f);
    } else if (mIsElectric) {
        int batLvl = mSuspensionLevel;
        if (batLvl < 0) batLvl = 0;
        if (batLvl > 20) batLvl = 20;
        mult = 1.0f - (float)batLvl * (0.35f / 21.0f);
    }
    if (mult < 0.25f) mult = 0.25f;
    return mult;
}

void PlayerCar::Update(float dt) {
    ProcessPendingImpact();
    UpdatePoliceParts(dt);
    UpdateAmbulanceParts(dt);
    UpdateElectricParts(dt);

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
    if (mConfig && (strcmp(mConfig->id, "jeep") == 0 || strcmp(mConfig->id, "race_car") == 0 || strcmp(mConfig->id, "monster_truck") == 0 || strcmp(mConfig->id, "screwfinger") == 0) && mChassis) {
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
        mRearJoint->EnableMotor(false);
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
            mElectricBoost = clampf(mElectricBoost - (4.0f * mElectricBoost + 1.0f) * dt, 0.0f, maxBoost);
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
        mTurbo = mElectricBoost;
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
        mTurbo = mPoliceTurbo;
    } else if (mIsDieselTruck) {
        int engLvl = (mEngineLevel > 15) ? 15 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        float maxDieselTurbo = 0.5f * powf(1.15f, (float)engLvl);
        float dieselTurboRate = 0.5f * powf(1.10f, (float)engLvl);
        if (mDieselEngineActive && !mOutOfFuel && !mIsDead) {
            mDieselTurbo = clampf(mDieselTurbo + (0.35f + 0.75f * mDieselTurbo) * dieselTurboRate * dt, 0.0f, maxDieselTurbo);
        } else {
            mDieselTurbo = clampf(mDieselTurbo - (0.75f * mDieselTurbo + 0.01f) * dt, 0.0f, maxDieselTurbo);
        }
        mTurbo = mDieselTurbo;
    } else {
        int capTurboLvl = (mEngineLevel > 18) ? 18 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        float maxTurbo = 0.5f * powf(1.12f, (float)capTurboLvl);
        int capRateLvl = (mEngineLevel > 15) ? 15 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        float baseTurboRate = 1.0f;
        if (mConfig) {
            if (strcmp(mConfig->id, "motocross") == 0 || strcmp(mConfig->id, "quadbike") == 0) baseTurboRate = 2.0f;
            else if (strcmp(mConfig->id, "monster_truck") == 0 || strcmp(mConfig->id, "race_car") == 0) baseTurboRate = 2.5f;
            else if (strcmp(mConfig->id, "tractor") == 0 || strcmp(mConfig->id, "hippievan") == 0 || strcmp(mConfig->id, "touristbus") == 0) baseTurboRate = 0.3f;
        }
        float turboRate = baseTurboRate * powf(1.10f, (float)capRateLvl);
        if (mThrottleActive && !mOutOfFuel) {
            mTurbo = clampf(mTurbo + (0.75f * mTurbo + 0.35f) * turboRate * dt, 0.0f, maxTurbo);
        } else {
            mTurbo = clampf(mTurbo - (4.0f * mTurbo * dt + dt), 0.0f, maxTurbo);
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
    bool inAir = IsInAir();
    if (inAir && !chassisOnGround) {
        mAirFrames++;
    } else {
        mAirFrames = 0;
    }
    if (inAir) {
        mAirTime += dt;
    } else {
        if (mPrevInAir && !mIsDead && mAirTime >= Config::Physics.air_time_threshold) {
            int seconds = (int)floorf(mAirTime);
            if (seconds < 1) seconds = 1;
            mPendingAirTimeBonus = seconds * (int)Config::Physics.air_time_bonus_rate;
            mPendingAirTimeSeconds = mAirTime;
        }
        mAirTime = 0.0f;
        mAirRotation = 0.0f;
    }
    mPrevInAir = inAir;

    // Track flips in air
    float angle = mChassis->GetAngle();
    if (mAirTime > 0.08f) {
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

    // 2b. Wheelie tracking (rear wheel on ground, front in air, pitch angle in [0.08, 1.40] rad)
    bool rearOnGround = IsRearWheelOnGround();
    bool frontOnGround = IsFrontWheelOnGround();
    float wrappedAngle = WrapAnglePi(angle);
    bool isWheelie = (!mIsDead && !singleWheel && rearOnGround && !frontOnGround &&
                      wrappedAngle > 0.08f && wrappedAngle < 1.40f);

    if (isWheelie) {
        mWheelieTime += dt;
    } else {
        if (mWheelieTime >= Config::Physics.wheelie_threshold && !mIsDead) {
            int seconds = (int)floorf(mWheelieTime);
            if (seconds < 1) seconds = 1;
            mPendingWheelieBonus = seconds * Config::Physics.wheelie_bonus_coins;
            mPendingWheelieTime = mWheelieTime;
        }
        mWheelieTime = 0.0f;
    }

    // 3. 1:1 Motor & Wheel Physics Actuation (aligned with libgame.so PlayerCar::accelerate / decelerate)
    float maxSpeed = mConfig->base_motor_speed * powf(1.032f, (float)mEngineLevel);
    float engineTorque = mConfig->base_motor_torque;
    if (mConfig->fourth_upgrade_type == 5 && mAWDLevel > 0 && mThrottleActive && !mOutOfFuel) {
        maxSpeed *= (1.0f + 0.025f * (float)mAWDLevel);
        engineTorque *= (1.0f + 0.018f * (float)mAWDLevel);
    }
    if (mConfig->fourth_upgrade_type == 0 && mAWDLevel > 0) {
        engineTorque *= (1.0f + 0.008f * (float)mAWDLevel);
    }
    float awdFactor = (mConfig->fourth_upgrade_type == 0) ? clampf((float)mAWDLevel / 18.0f, 0.0f, 0.50f) : 0.50f;
    bool isTractorVeh = (mConfig && strcmp(mConfig->id, "tractor") == 0);
    float turboMult = isTractorVeh ? (1.0f + mTurbo) : (0.5f + mTurbo);
    float airTorque = GetAirPitchTorque();

    // Scale wheel motor reaction torque by 0.25x in mid-air and curb excessive wheelie pitch-up relative to terrain slope
    float airMotorScale = IsInAir() ? 0.25f : 1.0f;
    float wheeliePitchClamp = 1.0f;
    float curPitchVel = mChassis ? mChassis->GetAngularVelocity() : 0.0f;
    float terrainSlope = 0.0f;
    if (mTerrain && mChassis) {
        float cx = mChassis->GetPosition().x;
        float hL = mTerrain->GetBridgeOrTerrainHeightAtX(cx - 0.8f);
        float hR = mTerrain->GetBridgeOrTerrainHeightAtX(cx + 0.8f);
        terrainSlope = atan2f(hR - hL, 1.6f);
    }
    float relAngle = WrapAnglePi(angle - terrainSlope);
    if (!inAir && rearOnGround && !frontOnGround && !singleWheel && relAngle > 0.40f) {
        float angExcess = (relAngle - 0.40f) * 1.6f;
        float velExcess = (curPitchVel > 0.0f) ? (curPitchVel * 0.45f) : 0.0f;
        wheeliePitchClamp = clampf(1.0f - angExcess - velExcess, 0.10f, 1.0f);
    }
    if (!inAir && rearOnGround && !frontOnGround && !singleWheel && relAngle > 0.40f && curPitchVel > -0.5f && mChassis) {
        mChassis->ApplyTorque(-mChassis->GetInertia() * ((relAngle - 0.40f) * 18.0f + fmaxf(0.0f, curPitchVel) * 3.5f), true);
    }
    float driveTorqueScale = airMotorScale * wheeliePitchClamp;

    bool isMotocrossVeh = (mConfig && strcmp(mConfig->id, "motocross") == 0);
    bool isQuadVeh = (mConfig && strcmp(mConfig->id, "quadbike") == 0);
    bool isBikeQuad = isMotocrossVeh || isQuadVeh;
    if (mIsPoliceCar) {
        int engLvl = (mEngineLevel > 15) ? 15 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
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
        int engLvl = (mEngineLevel > 16) ? 16 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        maxSpeed = 23.0f * powf(1.046f, (float)engLvl);
        engineTorque = 22.0f;
        if (mThrottleActive && !mOutOfFuel) {
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(maxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(maxSpeed - wFront, 0.0f, 1.0f);
            float airMult = (mAirFrames > 5) ? 0.25f : 1.0f;
            float rearTrq = engineTorque * 0.5f * rearRatio * 0.25f * airMult;
            float frontTrq = engineTorque * 0.5f * frontRatio * 0.50f * airMult;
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
                float rearTrq = engineTorque * 0.5f * rearRatio * 0.30f;
                float frontTrq = engineTorque * 0.5f * frontRatio * 0.50f;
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
        int engLvl = (mEngineLevel > 15) ? 15 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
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
    } else if (mIsElectric) {
        int rearEngLvl = (mEngineLevel > 18) ? 18 : ((mEngineLevel < 0) ? 0 : mEngineLevel);
        int frontEngLvl = (mAWDLevel > 18) ? 18 : ((mAWDLevel < 0) ? 0 : mAWDLevel);
        int tiresLvl = (mTireLevel > 16) ? 16 : ((mTireLevel < 0) ? 0 : mTireLevel);
        float tireBonus = 20.0f * powf(1.0f - (float)tiresLvl / 18.0f, 2.0f);
        float rearMaxSpeed = 4.0f * powf(1.11f, (float)rearEngLvl) + tireBonus;
        float frontMaxSpeed = 4.0f * powf(1.11f, (float)frontEngLvl) + tireBonus;
        maxSpeed = (rearMaxSpeed > frontMaxSpeed) ? rearMaxSpeed : frontMaxSpeed;
        engineTorque = 50.0f;
        if (mThrottleActive && !mOutOfFuel) {
            float wRear = fabsf(mRearWheel->GetAngularVelocity());
            float wFront = mFrontWheel ? fabsf(mFrontWheel->GetAngularVelocity()) : 0.0f;
            float rearRatio = clampf(rearMaxSpeed - wRear, 0.0f, 1.0f);
            float frontRatio = clampf(frontMaxSpeed - wFront, 0.0f, 1.0f);
            float rearTrq = engineTorque * 0.5f * rearRatio * (0.5f + mElectricBoost);
            float frontTrq = engineTorque * 0.5f * frontRatio * (0.5f + mElectricBoost);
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
                float rearTrq = engineTorque * 0.5f * rearRatio;
                float frontTrq = engineTorque * 0.5f * frontRatio;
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
            float airScale = (mAirFrames > 0) ? 0.25f : 1.0f;
            float rearTorque = engineTorque * rearRatio * (0.5f + mTurbo) * airScale * wheeliePitchClamp;
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTorque);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) mFrontJoint->EnableMotor(false);
        } else if (mExtraWheelCount > 0) {
            // Multi-wheel / multi-axle vehicles: distribute total engine torque across all driven axles/rollers
            bool rearDriven = true;
            bool frontDriven = (mConfig->drive_type == 1 || (mConfig->drive_type == 2 && (mConfig->fourth_upgrade_type != 0 || mAWDLevel > 0)));
            int drivenCount = (rearDriven ? 1 : 0) + (frontDriven && mFrontJoint ? 1 : 0);
            for (int i = 0; i < mExtraWheelCount; ++i) {
                if (mExtraJoints[i] && mExtraWheelDriven[i]) drivenCount++;
            }
            float perWheelShare = (drivenCount > 0) ? (1.0f / (float)drivenCount) : 1.0f;
            float awdBoostMult = 1.0f;

            float rearOmega = -mRearWheel->GetAngularVelocity();
            float rearRatio = clampf(maxSpeed - rearOmega, 0.0f, 1.0f);
            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(turboMult * engineTorque * perWheelShare * rearRatio * driveTorqueScale);
            mRearJoint->EnableMotor(true);

            if (mFrontJoint) {
                if (frontDriven) {
                    float frontOmega = -mFrontWheel->GetAngularVelocity();
                    float frontRatio = clampf(maxSpeed - frontOmega, 0.0f, 1.0f);
                    mFrontJoint->SetMotorSpeed(-maxSpeed);
                    mFrontJoint->SetMaxMotorTorque(turboMult * engineTorque * perWheelShare * awdBoostMult * frontRatio * driveTorqueScale);
                    mFrontJoint->EnableMotor(true);
                } else {
                    mFrontJoint->EnableMotor(false);
                }
            }
            for (int i = 0; i < mExtraWheelCount; ++i) {
                if (!mExtraJoints[i] || !mExtraWheels[i]) continue;
                if (mExtraWheelDriven[i]) {
                    float exOmega = -mExtraWheels[i]->GetAngularVelocity();
                    float exRatio = clampf(maxSpeed - exOmega, 0.0f, 1.0f);
                    mExtraJoints[i]->SetMotorSpeed(-maxSpeed);
                    mExtraJoints[i]->SetMaxMotorTorque(turboMult * engineTorque * perWheelShare * exRatio * driveTorqueScale);
                    mExtraJoints[i]->EnableMotor(true);
                } else {
                    mExtraJoints[i]->EnableMotor(false);
                }
            }
        } else if (mConfig->drive_type == 0 || singleWheel || !mFrontJoint) {
            // RWD (or single wheel)
            float rearOmega = -mRearWheel->GetAngularVelocity();
            float rearRatio = clampf(maxSpeed - rearOmega, 0.0f, 1.0f);
            float rearTorque = turboMult * engineTorque * rearRatio * driveTorqueScale;

            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTorque);
            mRearJoint->EnableMotor(true);
            if (mFrontJoint) mFrontJoint->EnableMotor(false);
        } else if (mConfig->drive_type == 1) {
            // FWD
            float frontOmega = -mFrontWheel->GetAngularVelocity();
            float frontRatio = clampf(maxSpeed - frontOmega, 0.0f, 1.0f);
            float frontTorque = turboMult * engineTorque * frontRatio * driveTorqueScale;

            mFrontJoint->SetMotorSpeed(-maxSpeed);
            mFrontJoint->SetMaxMotorTorque(frontTorque);
            mFrontJoint->EnableMotor(true);
            if (mRearJoint) mRearJoint->EnableMotor(false);
        } else {
            // AWD (drive_type == 2)
            float rearOmega = -mRearWheel->GetAngularVelocity();
            float rearRatio = clampf(maxSpeed - rearOmega, 0.0f, 1.0f);
            float rearTorque = turboMult * engineTorque * (1.0f - awdFactor) * rearRatio * driveTorqueScale;

            mRearJoint->SetMotorSpeed(-maxSpeed);
            mRearJoint->SetMaxMotorTorque(rearTorque);
            mRearJoint->EnableMotor(true);

            bool frontActive = (mConfig->fourth_upgrade_type == 0) ? (mAWDLevel > 0) : true;
            if (frontActive && mFrontJoint) {
                float frontMaxSpeed = isTractorVeh ? (maxSpeed * 2.31915f) : maxSpeed;
                float frontOmega = -mFrontWheel->GetAngularVelocity();
                float frontRatio = clampf(frontMaxSpeed - frontOmega, 0.0f, 1.0f);
                float frontTorque = turboMult * engineTorque * awdFactor * frontRatio * driveTorqueScale;

                mFrontJoint->SetMotorSpeed(-frontMaxSpeed);
                mFrontJoint->SetMaxMotorTorque(frontTorque);
                mFrontJoint->EnableMotor(true);
            } else if (mFrontJoint) {
                mFrontJoint->EnableMotor(false);
            }
        }

        // BOOST linear propulsion along chassis forward axis when grounded (avoids violent wheelie flip on lvl 20)
        if (mConfig->fourth_upgrade_type == 5 && mAWDLevel > 0 && !inAir && mChassis) {
            float boostForce = mChassis->GetMass() * 0.28f * (float)mAWDLevel * mTurbo;
            mChassis->ApplyForceToCenter(b2Vec2(cosf(angle) * boostForce, sinf(angle) * boostForce), true);
        }

        // Air control: cap torque relative to chassis inertia so light bikes do not helicopter
        if (isBikeQuad && mChassis) {
            float airFactor = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
            int upgLvl = (mAWDLevel > 0) ? (mAWDLevel - 1) : 0;
            float airControl = isMotocrossVeh ? (1.65f * (1.0f + 0.055f * (float)upgLvl)) : 1.40f;
            float torqueGain = isMotocrossVeh ? 72.0f : 65.0f;
            float targetOmega = airFactor * airControl;
            float err = clampf(targetOmega - mChassis->GetAngularVelocity(), 0.0f, 1.0f);
            mChassis->ApplyTorque(targetOmega * torqueGain * err, true);
        } else {
            bool isAirBike = (mConfig->fourth_upgrade_type == 2);
            float minAirT = isAirBike ? 0.08f : 0.28f;
            if (!isBikeQuad && mAirTime > minAirT && mChassis) {
                float targetSpin = isAirBike ? clampf(airTorque * 0.45f, 3.8f, 7.2f) : clampf(airTorque * 0.42f, 3.0f, 5.2f);
                float curW = mChassis->GetAngularVelocity();
                float scale = clampf((targetSpin - curW) / targetSpin, 0.0f, 1.0f);
                float inertiaCap = mChassis->GetInertia() * (isAirBike ? 18.0f : ((airTorque >= 14.0f) ? 6.5f : 4.8f));
                float maxAirTorque = (airTorque * 0.85f < inertiaCap) ? (airTorque * 0.85f) : inertiaCap;
                mChassis->ApplyTorque(scale * maxAirTorque, true);
            }
        }
    } else if (mBrakeActive && !mOutOfFuel) {
        if (isBikeQuad) {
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
                float revTrq = engineTorque * rearRatio * (0.5f + 0.5f * mTurbo);
                mRearJoint->SetMotorSpeed(maxSpeed * 0.5f);
                mRearJoint->SetMaxMotorTorque(revTrq);
                mRearJoint->EnableMotor(true);
                if (mFrontJoint) mFrontJoint->EnableMotor(false);
            }
            if (mChassis) {
                float airFactor = clampf(((float)mAirFrames - 5.0f) / 15.0f, 0.0f, 1.0f);
                int upgLvl = (mAWDLevel > 0) ? (mAWDLevel - 1) : 0;
                float airControl = isMotocrossVeh ? (1.65f * (1.0f + 0.055f * (float)upgLvl)) : 1.40f;
                float torqueGain = isMotocrossVeh ? 72.0f : 65.0f;
                float targetOmega = airFactor * airControl;
                float err = clampf(-targetOmega - mChassis->GetAngularVelocity(), -1.0f, 0.0f);
                mChassis->ApplyTorque(targetOmega * torqueGain * err, true);
            }
        } else {
            float forwardSpeed = mChassis->GetLinearVelocity().x;

            if (forwardSpeed > 0.5f) {
                // Forward motion: controlled wheel braking (20 N*m grounded, 1 N*m in air - libgame.so parity)
                float brakeTorque = (mAirTime > 0.08f) ? 1.0f : clampf(mChassis->GetMass() * 4.5f, 14.0f, 32.0f);
                if (mConfig->drive_type == 0 || mConfig->drive_type == 2 || singleWheel || !mFrontJoint) {
                    mRearJoint->SetMotorSpeed(0.0f);
                    mRearJoint->SetMaxMotorTorque(brakeTorque);
                    mRearJoint->EnableMotor(true);
                } else {
                    mRearJoint->EnableMotor(false);
                }

                bool frontBrake = (mConfig->drive_type == 1) || (mConfig->drive_type == 2 && (mConfig->fourth_upgrade_type != 0 || mAWDLevel > 0));
                if (frontBrake && mFrontJoint) {
                    mFrontJoint->SetMotorSpeed(0.0f);
                    mFrontJoint->SetMaxMotorTorque(brakeTorque * 0.85f);
                    mFrontJoint->EnableMotor(true);
                } else if (mFrontJoint) {
                    mFrontJoint->EnableMotor(false);
                }
                for (int i = 0; i < mExtraWheelCount; ++i) {
                    if (mExtraJoints[i]) {
                        mExtraJoints[i]->SetMotorSpeed(0.0f);
                        mExtraJoints[i]->SetMaxMotorTorque(brakeTorque * 0.5f);
                        mExtraJoints[i]->EnableMotor(true);
                    }
                }
            } else {
                // Stopped or reversing: reverse with smooth powf(..., 4.05f) rolloff
                float reverseSpeed = maxSpeed * 0.5f;
                bool rearRev = (mConfig->drive_type == 0 || mConfig->drive_type == 2 || singleWheel || !mFrontJoint);
                bool frontRev = (mConfig->drive_type == 1) || (mConfig->drive_type == 2 && (mConfig->fourth_upgrade_type != 0 || mAWDLevel > 0));
                int revDrivenCount = (rearRev ? 1 : 0) + (frontRev && mFrontJoint ? 1 : 0);
                for (int i = 0; i < mExtraWheelCount; ++i) {
                    if (mExtraJoints[i] && mExtraWheels[i] && mExtraWheelDriven[i]) revDrivenCount++;
                }
                float exShare = (mExtraWheelCount > 0 && revDrivenCount > 0) ? (1.0f / (float)revDrivenCount) : 1.0f;

                if (rearRev) {
                    float rearOmega = mRearWheel->GetAngularVelocity();
                    float rearRatio = powf(clampf(reverseSpeed - rearOmega, 0.0f, 1.0f), 4.05f);
                    mRearJoint->SetMotorSpeed(reverseSpeed);
                    mRearJoint->SetMaxMotorTorque(engineTorque * 0.65f * exShare * rearRatio * airMotorScale);
                    mRearJoint->EnableMotor(true);
                } else {
                    mRearJoint->EnableMotor(false);
                }

                if (frontRev && mFrontJoint) {
                    float frontOmega = mFrontWheel->GetAngularVelocity();
                    float frontRatio = powf(clampf(reverseSpeed - frontOmega, 0.0f, 1.0f), 4.05f);
                    mFrontJoint->SetMotorSpeed(reverseSpeed);
                    mFrontJoint->SetMaxMotorTorque(engineTorque * 0.45f * exShare * frontRatio * airMotorScale);
                    mFrontJoint->EnableMotor(true);
                } else if (mFrontJoint) {
                    mFrontJoint->EnableMotor(false);
                }
                for (int i = 0; i < mExtraWheelCount; ++i) {
                    if (mExtraJoints[i] && mExtraWheels[i] && mExtraWheelDriven[i]) {
                        float exOmega = mExtraWheels[i]->GetAngularVelocity();
                        float exRatio = powf(clampf(reverseSpeed - exOmega, 0.0f, 1.0f), 4.05f);
                        mExtraJoints[i]->SetMotorSpeed(reverseSpeed);
                        mExtraJoints[i]->SetMaxMotorTorque(engineTorque * 0.55f * exShare * exRatio * airMotorScale);
                        mExtraJoints[i]->EnableMotor(true);
                    }
                }
            }
        }

        // Air control: brake tilts nose down (inertia-capped so light bikes do not helicopter)
        bool isAirBike = (mConfig->fourth_upgrade_type == 2);
        float minAirT = isAirBike ? 0.08f : 0.28f;
        if (!isBikeQuad && mAirTime > minAirT && mChassis) {
            float targetSpin = isAirBike ? clampf(airTorque * 0.45f, 3.8f, 7.2f) : clampf(airTorque * 0.42f, 3.0f, 5.2f);
            float curW = mChassis->GetAngularVelocity();
            float scale = clampf((curW + targetSpin) / targetSpin, 0.0f, 1.0f);
            float inertiaCap = mChassis->GetInertia() * (isAirBike ? 18.0f : ((airTorque >= 14.0f) ? 6.5f : 4.8f));
            float maxAirTorque = (airTorque * 0.85f < inertiaCap) ? (airTorque * 0.85f) : inertiaCap;
            mChassis->ApplyTorque(-scale * maxAirTorque, true);
        }
    } else {
        // Coasting / Idle: disable motor so wheels rotate completely freely down hills
        mRearJoint->EnableMotor(false);
        if (mFrontJoint) {
            mFrontJoint->EnableMotor(false);
        }
        for (int i = 0; i < mExtraWheelCount; ++i) {
            if (mExtraJoints[i]) mExtraJoints[i]->EnableMotor(false);
        }
    }

    // 4. Fuel consumption (1:1 HCR 1.30.0: constant 2.5 * GetFuelConsumptionMultiplier() per sec)
    if (mFuel > 0.0f) {
        float drain = 2.5f * GetFuelConsumptionMultiplier();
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
        float speed = fabsf(mRearWheel->GetAngularVelocity()) / maxSpeed;
        if (speed > 1.0f) speed = 1.0f;
        targetRev = 0.35f + speed * 0.65f;
    } else if (mBrakeActive && !mOutOfFuel) {
        targetRev = 0.25f;
    }
    mEngineRev += (targetRev - mEngineRev) * 10.0f * dt;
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

    // Active pitch stabilization (fourth_upgrade_type == 4: STABILITY)
    if (mConfig->fourth_upgrade_type == 4 && mAWDLevel > 0 && mChassis) {
        mChassis->ApplyTorque(-mChassis->GetAngularVelocity() * 0.5f * (float)mAWDLevel, true);
    }

    // Single-wheel gyro self-balancing (e.g. OneWheeler): keeps rider upright on hills while permitting flips in air
    if (singleWheel && mChassis && !mIsDead && mAirTime <= 0.08f) {
        float cAng = mChassis->GetAngle();
        while (cAng > 3.14159265f)  cAng -= 6.2831853f;
        while (cAng < -3.14159265f) cAng += 6.2831853f;
        float kP = 34.0f + 1.5f * (float)mAWDLevel;
        float kD = 10.0f + 0.5f * (float)mAWDLevel;
        mChassis->ApplyTorque(-cAng * kP - mChassis->GetAngularVelocity() * kD, true);
    }

    // 8. Viscous Mud Damping (1:1 HCR 1.30.0 libgame.so 0x0c4a87..0x0c4bbe: chassis-only damping, zero wheel kill)
    if (mChassis && mTerrain && mTerrain->GetStageConfig() && mTerrain->GetStageConfig()->has_mud_pools != 0) {
        float mudDamping = mTerrain->GetStageConfig()->mud_damping;
        if (mudDamping > 0.0f) {
            int wheelsInMud = 0;
            if (mRearWheel && IsRearWheelOnGround() && mTerrain->IsInMudZone(mRearWheel->GetPosition().x)) {
                ++wheelsInMud;
            }
            if (mFrontWheel && IsFrontWheelOnGround() && mTerrain->IsInMudZone(mFrontWheel->GetPosition().x)) {
                ++wheelsInMud;
            }
            for (int i = 0; i < mExtraWheelCount; ++i) {
                if (mExtraWheels[i] && IsWheelOnGround(mExtraWheels[i]) && mTerrain->IsInMudZone(mExtraWheels[i]->GetPosition().x)) {
                    ++wheelsInMud;
                }
            }
            if (wheelsInMud == 0) {
                mChassis->SetLinearDamping(mBaseChassisLinearDamping);
                mChassis->SetAngularDamping(mBaseChassisAngularDamping);
            } else if (wheelsInMud == 1) {
                mChassis->SetLinearDamping(mBaseChassisLinearDamping + 0.5f * mudDamping);
                mChassis->SetAngularDamping(mBaseChassisAngularDamping);
            } else {
                mChassis->SetLinearDamping(mBaseChassisLinearDamping + mudDamping);
                mChassis->SetAngularDamping(mBaseChassisAngularDamping + mudDamping);
            }
        }
    }
}

float PlayerCar::GetAirPitchTorque() const {
    if (!mConfig) return 10.0f;
    if (mConfig->fourth_upgrade_type == 2) {
        return mConfig->air_pitch_torque * (1.0f + 0.06f * (float)mAWDLevel);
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

static void DrawStrutSprite(Texture* tex, const b2Vec2& a, const b2Vec2& b, float thickness, unsigned int color = 0xFFFFFFFF, float angleOffset = 0.0f) {
    if (!tex || tex->GetWidth() <= 0) return;
    b2Vec2 span = b - a;
    float len = span.Length();
    if (len < 0.05f) return;
    float ang = atan2f(span.y, span.x) + angleOffset;
    b2Vec2 mid = 0.5f * (a + b);
    if (fabsf(angleOffset) > 1.0f) {
        // Vertical strut texture rotated +/-PI/2 aligns height along span length
        Renderer2D::DrawSprite(tex, mid.x, mid.y, thickness, len, ang, color);
    } else {
        Renderer2D::DrawSprite(tex, mid.x, mid.y, len, thickness, ang, color);
    }
}

static void DrawScrollingTreads(Texture* tex, const b2Vec2& p0, const b2Vec2& p1, float radius, float travelMeters, int segs, bool drawBacking = true, bool drawLinks = true, const b2Vec2* midPts = NULL, int midCount = 0) {
    if (!tex || tex->GetWidth() <= 0 || segs < 2) return;
    b2Vec2 hull[8];
    int hullN = 0;
    hull[hullN++] = p0;
    for (int i = 0; i < midCount && hullN < 7; ++i) {
        hull[hullN++] = midPts[i];
    }
    hull[hullN++] = p1;

    float totalLen = 0.0f;
    float segLens[8];
    for (int i = 0; i < hullN - 1; ++i) {
        segLens[i] = (hull[i + 1] - hull[i]).Length();
        if (segLens[i] < 0.05f) segLens[i] = 0.05f;
        totalLen += segLens[i];
    }
    if (totalLen < 0.2f) totalLen = radius * 2.4f;

    if (drawBacking) {
        for (int i = 0; i < hullN - 1; ++i) {
            b2Vec2 sp = hull[i + 1] - hull[i];
            float ang = atan2f(sp.y, sp.x);
            b2Vec2 m = 0.5f * (hull[i] + hull[i + 1]);
            Renderer2D::DrawSprite(tex, m.x, m.y, segLens[i], radius * 1.90f, ang, 0xCC202020);
        }
        Renderer2D::DrawSprite(tex, p0.x, p0.y, radius * 1.94f, radius * 1.94f, atan2f(p1.y - p0.y, p1.x - p0.x), 0x40202020);
        Renderer2D::DrawSprite(tex, p1.x, p1.y, radius * 1.94f, radius * 1.94f, atan2f(p1.y - p0.y, p1.x - p0.x), 0x40202020);
    }

    if (drawLinks) {
        float segW = totalLen / (float)segs;
        float phase = fmodf(travelMeters, segW);
        if (phase < 0.0f) phase += segW;

        auto sampleHull = [&](float dist, b2Vec2& outPt, b2Vec2& outNrm, float& outAng) {
            float rem = dist;
            int idx = hullN - 2;
            for (int i = 0; i < hullN - 1; ++i) {
                if (rem <= segLens[i] || i == hullN - 2) {
                    idx = i;
                    break;
                }
                rem -= segLens[i];
            }
            float u = rem / segLens[idx];
            if (u < 0.0f) u = 0.0f;
            if (u > 1.0f) u = 1.0f;
            outPt = (1.0f - u) * hull[idx] + u * hull[idx + 1];
            b2Vec2 sp = hull[idx + 1] - hull[idx];
            outAng = atan2f(sp.y, sp.x);
            outNrm.Set(-sinf(outAng), cosf(outAng));
        };

        for (int s = 0; s < segs; ++s) {
            float dTop = (float)s * segW + phase;
            if (dTop > totalLen) dTop -= totalLen;
            float dBot = (float)s * segW + (segW - phase);
            if (dBot > totalLen) dBot -= totalLen;

            b2Vec2 pTop, nTop, pBot, nBot;
            float aTop = 0.0f, aBot = 0.0f;
            sampleHull(dTop, pTop, nTop, aTop);
            sampleHull(dBot, pBot, nBot, aBot);
            pTop += (radius * 0.90f) * nTop;
            pBot -= (radius * 0.90f) * nBot;
            Renderer2D::DrawSprite(tex, pTop.x, pTop.y, segW * 0.92f, 0.13f, aTop, 0xFFFFFFFF);
            Renderer2D::DrawSprite(tex, pBot.x, pBot.y, segW * 0.92f, 0.13f, aBot, 0xFFFFFFFF);
        }
    }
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

    b2Vec2 curChassisPos = mChassis->GetPosition();
    float curChassisAngle = mChassis->GetAngle();
    b2Vec2 chassisPos = (1.0f - alpha) * mPrevChassis.position + alpha * curChassisPos;
    float chassisAngle = LerpAngle(mPrevChassis.angle, curChassisAngle, alpha);
    b2Rot chassisRot(chassisAngle);

    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "";
    bool isScrew = (strcmp(cid, "screwfinger") == 0);
    bool isJeep = (strcmp(cid, "jeep") == 0);
    bool isRaceCar = (strcmp(cid, "race_car") == 0);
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

    // 2c. Flexible 4-segment whip antenna BEHIND chassis (Jeep, Race Car, Monster Truck & Screw Finger)
    bool isMonsterTruck = (strcmp(cid, "monster_truck") == 0);
    if ((isJeep || isRaceCar || isMonsterTruck || isScrew) && mTexExtraDetail.GetWidth() > 0) {
        b2Vec2 anchorLocal = isScrew ? b2Vec2(-1.55f, 0.48f) : b2Vec2(-1.00f, 0.175f);
        float segLen = isScrew ? 0.30f : 0.35f;
        float segW = 0.15f;
        float segH = isScrew ? 0.34f : 0.385f;
        b2Vec2 curBase = chassisPos + b2Mul(chassisRot, anchorLocal);
        for (int s = 0; s < 4; ++s) {
            float segAng = chassisAngle + mAntennaSegAng[s];
            b2Vec2 tip = curBase + b2Vec2(-sinf(segAng) * segLen, cosf(segAng) * segLen);
            b2Vec2 center = 0.5f * (curBase + tip);
            Renderer2D::DrawSprite(&mTexExtraDetail, center.x, center.y, segW, segH, segAng);
            curBase = tip;
        }
    }

    if (mTractorExhaustBody && mTexTractorExhaust.GetWidth() > 0) {
        b2Vec2 ePos = (1.0f - alpha) * mPrevExhaustPos + alpha * mTractorExhaustBody->GetPosition();
        float eAng = LerpAngle(mPrevExhaustAngle, mTractorExhaustBody->GetAngle(), alpha);
        Renderer2D::DrawSprite(&mTexTractorExhaust, ePos.x, ePos.y, 0.836571f, 1.67314f, eAng);
    }

    // 2d. Wheels tucked behind cutout wheel arches (Hippie Van, Jeep, Tourist Bus, Ambulance, Police Car)
    bool wheelsBehindChassis = isHippie || isJeep || (strcmp(cid, "touristbus") == 0) || mIsAmbulance || mIsPoliceCar;
    if (wheelsBehindChassis && (!mConfig || mConfig->hide_wheels == 0)) {
        if (mRearWheel) {
            float rearRadius = mIsElectric ? mElectricTireRadius : ((mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius);
            float diameter = rearRadius * 2.15f;
            Renderer2D::DrawSprite(&mTexTire, rearPos.x, rearPos.y, diameter, diameter, rearAngle);
        }
        if (mFrontWheel && !singleWheel) {
            float frontRadius = mIsElectric ? mElectricTireRadius : ((mConfig->front_wheel_radius > 0.0f) ? mConfig->front_wheel_radius : mConfig->wheel_radius);
            float diameter = frontRadius * 2.15f;
            Renderer2D::DrawSprite(&mTexFrontTire, frontPos.x, frontPos.y, diameter, diameter, frontAngle);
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

    // 5. Rear & Front Wheels (Screwfinger pontoon: drillcover_bg -> screw -> drillcover over hull, standard/3-wheel)
    if (isScrew && mRearWheel && mFrontWheel) {
        b2Vec2 span = frontPos - rearPos;
        float trkAngle = atan2f(span.y, span.x);
        b2Rot trkRot(trkAngle);
        b2Vec2 mid = 0.5f * (rearPos + frontPos);
        for (int i = 0; i < mPartCount; ++i) {
            CarAttachment& p = mParts[i];
            if (!p.detached && p.layer == LAYER_OVER_WHEELS && !p.breakable && p.tex.GetWidth() > 0) {
                b2Vec2 bgPos = mid + b2Mul(trkRot, b2Vec2(-0.22f, 0.16f));
                Renderer2D::DrawSprite(&p.tex, bgPos.x, bgPos.y, p.width, p.height, trkAngle);
            }
        }
        int frame = ((int)floorf(-rearAngle * 4.5f)) & 7;
        if (mTexScrewFrames[frame].GetWidth() > 0) {
            b2Vec2 screwPos = mid + b2Mul(trkRot, b2Vec2(0.0f, -0.02f));
            Renderer2D::DrawSprite(&mTexScrewFrames[frame], screwPos.x, screwPos.y, 4.45f, 0.68f, trkAngle);
        }
        for (int i = 0; i < mPartCount; ++i) {
            CarAttachment& p = mParts[i];
            Texture* drawTex = (p.useAltTex && p.altTex.GetWidth() > 0) ? &p.altTex : &p.tex;
            if (!p.detached && p.layer == LAYER_OVER_WHEELS && p.breakable && drawTex->GetWidth() > 0) {
                b2Vec2 covPos = mid + b2Mul(trkRot, b2Vec2(0.06f, 0.16f));
                Renderer2D::DrawSprite(drawTex, covPos.x, covPos.y, p.width, p.height, trkAngle);
            }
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
                    for (int k = 0; k < 16; ++k) {
                        compressed[k] = false;
                        float ak = rearAngle + (float)k * kStep;
                        float cs = cosf(ak), sn = sinf(ak);
                        float wx = rearPos.x + cs * softR;
                        float wy = rearPos.y + sn * softR;
                        float gy = mTerrain->GetBridgeOrTerrainHeightAtX(wx);
                        if (wy < gy && sn < -0.15f) {
                            float targetR = (gy - rearPos.y) / sn;
                            float sc = clampf(targetR / softR, 0.72f, 1.0f);
                            rimScale[k] = sc;
                            if (sc < 0.98f) compressed[k] = true;
                        }
                    }
                    for (int k = 0; k < 16; ++k) {
                        if (compressed[k]) {
                            int prev = (k + 15) & 15;
                            int next = (k + 1) & 15;
                            if (!compressed[prev]) rimScale[prev] = clampf(rimScale[prev] + 0.04f, 0.72f, 1.06f);
                            if (!compressed[next]) rimScale[next] = clampf(rimScale[next] + 0.04f, 0.72f, 1.06f);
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
            float exRadius = (mConfig->rear_wheel_radius > 0.0f) ? mConfig->rear_wheel_radius : mConfig->wheel_radius;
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
