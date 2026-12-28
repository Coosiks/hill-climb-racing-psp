#ifndef HCR_DRIVER_RIG_H
#define HCR_DRIVER_RIG_H

#include <Box2D/Box2D.h>
#include "core/GameConstants.h"
#include "graphics/Texture.h"
#include "graphics/Renderer2D.h"

struct VehicleConfig;

enum DriverSeatType {
    SEAT_CAR = 0,
    SEAT_BIKE = 1,
    SEAT_OPEN_STAND = 2
};

struct DriverTransform {
    b2Vec2 position;
    float angle;
    DriverTransform() : position(0.0f, 0.0f), angle(0.0f) {}
};

#define MAX_PASSENGERS 4

struct PassengerSlot {
    bool active;
    bool neckBroken;
    float localX;
    float localY;
    float scale;
    float angle;
    float angVel;
    float headAngle;
    float headAngVel;
    b2Vec2 worldPos;
    b2Vec2 prevPos;
    b2Vec2 worldVel;
    b2Vec2 prevTorsoPos;
    float prevAngle;
    float prevHeadAngle;
    float prevTorsoAngle;
    b2Body* torsoBody;
    b2Body* headBody;
    b2RevoluteJoint* hipJoint;
    b2RevoluteJoint* neckJoint;
    b2DistanceJoint* torsoDistJoint;
    b2DistanceJoint* distJoint;
    Texture texHead;
    Texture texTorso;
};

class Terrain;

class DriverRig {
public:
    DriverRig();
    ~DriverRig();

    void Init(b2World* world, b2Body* chassis, const VehicleConfig* config, const b2Vec2& startPos);
    void SetNightMode(bool isNight);
    void SetHauntedMode(bool isHaunted);
    bool GetHeadLampOrigin(float alpha, b2Vec2* outPos, float* outAngle) const;
    void Destroy();

    void CapturePreviousTransforms();
    void Update(float dt, bool throttleActive, bool brakeActive, const Terrain* terrain = NULL);
    void SetOneWheelerTilt(float tilt);
    void Kill(const b2Vec2& chassisVel);
    void BreakPassengerNecks();
    void Render(float alpha, const b2Vec2& chassisPos, float chassisAngle, bool drawOverOnly, bool passPassengersOnly = false, bool ejectedOnly = false);

    bool IsDead() const { return mIsDead; }
    bool DrawsOverChassis() const { return mSeatType == SEAT_BIKE || mSeatType == SEAT_OPEN_STAND; }
    DriverSeatType GetSeatType() const { return mSeatType; }
    bool AreBikeLimbTexturesLoaded() const {
        return mTexArmUpper.GetWidth() > 0 && mTexArmLower.GetWidth() > 0 &&
               mTexLegUpper.GetWidth() > 0 && mTexLegLower.GetWidth() > 0 &&
               mTexShoe.GetWidth() > 0;
    }

    b2Body* GetHeadBody() const { return mHead; }
    b2Body* GetTorsoBody() const { return mTorso; }
    b2RevoluteJoint* GetNeckJoint() const { return mNeckJoint; }
    b2RevoluteJoint* GetHipJoint() const { return mHipJoint; }
    int GetPassengerCount() const { return mPassengerCount; }
    const PassengerSlot* GetPassenger(int i) const { return (i >= 0 && i < mPassengerCount) ? &mPassengers[i] : NULL; }

private:
    b2World* mWorld;
    b2Body* mChassis;
    const VehicleConfig* mConfig;
    DriverSeatType mSeatType;
    bool mIsHippie;
    bool mIsAmbulance;
    bool mIsElectric;
    bool mIsTouristBus;
    bool mIsTractor;
    bool mIsJeep;
    bool mIsMonsterTruck;
    bool mIsRaceCar;
    bool mIsScrewFinger;
    bool mUseBikeRagdoll;
    bool mIsOneWheeler;
    bool mIsDead;
    bool mIsNight;
    bool mIsHaunted;
    float mCapeTime;
    static const int CAPE_NODES = 4;
    b2Vec2 mCapeTop[CAPE_NODES];
    b2Vec2 mCapePrevTop[CAPE_NODES];
    b2Vec2 mCapeBot[CAPE_NODES];
    b2Vec2 mCapePrevBot[CAPE_NODES];
    b2Vec2 mCapeRenderPrevTop[CAPE_NODES];
    b2Vec2 mCapeRenderPrevBot[CAPE_NODES];
    bool mCapeInitialized;

    b2Body* mTorso;
    b2Body* mHead;
    b2Body* mUpperArm;
    b2Body* mLowerArm;
    b2Body* mUpperLeg;
    b2Body* mLowerLeg;
    b2Body* mShoe;
    b2RevoluteJoint* mHipJoint;
    b2RevoluteJoint* mNeckJoint;
    b2DistanceJoint* mTorsoDistJoint;
    b2DistanceJoint* mHeadDistJoint;
    b2RevoluteJoint* mShoulderJoint;
    b2RevoluteJoint* mElbowJoint;
    b2RevoluteJoint* mHandBarJoint;
    b2RevoluteJoint* mHipThighJoint;
    b2RevoluteJoint* mKneeJoint;
    b2RevoluteJoint* mAnkleJoint;
    b2RevoluteJoint* mFootPegJoint;
    b2DistanceJoint* mOneWheelerSupportJoint;
    b2Joint* mOneWheelerRopeJoint;

    DriverTransform mPrevTorso;
    DriverTransform mPrevHead;
    DriverTransform mPrevUpperArm;
    DriverTransform mPrevLowerArm;
    DriverTransform mPrevUpperLeg;
    DriverTransform mPrevLowerLeg;
    DriverTransform mPrevShoe;

    b2Vec2 mPrevChassisVel;
    float mPrevChassisAngVel;
    float mTorsoLen;
    float mBikeLegPart1YOff;

    // 1-DOF ragdoll dangle state for IK limbs after Kill()
    float mLimpArmAngle;
    float mLimpArmVel;
    float mLimpLegAngle;
    float mLimpLegVel;

    // Textures
    Texture mTexHead;
    Texture mTexBody;
    Texture mTexHeadLamp;
    Texture mTexHeadLampLight;
    Texture mTexHauntedCape;
    Texture mTexLegs;
    Texture mTexArmUpper;
    Texture mTexArmLower;
    Texture mTexLegUpper;
    Texture mTexLegLower;
    Texture mTexShoe;
    Texture mTexHippieLeg;
    Texture mTexHippieArm;
    Texture mTexHippieHand;

    b2Body* mHippieTorso;
    b2Body* mHippieArm;
    b2Body* mHippieHand;
    b2Body* mHippieLeg;
    b2RevoluteJoint* mHippieTorsoJoint;
    b2DistanceJoint* mHippieTorsoDistJoint;
    b2RevoluteJoint* mHippieArmJoint;
    b2RevoluteJoint* mHippieHandJoint;
    b2RevoluteJoint* mHippieLegJoint;

    DriverTransform mPrevHippieTorso;
    DriverTransform mPrevHippieArm;
    DriverTransform mPrevHippieHand;
    DriverTransform mPrevHippieLeg;

    PassengerSlot mPassengers[MAX_PASSENGERS];
    int mPassengerCount;

    void LoadTextures();
    void InitPassengers(const b2Vec2& startPos);
    void UpdatePassengers(float dt, const b2Vec2& chassisAccel, const Terrain* terrain);
    void InitBikeRagdoll(const b2Vec2& startPos);
    void RenderBikeRagdoll(float alpha);
    void InitOneWheelerRagdoll(const b2Vec2& startPos);
    void RenderOneWheelerRagdoll(float alpha, bool foregroundOnly);
    void RenderBikeIK(const b2Vec2& chassisPos, float chassisAngle, const b2Vec2& torsoPos, float torsoAngle, float headSize);
    void RenderHeadLamp(const b2Vec2& headPos, float headDrawAng, float headW);
    float GetTorsoUprightAngle() const;
    void UpdateHauntedCape(float dt, const Terrain* terrain);
    void RenderHauntedCape(const b2Vec2& torsoPos, float torsoAngle, float alpha);
};

#endif // HCR_DRIVER_RIG_H
