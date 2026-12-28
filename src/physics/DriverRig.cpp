#include "DriverRig.h"
#include "Terrain.h"
#include "core/Config.h"
#include <math.h>
#include <string.h>

static inline float clampf_rig(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float LerpAngleRig(float prevAngle, float curAngle, float alpha) {
    float diff = curAngle - prevAngle;
    while (diff > 3.14159265f)  diff -= 6.2831853f;
    while (diff < -3.14159265f) diff += 6.2831853f;
    return prevAngle + diff * alpha;
}

static void Solve2BoneIK(const b2Vec2& root, const b2Vec2& target, float l1, float l2, float bendSign, b2Vec2* outMid) {
    b2Vec2 diff = target - root;
    float dist = diff.Length();
    float minD = fabsf(l1 - l2) + 0.02f;
    float maxD = (l1 + l2) - 0.01f;
    if (dist < minD) dist = minD;
    if (dist > maxD) dist = maxD;

    float baseAng = atan2f(diff.y, diff.x);
    float cosBeta = clampf_rig((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    float beta = acosf(cosBeta);
    float theta1 = baseAng + bendSign * beta;
    outMid->Set(root.x + l1 * cosf(theta1), root.y + l1 * sinf(theta1));
}

DriverRig::DriverRig()
    : mWorld(NULL), mChassis(NULL), mConfig(NULL),
      mSeatType(SEAT_CAR), mIsHippie(false), mIsAmbulance(false), mIsElectric(false), mIsTouristBus(false), mIsTractor(false), mIsJeep(false), mIsMonsterTruck(false), mIsRaceCar(false), mIsScrewFinger(false), mUseBikeRagdoll(false), mIsOneWheeler(false), mIsDead(false), mIsNight(false), mIsHaunted(false), mCapeTime(0.0f), mCapeInitialized(false),
      mTorso(NULL), mHead(NULL),
      mUpperArm(NULL), mLowerArm(NULL), mUpperLeg(NULL), mLowerLeg(NULL), mShoe(NULL),
      mHipJoint(NULL), mNeckJoint(NULL), mTorsoDistJoint(NULL), mHeadDistJoint(NULL),
      mShoulderJoint(NULL), mElbowJoint(NULL), mHandBarJoint(NULL),
      mHipThighJoint(NULL), mKneeJoint(NULL), mAnkleJoint(NULL), mFootPegJoint(NULL),
      mOneWheelerSupportJoint(NULL), mOneWheelerRopeJoint(NULL),
      mPrevChassisVel(0.0f, 0.0f), mPrevChassisAngVel(0.0f), mTorsoLen(0.35f),
      mBikeLegPart1YOff(-7.0f),
      mLimpArmAngle(-1.2f), mLimpArmVel(0.0f), mLimpLegAngle(-1.5f), mLimpLegVel(0.0f),
      mHippieTorso(NULL), mHippieArm(NULL), mHippieHand(NULL), mHippieLeg(NULL),
      mHippieTorsoJoint(NULL), mHippieTorsoDistJoint(NULL),
      mHippieArmJoint(NULL), mHippieHandJoint(NULL), mHippieLegJoint(NULL),
      mPassengerCount(0) {
    for (int i = 0; i < CAPE_NODES; ++i) {
        mCapeTop[i].SetZero();
        mCapePrevTop[i].SetZero();
        mCapeBot[i].SetZero();
        mCapePrevBot[i].SetZero();
        mCapeRenderPrevTop[i].SetZero();
        mCapeRenderPrevBot[i].SetZero();
    }
    for (int i = 0; i < MAX_PASSENGERS; ++i) {
        mPassengers[i].active = false;
        mPassengers[i].neckBroken = false;
        mPassengers[i].localX = 0.0f;
        mPassengers[i].localY = 0.0f;
        mPassengers[i].scale = 0.56f;
        mPassengers[i].angle = 0.0f;
        mPassengers[i].angVel = 0.0f;
        mPassengers[i].headAngle = 0.0f;
        mPassengers[i].headAngVel = 0.0f;
        mPassengers[i].worldPos.SetZero();
        mPassengers[i].prevPos.SetZero();
        mPassengers[i].worldVel.SetZero();
        mPassengers[i].prevTorsoPos.SetZero();
        mPassengers[i].prevAngle = 0.0f;
        mPassengers[i].prevHeadAngle = 0.0f;
        mPassengers[i].prevTorsoAngle = 0.0f;
        mPassengers[i].torsoBody = NULL;
        mPassengers[i].headBody = NULL;
        mPassengers[i].hipJoint = NULL;
        mPassengers[i].neckJoint = NULL;
        mPassengers[i].torsoDistJoint = NULL;
        mPassengers[i].distJoint = NULL;
    }
}

DriverRig::~DriverRig() {
    Destroy();
}

void DriverRig::Destroy() {
    if (mWorld) {
        if (mHippieLegJoint)       { mWorld->DestroyJoint(mHippieLegJoint);       mHippieLegJoint = NULL; }
        if (mHippieHandJoint)      { mWorld->DestroyJoint(mHippieHandJoint);      mHippieHandJoint = NULL; }
        if (mHippieArmJoint)       { mWorld->DestroyJoint(mHippieArmJoint);       mHippieArmJoint = NULL; }
        if (mHippieTorsoDistJoint) { mWorld->DestroyJoint(mHippieTorsoDistJoint); mHippieTorsoDistJoint = NULL; }
        if (mHippieTorsoJoint)     { mWorld->DestroyJoint(mHippieTorsoJoint);     mHippieTorsoJoint = NULL; }
        for (int i = 0; i < CAPE_NODES; ++i) {
        mCapeTop[i].SetZero();
        mCapePrevTop[i].SetZero();
        mCapeBot[i].SetZero();
        mCapePrevBot[i].SetZero();
        mCapeRenderPrevTop[i].SetZero();
        mCapeRenderPrevBot[i].SetZero();
    }
    for (int i = 0; i < MAX_PASSENGERS; ++i) {
            if (mPassengers[i].torsoDistJoint) {
                mWorld->DestroyJoint(mPassengers[i].torsoDistJoint);
                mPassengers[i].torsoDistJoint = NULL;
            }
            if (mPassengers[i].distJoint) {
                mWorld->DestroyJoint(mPassengers[i].distJoint);
                mPassengers[i].distJoint = NULL;
            }
            if (mPassengers[i].hipJoint) {
                mWorld->DestroyJoint(mPassengers[i].hipJoint);
                mPassengers[i].hipJoint = NULL;
            }
            if (mPassengers[i].neckJoint) {
                mWorld->DestroyJoint(mPassengers[i].neckJoint);
                mPassengers[i].neckJoint = NULL;
            }
            if (mPassengers[i].torsoBody) {
                mWorld->DestroyBody(mPassengers[i].torsoBody);
                mPassengers[i].torsoBody = NULL;
            }
            if (mPassengers[i].headBody) {
                mWorld->DestroyBody(mPassengers[i].headBody);
                mPassengers[i].headBody = NULL;
            }
        }
        if (mHippieLeg)            { mWorld->DestroyBody(mHippieLeg);             mHippieLeg = NULL; }
        if (mHippieHand)           { mWorld->DestroyBody(mHippieHand);            mHippieHand = NULL; }
        if (mHippieArm)            { mWorld->DestroyBody(mHippieArm);             mHippieArm = NULL; }
        if (mHippieTorso)          { mWorld->DestroyBody(mHippieTorso);           mHippieTorso = NULL; }
        if (mOneWheelerRopeJoint)    { mWorld->DestroyJoint(mOneWheelerRopeJoint);    mOneWheelerRopeJoint = NULL; }
        if (mOneWheelerSupportJoint) { mWorld->DestroyJoint(mOneWheelerSupportJoint); mOneWheelerSupportJoint = NULL; }
        if (mFootPegJoint)   { mWorld->DestroyJoint(mFootPegJoint);   mFootPegJoint = NULL; }
        if (mAnkleJoint)     { mWorld->DestroyJoint(mAnkleJoint);     mAnkleJoint = NULL; }
        if (mKneeJoint)      { mWorld->DestroyJoint(mKneeJoint);      mKneeJoint = NULL; }
        if (mHipThighJoint)  { mWorld->DestroyJoint(mHipThighJoint);  mHipThighJoint = NULL; }
        if (mHandBarJoint)   { mWorld->DestroyJoint(mHandBarJoint);   mHandBarJoint = NULL; }
        if (mElbowJoint)     { mWorld->DestroyJoint(mElbowJoint);     mElbowJoint = NULL; }
        if (mShoulderJoint)  { mWorld->DestroyJoint(mShoulderJoint);  mShoulderJoint = NULL; }
        if (mHeadDistJoint)  { mWorld->DestroyJoint(mHeadDistJoint);  mHeadDistJoint = NULL; }
        if (mTorsoDistJoint) { mWorld->DestroyJoint(mTorsoDistJoint); mTorsoDistJoint = NULL; }
        if (mNeckJoint)      { mWorld->DestroyJoint(mNeckJoint);      mNeckJoint = NULL; }
        if (mHipJoint)       { mWorld->DestroyJoint(mHipJoint);       mHipJoint = NULL; }
        if (mShoe)           { mWorld->DestroyBody(mShoe);            mShoe = NULL; }
        if (mLowerLeg)       { mWorld->DestroyBody(mLowerLeg);        mLowerLeg = NULL; }
        if (mUpperLeg)       { mWorld->DestroyBody(mUpperLeg);        mUpperLeg = NULL; }
        if (mLowerArm)       { mWorld->DestroyBody(mLowerArm);        mLowerArm = NULL; }
        if (mUpperArm)       { mWorld->DestroyBody(mUpperArm);        mUpperArm = NULL; }
        if (mHead)           { mWorld->DestroyBody(mHead);            mHead = NULL; }
        if (mTorso)          { mWorld->DestroyBody(mTorso);           mTorso = NULL; }
    }
    mUseBikeRagdoll = false;
    mIsOneWheeler = false;
    mIsHippie = false;
    mIsAmbulance = false;
    mIsElectric = false;
    mIsTouristBus = false;
    mIsTractor = false;
    mIsJeep = false;
    mIsMonsterTruck = false;
    mIsRaceCar = false;
    mIsScrewFinger = false;
    mChassis = NULL;
    mWorld = NULL;
}

void DriverRig::LoadTextures() {
    const char* id = (mConfig && mConfig->id[0]) ? mConfig->id : "jeep";

    if (strcmp(id, "motocross") == 0 || strcmp(id, "quadbike") == 0 || strcmp(id, "minibike") == 0) {
        mSeatType = SEAT_BIKE;
    } else if (strcmp(id, "onewheeler") == 0) {
        mSeatType = SEAT_OPEN_STAND;
    } else {
        mSeatType = SEAT_CAR;
    }

    if (mSeatType == SEAT_BIKE || mSeatType == SEAT_OPEN_STAND) {
        if (mIsHaunted) {
            if (!mTexBody.LoadPNG("assets/bike-driver-body-vampire.png"))        mTexBody.LoadPNG("assets/bike-driver-body.png");
            if (!mTexArmUpper.LoadPNG("assets/bike-driver-hand-part1-vampire.png")) mTexArmUpper.LoadPNG("assets/bike-driver-hand-part1.png");
            if (!mTexArmLower.LoadPNG("assets/bike-driver-hand-part2-vampire.png")) mTexArmLower.LoadPNG("assets/bike-driver-hand-part2.png");
            if (!mTexLegUpper.LoadPNG("assets/bike-driver-leg-part1-vampire.png"))  mTexLegUpper.LoadPNG("assets/bike-driver-leg-part1.png");
            if (!mTexLegLower.LoadPNG("assets/bike-driver-leg-part2-vampire.png"))  mTexLegLower.LoadPNG("assets/bike-driver-leg-part2.png");
            if (mTexLegUpper.GetWidth() == 0 || mTexLegLower.GetWidth() == 0) {
                if (!mTexLegs.LoadPNG("assets/bike-driver-leg-full-vampire.png"))   mTexLegs.LoadPNG("assets/bike-driver-leg-full.png");
            }
            if (!mTexShoe.LoadPNG("assets/bike-driver-leg-shoe-vampire.png"))   mTexShoe.LoadPNG("assets/bike-driver-leg-shoe.png");
            if (!mTexHead.LoadPNG("assets/driver-head-vampire.png"))            mTexHead.LoadPNG("assets/driver-head.png");
        } else {
            mTexBody.LoadPNG("assets/bike-driver-body.png");
            mTexArmUpper.LoadPNG("assets/bike-driver-hand-part1.png");
            mTexArmLower.LoadPNG("assets/bike-driver-hand-part2.png");
            mTexLegUpper.LoadPNG("assets/bike-driver-leg-part1.png");
            mTexLegLower.LoadPNG("assets/bike-driver-leg-part2.png");
            if (mTexLegUpper.GetWidth() == 0 || mTexLegLower.GetWidth() == 0) {
                mTexLegs.LoadPNG("assets/bike-driver-leg-full.png");
            }
            mTexShoe.LoadPNG("assets/bike-driver-leg-shoe.png");
            mTexHead.LoadPNG("assets/driver-head.png");
        }
    } else {
        if (mIsHaunted) {
            if (!mTexBody.LoadPNG("assets/driver-body-vampire.png")) mTexBody.LoadPNG("assets/driver-body.png");
            if (!mTexHead.LoadPNG("assets/driver-head-vampire.png")) mTexHead.LoadPNG("assets/driver-head.png");
        } else {
            mTexBody.LoadPNG("assets/driver-body.png");
            mTexHead.LoadPNG("assets/driver-head.png");
        }
    }
}

void DriverRig::SetNightMode(bool isNight) {
    mIsNight = isNight;
    if (mIsNight) {
        if (mTexHeadLamp.GetWidth() == 0) {
            mTexHeadLamp.LoadPNG("assets/driver-head-lamp.png");
        }
        if (mTexHeadLampLight.GetWidth() == 0) {
            mTexHeadLampLight.LoadPNG("assets/driver-head-lamp-light.png");
        }
    }
}

void DriverRig::SetHauntedMode(bool isHaunted) {
    bool changed = (mIsHaunted != isHaunted);
    mIsHaunted = isHaunted;
    mCapeInitialized = false;
    if (mIsHaunted) {
        if (mTexHauntedCape.GetWidth() == 0) {
            mTexHauntedCape.LoadPNG("assets/haunted-cape.png");
        }
        if (changed) {
            LoadTextures();
        }
    } else if (changed) {
        LoadTextures();
    }
}

float DriverRig::GetTorsoUprightAngle() const {
    if (!mTorso) return 0.0f;
    const float kPi = 3.14159265f;
    const bool invertedTorso = (mUseBikeRagdoll || mIsOneWheeler || mIsTouristBus || mIsHippie || mIsTractor || mIsJeep ||
                                mIsMonsterTruck || mIsRaceCar || mIsScrewFinger || mIsElectric || mIsAmbulance ||
                                (mConfig && (strcmp(mConfig->id, "policecar") == 0 || strcmp(mConfig->id, "dieseltruck") == 0 ||
                                             strcmp(mConfig->id, "rallycar") == 0 || strcmp(mConfig->id, "dunebuggy") == 0 ||
                                             strcmp(mConfig->id, "truck") == 0 || strcmp(mConfig->id, "bigfinger") == 0 ||
                                             strcmp(mConfig->id, "dragster") == 0)));
    return invertedTorso ? (mTorso->GetAngle() + kPi) : mTorso->GetAngle();
}

void DriverRig::UpdateHauntedCape(float dt, const Terrain* terrain) {
    if (!mIsHaunted || !mTorso || !mChassis || dt <= 0.0f) return;
    const float uprightAngle = GetTorsoUprightAngle();
    const b2Rot rot(uprightAngle);
    const b2Vec2 torsoPos = mTorso->GetPosition();

    // 1:1 libgame_x86.so Cape::Cape + updateMesh (0xc439b, 0x66490, 0x65f13..0x65f32):
    // A[0] welded at (-0.15 - 0.08, +0.30) = (-0.23, +0.30), B[0] welded at (-0.23, +0.10)
    const b2Vec2 anchorA0 = torsoPos + b2Mul(rot, b2Vec2(-0.23f, 0.30f));
    const b2Vec2 anchorB0 = torsoPos + b2Mul(rot, b2Vec2(-0.23f, 0.10f));

    // Exact node rest layout (0x66558..0x666bd + 0x65f13..0x65f32):
    // A[i]: x_local = {-0.23, -0.99, -1.75, -2.55}, y_local = +0.30
    // B[i] offsets from A[i]: (0,-0.20), (0,-0.50), (0,-0.50), (+0.60,-0.20)
    static const float kRestAX[CAPE_NODES] = { -0.23f, -0.99f, -1.75f, -2.55f };
    static const float kSpineLen[CAPE_NODES] = { 0.0f, 0.76f, 0.76f, 0.80f };
    static const float kTorsoRadiusMax[CAPE_NODES] = { 0.378f, 1.034f, 1.776f, 2.568f };
    static const float kHemFwdOff[CAPE_NODES] = { 0.0f, 0.0f, 0.0f, 0.60f };
    static const float kHemDownOff[CAPE_NODES] = { 0.20f, 0.50f, 0.50f, 0.20f };
    static const float kHemLen[CAPE_NODES] = { 0.20f, 0.50f, 0.50f, 0.6324555f };

    if (!mCapeInitialized) {
        for (int i = 0; i < CAPE_NODES; ++i) {
            mCapeTop[i] = torsoPos + b2Mul(rot, b2Vec2(kRestAX[i], 0.30f));
            mCapeBot[i] = mCapeTop[i] + b2Mul(rot, b2Vec2(kHemFwdOff[i], -kHemDownOff[i]));
            mCapePrevTop[i] = mCapeTop[i];
            mCapePrevBot[i] = mCapeBot[i];
            mCapeRenderPrevTop[i] = mCapeTop[i];
            mCapeRenderPrevBot[i] = mCapeBot[i];
        }
        mCapeInitialized = true;
        return;
    }

    const b2Vec2 carVel = mChassis->GetLinearVelocity();
    const b2Vec2 grav = mWorld ? mWorld->GetGravity() : b2Vec2(0.0f, -10.0f);
    // Box2D linearDamping = 1.0f (0x6653f) + wind/drag (0x65d1b..0x65d49)
    const float damp = 1.0f / (1.0f + 1.0f * dt);
    const float dt2 = dt * dt;
    // Aerodynamic stream behind vehicle + gentle leftward breeze (-0.004 per 60Hz frame)
    const b2Vec2 windAccel(-carVel.x * 2.1f - 1.1f, -carVel.y * 1.1f - 0.06f);
    const b2Vec2 totalAccel = 0.72f * grav + windAccel;

    mCapeTop[0] = anchorA0;
    mCapePrevTop[0] = anchorA0;
    mCapeBot[0] = anchorB0;
    mCapePrevBot[0] = anchorB0;

    for (int i = 1; i < CAPE_NODES; ++i) {
        b2Vec2 curA = mCapeTop[i];
        b2Vec2 velA = damp * (curA - mCapePrevTop[i]);
        mCapePrevTop[i] = curA;
        mCapeTop[i] = curA + velA + dt2 * totalAccel;

        b2Vec2 curB = mCapeBot[i];
        b2Vec2 velB = damp * (curB - mCapePrevBot[i]);
        mCapePrevBot[i] = curB;
        mCapeBot[i] = curB + velB + dt2 * totalAccel;
    }

    const b2Vec2 carDown = b2Mul(rot, b2Vec2(0.0f, -1.0f));
    for (int iter = 0; iter < 4; ++iter) {
        mCapeTop[0] = anchorA0;
        mCapeBot[0] = anchorB0;

        // 1. Spine segment lengths (A[i-1] <-> A[i]) + radial DistanceJoint cap to torso
        for (int i = 1; i < CAPE_NODES; ++i) {
            b2Vec2 d = mCapeTop[i] - mCapeTop[i - 1];
            float len = d.Length();
            if (len > 1e-4f) {
                float diff = (len - kSpineLen[i]) / len;
                if (i == 1) {
                    mCapeTop[i] -= diff * d;
                } else {
                    mCapeTop[i - 1] += (0.25f * diff) * d;
                    mCapeTop[i]     -= (0.75f * diff) * d;
                }
            }
            b2Vec2 rt = mCapeTop[i] - torsoPos;
            float rLen = rt.Length();
            if (rLen > kTorsoRadiusMax[i]) {
                mCapeTop[i] = torsoPos + (kTorsoRadiusMax[i] / rLen) * rt;
            }
        }

        // 2. Hem nodes B[1..3]: maintain height + swallowtail taper without twisting
        for (int i = 1; i < CAPE_NODES; ++i) {
            b2Vec2 seg = mCapeTop[i] - mCapeTop[i - 1];
            float sl = seg.Length();
            b2Vec2 backDir = (sl > 1e-4f) ? ((1.0f / sl) * seg) : b2Mul(rot, b2Vec2(-1.0f, 0.0f));
            b2Vec2 fwdDir(-backDir.x, -backDir.y);
            // Normal pointing toward hem side aligned consistently with vehicle down (-Y in upright torso frame)
            b2Vec2 hemDir(-backDir.y, backDir.x);
            if (b2Dot(hemDir, carDown) < 0.0f) {
                hemDir.Set(backDir.y, -backDir.x);
            }
            b2Vec2 targetB = mCapeTop[i] + kHemFwdOff[i] * fwdDir + kHemDownOff[i] * hemDir;
            mCapeBot[i] += 0.35f * (targetB - mCapeBot[i]);

            b2Vec2 db = mCapeBot[i] - mCapeTop[i];
            float blen = db.Length();
            if (blen > 1e-4f) {
                mCapeBot[i] = mCapeTop[i] + (kHemLen[i] / blen) * db;
            }
        }
    }

    if (terrain) {
        for (int i = 1; i < CAPE_NODES; ++i) {
            float floorTop = terrain->GetHeightAtX(mCapeTop[i].x) + 0.06f;
            if (mCapeTop[i].y < floorTop) mCapeTop[i].y = floorTop;
            float floorBot = terrain->GetHeightAtX(mCapeBot[i].x) + 0.06f;
            if (mCapeBot[i].y < floorBot) mCapeBot[i].y = floorBot;
        }
    }
}

void DriverRig::RenderHauntedCape(const b2Vec2& torsoPos, float torsoAngle, float alpha) {
    if (!mIsHaunted || mTexHauntedCape.GetWidth() == 0 || !mChassis) return;
    const b2Rot rot(torsoAngle);
    const b2Vec2 anchorA0 = torsoPos + b2Mul(rot, b2Vec2(-0.23f, 0.30f));
    const b2Vec2 anchorB0 = torsoPos + b2Mul(rot, b2Vec2(-0.23f, 0.10f));

    static const float kRestAX[CAPE_NODES] = { -0.23f, -0.99f, -1.75f, -2.55f };
    static const float kHemFwdOff[CAPE_NODES] = { 0.0f, 0.0f, 0.0f, 0.60f };
    static const float kHemDownOff[CAPE_NODES] = { 0.20f, 0.50f, 0.50f, 0.20f };

    float topXs[CAPE_NODES], topYs[CAPE_NODES];
    float botXs[CAPE_NODES], botYs[CAPE_NODES];

    if (mCapeInitialized) {
        b2Vec2 simTop0 = (1.0f - alpha) * mCapeRenderPrevTop[0] + alpha * mCapeTop[0];
        b2Vec2 delta = anchorA0 - simTop0;
        topXs[0] = anchorA0.x; topYs[0] = anchorA0.y;
        botXs[0] = anchorB0.x; botYs[0] = anchorB0.y;
        for (int i = 1; i < CAPE_NODES; ++i) {
            b2Vec2 t = (1.0f - alpha) * mCapeRenderPrevTop[i] + alpha * mCapeTop[i] + delta;
            b2Vec2 b = (1.0f - alpha) * mCapeRenderPrevBot[i] + alpha * mCapeBot[i] + delta;
            topXs[i] = t.x; topYs[i] = t.y;
            botXs[i] = b.x; botYs[i] = b.y;
        }
    } else {
        for (int i = 0; i < CAPE_NODES; ++i) {
            b2Vec2 t = torsoPos + b2Mul(rot, b2Vec2(kRestAX[i], 0.30f));
            b2Vec2 b = t + b2Mul(rot, b2Vec2(kHemFwdOff[i], -kHemDownOff[i]));
            topXs[i] = t.x; topYs[i] = t.y;
            botXs[i] = b.x; botYs[i] = b.y;
        }
    }

    // Single seamless TRIANGLE_STRIP (0x65d58..0x6607d): v=0 at top spine A[i], v=1 at bottom hem B[i], u toggles 0/1
    Renderer2D::DrawTexturedStrip(&mTexHauntedCape, topXs, topYs, botXs, botYs, CAPE_NODES, 0xFFFFFFFFu);
}

bool DriverRig::GetHeadLampOrigin(float alpha, b2Vec2* outPos, float* outAngle) const {
    if (!mHead || !outPos || !outAngle) return false;
    const float kPi = 3.14159265f;
    b2Vec2 hPos = (1.0f - alpha) * mPrevHead.position + alpha * mHead->GetPosition();
    float hAng = LerpAngleRig(mPrevHead.angle, mHead->GetAngle(), alpha);
    float headDrawAng = hAng + kPi;
    float headW = mIsAmbulance ? 0.7798f : ((mConfig && strcmp(mConfig->id, "policecar") == 0) ? 0.8664f : (mIsHippie ? 0.8208f : 0.96f));
    b2Vec2 localLamp((81.0f - 64.0f) / 128.0f * headW, (106.0f - 64.0f) / 128.0f * headW);
    *outPos = hPos + b2Mul(b2Rot(headDrawAng), localLamp);
    *outAngle = headDrawAng;
    return true;
}

void DriverRig::RenderHeadLamp(const b2Vec2& headPos, float headDrawAng, float headW) {
    if (!mIsNight) return;
    // Keep headlamp & light glow un-tinted so they shine brightly over the 0xFF646464 night car/driver
    const unsigned int prevTint = Renderer2D::GetSpriteTint();
    Renderer2D::SetSpriteTint(0xFFFFFFFFu);
    b2Rot rot(headDrawAng);
    // Exact libgame_x86.so @ 0xc8898..0xc8a23 (driver-head.png 128x128 -> center (64,64))
    if (mTexHeadLampLight.GetWidth() > 0) {
        b2Vec2 localLight((178.0f - 64.0f) / 128.0f * headW, (83.0f - 64.0f) / 128.0f * headW);
        b2Vec2 lightPos = headPos + b2Mul(rot, localLight);
        float lightSize = 1.25f * headW; // scale 2.5 * (64/128) * headW
        Renderer2D::DrawSprite(&mTexHeadLampLight, lightPos.x, lightPos.y, lightSize, lightSize, headDrawAng - 0.34906585f, 0xB4FFFFFF);
    }
    if (mTexHeadLamp.GetWidth() > 0) {
        b2Vec2 localLamp((81.0f - 64.0f) / 128.0f * headW, (106.0f - 64.0f) / 128.0f * headW);
        b2Vec2 lampPos = headPos + b2Mul(rot, localLamp);
        Renderer2D::DrawSprite(&mTexHeadLamp, lampPos.x, lampPos.y, headW, headW * 0.25f, headDrawAng + 0.26179939f);
    }
    Renderer2D::SetSpriteTint(prevTint);
}

void DriverRig::InitPassengers(const b2Vec2& startPos) {
    mPassengerCount = 0;
    if (!mConfig) return;

    if (strcmp(mConfig->id, "touristbus") == 0) {
        mIsTouristBus = true;
        const float kPi = 3.14159265f;
        const float px[3] = { -2.40f, -1.05f, 0.30f };
        const char* headPaths[3] = {
            "assets/passanger1-head.png",
            "assets/passanger2-head.png",
            "assets/passanger3-head.png"
        };
        for (int i = 0; i < 3; ++i) {
            PassengerSlot& ps = mPassengers[i];
            ps.active = true;
            ps.neckBroken = false;
            ps.localX = px[i];
            ps.localY = 1.35f;
            ps.scale = 0.96f;
            ps.angle = kPi;
            ps.angVel = 0.0f;
            ps.headAngle = kPi;
            ps.headAngVel = 0.0f;
            b2Vec2 passOrigin = startPos + b2Vec2(px[i], 1.35f);
            ps.worldPos = passOrigin + b2Vec2(0.0f, 0.90f);
            ps.prevPos = ps.worldPos;
            ps.worldVel.SetZero();
            ps.prevTorsoPos = passOrigin + b2Vec2(0.0f, 0.30f);
            ps.prevAngle = kPi;
            ps.prevHeadAngle = kPi;
            ps.prevTorsoAngle = kPi;
            if (!ps.texHead.LoadPNG(headPaths[i])) ps.texHead.LoadPNG("assets/driver-head.png");
            ps.texTorso.LoadPNG("assets/driver-body.png");
            if (mWorld && mChassis) {
                b2BodyDef tbd;
                tbd.type = b2_dynamicBody;
                tbd.position = passOrigin + b2Vec2(0.0f, 0.30f);
                tbd.angle = kPi;
                tbd.angularDamping = 2.0f;
                ps.torsoBody = mWorld->CreateBody(&tbd);
                if (ps.torsoBody) {
                    b2CircleShape tcs;
                    tcs.m_radius = 0.30f;
                    b2FixtureDef tfd;
                    tfd.shape = &tcs;
                    tfd.density = 1.0f;
                    tfd.friction = 0.0f;
                    tfd.restitution = 0.33f;
                    tfd.filter.categoryBits = CAT_TORSO;
                    tfd.filter.maskBits = CAT_OBSTACLE;
                    ps.torsoBody->CreateFixture(&tfd);

                    b2RevoluteJointDef hjd;
                    hjd.bodyA = mChassis;
                    hjd.bodyB = ps.torsoBody;
                    hjd.localAnchorA = mChassis->GetLocalPoint(passOrigin);
                    hjd.localAnchorB.Set(0.0f, 0.30f);
                    hjd.referenceAngle = kPi;
                    hjd.collideConnected = false;
                    hjd.enableLimit = true;
                    hjd.lowerAngle = -0.3f;
                    hjd.upperAngle =  0.3f;
                    ps.hipJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&hjd);

                    b2DistanceJointDef tdjd;
                    tdjd.bodyA = mChassis;
                    tdjd.bodyB = ps.torsoBody;
                    tdjd.localAnchorA = mChassis->GetLocalPoint(ps.torsoBody->GetWorldPoint(b2Vec2(-0.15f, 0.20f)));
                    tdjd.localAnchorB.Set(-0.15f, 0.40f);
                    tdjd.length = 0.20f;
                    tdjd.frequencyHz = 10.1f;
                    tdjd.dampingRatio = 1.2f;
                    tdjd.collideConnected = false;
                    ps.torsoDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&tdjd);
                }

                b2BodyDef pbd;
                pbd.type = b2_dynamicBody;
                pbd.position = passOrigin + b2Vec2(0.0f, 0.90f);
                pbd.angle = kPi;
                pbd.angularDamping = 2.0f;
                ps.headBody = mWorld->CreateBody(&pbd);
                if (ps.headBody) {
                    b2CircleShape pcs;
                    pcs.m_radius = 0.30f;
                    b2FixtureDef pfd;
                    pfd.shape = &pcs;
                    pfd.density = 1.0f;
                    pfd.friction = 0.0f;
                    pfd.restitution = 0.33f;
                    pfd.filter.categoryBits = CAT_TORSO;
                    pfd.filter.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
                    ps.headBody->CreateFixture(&pfd);

                    b2RevoluteJointDef pjd;
                    if (ps.torsoBody) {
                        pjd.bodyA = ps.torsoBody;
                        pjd.bodyB = ps.headBody;
                        pjd.localAnchorA.Set(0.0f, -0.30f);
                        pjd.localAnchorB.Set(0.0f, 0.30f);
                        pjd.referenceAngle = 0.0f;
                    } else {
                        pjd.bodyA = mChassis;
                        pjd.bodyB = ps.headBody;
                        pjd.localAnchorA = mChassis->GetLocalPoint(passOrigin + b2Vec2(0.0f, 0.60f));
                        pjd.localAnchorB.Set(0.0f, 0.30f);
                        pjd.referenceAngle = kPi;
                    }
                    pjd.collideConnected = false;
                    pjd.enableLimit = true;
                    pjd.lowerAngle = -0.3f;
                    pjd.upperAngle =  0.3f;
                    ps.neckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&pjd);

                    b2DistanceJointDef djd;
                    if (ps.torsoBody) {
                        djd.bodyA = ps.torsoBody;
                        djd.bodyB = ps.headBody;
                        djd.localAnchorA.Set(-0.15f, -0.40f);
                        djd.localAnchorB.Set(-0.15f, 0.40f);
                        djd.length = 0.20f;
                    } else {
                        djd.bodyA = mChassis;
                        djd.bodyB = ps.headBody;
                        djd.localAnchorA = mChassis->GetLocalPoint(ps.headBody->GetWorldPoint(b2Vec2(-0.15f, 0.20f)));
                        djd.localAnchorB.Set(-0.15f, 0.40f);
                        djd.length = 0.20f;
                    }
                    djd.frequencyHz = 8.08f;
                    djd.dampingRatio = 1.2f;
                    djd.collideConnected = false;
                    ps.distJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
                }
            }
        }
        mPassengerCount = 3;
    } else if (strcmp(mConfig->id, "hippievan") == 0) {
        mIsHippie = true;
        const float kPi = 3.14159265f;

        // Slot 0: Hippie (6 dynamic Box2D bodies from 0x0eae24, chassis-rel (-0.33, +0.43))
        PassengerSlot& ps0 = mPassengers[0];
        ps0.active = true;
        ps0.neckBroken = false;
        ps0.localX = -0.33f;
        ps0.localY = 0.43f;
        ps0.scale = 1.0f;
        ps0.angle = 0.0f;
        ps0.angVel = 0.0f;
        ps0.headAngle = kPi;
        ps0.headAngVel = 0.0f;
        ps0.worldPos = startPos + b2Vec2(ps0.localX, ps0.localY + 0.90f);
        ps0.prevPos = ps0.worldPos;
        ps0.worldVel.SetZero();
        ps0.prevAngle = 0.0f;
        ps0.prevHeadAngle = kPi;
        if (!ps0.texHead.LoadPNG("assets/passenger-hippie-head.png")) {
            ps0.texHead.LoadPNG("assets/passanger2-head.png");
        }
        if (!ps0.texTorso.LoadPNG("assets/passenger-hippie-body.png")) {
            ps0.texTorso.LoadPNG("assets/passenger2-torso.png");
        }
        mTexHippieLeg.LoadPNG("assets/passenger-hippie-leg.png");
        mTexHippieArm.LoadPNG("assets/passenger-hippie-arm.png");
        mTexHippieHand.LoadPNG("assets/passenger-hippie-hand.png");

        if (mWorld && mChassis) {
            b2Vec2 pass0Origin = startPos + b2Vec2(ps0.localX, ps0.localY);

            // 1a. Hippie Torso (0x0eae87, r=0.30, pos=+0.30, angle=PI)
            b2BodyDef tbd;
            tbd.type = b2_dynamicBody;
            tbd.position = pass0Origin + b2Vec2(0.0f, 0.30f);
            tbd.angle = kPi;
            tbd.angularDamping = 2.0f;
            mHippieTorso = mWorld->CreateBody(&tbd);

            b2CircleShape torsoShape;
            torsoShape.m_radius = 0.30f;
            b2FixtureDef tfd;
            tfd.shape = &torsoShape;
            tfd.density = 0.5f;
            tfd.friction = 0.0f;
            tfd.restitution = 0.01f;
            tfd.filter.categoryBits = CAT_TORSO;
            tfd.filter.maskBits = CAT_OBSTACLE;
            mHippieTorso->CreateFixture(&tfd);

            b2RevoluteJointDef tjd;
            tjd.bodyA = mChassis;
            tjd.bodyB = mHippieTorso;
            tjd.localAnchorA = mChassis->GetLocalPoint(pass0Origin);
            tjd.localAnchorB.Set(0.0f, 0.30f);
            tjd.referenceAngle = kPi;
            tjd.collideConnected = false;
            tjd.enableLimit = true;
            tjd.lowerAngle = -0.3f;
            tjd.upperAngle =  0.3f;
            tjd.enableMotor = false;
            mHippieTorsoJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&tjd);

            b2DistanceJointDef tdjd;
            tdjd.bodyA = mChassis;
            tdjd.bodyB = mHippieTorso;
            tdjd.localAnchorA = mChassis->GetLocalPoint(mHippieTorso->GetWorldPoint(b2Vec2(-0.15f, 0.20f)));
            tdjd.localAnchorB.Set(-0.15f, 0.40f);
            tdjd.length = 0.20f;
            tdjd.frequencyHz = 10.1f;
            tdjd.dampingRatio = 1.2f;
            tdjd.collideConnected = false;
            mHippieTorsoDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&tdjd);

            // 1b. Hippie Head (0x0eae83, r=0.30, pos=+0.90, angle=PI)
            b2BodyDef hbd;
            hbd.type = b2_dynamicBody;
            hbd.position = pass0Origin + b2Vec2(0.0f, 0.90f);
            hbd.angle = kPi;
            hbd.angularDamping = 2.0f;
            ps0.headBody = mWorld->CreateBody(&hbd);

            b2CircleShape headShape;
            headShape.m_radius = 0.30f;
            b2FixtureDef hfd;
            hfd.shape = &headShape;
            hfd.density = 0.5f;
            hfd.friction = 0.0f;
            hfd.restitution = 0.01f;
            hfd.filter.categoryBits = CAT_TORSO;
            hfd.filter.maskBits = CAT_OBSTACLE;
            ps0.headBody->CreateFixture(&hfd);

            b2RevoluteJointDef njd;
            njd.bodyA = mHippieTorso;
            njd.bodyB = ps0.headBody;
            njd.localAnchorA.Set(0.0f, -0.30f);
            njd.localAnchorB.Set(0.0f, 0.30f);
            njd.referenceAngle = 0.0f;
            njd.collideConnected = false;
            njd.enableLimit = true;
            njd.lowerAngle = -0.3f;
            njd.upperAngle =  0.3f;
            njd.enableMotor = false;
            ps0.neckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&njd);

            b2DistanceJointDef djd;
            djd.bodyA = mHippieTorso;
            djd.bodyB = ps0.headBody;
            djd.localAnchorA.Set(-0.15f, -0.40f);
            djd.localAnchorB.Set(-0.15f, 0.40f);
            djd.length = 0.20f;
            djd.frequencyHz = 8.08f;
            djd.dampingRatio = 1.2f;
            djd.collideConnected = false;
            ps0.distJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);

            auto makeHippieBox = [&](const b2Vec2& pos, float ang, float hx, float hy, float dens) -> b2Body* {
                b2BodyDef bd;
                bd.type = b2_dynamicBody;
                bd.position = pos;
                bd.angle = ang;
                b2Body* b = mWorld->CreateBody(&bd);
                b2PolygonShape box;
                box.SetAsBox(hx, hy);
                b2FixtureDef fd;
                fd.shape = &box;
                fd.density = dens;
                fd.friction = 0.0f;
                fd.restitution = 0.01f;
                fd.filter.categoryBits = CAT_TORSO;
                fd.filter.maskBits = CAT_OBSTACLE;
                b->CreateFixture(&fd);
                return b;
            };

            // 2. Hippie Arm (0x0eb342..0x0eb4e5: SetAsBox(0.10, 0.225), angle = 0.174533, limits [-2.61799, 0.0872665])
            mHippieArm = makeHippieBox(mHippieTorso->GetWorldPoint(b2Vec2(0.0f, 0.0f)), 0.174533f, 0.10f, 0.225f, 0.5f);
            {
                b2RevoluteJointDef jd;
                jd.bodyA = mHippieTorso;
                jd.bodyB = mHippieArm;
                jd.localAnchorA.Set(0.05f, -0.195f);
                jd.localAnchorB.Set(-0.07f, 0.175f);
                jd.referenceAngle = -kPi + 0.174533f;
                jd.collideConnected = false;
                jd.enableLimit = true;
                jd.lowerAngle = -2.61799f;
                jd.upperAngle =  0.0872665f;
                jd.enableMotor = false;
                mHippieArmJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
            }

            // 3. Hippie Hand (0x0eb506..0x0eb6a0: SetAsBox(0.10, 0.30), angle = 1.91986, limits [1.39626, 1.74533])
            {
                b2Vec2 elbowAnchor = mHippieArm->GetWorldPoint(b2Vec2(0.04f, -0.29f));
                b2Vec2 handPos = elbowAnchor - b2Mul(b2Rot(1.91986f), b2Vec2(-0.01f, 0.30f));
                mHippieHand = makeHippieBox(handPos, 1.91986f, 0.10f, 0.30f, 0.5f);

                b2RevoluteJointDef jd;
                jd.bodyA = mHippieArm;
                jd.bodyB = mHippieHand;
                jd.localAnchorA.Set(0.04f, -0.29f);
                jd.localAnchorB.Set(-0.01f, 0.30f);
                jd.referenceAngle = 0.0f;
                jd.collideConnected = false;
                jd.enableLimit = true;
                jd.lowerAngle = 1.39626f;
                jd.upperAngle = 1.74533f;
                jd.enableMotor = false;
                mHippieHandJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
            }

            // 4. Hippie Leg (0x0eb6c5..0x0eb85a: SetAsBox(0.15, 0.40), angle = 1.74533, limits [0.523599, 1.22173])
            mHippieLeg = makeHippieBox(pass0Origin + b2Vec2(0.10f, 0.0f), 1.74533f, 0.15f, 0.40f, 0.5f);
            {
                b2RevoluteJointDef jd;
                jd.Initialize(mHippieTorso, mHippieLeg, mHippieTorso->GetPosition() + b2Vec2(0.0f, -0.27f));
                jd.localAnchorB.Set(0.10f, -0.60f);
                jd.referenceAngle = -2.26893f;
                jd.collideConnected = false;
                jd.enableLimit = true;
                jd.lowerAngle = 0.523599f;
                jd.upperAngle = 1.22173f;
                jd.enableMotor = false;
                mHippieLegJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
            }
        }

        // Slot 1: Second passenger (2 dynamic Box2D bodies: torso + head, matching Driver & Pass 0)
        PassengerSlot& ps1 = mPassengers[1];
        ps1.active = true;
        ps1.neckBroken = false;
        ps1.localX = -1.03f;
        ps1.localY = 0.49f;
        ps1.scale = 1.0f;
        ps1.angle = kPi;
        ps1.angVel = 0.0f;
        ps1.headAngle = kPi;
        ps1.headAngVel = 0.0f;
        ps1.worldPos = startPos + b2Vec2(ps1.localX, ps1.localY + 0.90f);
        ps1.prevPos = ps1.worldPos;
        ps1.worldVel.SetZero();
        ps1.prevTorsoPos = startPos + b2Vec2(ps1.localX, ps1.localY + 0.30f);
        ps1.prevAngle = kPi;
        ps1.prevHeadAngle = kPi;
        ps1.prevTorsoAngle = kPi;
        if (!ps1.texHead.LoadPNG("assets/passanger1-head.png")) {
            ps1.texHead.LoadPNG("assets/driver-head.png");
        }
        if (!ps1.texTorso.LoadPNG("assets/passenger1-torso.png")) {
            ps1.texTorso.LoadPNG("assets/driver-body.png");
        }

        if (mWorld && mChassis) {
            b2Vec2 pass1Origin = startPos + b2Vec2(ps1.localX, ps1.localY);

            b2BodyDef tbd;
            tbd.type = b2_dynamicBody;
            tbd.position = pass1Origin + b2Vec2(0.0f, 0.30f);
            tbd.angle = kPi;
            tbd.angularDamping = 2.0f;
            ps1.torsoBody = mWorld->CreateBody(&tbd);

            if (ps1.torsoBody) {
                b2CircleShape torsoShape;
                torsoShape.m_radius = 0.30f;
                b2FixtureDef tfd;
                tfd.shape = &torsoShape;
                tfd.density = 0.5f;
                tfd.friction = 0.0f;
                tfd.restitution = 0.01f;
                tfd.filter.categoryBits = CAT_TORSO;
                tfd.filter.maskBits = CAT_OBSTACLE;
                ps1.torsoBody->CreateFixture(&tfd);

                b2RevoluteJointDef tjd;
                tjd.bodyA = mChassis;
                tjd.bodyB = ps1.torsoBody;
                tjd.localAnchorA = mChassis->GetLocalPoint(pass1Origin);
                tjd.localAnchorB.Set(0.0f, 0.30f);
                tjd.referenceAngle = kPi;
                tjd.collideConnected = false;
                tjd.enableLimit = true;
                tjd.lowerAngle = -0.3f;
                tjd.upperAngle =  0.3f;
                tjd.enableMotor = false;
                ps1.hipJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&tjd);

                b2DistanceJointDef tdjd;
                tdjd.bodyA = mChassis;
                tdjd.bodyB = ps1.torsoBody;
                tdjd.localAnchorA = mChassis->GetLocalPoint(ps1.torsoBody->GetWorldPoint(b2Vec2(-0.15f, 0.20f)));
                tdjd.localAnchorB.Set(-0.15f, 0.40f);
                tdjd.length = 0.20f;
                tdjd.frequencyHz = 10.1f;
                tdjd.dampingRatio = 1.2f;
                tdjd.collideConnected = false;
                ps1.torsoDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&tdjd);
            }

            b2BodyDef hbd;
            hbd.type = b2_dynamicBody;
            hbd.position = pass1Origin + b2Vec2(0.0f, 0.90f);
            hbd.angle = kPi;
            hbd.angularDamping = 2.0f;
            ps1.headBody = mWorld->CreateBody(&hbd);

            b2CircleShape headShape;
            headShape.m_radius = 0.30f;
            b2FixtureDef hfd;
            hfd.shape = &headShape;
            hfd.density = 0.5f;
            hfd.friction = 0.0f;
            hfd.restitution = 0.01f;
            hfd.filter.categoryBits = CAT_TORSO;
            hfd.filter.maskBits = CAT_OBSTACLE;
            ps1.headBody->CreateFixture(&hfd);

            b2RevoluteJointDef njd;
            njd.bodyA = ps1.torsoBody ? ps1.torsoBody : mChassis;
            njd.bodyB = ps1.headBody;
            if (ps1.torsoBody) {
                njd.localAnchorA.Set(0.0f, -0.30f);
                njd.localAnchorB.Set(0.0f, 0.30f);
                njd.referenceAngle = 0.0f;
            } else {
                njd.localAnchorA = mChassis->GetLocalPoint(pass1Origin + b2Vec2(0.0f, 0.60f));
                njd.localAnchorB.Set(0.0f, 0.30f);
                njd.referenceAngle = kPi;
            }
            njd.collideConnected = false;
            njd.enableLimit = true;
            njd.lowerAngle = -0.3f;
            njd.upperAngle =  0.3f;
            njd.enableMotor = false;
            ps1.neckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&njd);

            b2DistanceJointDef djd;
            djd.bodyA = ps1.torsoBody ? ps1.torsoBody : mChassis;
            djd.bodyB = ps1.headBody;
            if (ps1.torsoBody) {
                djd.localAnchorA.Set(-0.15f, -0.40f);
                djd.localAnchorB.Set(-0.15f, 0.40f);
            } else {
                djd.localAnchorA = mChassis->GetLocalPoint(ps1.headBody->GetWorldPoint(b2Vec2(-0.15f, 0.20f)));
                djd.localAnchorB.Set(-0.15f, 0.40f);
            }
            djd.length = 0.20f;
            djd.frequencyHz = 8.08f;
            djd.dampingRatio = 1.2f;
            djd.collideConnected = false;
            ps1.distJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
        }

        mPassengerCount = 2;
    } else {
        mIsHippie = false;
    mIsAmbulance = false;
    }
}

void DriverRig::Init(b2World* world, b2Body* chassis, const VehicleConfig* config, const b2Vec2& startPos) {
    Destroy();
    mWorld = world;
    mChassis = chassis;
    mConfig = config;
    mIsDead = false;
    mPrevChassisVel.SetZero();
    mPrevChassisAngVel = 0.0f;
    mLimpArmAngle = -1.2f;
    mLimpArmVel = 0.0f;
    mLimpLegAngle = -1.5f;
    mLimpLegVel = 0.0f;

    LoadTextures();
    InitPassengers(startPos);

    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "jeep";
    mIsTractor = (strcmp(cid, "tractor") == 0);
    mIsJeep = (strcmp(cid, "jeep") == 0);
    mIsMonsterTruck = (strcmp(cid, "monster_truck") == 0);
    mIsRaceCar = (strcmp(cid, "race_car") == 0);
    mIsScrewFinger = (strcmp(cid, "screwfinger") == 0);
    if (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0 || strcmp(cid, "minibike") == 0) {
        mUseBikeRagdoll = true;
        mBikeLegPart1YOff = (strcmp(cid, "quadbike") == 0) ? -5.0f : -7.0f;
        InitBikeRagdoll(startPos);
        CapturePreviousTransforms();
        return;
    }
    if (strcmp(cid, "onewheeler") == 0) {
        mIsOneWheeler = true;
        InitOneWheelerRagdoll(startPos);
        CapturePreviousTransforms();
        return;
    }

    const bool isPoliceCar = (strcmp(cid, "policecar") == 0);
    const bool isDieselTruck = (strcmp(cid, "dieseltruck") == 0);
    const bool isRallyCar = (strcmp(cid, "rallycar") == 0);
    const bool isDuneBuggy = (strcmp(cid, "dunebuggy") == 0);
    const bool isTruck = (strcmp(cid, "truck") == 0);
    const bool isBigFinger = (strcmp(cid, "bigfinger") == 0);
    const bool isDragster = (strcmp(cid, "dragster") == 0);
    mIsAmbulance = (strcmp(cid, "ambulance") == 0);
    mIsElectric = (strcmp(cid, "electric") == 0);
    if (mIsTouristBus || mIsHippie || mIsTractor || mIsJeep || mIsMonsterTruck || mIsRaceCar || mIsScrewFinger || isPoliceCar || mIsAmbulance || mIsElectric || isDieselTruck || isRallyCar || isDuneBuggy || isTruck || isBigFinger || isDragster) {
        const float kPi = 3.14159265f;
        const bool isSmallDriver = (mIsHippie || mIsAmbulance || isPoliceCar);
        const float r = isSmallDriver ? 0.285f : 0.30f;
        b2Vec2 chassisPos = mChassis ? mChassis->GetPosition() : startPos;
        b2Vec2 driverOrigin = mIsHippie
            ? (startPos + b2Vec2(1.52f, 0.31f))
            : (isDragster ? (chassisPos + b2Vec2(-0.366f, 0.1565f)) : (isTruck ? (chassisPos + b2Vec2(0.85f, 0.65f)) : ((isDuneBuggy || isBigFinger) ? (chassisPos + b2Vec2(-0.15f, -0.15f)) : (isRallyCar ? (chassisPos + b2Vec2(-0.25f, -0.10f)) : (isDieselTruck ? (chassisPos + b2Vec2(0.10f, 0.25f)) : (mIsElectric ? (chassisPos + b2Vec2(-0.38f, -0.52f)) : (mIsAmbulance ? (chassisPos + b2Vec2(1.40f, -0.35f)) : (isPoliceCar ? (chassisPos + b2Vec2(0.35f, 0.10f)) : (mIsTractor ? (startPos + b2Vec2(-1.175775f, 1.013f)) : (mIsRaceCar ? (startPos + b2Vec2(0.15f, -0.35f)) : (mIsScrewFinger ? (chassisPos + b2Vec2(0.50f, -0.22f)) : ((mIsJeep || mIsMonsterTruck) ? (startPos + b2Vec2(-0.10f, -0.20f)) : (startPos + b2Vec2(2.55f, 1.55f))))))))))))));
        mTorsoLen = 2.0f * r;

        b2BodyDef tbd;
        tbd.type = b2_dynamicBody;
        tbd.position = driverOrigin + b2Vec2(0.0f, r);
        tbd.angle = kPi;
        mTorso = mWorld->CreateBody(&tbd);

        b2PolygonShape torsoShape;
        torsoShape.SetAsBox(r, r);
        b2FixtureDef tfd;
        tfd.shape = &torsoShape;
        tfd.density = 0.01f;
        tfd.friction = 0.5f;
        tfd.restitution = 0.0f;
        tfd.filter.categoryBits = CAT_TORSO;
        tfd.filter.maskBits = CAT_OBSTACLE;
        mTorso->CreateFixture(&tfd);

        b2RevoluteJointDef hjd;
        hjd.bodyA = mChassis;
        hjd.bodyB = mTorso;
        hjd.localAnchorA = mChassis->GetLocalPoint(driverOrigin);
        hjd.localAnchorB.Set(0.0f, r);
        hjd.referenceAngle = kPi;
        hjd.collideConnected = false;
        hjd.enableLimit = true;
        hjd.lowerAngle = -0.3f;
        hjd.upperAngle =  0.3f;
        mHipJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&hjd);

        b2DistanceJointDef tdjd;
        tdjd.bodyA = mChassis;
        tdjd.bodyB = mTorso;
        tdjd.localAnchorA = mChassis->GetLocalPoint(mTorso->GetWorldPoint(b2Vec2(-0.15f, r)));
        tdjd.localAnchorB.Set(-0.15f, r);
        tdjd.length = 0.0f;
        tdjd.frequencyHz = 10.1f;
        tdjd.dampingRatio = 10.0f;
        tdjd.collideConnected = false;
        mTorsoDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&tdjd);

        b2BodyDef hbd;
        hbd.type = b2_dynamicBody;
        hbd.position = driverOrigin + b2Vec2(0.0f, 3.0f * r);
        hbd.angle = kPi;
        mHead = mWorld->CreateBody(&hbd);

        b2CircleShape headShape;
        headShape.m_radius = isSmallDriver ? 0.3135f : 0.33f;
        b2FixtureDef hfd;
        hfd.shape = &headShape;
        hfd.density = 0.01f;
        hfd.friction = 0.5f;
        hfd.restitution = 0.0f;
        hfd.filter.categoryBits = CAT_DRIVER;
        hfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        mHead->CreateFixture(&hfd);

        b2RevoluteJointDef njd;
        njd.bodyA = mTorso;
        njd.bodyB = mHead;
        njd.localAnchorA.Set(0.0f, -r);
        njd.localAnchorB.Set(0.0f, r);
        njd.referenceAngle = 0.0f;
        njd.collideConnected = false;
        njd.enableLimit = true;
        njd.lowerAngle = -0.3f;
        njd.upperAngle =  0.3f;
        mNeckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&njd);

        b2DistanceJointDef hdjd;
        hdjd.bodyA = mTorso;
        hdjd.bodyB = mHead;
        hdjd.localAnchorA.Set(-0.15f, -r);
        hdjd.localAnchorB.Set(-0.15f, r);
        hdjd.length = 0.0f;
        hdjd.frequencyHz = 8.08f;
        hdjd.dampingRatio = 8.0f;
        hdjd.collideConnected = false;
        mHeadDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&hdjd);

        CapturePreviousTransforms();
        return;
    }

    float headOffX = mConfig ? mConfig->driver_head_offset[0] : -0.10f;
    float headOffY = mConfig ? mConfig->driver_head_offset[1] : 0.50f;
    float headRadius = (mConfig && mConfig->driver_head_radius > 0.0f) ? mConfig->driver_head_radius : 0.24f;

    float scale = headRadius / 0.33f;
    b2Vec2 headLocal(headOffX, headOffY);
    b2Vec2 neckAnchorLocal(headOffX, headOffY - 0.30f * scale);
    b2Vec2 hipAnchorLocal;
    if (mSeatType == SEAT_BIKE) {
        if (strcmp(cid, "motocross") == 0) {
            hipAnchorLocal.Set(-0.22f, 0.23f);
            neckAnchorLocal.Set(-0.29f, 0.84f);
        } else if (strcmp(cid, "quadbike") == 0) {
            hipAnchorLocal.Set(-0.36f, 0.24f);
            neckAnchorLocal.Set(-0.42f, 0.85f);
        } else if (strcmp(cid, "minibike") == 0) {
            hipAnchorLocal.Set(-0.40f, 0.45f);
            neckAnchorLocal.Set(-0.40f, 1.05f);
        } else {
            hipAnchorLocal.Set(headOffX - 0.08f * scale, headOffY - 0.90f * scale);
        }
    } else {
        hipAnchorLocal.Set(headOffX, headOffY - 0.90f * scale);
    }
    b2Vec2 torsoVec = neckAnchorLocal - hipAnchorLocal;
    mTorsoLen = torsoVec.Length();
    if (mTorsoLen < 0.20f) mTorsoLen = 0.26f;
    float initTorsoAngle = -atan2f(torsoVec.x, torsoVec.y); // local +Y aligns with hip -> neck

    // 1. Dynamic Torso Body (non-lethal CAT_TORSO so leaning does not trigger instant Driver Down)
    b2BodyDef tbd;
    tbd.type = b2_dynamicBody;
    tbd.position = startPos + 0.5f * (hipAnchorLocal + neckAnchorLocal);
    tbd.angle = initTorsoAngle;
    tbd.angularDamping = 0.25f;
    mTorso = mWorld->CreateBody(&tbd);

    b2PolygonShape torsoShape;
    torsoShape.SetAsBox(0.11f, mTorsoLen * 0.46f);

    b2FixtureDef tfd;
    tfd.shape = &torsoShape;
    tfd.density = 3.2f; // ~0.26 kg torso
    tfd.friction = 0.4f;
    tfd.filter.categoryBits = CAT_TORSO;
    tfd.filter.maskBits = CAT_OBSTACLE;
    mTorso->CreateFixture(&tfd);

    // Hip Joint (Chassis <-> Torso)
    b2RevoluteJointDef hjd;
    hjd.Initialize(mChassis, mTorso, startPos + hipAnchorLocal);
    hjd.collideConnected = false;
    hjd.enableLimit = true;
    hjd.lowerAngle = -0.36f;
    hjd.upperAngle =  0.42f;
    hjd.enableMotor = false;
    mHipJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&hjd);

    // 2. Dynamic Head Body (CAT_DRIVER triggers Driver Down on solid terrain contact)
    b2BodyDef hbd;
    hbd.type = b2_dynamicBody;
    hbd.position = startPos + headLocal;
    hbd.angularDamping = 0.15f;
    mHead = mWorld->CreateBody(&hbd);

    b2CircleShape headShape;
    headShape.m_radius = headRadius;

    b2FixtureDef hfd;
    hfd.shape = &headShape;
    hfd.density = 0.65f; // ~0.118 kg head
    hfd.friction = 0.5f;
    hfd.filter.categoryBits = CAT_DRIVER;
    hfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
    mHead->CreateFixture(&hfd);

    // Neck Joint (Torso <-> Head) with true spring torque in Update(), NOT motor clamp!
    b2RevoluteJointDef njd;
    njd.Initialize(mTorso, mHead, startPos + neckAnchorLocal);
    njd.collideConnected = false;
    njd.enableLimit = true;
    njd.lowerAngle = -0.60f;
    njd.upperAngle =  0.60f;
    njd.enableMotor = false;
    mNeckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&njd);

    CapturePreviousTransforms();
}

void DriverRig::InitBikeRagdoll(const b2Vec2& startPos) {
    if (!mWorld || !mChassis) return;
    const float kPi = 3.14159265f;
    // Original libgame.so spawns chassis at startPos+(0,1.0) and driverOrigin at startPos+(-0.3,1.35)
    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "motocross";
    const bool isMini = (strcmp(cid, "minibike") == 0);
    b2Vec2 driverOrigin = isMini ? (startPos + b2Vec2(-0.40f, 0.45f)) : (startPos + b2Vec2(-0.30f, 0.35f));

    auto makeBoxBody = [&](const b2Vec2& pos, float angle, float hx, float hy) -> b2Body* {
        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position = pos;
        bd.angle = angle;
        b2Body* b = mWorld->CreateBody(&bd);
        b2PolygonShape poly;
        poly.SetAsBox(hx, hy);
        b2FixtureDef fd;
        fd.shape = &poly;
        fd.density = isMini ? 0.01f : 0.75f;
        fd.friction = isMini ? 0.75f : 0.2f;
        fd.restitution = isMini ? 0.0f : 0.01f;
        fd.filter.categoryBits = CAT_TORSO;
        fd.filter.maskBits = CAT_OBSTACLE;
        b->CreateFixture(&fd);
        return b;
    };

    // 1. Torso & 2. Head (1:1 libgame_x86.so new5_dump.json for minibike; 0x0d3cd2..0x0d41e2 for motocross)
    mTorso = makeBoxBody(driverOrigin + b2Vec2(0.0f, 0.30f), isMini ? 2.94159f : kPi, 0.30f, 0.30f);

    b2BodyDef hbd;
    hbd.type = b2_dynamicBody;
    hbd.position = driverOrigin + b2Vec2(0.0f, 0.90f);
    hbd.angle = isMini ? 2.94159f : kPi;
    mHead = mWorld->CreateBody(&hbd);
    {
        b2CircleShape circle;
        circle.m_radius = 0.33f;
        b2FixtureDef hfd;
        hfd.shape = &circle;
        hfd.density = isMini ? 0.01f : 0.75f;
        hfd.friction = isMini ? 0.75f : 0.2f;
        hfd.restitution = isMini ? 0.0f : 0.01f;
        hfd.filter.categoryBits = CAT_DRIVER;
        hfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        mHead->CreateFixture(&hfd);
    }

    // Joint 1: Hip Revolute (chassis <-> torso)
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mChassis;
        jd.bodyB = mTorso;
        jd.localAnchorA = mChassis->GetLocalPoint(driverOrigin);
        jd.localAnchorB.Set(0.0f, 0.30f);
        jd.referenceAngle = kPi;
        jd.enableLimit = true;
        jd.lowerAngle = isMini ? -0.6f : -0.4f;
        jd.upperAngle = isMini ?  0.2f :  0.4f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mHipJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    // Joint 2: Torso-Chassis Distance (freq=10.1, damp=10.0)
    {
        b2DistanceJointDef djd;
        djd.bodyA = mChassis;
        djd.bodyB = mTorso;
        b2Vec2 wAnchor = mTorso->GetWorldPoint(b2Vec2(-0.15f, 0.30f));
        djd.localAnchorA = mChassis->GetLocalPoint(wAnchor);
        djd.localAnchorB.Set(-0.15f, 0.30f);
        djd.length = 0.0f;
        djd.frequencyHz = 10.1f;
        djd.dampingRatio = 10.0f;
        djd.collideConnected = false;
        mTorsoDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
    }
    // Joint 3: Neck Revolute (torso <-> head)
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mTorso;
        jd.bodyB = mHead;
        jd.localAnchorA.Set(0.0f, -0.30f);
        jd.localAnchorB.Set(0.0f, 0.30f);
        jd.referenceAngle = isMini ? 0.087266f : 0.0f;
        jd.enableLimit = true;
        jd.lowerAngle = isMini ? -0.55f : -0.4f;
        jd.upperAngle = isMini ?  0.15f :  0.4f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mNeckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    // Joint 4: Head-Torso Distance (freq=8.08, damp=8.0)
    {
        b2DistanceJointDef djd;
        djd.bodyA = mTorso;
        djd.bodyB = mHead;
        djd.localAnchorA.Set(-0.15f, -0.30f);
        djd.localAnchorB.Set(-0.15f, 0.30f);
        djd.length = 0.0f;
        djd.frequencyHz = 10.1f / 1.25f;
        djd.dampingRatio = 10.0f / 1.25f;
        djd.collideConnected = false;
        mHeadDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
    }

    // 3. Upper Arm & Joint 5: Shoulder Revolute (1:1 new5_dump.json for minibike)
    mUpperArm = makeBoxBody(isMini ? (startPos + b2Vec2(-0.40f, 0.75f)) : mTorso->GetWorldPoint(b2Vec2(0.0f, 0.0f)),
                            isMini ? 0.174533f : 0.349066f, 0.10f, 0.25f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mTorso;
        jd.bodyB = mUpperArm;
        jd.localAnchorA.Set(0.0f, -0.25f);
        jd.localAnchorB.Set(0.0f, 0.25f);
        jd.referenceAngle = isMini ? 0.0f : -kPi;
        jd.enableLimit = true;
        jd.lowerAngle = isMini ? -0.349066f : -0.785398f;
        jd.upperAngle = isMini ?  0.349066f :  kPi;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mShoulderJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 4. Lower Arm & Joints 6 (Elbow) & 7 (Hand-Handlebar)
    mLowerArm = makeBoxBody(isMini ? (startPos + b2Vec2(-0.061146f, 0.555893f)) : mUpperArm->GetWorldPoint(b2Vec2(0.30f, -0.25f)),
                            isMini ? 1.745329f : 1.91986f, 0.10f, 0.30f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mUpperArm;
        jd.bodyB = mLowerArm;
        jd.localAnchorA.Set(0.0f, -0.30f);
        jd.localAnchorB.Set(0.0f, 0.30f);
        jd.referenceAngle = isMini ? 1.047198f : 1.570796f;
        jd.enableLimit = true;
        jd.lowerAngle = isMini ? -0.436332f : -1.570796f;
        jd.upperAngle = isMini ?  0.436332f :  0.0f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mElbowJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mLowerArm;
        jd.bodyB = mChassis;
        jd.localAnchorA.Set(0.10f, -0.30f);
        if (isMini) {
            // Exact 1:1 libgame_x86.so new5_dump.json J8 handlebar grip anchor
            jd.localAnchorB.Set(0.435873f, 0.50137f);
        } else {
            jd.localAnchorB = mChassis->GetLocalPoint(mLowerArm->GetWorldPoint(b2Vec2(0.10f, -0.30f)));
        }
        jd.enableLimit = false;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mHandBarJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 5. Upper Leg & Joint 8: Hip-Thigh Revolute
    mUpperLeg = makeBoxBody(isMini ? (startPos + b2Vec2(-0.263854f, 0.314266f)) : mTorso->GetWorldPoint(b2Vec2(-0.22f, 0.40f)),
                            isMini ? 1.745329f : 1.39626f, 0.175f, 0.325f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mTorso;
        jd.bodyB = mUpperLeg;
        jd.localAnchorA.Set(isMini ? 0.05f : 0.0f, 0.40f);
        jd.localAnchorB.Set(0.0f, 0.325f);
        jd.referenceAngle = isMini ? -3.141587f : -kPi;
        jd.enableLimit = true;
        jd.lowerAngle = -0.785398f;
        jd.upperAngle = 2.268928f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mHipThighJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 6. Lower Leg & Joint 9: Knee Revolute
    mLowerLeg = makeBoxBody(isMini ? (startPos + b2Vec2(0.016625f, 0.033708f)) : mUpperLeg->GetWorldPoint(b2Vec2(-0.325f, -0.2275f)),
                            isMini ? -0.698132f : -0.872665f, 0.175f, 0.325f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mUpperLeg;
        jd.bodyB = mLowerLeg;
        jd.localAnchorA.Set(0.0f, -0.2275f);
        jd.localAnchorB.Set(0.0f, 0.325f);
        jd.referenceAngle = isMini ? -3.141587f : -kPi;
        jd.enableLimit = true;
        jd.lowerAngle = 0.523599f;
        jd.upperAngle = isMini ? 1.570796f : kPi;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mKneeJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 7. Shoe & Joints 10 (Ankle) & 11 (Foot-Chassis)
    mShoe = makeBoxBody(isMini ? (startPos + b2Vec2(-0.128665f, -0.333907f)) : mLowerLeg->GetWorldPoint(b2Vec2(0.125f, -0.375f)),
                        -0.610865f, 0.25f, 0.10f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mLowerLeg;
        jd.bodyB = mShoe;
        jd.localAnchorA.Set(0.0f, -0.325f);
        if (isMini) {
            jd.localAnchorB.Set(-0.120167f, 0.060704f);
        } else {
            jd.localAnchorB = mShoe->GetLocalPoint(mLowerLeg->GetWorldPoint(b2Vec2(0.0f, -0.325f)));
        }
        jd.referenceAngle = isMini ? -3.141587f : -kPi;
        jd.enableLimit = true;
        jd.lowerAngle = 2.617994f;
        jd.upperAngle = 3.490659f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mAnkleJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mShoe;
        jd.bodyB = mChassis;
        jd.localAnchorA.Set(0.0f, 0.0f);
        if (isMini) {
            // Exact 1:1 libgame_x86.so new5_dump.json J12 footpeg anchor
            jd.localAnchorB.Set(-0.24338f, -0.497738f);
        } else {
            jd.localAnchorB = mChassis->GetLocalPoint(mShoe->GetWorldPoint(b2Vec2(0.0f, 0.0f)));
        }
        jd.enableLimit = false;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mFootPegJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
}

void DriverRig::InitOneWheelerRagdoll(const b2Vec2& startPos) {
    if (!mWorld || !mChassis) return;
    const float kPi = 3.14159265f;
    // Standing OneWheeler rider origin: aligns hand-bar grip to (+0.61, +0.91) and footpeg to (-0.06, -0.60)
    b2Vec2 driverOrigin = startPos + b2Vec2(-0.20f, 0.85f);

    auto makeBoxBody = [&](const b2Vec2& pos, float angle, float hx, float hy) -> b2Body* {
        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position = pos;
        bd.angle = angle;
        // Damp feather-light (density=0.08) ragdoll limbs while alive to prevent start/gas whiplash
        bd.angularDamping = 20.0f;
        bd.linearDamping = 6.0f;
        b2Body* b = mWorld->CreateBody(&bd);
        b2PolygonShape poly;
        poly.SetAsBox(hx, hy);
        b2FixtureDef fd;
        fd.shape = &poly;
        // Exact 1:1 hcr_1300_contract.h:174 (density=0.08, friction=0.75, restitution=0.00)
        fd.density = 0.08f;
        fd.friction = 0.75f;
        fd.restitution = 0.0f;
        fd.filter.categoryBits = CAT_TORSO;
        fd.filter.maskBits = CAT_OBSTACLE;
        b->CreateFixture(&fd);
        return b;
    };

    // 1. Torso & 2. Head (0x106cb3..0x1072b6)
    mTorso = makeBoxBody(driverOrigin + b2Vec2(0.0f, 0.30f), kPi, 0.30f, 0.30f);

    b2BodyDef hbd;
    hbd.type = b2_dynamicBody;
    hbd.position = driverOrigin + b2Vec2(0.0f, 0.90f);
    hbd.angle = kPi;
    hbd.angularDamping = 20.0f;
    hbd.linearDamping = 6.0f;
    mHead = mWorld->CreateBody(&hbd);
    {
        b2CircleShape circle;
        circle.m_radius = 0.33f;
        b2FixtureDef hfd;
        hfd.shape = &circle;
        // Exact 1:1 hcr_1300_contract.h:174 (density=0.08, friction=0.75, restitution=0.00)
        hfd.density = 0.08f;
        hfd.friction = 0.75f;
        hfd.restitution = 0.0f;
        hfd.filter.categoryBits = CAT_DRIVER;
        hfd.filter.maskBits = CAT_TERRAIN | CAT_ITEM | CAT_OBSTACLE;
        mHead->CreateFixture(&hfd);
    }

    // Joint 1: Chassis-Torso rigid-length Distance (len=hypot(-0.20, 1.15)=1.167262, freq=0, damp=0)
    {
        b2DistanceJointDef djd;
        djd.bodyA = mChassis;
        djd.bodyB = mTorso;
        djd.localAnchorA.Set(0.0f, 0.0f);
        djd.localAnchorB.Set(0.0f, 0.0f);
        djd.length = (mTorso->GetPosition() - mChassis->GetPosition()).Length();
        djd.frequencyHz = 0.0f;
        djd.dampingRatio = 0.0f;
        djd.collideConnected = false;
        mOneWheelerSupportJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
    }
    // Joint 2: Chassis-Torso Rope Joint (0x106f62..0x106fdf: anchorB = bodyB local center (0,0), maxLength=2.0f)
    {
        b2RopeJointDef rjd;
        rjd.bodyA = mChassis;
        rjd.bodyB = mTorso;
        rjd.localAnchorA.Set(-2.0f, 2.0f);
        rjd.localAnchorB.Set(0.0f, 0.0f);
        rjd.maxLength = 2.0f;
        rjd.collideConnected = false;
        mOneWheelerRopeJoint = mWorld->CreateJoint(&rjd);
    }
    // Joint 3: Torso-Chassis Spring Distance (anchorA=(0.5, 0.7), anchorB=(0,0), freq=5.1, damp=1.0)
    {
        b2DistanceJointDef djd;
        djd.Initialize(mChassis, mTorso, mChassis->GetWorldPoint(b2Vec2(0.5f, 0.7f)), mTorso->GetPosition());
        djd.frequencyHz = 5.1f;
        djd.dampingRatio = 1.0f;
        djd.collideConnected = false;
        mTorsoDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
    }
    mHipJoint = NULL;
    // Joint 3: Neck Revolute (torso <-> head)
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mTorso;
        jd.bodyB = mHead;
        jd.localAnchorA.Set(0.0f, -0.30f);
        jd.localAnchorB.Set(0.0f, 0.30f);
        jd.referenceAngle = 0.0f;
        jd.enableLimit = true;
        jd.lowerAngle = -0.4f;
        jd.upperAngle = 0.0f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mNeckJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    // Joint 4: Head-Torso Distance (freq=10.1, damp=10.0)
    {
        b2DistanceJointDef djd;
        djd.bodyA = mTorso;
        djd.bodyB = mHead;
        djd.localAnchorA.Set(-0.15f, -0.30f);
        djd.localAnchorB.Set(-0.15f, 0.30f);
        djd.length = 0.0f;
        djd.frequencyHz = 10.1f;
        djd.dampingRatio = 10.0f;
        djd.collideConnected = false;
        mHeadDistJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);
    }

    // 3. Upper Arm & Joint 5: Shoulder Revolute (0x1072ee..0x1074e4)
    const float upperArmAng = 0.17453f;
    b2Vec2 shoulderWorld = mTorso->GetWorldPoint(b2Vec2(0.0f, -0.25f));
    mUpperArm = makeBoxBody(shoulderWorld - b2Mul(b2Rot(upperArmAng), b2Vec2(0.0f, 0.25f)), upperArmAng, 0.10f, 0.25f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mTorso;
        jd.bodyB = mUpperArm;
        jd.localAnchorA.Set(0.0f, -0.25f);
        jd.localAnchorB.Set(0.0f, 0.25f);
        jd.referenceAngle = 0.0f;
        jd.enableLimit = true;
        jd.lowerAngle = -4.18879f;
        jd.upperAngle = 0.087266f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mShoulderJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 4. Lower Arm & Joints 6 (Elbow) & 7 (Hand-Handlebar) (0x1074e9..0x1077af)
    const float lowerArmAng = 1.91986f;
    b2Vec2 elbowWorld = mUpperArm->GetWorldPoint(b2Vec2(0.0f, -0.30f));
    mLowerArm = makeBoxBody(elbowWorld - b2Mul(b2Rot(lowerArmAng), b2Vec2(0.0f, 0.30f)), lowerArmAng, 0.10f, 0.30f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mUpperArm;
        jd.bodyB = mLowerArm;
        jd.localAnchorA.Set(0.0f, -0.30f);
        jd.localAnchorB.Set(0.0f, 0.30f);
        jd.referenceAngle = 0.0f;
        jd.enableLimit = true;
        jd.lowerAngle = 0.174533f;
        jd.upperAngle = 2.094395f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mElbowJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    {
        // Exact 1:1 libgame_x86.so hcr_1300_contract.h Joint 8 (hand <-> handlebar grip)
        b2RevoluteJointDef jd;
        jd.bodyA = mLowerArm;
        jd.bodyB = mChassis;
        jd.localAnchorA.Set(0.10f, -0.30f);
        jd.localAnchorB.Set(0.641785f, 1.162206f);
        jd.enableLimit = false;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mHandBarJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 5. Upper Leg & Joint 8: Hip-Thigh Revolute (0x1077ba..0x1079aa)
    const float upperLegAng = 0.087266f;
    b2Vec2 hipThighWorld = mTorso->GetWorldPoint(b2Vec2(0.0f, 0.40f));
    mUpperLeg = makeBoxBody(hipThighWorld - b2Mul(b2Rot(upperLegAng), b2Vec2(0.0f, 0.325f)), upperLegAng, 0.175f, 0.325f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mTorso;
        jd.bodyB = mUpperLeg;
        jd.localAnchorA.Set(0.0f, 0.40f);
        jd.localAnchorB.Set(0.0f, 0.325f);
        jd.referenceAngle = -kPi;
        jd.enableLimit = true;
        jd.lowerAngle = -0.785398f;
        jd.upperAngle = 2.268928f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mHipThighJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 6. Lower Leg & Joint 9: Knee Revolute (0x1079b5..0x107b8a)
    const float lowerLegAng = -0.087266f;
    b2Vec2 kneeWorld = mUpperLeg->GetWorldPoint(b2Vec2(0.0f, -0.2275f));
    mLowerLeg = makeBoxBody(kneeWorld - b2Mul(b2Rot(lowerLegAng), b2Vec2(0.0f, 0.325f)), lowerLegAng, 0.175f, 0.325f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mUpperLeg;
        jd.bodyB = mLowerLeg;
        jd.localAnchorA.Set(0.0f, -0.2275f);
        jd.localAnchorB.Set(0.0f, 0.325f);
        jd.referenceAngle = 0.0f;
        jd.enableLimit = true;
        jd.lowerAngle = -1.396263f;
        jd.upperAngle = -0.087266f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mKneeJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // 7. Shoe & Joints 10 (Ankle) & 11 (Foot-Peg) (horizontal sole, toe +X)
    const float shoeAng = 0.0f;
    b2Vec2 ankleWorld = mLowerLeg->GetWorldPoint(b2Vec2(0.0f, -0.325f));
    mShoe = makeBoxBody(ankleWorld + b2Vec2(0.08f, -0.04f), shoeAng, 0.25f, 0.10f);
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mLowerLeg;
        jd.bodyB = mShoe;
        jd.localAnchorA.Set(0.0f, -0.325f);
        jd.localAnchorB = mShoe->GetLocalPoint(ankleWorld);
        jd.referenceAngle = 0.0f;
        jd.enableLimit = true;
        jd.lowerAngle = 0.0f;
        jd.upperAngle = 0.0f;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mAnkleJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
    {
        b2RevoluteJointDef jd;
        jd.bodyA = mShoe;
        jd.bodyB = mChassis;
        jd.localAnchorA.Set(0.0f, 0.0f);
        jd.localAnchorB = mChassis->GetLocalPoint(mShoe->GetWorldPoint(b2Vec2(0.0f, 0.0f)));
        jd.enableLimit = false;
        jd.enableMotor = false;
        jd.collideConnected = false;
        mFootPegJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }
}

void DriverRig::CapturePreviousTransforms() {
    if (mTorso) {
        mPrevTorso.position = mTorso->GetPosition();
        mPrevTorso.angle = mTorso->GetAngle();
    }
    if (mHead) {
        mPrevHead.position = mHead->GetPosition();
        mPrevHead.angle = mHead->GetAngle();
    }
    if (mUpperArm) { mPrevUpperArm.position = mUpperArm->GetPosition(); mPrevUpperArm.angle = mUpperArm->GetAngle(); }
    if (mLowerArm) { mPrevLowerArm.position = mLowerArm->GetPosition(); mPrevLowerArm.angle = mLowerArm->GetAngle(); }
    if (mUpperLeg) { mPrevUpperLeg.position = mUpperLeg->GetPosition(); mPrevUpperLeg.angle = mUpperLeg->GetAngle(); }
    if (mLowerLeg) { mPrevLowerLeg.position = mLowerLeg->GetPosition(); mPrevLowerLeg.angle = mLowerLeg->GetAngle(); }
    if (mShoe)     { mPrevShoe.position     = mShoe->GetPosition();     mPrevShoe.angle     = mShoe->GetAngle();     }
    for (int i = 0; i < mPassengerCount; ++i) {
        if (mPassengers[i].active) {
            if (mPassengers[i].headBody) {
                mPassengers[i].prevPos = mPassengers[i].headBody->GetPosition();
                mPassengers[i].prevHeadAngle = mPassengers[i].headBody->GetAngle();
            } else {
                mPassengers[i].prevPos = mPassengers[i].worldPos;
                mPassengers[i].prevHeadAngle = mPassengers[i].headAngle;
            }
            if (mPassengers[i].torsoBody) {
                mPassengers[i].prevTorsoPos = mPassengers[i].torsoBody->GetPosition();
                mPassengers[i].prevTorsoAngle = mPassengers[i].torsoBody->GetAngle();
            }
            mPassengers[i].prevAngle = mPassengers[i].angle;
        }
    }
    if (mHippieTorso) { mPrevHippieTorso.position = mHippieTorso->GetPosition(); mPrevHippieTorso.angle = mHippieTorso->GetAngle(); }
    if (mHippieArm)   { mPrevHippieArm.position   = mHippieArm->GetPosition();   mPrevHippieArm.angle   = mHippieArm->GetAngle(); }
    if (mHippieHand)  { mPrevHippieHand.position  = mHippieHand->GetPosition();  mPrevHippieHand.angle  = mHippieHand->GetAngle(); }
    if (mHippieLeg)   { mPrevHippieLeg.position   = mHippieLeg->GetPosition();   mPrevHippieLeg.angle   = mHippieLeg->GetAngle(); }
    if (mIsHaunted && mCapeInitialized) {
        for (int i = 0; i < CAPE_NODES; ++i) {
            mCapeRenderPrevTop[i] = mCapeTop[i];
            mCapeRenderPrevBot[i] = mCapeBot[i];
        }
    }
}

void DriverRig::UpdatePassengers(float dt, const b2Vec2& chassisAccel, const Terrain* terrain) {
    (void)terrain;
    if (!mChassis || mPassengerCount == 0) return;
    b2Vec2 cPos = mChassis->GetPosition();
    float cAng = mChassis->GetAngle();
    b2Rot cRot(cAng);
    float grav = mWorld ? fabsf(mWorld->GetGravity().y) : 10.0f;

    for (int i = 0; i < mPassengerCount; ++i) {
        PassengerSlot& ps = mPassengers[i];
        if (!ps.active) continue;
        if (ps.headBody) {
            if (!ps.neckBroken) {
                if (!mIsTouristBus && !mIsHippie) {
                    float relAng = ps.neckJoint ? ps.neckJoint->GetJointAngle() : 0.0f;
                    float relVel = ps.headBody->GetAngularVelocity() - mChassis->GetAngularVelocity();
                    float iHead = ps.headBody->GetInertia();
                    if (iHead < 0.01f) iHead = 0.01f;
                    float tau = -iHead * 110.0f * relAng - iHead * 3.8f * relVel;
                    ps.headBody->ApplyTorque(tau, true);
                }

                // Check ground contact on passenger head -> break neck (keep joint attached!)
                for (b2ContactEdge* ce = ps.headBody->GetContactList(); ce; ce = ce->next) {
                    if (ce->contact && ce->contact->IsTouching()) {
                        b2Fixture* other = (ce->contact->GetFixtureA()->GetBody() == ps.headBody)
                            ? ce->contact->GetFixtureB() : ce->contact->GetFixtureA();
                        if (other && (other->GetFilterData().categoryBits & CAT_TERRAIN)) {
                            if (mIsTouristBus || mIsHippie) {
                                ps.neckBroken = true;
                                if (mWorld && ps.distJoint) {
                                    mWorld->DestroyJoint(ps.distJoint);
                                    ps.distJoint = NULL;
                                }
                                if (ps.neckJoint) ps.neckJoint->SetLimits(-1.22173f, 1.0472f);
                                ps.headBody->SetAngularDamping(0.45f);
                            } else {
                                ps.neckBroken = true;
                                if (ps.neckJoint) ps.neckJoint->SetLimits(-1.85f, 1.85f);
                                ps.headBody->SetAngularDamping(0.45f);
                            }
                            break;
                        }
                    }
                }
            }
            ps.worldPos = ps.headBody->GetPosition();
            ps.headAngle = ps.headBody->GetAngle();
            continue;
        }

        // 2-DOF underdamped spring pendulum (torso stays in seat; broken neck becomes loose gravity pendulum)
        float cAngVel = mChassis->GetAngularVelocity();
        float kPT = 28.0f + (float)(i % 3) * 4.0f;
        float kDT = 3.2f;
        float driveT = -chassisAccel.x * 0.28f - cAngVel * 0.85f + chassisAccel.y * 0.08f;
        float angAccTorso = -kPT * ps.angle - kDT * ps.angVel + driveT;
        ps.angVel += angAccTorso * dt;
        ps.angle = clampf_rig(ps.angle + ps.angVel * dt, -0.36f, 0.36f);

        if (ps.neckBroken) {
            float angAccHead = -grav * 1.4f * sinf(ps.headAngle - (-1.57f - cAng)) - 3.2f * ps.headAngVel;
            ps.headAngVel += angAccHead * dt;
            ps.headAngle = clampf_rig(ps.headAngle + ps.headAngVel * dt, -1.65f, 1.65f);
        } else {
            float kPH = 125.0f + (float)(i % 3) * 18.0f;
            float kDH = 4.2f;
            float altSign = (i % 2) ? 1.0f : -1.0f;
            float driveH = -chassisAccel.x * 0.65f - cAngVel * 1.45f - angAccTorso * 0.55f + (chassisAccel.y * 0.14f * altSign);
            float angAccHead = -kPH * ps.headAngle - kDH * ps.headAngVel + driveH;
            ps.headAngVel += angAccHead * dt;
            ps.headAngle = clampf_rig(ps.headAngle + ps.headAngVel * dt, -0.65f, 0.65f);
        }

        ps.worldPos = cPos + b2Mul(cRot, b2Vec2(ps.localX, ps.localY));
    }
}

void DriverRig::Update(float dt, bool throttleActive, bool brakeActive, const Terrain* terrain) {
    if (!mChassis || dt <= 0.0f) return;
    if (mIsHaunted) {
        mCapeTime += dt;
        UpdateHauntedCape(dt, terrain);
    }

    b2Vec2 curVel = mChassis->GetLinearVelocity();
    b2Vec2 chassisAccel = (1.0f / dt) * (curVel - mPrevChassisVel);
    mPrevChassisVel = curVel;
    mPrevChassisAngVel = mChassis->GetAngularVelocity();

    UpdatePassengers(dt, chassisAccel, terrain);

    if (mUseBikeRagdoll || mIsOneWheeler || mIsTouristBus || mIsHippie || mIsTractor || mIsJeep || mIsMonsterTruck || mIsRaceCar || mIsScrewFinger || mIsElectric || (mConfig && (strcmp(mConfig->id, "policecar") == 0 || strcmp(mConfig->id, "ambulance") == 0 || strcmp(mConfig->id, "dieseltruck") == 0 || strcmp(mConfig->id, "rallycar") == 0 || strcmp(mConfig->id, "dunebuggy") == 0 || strcmp(mConfig->id, "truck") == 0 || strcmp(mConfig->id, "bigfinger") == 0 || strcmp(mConfig->id, "dragster") == 0))) {
        return;
    }

    if (mIsDead) {
        // Gentle pendulum damping for visual ragdoll limbs on open bikes
        float grav = mWorld ? fabsf(mWorld->GetGravity().y) : 10.0f;
        float tAng = mTorso ? mTorso->GetAngle() : 0.0f;
        float armRestore = -grav * 1.4f * sinf(mLimpArmAngle - (-1.57f + tAng * 0.3f)) - 3.5f * mLimpArmVel;
        mLimpArmVel += armRestore * dt;
        mLimpArmAngle += mLimpArmVel * dt;

        float legRestore = -grav * 1.6f * sinf(mLimpLegAngle - (-1.57f + tAng * 0.3f)) - 3.5f * mLimpLegVel;
        mLimpLegVel += legRestore * dt;
        mLimpLegAngle += mLimpLegVel * dt;
        return;
    }

    // 1. Underdamped PD spring on Hip Joint (Torso <-> Chassis) via ApplyTorque
    if (mTorso && mHipJoint) {
        float targetHip = 0.0f;
        if (mSeatType == SEAT_BIKE) {
            targetHip = throttleActive ? 0.04f : (brakeActive ? -0.06f : 0.0f);
        } else if (mSeatType == SEAT_OPEN_STAND) {
            targetHip = throttleActive ? -0.14f : (brakeActive ? 0.12f : -0.02f);
        }

        float hipAngle = mHipJoint->GetJointAngle();
        float hipVel = mTorso->GetAngularVelocity() - mChassis->GetAngularVelocity();
        float headDist = mTorsoLen + 0.20f;
        float iHip = mTorso->GetInertia() + mTorso->GetMass() * (mTorsoLen * 0.5f) * (mTorsoLen * 0.5f)
                   + (mHead ? (mHead->GetMass() * headDist * headDist) : 0.0f);
        if (iHip < 0.02f) iHip = 0.02f;

        const float wnHip = 14.5f;
        const float zetaHip = 0.36f;
        float kPHip = iHip * wnHip * wnHip;
        float kDHip = 2.0f * zetaHip * iHip * wnHip;

        float tauHip = -kPHip * (hipAngle - targetHip) - kDHip * hipVel;
        float maxImpulseHip = 0.45f * iHip * (fabsf(hipVel) + 12.0f);
        float maxTauHip = clampf_rig(maxImpulseHip / dt, 0.8f, 6.0f);
        tauHip = clampf_rig(tauHip, -maxTauHip, maxTauHip);

        mTorso->ApplyTorque(tauHip, true);
        mChassis->ApplyTorque(-tauHip, true);
    }

    // 2. Underdamped PD spring on Neck Joint (Head <-> Torso) via ApplyTorque
    if (mHead && mTorso && mNeckJoint) {
        float neckAngle = mNeckJoint->GetJointAngle();
        float neckVel = mHead->GetAngularVelocity() - mTorso->GetAngularVelocity();
        float iNeck = mHead->GetInertia() + mHead->GetMass() * (0.20f * 0.20f);
        if (iNeck < 0.003f) iNeck = 0.003f;

        const float wnNeck = 13.5f;
        const float zetaNeck = 0.34f;
        float kPNeck = iNeck * wnNeck * wnNeck;
        float kDNeck = 2.0f * zetaNeck * iNeck * wnNeck;

        float tauNeck = -kPNeck * neckAngle - kDNeck * neckVel;
        float maxImpulseNeck = 0.45f * iNeck * (fabsf(neckVel) + 14.0f);
        float maxTauNeck = clampf_rig(maxImpulseNeck / dt, 0.2f, 1.4f);
        tauNeck = clampf_rig(tauNeck, -maxTauNeck, maxTauNeck);

        mHead->ApplyTorque(tauNeck, true);
        mTorso->ApplyTorque(-tauNeck, true);
    }
}

void DriverRig::SetOneWheelerTilt(float tilt) {
    if (!mIsOneWheeler || !mTorsoDistJoint || mIsDead) return;
    // Exact 1:1 libgame_x86.so PlayerCarOneWheeler::update (0x106be5..0x106c01)
    float clampedTilt = (tilt < -1.0f) ? -1.0f : ((tilt > 1.0f) ? 1.0f : tilt);
    mTorsoDistJoint->SetLength(0.85f - 0.25f * clampedTilt);
    if (mTorso) mTorso->SetAwake(true);
    if (mHead) mHead->SetAwake(true);
}

void DriverRig::BreakPassengerNecks() {
    for (int i = 0; i < mPassengerCount; ++i) {
        PassengerSlot& ps = mPassengers[i];
        if (!ps.active || ps.neckBroken) continue;
        ps.neckBroken = true;
        if (mIsTouristBus || mIsHippie) {
            if (mWorld && ps.torsoDistJoint) {
                mWorld->DestroyJoint(ps.torsoDistJoint);
                ps.torsoDistJoint = NULL;
            }
            if (mWorld && ps.distJoint) {
                mWorld->DestroyJoint(ps.distJoint);
                ps.distJoint = NULL;
            }
            if (ps.hipJoint) {
                ps.hipJoint->SetLimits(-1.22173f, 1.0472f);
            }
            if (ps.neckJoint) {
                ps.neckJoint->SetLimits(-1.22173f, 1.0472f);
            }
        } else {
            if (ps.neckJoint) {
                ps.neckJoint->SetLimits(-1.85f, 1.85f);
            }
        }
        if (ps.torsoBody) {
            ps.torsoBody->SetAngularDamping(0.45f);
        }
        if (ps.headBody) {
            ps.headBody->SetAngularDamping(0.45f);
        }
    }
}

void DriverRig::Kill(const b2Vec2& chassisVel) {
    if (mIsDead) return;
    mIsDead = true;

    if (mIsTouristBus || mIsHippie || mIsTractor || mIsJeep || mIsMonsterTruck || mIsRaceCar || mIsScrewFinger || mIsElectric || (mConfig && (strcmp(mConfig->id, "policecar") == 0 || strcmp(mConfig->id, "ambulance") == 0 || strcmp(mConfig->id, "dieseltruck") == 0 || strcmp(mConfig->id, "rallycar") == 0 || strcmp(mConfig->id, "dunebuggy") == 0 || strcmp(mConfig->id, "truck") == 0 || strcmp(mConfig->id, "bigfinger") == 0 || strcmp(mConfig->id, "dragster") == 0))) {
        if (mWorld) {
            if (mHeadDistJoint)         { mWorld->DestroyJoint(mHeadDistJoint);         mHeadDistJoint = NULL; }
            if (mTorsoDistJoint)        { mWorld->DestroyJoint(mTorsoDistJoint);        mTorsoDistJoint = NULL; }
            if (mHippieTorsoDistJoint)  { mWorld->DestroyJoint(mHippieTorsoDistJoint);  mHippieTorsoDistJoint = NULL; }
        }
        if (mHipJoint) {
            mHipJoint->EnableMotor(false);
            mHipJoint->SetLimits(-1.22173f, 1.0472f);
        }
        if (mNeckJoint) {
            mNeckJoint->EnableMotor(false);
            mNeckJoint->SetLimits(-1.22173f, 1.0472f);
        }
        if (mHippieTorsoJoint) {
            mHippieTorsoJoint->EnableMotor(false);
            mHippieTorsoJoint->SetLimits(-1.22173f, 1.0472f);
        }
        if (mHippieTorso) {
            mHippieTorso->SetAngularDamping(0.15f);
        }
        if (mHead)  mHead->SetAngularDamping(0.15f);
        if (mTorso) {
            mTorso->SetAngularDamping(0.15f);
            for (b2Fixture* f = mTorso->GetFixtureList(); f; f = f->GetNext()) {
                b2Filter flt = f->GetFilterData();
                flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
                f->SetFilterData(flt);
            }
        }
        BreakPassengerNecks();
        return;
    }

    if (mIsOneWheeler) {
        if (mWorld) {
            if (mHeadDistJoint)          { mWorld->DestroyJoint(mHeadDistJoint);          mHeadDistJoint = NULL; }
            if (mTorsoDistJoint)         { mWorld->DestroyJoint(mTorsoDistJoint);         mTorsoDistJoint = NULL; }
            if (mOneWheelerSupportJoint) { mWorld->DestroyJoint(mOneWheelerSupportJoint); mOneWheelerSupportJoint = NULL; }
            if (mOneWheelerRopeJoint)    { mWorld->DestroyJoint(mOneWheelerRopeJoint);    mOneWheelerRopeJoint = NULL; }
            if (mHandBarJoint)           { mWorld->DestroyJoint(mHandBarJoint);           mHandBarJoint = NULL; }
            if (mFootPegJoint)           { mWorld->DestroyJoint(mFootPegJoint);           mFootPegJoint = NULL; }
        }
        if (mHipJoint) {
            mHipJoint->EnableMotor(false);
            mHipJoint->SetLimits(-1.22173f, 1.0472f);
        }
        if (mNeckJoint) {
            mNeckJoint->EnableMotor(false);
            mNeckJoint->SetLimits(-1.22173f, 1.0472f);
        }
        b2Body* ragBodies[6] = { mTorso, mUpperArm, mLowerArm, mUpperLeg, mLowerLeg, mShoe };
        for (int i = 0; i < 6; ++i) {
            if (!ragBodies[i]) continue;
            for (b2Fixture* f = ragBodies[i]->GetFixtureList(); f; f = f->GetNext()) {
                b2Filter flt = f->GetFilterData();
                flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
                f->SetFilterData(flt);
            }
        }
        BreakPassengerNecks();
        return;
    }

    if (mUseBikeRagdoll) {
        // 1:1 libgame.so BreakNeck (0x0d352a..0x0d35e8): destroy 5 joints, relax neck limits
        if (mWorld) {
            if (mHeadDistJoint)  { mWorld->DestroyJoint(mHeadDistJoint);  mHeadDistJoint = NULL; }
            if (mTorsoDistJoint) { mWorld->DestroyJoint(mTorsoDistJoint); mTorsoDistJoint = NULL; }
            if (mHipJoint)       { mWorld->DestroyJoint(mHipJoint);       mHipJoint = NULL; }
            if (mHandBarJoint)   { mWorld->DestroyJoint(mHandBarJoint);   mHandBarJoint = NULL; }
            if (mFootPegJoint)   { mWorld->DestroyJoint(mFootPegJoint);   mFootPegJoint = NULL; }
        }
        if (mNeckJoint) {
            mNeckJoint->EnableMotor(false);
            mNeckJoint->SetLimits(-1.22173f, 1.0472f);
        }
        b2Body* ragBodies[6] = { mTorso, mUpperArm, mLowerArm, mUpperLeg, mLowerLeg, mShoe };
        for (int i = 0; i < 6; ++i) {
            if (!ragBodies[i]) continue;
            for (b2Fixture* f = ragBodies[i]->GetFixtureList(); f; f = f->GetNext()) {
                b2Filter flt = f->GetFilterData();
                flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
                f->SetFilterData(flt);
            }
        }
        BreakPassengerNecks();
        return;
    }

    if (mNeckJoint) {
        mNeckJoint->EnableMotor(false);
        mNeckJoint->SetLimits(-1.85f, 1.85f);
    }
    if (mHead) {
        mHead->SetAngularDamping(0.45f);
    }
    if (mTorso) {
        for (b2Fixture* f = mTorso->GetFixtureList(); f; f = f->GetNext()) {
            b2Filter flt = f->GetFilterData();
            flt.maskBits = CAT_TERRAIN | CAT_OBSTACLE;
            f->SetFilterData(flt);
        }
    }
    if (mHipJoint) {
        if (mSeatType == SEAT_BIKE || mSeatType == SEAT_OPEN_STAND) {
            if (mWorld) {
                mWorld->DestroyJoint(mHipJoint);
            }
            mHipJoint = NULL;
            if (mTorso) {
                mTorso->SetAngularDamping(0.6f);
                mTorso->ApplyLinearImpulse(b2Vec2(0.25f * chassisVel.x, 1.4f), mTorso->GetWorldCenter(), true);
                mTorso->ApplyAngularImpulse((chassisVel.x >= 0.0f ? -0.18f : 0.18f), true);
            }
        } else {
            mHipJoint->EnableMotor(false);
            mHipJoint->SetLimits(-1.45f, 1.45f);
            if (mTorso) mTorso->SetAngularDamping(1.0f);
        }
    }

    BreakPassengerNecks();
}

void DriverRig::RenderBikeRagdoll(float alpha) {
    const float kPi = 3.14159265f;
    auto drawPart = [&](Texture& tex, b2Body* body, const DriverTransform& prev,
                        float w, float h, float rotOff, float xOff, float yOff) {
        if (!body || tex.GetWidth() <= 0) return;
        b2Vec2 pos = (1.0f - alpha) * prev.position + alpha * body->GetPosition();
        float ang = LerpAngleRig(prev.angle, body->GetAngle(), alpha);
        float drawAng = ang + rotOff;
        float texW = (float)tex.GetWidth();
        float texH = (float)tex.GetHeight();
        b2Vec2 localOff(xOff * (w / texW), yOff * (h / texH));
        b2Vec2 drawPos = pos + b2Mul(b2Rot(drawAng), localOff);
        Renderer2D::DrawSprite(&tex, drawPos.x, drawPos.y, w, h, drawAng);
    };

    // Global Renderer2D::SetSpriteTint(0xFF646464) in PlayerCar::Render already applies single 1:1 night tint (0xc8854)
    const uint32_t driverTint = 0xFFFFFFFFu;
    if (mHead && mTexHead.GetWidth() > 0) {
        b2Vec2 hPos = (1.0f - alpha) * mPrevHead.position + alpha * mHead->GetPosition();
        float hAng = LerpAngleRig(mPrevHead.angle, mHead->GetAngle(), alpha);
        float headDrawAng = hAng + kPi;
        Renderer2D::DrawSprite(&mTexHead, hPos.x, hPos.y, 0.96f, 0.96f, headDrawAng, driverTint);
        RenderHeadLamp(hPos, headDrawAng, 0.96f);
    }
    if (mTorso && mTexBody.GetWidth() > 0) {
        b2Vec2 tPos = (1.0f - alpha) * mPrevTorso.position + alpha * mTorso->GetPosition();
        float tAng = LerpAngleRig(mPrevTorso.angle, mTorso->GetAngle(), alpha);
        float drawAng = tAng + kPi;
        RenderHauntedCape(tPos, tAng + kPi, alpha);
        float texW = (float)mTexBody.GetWidth();
        float texH = (float)mTexBody.GetHeight();
        b2Vec2 localOff(1.0f * (0.513f / texW), -13.0f * (0.96387f / texH));
        b2Vec2 drawPos = tPos + b2Mul(b2Rot(drawAng), localOff);
        Renderer2D::DrawSprite(&mTexBody, drawPos.x, drawPos.y, 0.513f, 0.96387f, drawAng, driverTint);
    }
    drawPart(mTexLegUpper, mUpperLeg, mPrevUpperLeg, 0.315f,    0.858f,    0.0f, 0.0f,  mBikeLegPart1YOff);
    drawPart(mTexShoe,     mShoe,     mPrevShoe,     0.60f,     0.48f,     0.0f, 0.0f, -10.0f);
    drawPart(mTexLegLower, mLowerLeg, mPrevLowerLeg, 0.315f,    0.78f,     0.0f, 0.0f,   0.0f);
    drawPart(mTexArmUpper, mUpperArm, mPrevUpperArm, 0.325f,    0.75f,     0.0f, 0.0f,  -5.0f);
    drawPart(mTexArmLower, mLowerArm, mPrevLowerArm, 0.382812f, 0.853125f, 0.0f, 0.0f,  -5.0f);
}

void DriverRig::RenderOneWheelerRagdoll(float alpha, bool foregroundOnly) {
    const float kPi = 3.14159265f;
    auto drawPart = [&](Texture& tex, b2Body* body, const DriverTransform& prev,
                        float w, float h, float rotOff, float xOff, float yOff) {
        if (!body || tex.GetWidth() <= 0) return;
        b2Vec2 pos = (1.0f - alpha) * prev.position + alpha * body->GetPosition();
        float ang = LerpAngleRig(prev.angle, body->GetAngle(), alpha);
        float drawAng = ang + rotOff;
        float texW = (float)tex.GetWidth();
        float texH = (float)tex.GetHeight();
        b2Vec2 localOff(xOff * (w / texW), yOff * (h / texH));
        b2Vec2 drawPos = pos + b2Mul(b2Rot(drawAng), localOff);
        Renderer2D::DrawSprite(&tex, drawPos.x, drawPos.y, w, h, drawAng);
    };

    if (foregroundOnly) {
        // z_base + 1: forearm/glove in front of chassis handlebar
        drawPart(mTexArmLower, mLowerArm, mPrevLowerArm, 0.382812f, 0.853125f, 0.0f, 0.0f, -5.0f);
        return;
    }

    // Global Renderer2D::SetSpriteTint(0xFF646464) in PlayerCar::Render already applies single 1:1 night tint (0xc8854)
    const uint32_t driverTint = 0xFFFFFFFFu;
    if (mHead && mTorso && mTexHead.GetWidth() > 0) {
        b2Vec2 tPos = (1.0f - alpha) * mPrevTorso.position + alpha * mTorso->GetPosition();
        float tAng = LerpAngleRig(mPrevTorso.angle, mTorso->GetAngle(), alpha);
        float hAng = LerpAngleRig(mPrevHead.angle, mHead->GetAngle(), alpha);
        float headDrawAng = hAng + kPi;
        b2Vec2 neckAnchor = tPos + b2Mul(b2Rot(tAng), b2Vec2(0.0f, -0.30f));
        b2Vec2 headCenter = neckAnchor + b2Mul(b2Rot(hAng), b2Vec2(0.0f, -0.30f));
        Renderer2D::DrawSprite(&mTexHead, headCenter.x, headCenter.y, 0.96f, 0.96f, headDrawAng, driverTint);
        RenderHeadLamp(headCenter, headDrawAng, 0.96f);
    }

    // Exact 1:1 libgame.so sprite order & offsets (behind chassis & wheel)
    if (mTorso) {
        b2Vec2 tPos = (1.0f - alpha) * mPrevTorso.position + alpha * mTorso->GetPosition();
        float tAng = LerpAngleRig(mPrevTorso.angle, mTorso->GetAngle(), alpha);
        RenderHauntedCape(tPos, tAng + kPi, alpha);
    }
    drawPart(mTexBody,     mTorso,    mPrevTorso,    0.5016f,   1.083f,    kPi,  1.0f, -15.0f);
    drawPart(mTexLegUpper, mUpperLeg, mPrevUpperLeg, 0.3675f,   0.78f,     0.0f, 0.0f, -15.0f);
    drawPart(mTexLegLower, mLowerLeg, mPrevLowerLeg, 0.3675f,   0.78f,     0.0f, 0.0f, -15.0f);
    drawPart(mTexShoe,     mShoe,     mPrevShoe,     0.6375f,   0.51f,     0.0f, 0.0f, -10.0f);
    drawPart(mTexArmUpper, mUpperArm, mPrevUpperArm, 0.325f,    0.75f,     0.0f, 0.0f,  -5.0f);
}

void DriverRig::RenderBikeIK(const b2Vec2& chassisPos, float chassisAngle, const b2Vec2& torsoPos, float torsoAngle, float headSize) {
    (void)headSize;
    b2Rot cRot(chassisAngle);
    b2Rot tRot(torsoAngle);

    const char* cid = (mConfig && mConfig->id[0]) ? mConfig->id : "motocross";
    float headR = (mConfig && mConfig->driver_head_radius > 0.0f) ? mConfig->driver_head_radius : 0.33f;
    float bikeScale = headR / 0.33f;

    // Exact hip & shoulder anchored to torso local +Y axis (hip -> neck)
    b2Vec2 hip      = torsoPos + b2Mul(tRot, b2Vec2(0.03f * bikeScale, -mTorsoLen * 0.48f));
    b2Vec2 shoulder = torsoPos + b2Mul(tRot, b2Vec2(-0.01f * bikeScale, mTorsoLen * 0.30f));

    bool isBikeCalib = (strcmp(cid, "motocross") == 0 || strcmp(cid, "quadbike") == 0 || strcmp(cid, "minibike") == 0);
    float upperArmL = (isBikeCalib ? 0.38f : 0.56f) * bikeScale;
    float lowerArmL = (isBikeCalib ? 0.42f : 0.58f) * bikeScale;
    float upperLegL = (isBikeCalib ? 0.42f : 0.62f) * bikeScale;
    float lowerLegL = (isBikeCalib ? 0.42f : 0.58f) * bikeScale;

    b2Vec2 gripTarget;
    b2Vec2 footTarget;
    if (!mIsDead) {
        b2Vec2 gripLocal(0.38f, 0.62f);
        b2Vec2 footLocal(-0.06f, -0.26f);

        if (strcmp(cid, "quadbike") == 0) {
            gripLocal.Set(0.28f, 0.58f);
            footLocal.Set(-0.14f, -0.24f);
        } else if (strcmp(cid, "minibike") == 0) {
            // Exact brown handlebar grip measured from minibike_small.png (512x256 -> 2.56x1.28m)
            gripLocal.Set(0.35f, 0.36f);
            footLocal.Set(-0.08f, -0.28f);
        }
        gripTarget = chassisPos + b2Mul(cRot, gripLocal);
        footTarget = chassisPos + b2Mul(cRot, footLocal);
    } else {
        gripTarget = shoulder + b2Vec2(cosf(mLimpArmAngle) * (upperArmL + lowerArmL * 0.85f),
                                       sinf(mLimpArmAngle) * (upperArmL + lowerArmL * 0.85f));
        footTarget = hip + b2Vec2(cosf(mLimpLegAngle) * (upperLegL + lowerLegL * 0.85f),
                                  sinf(mLimpLegAngle) * (upperLegL + lowerLegL * 0.85f));
    }

    auto clampEnd = [](const b2Vec2& mid, const b2Vec2& tgt, float segL) -> b2Vec2 {
        b2Vec2 d = tgt - mid;
        float len = d.Length();
        if (len > segL && len > 1e-4f) return mid + (segL / len) * d;
        return tgt;
    };

    // 1. Leg (hip -> knee -> footpeg + boot)
    if (mTexLegUpper.GetWidth() > 0 && mTexLegLower.GetWidth() > 0) {
        b2Vec2 knee;
        Solve2BoneIK(hip, footTarget, upperLegL, lowerLegL, 1.0f, &knee);
        b2Vec2 effFoot = clampEnd(knee, footTarget, lowerLegL);
        b2Vec2 thighMid = 0.5f * (hip + knee);
        float thighAng = atan2f(knee.y - hip.y, knee.x - hip.x) + 1.57079633f;
        Renderer2D::DrawSprite(&mTexLegUpper, thighMid.x, thighMid.y,
                               (isBikeCalib ? 0.28f : 0.315f) * bikeScale, (isBikeCalib ? 0.58f : 0.858f) * bikeScale, thighAng);

        b2Vec2 shinMid = 0.5f * (knee + effFoot);
        float shinAng = atan2f(effFoot.y - knee.y, effFoot.x - knee.x) + 1.57079633f;
        Renderer2D::DrawSprite(&mTexLegLower, shinMid.x, shinMid.y,
                               (isBikeCalib ? 0.27f : 0.315f) * bikeScale, (isBikeCalib ? 0.56f : 0.780f) * bikeScale, shinAng);

        if (mTexShoe.GetWidth() > 0) {
            float bootAng = mIsDead ? shinAng : chassisAngle;
            b2Vec2 bootOff = isBikeCalib ? b2Vec2(0.06f * bikeScale, 0.04f * bikeScale) : b2Vec2(0.08f * bikeScale, -0.02f * bikeScale);
            b2Vec2 bootPos = effFoot + b2Mul(b2Rot(bootAng), bootOff);
            Renderer2D::DrawSprite(&mTexShoe, bootPos.x, bootPos.y,
                                   (isBikeCalib ? 0.46f : 0.56f) * bikeScale, (isBikeCalib ? 0.36f : 0.45f) * bikeScale, bootAng);
        }
    } else if (mTexLegs.GetWidth() > 0) {
        Renderer2D::DrawSprite(&mTexLegs, hip.x, hip.y - 0.10f * bikeScale, 0.72f * bikeScale, 0.72f * bikeScale, torsoAngle);
    }

    // 2. Torso (bike-driver-body.png, collar overlaps neck cleanly)
    float bodyW = (isBikeCalib ? 0.48f : 0.513f) * bikeScale;
    float bodyH = (isBikeCalib ? 0.78f : 0.964f) * bikeScale;
    b2Vec2 neckFromTorso = torsoPos + b2Mul(tRot, b2Vec2(0.0f, mTorsoLen * 0.50f));
    b2Vec2 bodyCenter = isBikeCalib
        ? (0.5f * (hip + neckFromTorso) + b2Mul(tRot, b2Vec2(0.0f, 0.02f * bikeScale)))
        : (neckFromTorso + b2Mul(tRot, b2Vec2(0.0f, -0.45f * bodyH)));
    Renderer2D::DrawSprite(&mTexBody, bodyCenter.x, bodyCenter.y, bodyW, bodyH, torsoAngle);

    // 3. Arm (shoulder -> elbow -> handlebar grip)
    if (mTexArmUpper.GetWidth() > 0 && mTexArmLower.GetWidth() > 0) {
        b2Vec2 elbow;
        Solve2BoneIK(shoulder, gripTarget, upperArmL, lowerArmL, -1.0f, &elbow);
        b2Vec2 effGrip = clampEnd(elbow, gripTarget, lowerArmL);
        b2Vec2 uArmMid = 0.5f * (shoulder + elbow);
        float uArmAng = atan2f(elbow.y - shoulder.y, elbow.x - shoulder.x) + 1.57079633f;
        Renderer2D::DrawSprite(&mTexArmUpper, uArmMid.x, uArmMid.y,
                               (isBikeCalib ? 0.27f : 0.325f) * bikeScale, (isBikeCalib ? 0.54f : 0.750f) * bikeScale, uArmAng);

        b2Vec2 lArmMid = 0.5f * (elbow + effGrip);
        float lArmAng = atan2f(effGrip.y - elbow.y, effGrip.x - elbow.x) + 1.57079633f;
        Renderer2D::DrawSprite(&mTexArmLower, lArmMid.x, lArmMid.y,
                               (isBikeCalib ? 0.30f : 0.383f) * bikeScale, (isBikeCalib ? 0.60f : 0.853f) * bikeScale, lArmAng);
    }
}

void DriverRig::Render(float alpha, const b2Vec2& chassisPos, float chassisAngle, bool drawOverOnly, bool passPassengersOnly, bool ejectedOnly) {
    if (passPassengersOnly) {
        if (ejectedOnly) return;
        for (int i = 0; i < mPassengerCount; ++i) {
            PassengerSlot& ps = mPassengers[i];
            if (!ps.active) continue;
            b2Vec2 pPos = (1.0f - alpha) * ps.prevPos + alpha * ps.worldPos;
            float pAng = LerpAngleRig(ps.prevAngle, ps.angle, alpha);
            float headAng = LerpAngleRig(ps.prevHeadAngle, ps.headAngle, alpha);
            float drawAng = chassisAngle + pAng;
            float headDrawAng = drawAng + headAng;
            b2Rot pRot(drawAng);
            if (mIsHippie && i == 0 && ps.headBody) {
                const float kPi = 3.14159265f;
                const float kBaseScale = 95.0f;

                if (mHippieLeg && mTexHippieLeg.GetWidth() > 0) {
                    b2Vec2 lPos = (1.0f - alpha) * mPrevHippieLeg.position + alpha * mHippieLeg->GetPosition();
                    float lAng = LerpAngleRig(mPrevHippieLeg.angle, mHippieLeg->GetAngle(), alpha);
                    float lw = 48.0f / (kBaseScale * 0.8f);
                    float lh = 66.0f / (kBaseScale * 0.8f);
                    float lDrawAng = lAng + kPi;
                    b2Vec2 lOff(10.0f * (lw / 48.0f), 5.0f * (lh / 66.0f));
                    b2Vec2 drawLegPos = lPos + b2Mul(b2Rot(lDrawAng), lOff);
                    Renderer2D::DrawSprite(&mTexHippieLeg, drawLegPos.x, drawLegPos.y, lw, lh, lDrawAng);
                }
                if (ps.texHead.GetWidth() > 0) {
                    b2Vec2 hPos = (1.0f - alpha) * ps.prevPos + alpha * ps.headBody->GetPosition();
                    float hAng = LerpAngleRig(ps.prevHeadAngle, ps.headBody->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&ps.texHead, hPos.x, hPos.y, 51.0f / kBaseScale, 58.0f / kBaseScale, hAng + kPi);
                }
                if (mHippieTorso && ps.texTorso.GetWidth() > 0) {
                    b2Vec2 tPos = (1.0f - alpha) * mPrevHippieTorso.position + alpha * mHippieTorso->GetPosition();
                    float tAng = LerpAngleRig(mPrevHippieTorso.angle, mHippieTorso->GetAngle(), alpha);
                    float tDrawAng = tAng + kPi;
                    float tw = 37.0f / kBaseScale;
                    float th = 81.0f / kBaseScale;
                    b2Vec2 tOff(5.0f * (tw / 37.0f), -5.0f * (th / 81.0f));
                    b2Vec2 drawBodyPos = tPos + b2Mul(b2Rot(tDrawAng), tOff);
                    Renderer2D::DrawSprite(&ps.texTorso, drawBodyPos.x, drawBodyPos.y, tw, th, tDrawAng);
                }
                if (mHippieArm && mTexHippieArm.GetWidth() > 0) {
                    b2Vec2 aPos = (1.0f - alpha) * mPrevHippieArm.position + alpha * mHippieArm->GetPosition();
                    float aAng = LerpAngleRig(mPrevHippieArm.angle, mHippieArm->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&mTexHippieArm, aPos.x, aPos.y, 27.0f / kBaseScale, 50.0f / kBaseScale, aAng);
                }
                if (mHippieHand && mTexHippieHand.GetWidth() > 0) {
                    b2Vec2 hnPos = (1.0f - alpha) * mPrevHippieHand.position + alpha * mHippieHand->GetPosition();
                    float hnAng = LerpAngleRig(mPrevHippieHand.angle, mHippieHand->GetAngle(), alpha);
                    Renderer2D::DrawSprite(&mTexHippieHand, hnPos.x, hnPos.y, 63.0f / kBaseScale, 24.0f / kBaseScale, hnAng - kPi * 0.5f);
                }
            } else if (mIsHippie && i == 1 && ps.headBody) {
                const float kPi = 3.14159265f;
                b2Rot cRot(chassisAngle);
                if (ps.texHead.GetWidth() > 0) {
                    b2Vec2 hPos = (1.0f - alpha) * ps.prevPos + alpha * ps.headBody->GetPosition();
                    float hAng = LerpAngleRig(ps.prevHeadAngle, ps.headBody->GetAngle(), alpha);
                    float headDrawAng = hAng + kPi;
                    float hw = 0.672f;
                    b2Vec2 hOff(-5.0f * (hw / 128.0f), -28.0f * (hw / 128.0f));
                    b2Vec2 drawHeadPos = hPos + b2Mul(b2Rot(headDrawAng), hOff);
                    Renderer2D::DrawSprite(&ps.texHead, drawHeadPos.x, drawHeadPos.y, hw, hw, headDrawAng);
                }
                if (ps.texTorso.GetWidth() > 0) {
                    b2Vec2 tPos = ps.torsoBody
                        ? ((1.0f - alpha) * ps.prevTorsoPos + alpha * ps.torsoBody->GetPosition())
                        : (chassisPos + b2Mul(cRot, b2Vec2(ps.localX, ps.localY + 0.30f)));
                    float tDrawAng = ps.torsoBody
                        ? (LerpAngleRig(ps.prevTorsoAngle, ps.torsoBody->GetAngle(), alpha) + kPi)
                        : chassisAngle;
                    Renderer2D::DrawSprite(&ps.texTorso, tPos.x, tPos.y, 0.42f, 0.798f, tDrawAng);
                }
            } else if (mIsTouristBus) {
                const float kPi = 3.14159265f;
                b2Rot cRot(chassisAngle);
                b2Vec2 tPos = ps.torsoBody
                    ? ((1.0f - alpha) * ps.prevTorsoPos + alpha * ps.torsoBody->GetPosition())
                    : (chassisPos + b2Mul(cRot, b2Vec2(ps.localX, ps.localY + 0.30f)));
                float tAng = ps.torsoBody
                    ? LerpAngleRig(ps.prevTorsoAngle, ps.torsoBody->GetAngle(), alpha)
                    : (chassisAngle + kPi);
                if (ps.headBody && ps.texHead.GetWidth() > 0) {
                    float hAng = LerpAngleRig(ps.prevHeadAngle, ps.headBody->GetAngle(), alpha);
                    float headDrawAng = hAng + kPi;
                    b2Vec2 neckAnchor = ps.torsoBody
                        ? (tPos + b2Mul(b2Rot(tAng), b2Vec2(0.0f, -0.30f)))
                        : (chassisPos + b2Mul(cRot, b2Vec2(ps.localX, ps.localY + 0.60f)));
                    b2Vec2 headCenter = neckAnchor + b2Mul(b2Rot(hAng), b2Vec2(0.0f, -0.30f));
                    Renderer2D::DrawSprite(&ps.texHead, headCenter.x, headCenter.y, 0.96f, 0.96f, headDrawAng);
                }
                if (ps.texTorso.GetWidth() > 0) {
                    float tw = 0.969f, th = 0.969f;
                    float texW = (float)ps.texTorso.GetWidth();
                    float texH = (float)ps.texTorso.GetHeight();
                    float tDrawAng = ps.torsoBody ? (tAng + kPi) : chassisAngle;
                    b2Vec2 localOff(37.0f * (tw / texW), -9.0f * (th / texH));
                    b2Vec2 drawBodyPos = tPos + b2Mul(b2Rot(tDrawAng), localOff);
                    Renderer2D::DrawSprite(&ps.texTorso, drawBodyPos.x, drawBodyPos.y, tw, th, tDrawAng);
                }
            } else {
                b2Rot cRot(chassisAngle);
                if (ps.headBody) {
                    b2Vec2 torsoP = chassisPos + b2Mul(cRot, b2Vec2(ps.localX, ps.localY));
                    b2Vec2 hPos = (1.0f - alpha) * ps.prevPos + alpha * ps.headBody->GetPosition();
                    float hAng = LerpAngleRig(ps.prevHeadAngle, ps.headBody->GetAngle(), alpha);
                    if (ps.texHead.GetWidth() > 0) {
                        Renderer2D::DrawSprite(&ps.texHead, hPos.x, hPos.y, 0.96f, 0.96f, hAng);
                    }
                    if (ps.texTorso.GetWidth() > 0) {
                        Renderer2D::DrawSprite(&ps.texTorso, torsoP.x, torsoP.y, 0.969f, 0.969f, drawAng);
                    }
                } else {
                    b2Vec2 headP = pPos + b2Mul(pRot, b2Vec2(0.0f, 0.56f));
                    if (ps.texHead.GetWidth() > 0) {
                        Renderer2D::DrawSprite(&ps.texHead, headP.x, headP.y, 0.96f, 0.96f, headDrawAng);
                    }
                    if (ps.texTorso.GetWidth() > 0) {
                        Renderer2D::DrawSprite(&ps.texTorso, pPos.x, pPos.y, 0.62f, 0.88f, drawAng);
                    }
                }
            }
        }
        return;
    }

    if (mIsOneWheeler) {
        RenderOneWheelerRagdoll(alpha, drawOverOnly);
        return;
    }

    if (DrawsOverChassis() != drawOverOnly) return;

    if (mUseBikeRagdoll) {
        RenderBikeRagdoll(alpha);
        return;
    }

    const bool isPoliceCar = (mConfig && strcmp(mConfig->id, "policecar") == 0);
    const bool isDieselTruck = (mConfig && strcmp(mConfig->id, "dieseltruck") == 0);
    const bool isRallyCar = (mConfig && strcmp(mConfig->id, "rallycar") == 0);
    const bool isNewCar = (mConfig && (strcmp(mConfig->id, "dunebuggy") == 0 || strcmp(mConfig->id, "truck") == 0 || strcmp(mConfig->id, "bigfinger") == 0 || strcmp(mConfig->id, "dragster") == 0));
    if (mIsTouristBus || mIsHippie || mIsTractor || mIsJeep || mIsMonsterTruck || mIsRaceCar || mIsScrewFinger || mIsElectric || isPoliceCar || mIsAmbulance || isDieselTruck || isRallyCar || isNewCar) {
        const float kPi = 3.14159265f;
        // Global Renderer2D::SetSpriteTint(0xFF646464) in PlayerCar::Render already applies single 1:1 night tint (0xc8854)
        const uint32_t driverTint = 0xFFFFFFFFu;
        if (mHead && mTexHead.GetWidth() > 0) {
            b2Vec2 hPos = (1.0f - alpha) * mPrevHead.position + alpha * mHead->GetPosition();
            float hAng = LerpAngleRig(mPrevHead.angle, mHead->GetAngle(), alpha);
            float headDrawAng = hAng + kPi;
            float hw = mIsAmbulance ? 0.7798f : (isPoliceCar ? 0.8664f : (mIsHippie ? 0.8208f : 0.96f));
            Renderer2D::DrawSprite(&mTexHead, hPos.x, hPos.y, hw, hw, headDrawAng, driverTint);
            RenderHeadLamp(hPos, headDrawAng, hw);
        }
        if (mTorso && mTexBody.GetWidth() > 0) {
            b2Vec2 tPos = (1.0f - alpha) * mPrevTorso.position + alpha * mTorso->GetPosition();
            float tAng = LerpAngleRig(mPrevTorso.angle, mTorso->GetAngle(), alpha);
            float drawAng = tAng + kPi;
            RenderHauntedCape(tPos, drawAng, alpha);
            float bodySize = mIsAmbulance ? 0.6667f : (isPoliceCar ? 0.8231f : (mIsHippie ? 0.7871f : 0.969f));
            float tw = bodySize;
            float th = bodySize;
            float texW = (float)mTexBody.GetWidth();
            float texH = (float)mTexBody.GetHeight();
            float xOff = mIsHaunted ? 14.0f : (mIsHippie ? 29.0f : 37.0f);
            float yOff = mIsHaunted ? 12.0f : (mIsAmbulance ? 10.0f : -9.0f);
            b2Vec2 localOff(xOff * (tw / texW), yOff * (th / texH));
            b2Vec2 drawBodyPos = tPos + b2Mul(b2Rot(drawAng), localOff);
            Renderer2D::DrawSprite(&mTexBody, drawBodyPos.x, drawBodyPos.y, tw, th, drawAng, driverTint);
        }
        return;
    }

    float headR = (mConfig && mConfig->driver_head_radius > 0.0f) ? mConfig->driver_head_radius : 0.24f;
    float headSize = (mSeatType == SEAT_BIKE)
        ? clampf_rig(0.90f * (headR / 0.33f), 0.60f, 0.96f)
        : clampf_rig(headR * 2.91f, 0.58f, 0.96f); // 0.96 m for headR=0.33
    float torsoSize = headSize * 1.01f;                        // 0.97 m for headR=0.33

    b2Vec2 torsoPos = chassisPos;
    float torsoAngle = chassisAngle;
    if (mTorso) {
        torsoPos = (1.0f - alpha) * mPrevTorso.position + alpha * mTorso->GetPosition();
        torsoAngle = LerpAngleRig(mPrevTorso.angle, mTorso->GetAngle(), alpha);
    }

    b2Vec2 headPos = torsoPos;
    float headAngle = torsoAngle;
    if (mHead) {
        headPos = (1.0f - alpha) * mPrevHead.position + alpha * mHead->GetPosition();
        headAngle = LerpAngleRig(mPrevHead.angle, mHead->GetAngle(), alpha);
    }

    b2Rot tRot(torsoAngle);
    b2Rot hRot(headAngle);
    b2Vec2 neckFromTorso = torsoPos + b2Mul(tRot, b2Vec2(0.0f, mTorsoLen * 0.5f));
    b2Vec2 neckFromHead  = headPos  + b2Mul(hRot, b2Vec2(0.0f, -0.20f));

    if (mHead) {
        // Neck base in driver-head.png sits at (+0.03*headSize, -0.367*headSize) from sprite center
        b2Vec2 neckBase = mIsDead ? neckFromHead : neckFromTorso;
        b2Vec2 headLocalOff = (mSeatType == SEAT_BIKE)
            ? b2Vec2(-0.02f * headSize, 0.27f * headSize)
            : b2Vec2(-0.03f * headSize, 0.33f * headSize);
        b2Vec2 drawHeadPos = neckBase + b2Mul(hRot, headLocalOff);
        Renderer2D::DrawSprite(&mTexHead, drawHeadPos.x, drawHeadPos.y, headSize, headSize, headAngle);
    }

    if (mSeatType == SEAT_BIKE) {
        RenderHauntedCape(torsoPos, torsoAngle, alpha);
        RenderBikeIK(chassisPos, chassisAngle, torsoPos, torsoAngle, headSize);
    } else {
        RenderHauntedCape(torsoPos, torsoAngle, alpha);
        float tSize = torsoSize;
        // Collar in driver-body.png sits at (-0.21*tSize, +0.39*tSize) from sprite center
        b2Vec2 drawTorsoPos = neckFromTorso + b2Mul(tRot, b2Vec2(0.21f * tSize, -0.39f * tSize));
        Renderer2D::DrawSprite(&mTexBody, drawTorsoPos.x, drawTorsoPos.y, tSize, tSize, torsoAngle);
    }
}
