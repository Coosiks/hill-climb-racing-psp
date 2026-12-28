#ifndef HCR_TERRAIN_H
#define HCR_TERRAIN_H

#include <Box2D/Box2D.h>
#include <stdint.h>
#include <math.h>
#include "core/GameConstants.h"
#include "core/Config.h"
#include "graphics/Texture.h"
#include "graphics/Renderer2D.h"
#include "physics/StageBinary.h"

struct StageProp {
    bool active;
    int chunkIndex;
    float x, y, width, height, angle;
    int texSlot; // 0..5 -> mPropTextures, -1 -> mTexBestFlag
};

struct Collectible {
    float x, y;
    int type; // 5, 25, 100, 500 for coins, 1000 for fuel
    b2Body* body;
    bool collected;
};

#define MAX_COLLECTIBLES        128
#define DEFERRED_QUEUE_CAPACITY 64

#define CHUNK_WIDTH_METERS 30.0f
#define CHUNK_STEP_METERS  0.5f
#define VERTS_PER_CHUNK    61 // (30 / 0.5) + 1 vertices
#define NUM_CHUNK_SLOTS    6
#define MAX_RENDER_POINTS  256
#define CHUNK_GEN_BUDGET   8  // N vertices computed per step (design/TODO-TUNE)

#define MAX_ACTIVE_BRIDGES 4
#define MAX_BRIDGE_PLANKS  12
#define BRIDGE_PLANK_WIDTH 1.20f
#define BRIDGE_PLANK_HEIGHT 0.30f
#define MAX_STAGE_OBSTACLES 16

struct StageObstacle {
    bool active;
    bool bodyCreated;
    int chunkIndex;
    uint8_t type;
    bool isDynamic;
    bool triggered;
    float x, y, width, height, param0;
    b2Body* body;
    b2Fixture* fixture;
    int texSlot;
};

struct SuspensionBridge {
    bool active;
    int chunkIndex;
    float startX;
    float endX;
    float startY;
    float endY;
    float plankWidth;
    int plankCount;
    b2Body* planks[MAX_BRIDGE_PLANKS];
    b2RevoluteJoint* joints[MAX_BRIDGE_PLANKS + 1];
};

static const int MAX_FOREST_TREES = 14;
static const int MAX_PHYS_TREES = 11; // 11 x 2 = 22 bodies for Forest (<= 55 budget); Xmas capped at 4 x 3 = 12 bodies
static const int MAX_TREE_PARTS = 3;

static const int MAX_XMAS_PACKAGES = 12; // Exact libgame_x86.so @ 0x75938 + 0xbded8 (up to 3 trees x 4 package.png, no pop-in, <= 55 bodies)
struct XmasPackage {
    bool active;
    float size;
    int ownerTreeIdx;
    b2Body* body;
};

static const int MAX_PHYS_ICICLES = 14; // 14 chains x 1 full-height phys body = 14 bodies (<= 55 budget, no skips)
struct IceShardItem {
    bool active;
    bool detached;
    bool ghosted;
    float x, y;
    float baseScale;
    int segCount;      // 2..4 segments (exact 0x75b87..0x75c35)
    int physSegCount;  // segCount currently baked into body fixture
    float segW[4];
    float segH[4];
    float fallenTimer;
    b2Body* body;
    b2RevoluteJoint* joint;
};

struct ForestTreePart {
    b2Body* body;
    b2RevoluteJoint* revJoint;
    b2DistanceJoint* distJoint;
    bool broken;
    bool fading;
    float life;
    float w, h;
    float boxHalfW, boxHalfH;
    float localStepY;
    b2Vec2 prevPos;
    float prevAngle;
    b2Vec2 worldPos;
    float angle;
};

struct ForestTree {
    bool active;
    bool isBackground;
    int physSlot;
    int chunkIndex;
    float rootX, rootY;
    float scale;
    int partCount;
    int spawnOrdinal;
    bool packagesSpawned;
    ForestTreePart parts[MAX_TREE_PARTS];
};

struct TerrainChunk {
    int chunkIndex;
    b2Body* body;
    b2Fixture* fixture;
    b2Fixture* ceilingFixture;
    b2Vec2 vertices[VERTS_PER_CHUNK];
    b2Vec2 ceilingVertices[VERTS_PER_CHUNK];
    b2Vec2 prevVertex;
    b2Vec2 nextVertex;
    b2Vec2 prevCeilingVertex;
    b2Vec2 nextCeilingVertex;
    int verticesComputed;
    uint64_t accumulatedTicks;
    bool ready;
    bool active;
};

static const int MAX_CACHED_PITS = 128; // > 15 km of liquid pits, zero heap allocs
struct CachedPitDef {
    float p0;
    float p1;
    float width;
    float y0;       // Strictly horizontal water/bank level: y0 == y1 (libgame_x86.so @ 0x6e66c..0x6e687)
    float cumShift; // Cumulative width of all previous pits (0x6ed03..0x6ed10, 0x706be..0x707b9)
};

static const int MAX_CACHED_LOOPS = 64; // > 10 km of Rollercoaster loops, zero heap allocs
struct CachedLoopDef {
    float x0;
    float x1;
    float length;   // L = (int)(30 + 9*sin(idx*2.115)), 21..39 m (0x6dc33..0x6dc69)
    float radius;   // 0.5f * length, 10.5..19.5 m (0x6e793)
    float y0;       // Flat horizontal pad level (0x6e2a1..0x6e2af)
    float cumShift; // Cumulative width of all previous loops (0x6ed03..0x6ed10)
    bool awarded;   // True once LOOP +1000 bonus awarded for this loop
};

static const int MAX_CACHED_BUILDINGS = 256; // > 6 km of Rooftops buildings, zero heap allocs
static const int MAX_ACTIVE_BUILDINGS = 8;   // <= 8 static building bodies in window
static const int MAX_ACTIVE_RAMPS = 4;       // <= 4 static ramp wedges in window
static const int MAX_ROOF_PLANKS = 6;        // <= 6 static BridgeWoodBlock step planks (0x5ec60)
struct CachedBuildingDef {
    float x0;
    float x1;
    float width;     // 40m for i=0, else 15/20/25m (vt[0x020] @ 0x143692)
    float gapBefore; // gap BEFORE building i if i%12 in {0,4,6,9} (vt[0x01c] @ 0x13ff4a..0x13ffb2)
    float roofBaseY; // y_base + height (clamped per 0x5ffad..0x6008a)
    float roofY;     // Physical top surface = roofBaseY + 2.35f (0x6019e)
    int style;       // 0 = building-01, 1 = building-02 (vt[0x028] @ 0x13feb8)
    bool hasRamp;    // Branch A (0x60843): gap > 2 && (gap > 11 || dH > -2)
    bool hasPlank;   // Branch B (0x60903): gap <= 2 && dH > 0 (BridgeWoodBlock @ 0x5ec60)
    float plankX0;
    float plankY0;
    float plankX1;
    float plankY1;
    bool hasChimney; // Branch C (0x609cc): gap <= 2 && dH <= 0 && w > 10 && i%7 == 6 (static fixture @ 0x5f884)
    float chimneyX;
    float chimneyY;
};

struct ActiveBuildingSlot {
    int buildingIdx;
    b2Body* body;
    b2Body* rampBody;
};

struct ActiveRoofPlankSlot {
    int buildingIdx;
    b2Body* body;
    float x0, y0, x1, y1;
};

class Terrain {
public:
    Terrain(b2World* world, StageType stageType);
    ~Terrain();

    void Update(float playerX, float dt = 0.0166667f);
    void CapturePreviousTransforms();
    void UpdateForestTrees(float dt, const b2Vec2& carPos, const b2Vec2& carVel, b2Body* carChassis);
    void UpdateStageMechanics(float dt, const b2Vec2& carPos, b2Body* carChassis);
    float GetHauntedLightningFlash() const { return mHauntedFlashAlpha; }
    void AdvanceVisualTime(float dt) { mAnimTime += dt; }
    void ProcessDeferredDestroy(float carX);
    void EnqueueDestroy(b2Body* body);
    b2Body* SpawnItem(float x, float y, int type, bool createBody = true);
    void CheckCollectibles(const b2Vec2& chassisPos, const b2Vec2& rearPos, const b2Vec2& frontPos, const b2Vec2& headPos, class GameListener* listener);
    void Render(float cameraX, float cameraY, float alpha = 1.0f);
    void RenderForeground(float cameraX, float cameraY, float alpha = 1.0f);
    void RenderMudOverlay(float camX, float camY, float zoom = 1.0f);
    int ConsumeSantaBonusCoins();
    int ConsumeLoopBonusCoins();

    static void GetMudBasinRange(StageType st, float* out0, float* out1) {
        (void)st;
        *out0 = 18.0f; *out1 = 32.0f;
    }

    // Deterministic 1:1 libgame_x86.so pit (vt[0x14]) & bridge (vt[0x10]) span helpers (zero heap allocs)
    static bool FindLiquidPitSpanAt(StageType st, float x, float* outStart, float* outEnd);
    static bool FindBridgeSpanAt(float x, float* outStart, float* outEnd);
    static bool FindBridgeSpanInRange(float startX, float endX, float* outStart, float* outEnd);
    static bool FindLiquidPitSpanInRange(StageType st, float startX, float endX, float* outStart, float* outEnd);

    float GetHeightAtX(float x) const;
    float GetRawHeightAtX(float x) const;
    float GetBridgeOrTerrainHeightAtX(float x) const;
    float GetCeilingHeightAtX(float x) const;
    float GetRooftopFallLimitY(float x) const;
    bool GetRooftopTopSurfaceY(float x, float itemHalfW, float& outTopY) const;
    bool HasCeiling() const;
    inline bool IsInMudZone(float x) const {
        if (!mStageConfig || mStageConfig->has_mud_pools == 0) return false;
        if (x < 15.0f) return false;
        float s0 = 0.0f, s1 = 0.0f;
        return FindLiquidPitSpanAt(mStageType, x, &s0, &s1);
    }
    float GetPoolSurfaceY(float x) const;
    float GetStageFriction() const;
    float GetFrictionAtX(float x) const;
    float GetBeltSpeedForFixture(const b2Fixture* fix) const;
    void SetVehicleId(const char* vehicleId);
    float GetCoinMultiplier() const;
    const StageConfig* GetStageConfig() const { return mStageConfig; }
    StageType GetStageType() const { return mStageType; }

    int GetItemCount() const { return mItemCount; }
    const Collectible* GetItems() const { return mItems; }

    static float GetAverageChunkGenMs();
    static float GetMaxPerFrameGenMs();
    static float GetAveragePerFrameGenMs();
    static int GetChunkGenCount();

    int GetActiveChunkCount() const;
    int GetTotalChunkSlots() const { return NUM_CHUNK_SLOTS; }
    b2Body* GetRearWallBody() const { return mRearWallBody; }
    int GetActiveBridgeCount() const;
    const SuspensionBridge* GetBridge(int index) const { return (index >= 0 && index < MAX_ACTIVE_BRIDGES) ? &mBridges[index] : NULL; }
    void MaybeSpawnBridge(int slotIdx);

    // Stage binary (.stg), biomes & scenic zero-Box2D props (Stage 3)
    const StgParallaxDef* GetStgParallax() const { return mStgParallax; }
    int GetStgParallaxCount() const { return mStgParallaxCount; }
    const StgObstacleDef* GetStgObstacles() const { return mStgObstacles; }
    int GetStgObstacleCount() const { return mStgObstacleCount; }
    void SetBestDistance(float distMeters);
    int GetStagePropCount() const;
    int GetActiveObstacleCount() const;

    void GenerateChunkVertices(int chunkIndex, b2Vec2* outVerts, b2Vec2* outPrev, b2Vec2* outNext) const;

private:
    b2World* mWorld;
    StageType mStageType;
    const StageConfig* mStageConfig;

    // Static chunk pool
    TerrainChunk mChunks[NUM_CHUNK_SLOTS];
    b2Body* mRearWallBody;

    // Render coordinates cache
    float mRenderX[MAX_RENDER_POINTS];
    float mRenderY[MAX_RENDER_POINTS];
    float mCeilRenderX[MAX_RENDER_POINTS];
    float mCeilRenderY[MAX_RENDER_POINTS];

    // Static mud basin geometry cache (0 heap allocations)
    struct MudBasinCache {
        float startX;
        int count;
        float minFloorY;
        float xs[32];
        float floorY[32];
        float baseSurfY[32];
    };
    static const int MAX_MUD_BASIN_CACHE = 2;
    mutable MudBasinCache mMudCache[MAX_MUD_BASIN_CACHE];
    mutable int mMudCacheNext;
    const MudBasinCache* GetOrBuildMudBasinCache(float p0, float p1) const;
    static void EvalCachedMudSurface(const MudBasinCache* bc, float animTime, float* outSurfY);

    // Collectibles
    Collectible mItems[MAX_COLLECTIBLES];
    int mItemCount;
    float mLastItemSpawnX;
    int mFuelSpawnCount;
    int mFuelSegCounter;
    int mFuelIntervalSegments;

    // Deferred destroy ring buffer
    b2Body* mDestroyQueue[DEFERRED_QUEUE_CAPACITY];
    int mQueueHead;
    int mQueueTail;
    int mQueueCount;

    // Textures
    Texture mTexGround;
    Texture mTexSurface;
    Texture mTexLiquid;
    Texture mTexRooftopWall;
    Texture mTexStageDecor;
    Texture mTexCoin5;
    Texture mTexCoin25;
    Texture mTexCoin100;
    Texture mTexCoin500;
    Texture mTexFuel;
    char mFuelTexPath[64];
    Texture mTexBridge;
    Texture mTexBestFlag;
    Texture mZoneGroundTex[STG_MAX_ZONES];
    Texture mZoneSurfaceTex[STG_MAX_ZONES];

    // Compiled .stg binary metadata & scenic zero-Box2D prop pool
    StgParallaxDef mStgParallax[STG_MAX_PARALLAX];
    int mStgParallaxCount;
    StgZoneDef mStgZones[STG_MAX_ZONES];
    int mStgZoneCount;
    StgPropDef mStgPropDefs[STG_MAX_PROPS];
    int mStgPropDefCount;
    StgObstacleDef mStgObstacles[STG_MAX_OBSTACLES];
    int mStgObstacleCount;

    static const int MAX_STAGE_PROP_TEX = 8;
    Texture mPropTextures[MAX_STAGE_PROP_TEX];
    char mPropTexPaths[MAX_STAGE_PROP_TEX][48];
    int mPropTexCount;
    StageProp mProps[STG_MAX_PROPS];
    float mBestDistanceMeters;
    float mAnimTime;
    float mLavaSteamAccum;
    float mChimneySmokeAccum;

    static const int MAX_OBST_TEX = 6;
    Texture mObstTextures[MAX_OBST_TEX];
    char mObstTexPaths[MAX_OBST_TEX][48];
    int mObstTexCount;
    Texture mTexBeltWheel;
    Texture mTexBeltEnd;
    StageObstacle mObstacles[MAX_STAGE_OBSTACLES];

    // Fixed POD horizontal pit cache (zero heap allocs)
    mutable CachedPitDef mPits[MAX_CACHED_PITS];
    mutable int mPitCount;
    mutable float mNextPitX;
    void EnsurePitsUpTo(float maxX) const;

    // Fixed POD Rollercoaster LoopBlock cache + 3-body collision-switching pool (<= 3 Box2D bodies, 0 heap allocs)
    Texture mTexLoopBlock;
    mutable CachedLoopDef mLoops[MAX_CACHED_LOOPS];
    mutable int mLoopCount;
    mutable float mNextLoopX;
    int mActiveLoopIdx;
    bool mLoopExitState; // false = enterLeft (0xa519e), true = enterRight (0xa5108)
    bool mLoopTopReached;
    int mPendingLoopBonusCoins;
    b2Body* mLoopBodyShared;
    b2Body* mLoopBodyEntry;
    b2Body* mLoopBodyExit;
    void EnsureLoopsUpTo(float maxX) const;
    void DestroyLoopPool();
    void BuildLoopBodies(int loopIdx);
    void SetLoopState(bool exitState);
    void UpdateLoops(const b2Vec2& carPos, const b2Vec2& carVel);

    // Fixed POD Rooftops building cache + sliding static-body pool (<= 12 bodies, 0 heap allocs)
    Texture mTexBldgBody[2];
    Texture mTexBldgEdge[2];
    Texture mTexBldgRoof[2];
    Texture mTexBldgRoofEdge[2];
    Texture mTexBldgRamp;
    Texture mTexBldgChimney;
    mutable CachedBuildingDef mBuildings[MAX_CACHED_BUILDINGS];
    mutable int mBuildingCount;
    mutable float mNextBuildingX;
    ActiveBuildingSlot mActiveBuildings[MAX_ACTIVE_BUILDINGS];
    ActiveRoofPlankSlot mActivePlanks[MAX_ROOF_PLANKS];
    void EnsureBuildingsUpTo(float maxX) const;
    void InitRooftopsPool();
    void DestroyRooftopsPool();
    void UpdateRooftops(float carX);

    // Suspension bridge pool
    SuspensionBridge mBridges[MAX_ACTIVE_BRIDGES];

    // Interactive Forest tree pool (pre-allocated <= 18 Box2D bodies + 1 anchor, 0 heap allocs)
    Texture mTexTreeTrunk;
    Texture mTexTreeBranch;
    ForestTree mForestTrees[MAX_FOREST_TREES];
    b2Body* mTreeAnchorBody;
    b2Body* mTreeBodyPool[MAX_PHYS_TREES][MAX_TREE_PARTS];
    bool mTreePhysSlotUsed[MAX_PHYS_TREES];
    float mNextTreeSpawnX;
    float mTreeCrashCooldown;
    int mTreeSpawnCounter;
    int mTreeClusterCount;
    int mTreeClusterIndex;

    // Xmas physical package.png pool under nearest Christmas tree (exact 0xbded8: 0.8x0.8, density=0.05, no +1000 bonus)
    Texture mTexPresentRed;
    XmasPackage mPresents[MAX_XMAS_PACKAGES];

    // Arctic Cave dense hanging IceShard pool (Option A: 2-4 seg chains, up to 2 phys bodies, no CAT_TERRAIN)
    Texture mTexIceShard;
    b2Body* mIceAnchorBody;
    IceShardItem mIceShards[MAX_PHYS_ICICLES];
    float mNextIceClusterX;
    float mIceCrackCooldown;
    int mIceClusterCount;
    int mIceClusterIndex;
    int mIceSpawnOrdinal;
    uint32_t mIceRngState;

    // Haunted Stage (type = 7, 1:1 libgame_x86.so @ 0x142f00, 0x80a32, 0x8202a, 0x84a26, 0x137d2c)
    // Fixed POD caches & pools (0 runtime heap allocs, <= 26 Box2D bodies total: 11 bridge + 5 trees + 4 pumpkins + 6 zombie)
    static const int MAX_HAUNTED_COMPS = 96;
    static const int MAX_HAUNTED_BRIDGE_PLANKS = 10;
    static const int MAX_HAUNTED_PUMPKINS = 4;
    static const int MAX_PUMPKIN_SHARDS = 20;
    static const int MAX_HAUNTED_TREES = 2;
    static const int MAX_HAUNTED_TREE_PARTS = 2; // lower root+trunk, upper trunk+branches
    static const int MAX_HAUNTED_BATS = 10;
    static const int MAX_ZOMBIES = 1;
    static const int ZOMBIE_PARTS = 6; // body, head, leg1, leg2, arm1, arm2 (1:1 libgame_x86.so @ 0x163e52..0x16508d)
    static const int ZOMBIE_JOINTS = 5; // neck, hip1, hip2, shoulder1, shoulder2
    struct CachedHauntedComp {
        int index;
        int subtype; // 0=House+Pumpkins (7m @ 0x84170), 1=Graveyard+Trees+Tombstones (10/20m @ 0x815a2), 2=HauntedBridge (30/35/40m @ 0x80a32)
        float x0;
        float x1;
        float width;
        float y0;
        float y1;
        float cumShiftBefore;
        bool zombiesSpawned;
        bool treeBroken;
        uint8_t lightningState; // 0=idle, 1=buildup, 2=strike, 3=fadeout, 4=done
        float lightningTimer;
        float lightningX;
        float lightningY;
    };
    struct HauntedZombieSlot {
        bool active;
        bool disturbed; // true once physically struck by car -> stops upright walking drive
        int compIndex;
        float minX;
        float maxX;
        float walkPhase;
        float dir;
        float groundY;
        float age;
        float fadeTimer;
        float spawnX;
        b2Body* parts[ZOMBIE_PARTS];
        b2RevoluteJoint* joints[ZOMBIE_JOINTS];
        bool jointBroken[ZOMBIE_JOINTS];
        b2Vec2 prevPos[ZOMBIE_PARTS];
        float prevAngle[ZOMBIE_PARTS];
    };
    struct HauntedPumpkinSlot {
        bool active;
        bool smashed;
        int compIndex;
        int subIdx;
        float radius;
        float x, y;
        b2Body* body;
        b2Vec2 prevPos;
        float prevAngle;
    };
    struct HauntedPumpkinShard {
        bool active;
        uint8_t partIdx; // 0..4 -> haunted-pumpkin1..5
        float x, y;
        float vx, vy;
        float angle, angVel;
        float life, maxLife;
    };
    struct HauntedTreePart {
        b2Body* body;
        b2RevoluteJoint* revJoint;
        b2DistanceJoint* distJoint;
        bool broken;
        bool ghosted;
        float fadeTimer;
        b2Vec2 prevPos;
        float prevAngle;
        b2Vec2 worldPos;
        float angle;
    };
    struct HauntedTreeSlot {
        bool active;
        int compIndex;
        int treeOrd;
        float rootX, rootY;
        HauntedTreePart parts[MAX_HAUNTED_TREE_PARTS];
    };
    struct HauntedBat {
        bool active;
        bool scattered;
        int compIndex;
        float x, y;
        float vx, vy;
        float animTime;
        float frameInterval;
        float scale;
    };
    Texture mTexHauntedAtlas;
    Texture mTexSkeletonAtlas;
    Texture mTexHauntedLightning;
    Texture mTexHauntedLightningTarget;
    Texture mTexHauntedLightningTarget2;
    mutable CachedHauntedComp mHauntedComps[MAX_HAUNTED_COMPS];
    mutable int mHauntedCompCount;
    mutable float mNextHauntedX;
    mutable float mHauntedCumShift;
    // Active HauntedBridge (at most 1 in camera window: 1 static anchor + <=12 dynamic planks)
    int mActiveHauntedBridgeIdx;
    float mHauntedBridgeStartX, mHauntedBridgeEndX;
    float mHauntedBridgeStartY, mHauntedBridgeEndY;
    float mHauntedBridgePlankW;
    int mHauntedBridgePlankCount;
    b2Body* mHauntedBridgeAnchor;
    b2Body* mHauntedBridgePlanks[MAX_HAUNTED_BRIDGE_PLANKS];
    b2RevoluteJoint* mHauntedBridgeJoints[MAX_HAUNTED_BRIDGE_PLANKS + 1];
    b2Vec2 mHauntedBridgePrevPos[MAX_HAUNTED_BRIDGE_PLANKS];
    float mHauntedBridgePrevAng[MAX_HAUNTED_BRIDGE_PLANKS];
    // Destructible dead trees pool (<= 2 trees x 2 dynamic bodies + 1 shared static anchor = <= 5 bodies)
    b2Body* mHauntedTreeAnchor;
    HauntedTreeSlot mHauntedTrees[MAX_HAUNTED_TREES];
    // Persistent broken-tree bitset for Forest/Xmas (512 X-buckets, 0 heap allocs)
    uint64_t mBrokenTreeBits[8];
    // Breakable pumpkins pool (<= 4 dynamic bodies) + 20 visual tumbling shards (0 bodies)
    HauntedPumpkinSlot mHauntedPumpkins[MAX_HAUNTED_PUMPKINS];
    HauntedPumpkinShard mPumpkinShards[MAX_PUMPKIN_SHARDS];
    HauntedZombieSlot mZombies[MAX_ZOMBIES];
    // Graveyard animated bat flock (0 bodies)
    HauntedBat mHauntedBats[MAX_HAUNTED_BATS];
    int mHauntedBatCompIdx;
    // Lightning strike state (0x82139..0x8220d, 0x8394c..0x83af5)
    int mHauntedLightningCompIdx;
    float mHauntedLightningTimer;
    float mHauntedLightningDuration;
    float mHauntedLightningCooldown;
    float mHauntedLightningX;
    float mHauntedLightningY;
    float mHauntedFlashAlpha;
    float mPumpkinSplatCooldown;
    float mBoneCrackCooldown;
    void EnsureHauntedCompsUpTo(float maxX) const;
    void InitHauntedPool();
    void DestroyHauntedPool();
    void DestroyHauntedBridge();
    void BuildHauntedBridge(int compIdx);
    void ReleaseHauntedTree(int slotIdx);
    void SpawnHauntedTree(int compIdx, float rootX, int treeOrd);
    void ReleaseHauntedZombie(int slotIdx);
    void SpawnHauntedZombie(int compIdx, float x, float groundY, float minX, float maxX);
    void SpawnPumpkinShards(float x, float y, float baseVx, float baseVy);
    void UpdateHaunted(float dt, const b2Vec2& carPos, b2Body* carChassis);
    void RenderHauntedHouses(float minVisX, float maxVisX);
    void RenderHauntedBridge(float minVisX, float maxVisX, float alpha);
    void RenderHauntedTreesAndTombstones(float minVisX, float maxVisX, float alpha);
    void RenderHauntedZombies(float minVisX, float maxVisX, float alpha);
    void RenderHauntedPumpkins(float minVisX, float maxVisX, float alpha);
    void RenderHauntedBatsAndLightning(float minVisX, float maxVisX);
    void RenderHauntedBridgeMist(float minVisX, float maxVisX, float camY, bool blackOnly = false);

    // StageNorthpole (stage #20, id 0x1a, type = 8) 1:1 zero-alloc pools
    static const int MAX_NORTHPOLE_COMPS = 64;
    static const int MAX_NP_BUILDINGS = 6;
    static const int MAX_NORTHPOLE_PRESENTS = 8;
    struct CachedNorthpoleComp {
        int index;
        int subtype; // 0=Workshop (17m), 1=Sign (10/20m), 2=Village (76/100/124m)
        float x0, x1, width;
        float y0, y1;
        float cumShiftBefore;
        float cumYShiftBefore;
        bool presentsSpawned;
        int bldgCount; // 2/3/4 for subtype 2 (int((w-10)/24))
        uint8_t santaTriggered; // bitmask per building chimney (bits 0..5)
    };
    struct NorthpoleBuildingSlot {
        int compIdx;
        int localIdx;
        b2Body* body; // static body with building + chimney + plank fixtures (0 extra bodies)
        float x0, x1, roofY, roofBaseY;
        float chimneyX, chimneyY;
        int style;
    };
    struct NorthpolePresentSlot {
        bool active;
        int compIdx;
        bool green;
        float size;
        float ttl;
        b2Body* body;
        b2Vec2 prevPos;
        float prevAngle;
    };
    Texture mTexWorkshopIn;
    Texture mTexWorkshopOut;
    Texture mTexSignNorthpole;
    Texture mTexPackageRed;
    Texture mTexPackageGreen;
    mutable CachedNorthpoleComp mNpComps[MAX_NORTHPOLE_COMPS];
    mutable int mNpCompCount;
    mutable float mNextNpX;
    mutable float mNpCumShift;
    mutable float mNpCumYShift;
    NorthpoleBuildingSlot mNpBuildings[MAX_NP_BUILDINGS];
    NorthpolePresentSlot mNpPresents[MAX_NORTHPOLE_PRESENTS];
    int mPendingSantaBonusCoins;
    void EnsureNorthpoleCompsUpTo(float maxX) const;
    void InitNorthpolePool();
    void DestroyNorthpolePool();
    void UpdateNorthpole(float dt, const b2Vec2& carPos, b2Body* carChassis);
    bool GetNorthpoleTopSurfaceY(float x, float itemHalfW, float& outTopY) const;
    void RenderNorthpoleBack(float minVisX, float maxVisX, float camY, float alpha);
    void RenderNorthpoleBuildings(float minVisX, float maxVisX, float camY);
    void RenderNorthpoleForeground(float minVisX, float maxVisX);

    void LoadStageBinary();
    int RegisterPropTexture(const char* path, bool allowLoad = true);
    void SpawnPropsForChunk(int chunkIndex);
    void ClearPropsForChunk(int chunkIndex);
    void InitForestTreePool();
    void DestroyForestTreePool();
    void ReleaseForestTree(int idx);
    void ActivateForestTreePhysics(int idx);
    void SpawnForestTreesForChunk(int chunkIndex);
    void ClearForestTreesForChunk(int chunkIndex);
    void InitPresentPool();
    void DestroyPresentPool();
    void UpdatePresents(const b2Vec2& carPos, b2Body* carChassis);
    void InitIceShardPool();
    void DestroyIceShardPool();
    void UpdateIceShards(float dt, const b2Vec2& carPos);
    int RegisterObstacleTexture(const char* path, bool allowLoad = true);
    void SpawnObstaclesForChunk(int chunkIndex);
    void ClearObstaclesForChunk(int chunkIndex);
    void UpdateObstacles(float playerX, float dt);

    void InitBridgePool();
    void DestroyBridge(int bridgeIdx);
    void DestroyBridgeForChunk(int chunkIndex);
    void DestroyAllBridges();
    bool CreateBridge(int chunkIndex, float startX, float endX, float startY, float endY, b2Body* anchorBody);

    void InitChunkPool();
    void UpdateChunkWindow(int currentChunk);
    void StartChunkGeneration(int slotIdx, int chunkIndex);
    bool AdvanceGeneration(int slotIdx, int budget);
    void CompleteChunkImmediately(int slotIdx);
    void UnloadChunk(int slotIdx);
    void SpawnItemsAhead(float startX, float endX);
};

#endif // HCR_TERRAIN_H

