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
#define BRIDGE_PLANK_HEIGHT 0.20f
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

static const int MAX_FOREST_TREES = 10;
static const int MAX_PHYS_TREES = 4;
static const int MAX_TREE_PARTS = 3;

static const int MAX_XMAS_PACKAGES = 12; // Exact libgame_x86.so @ 0x75938 + 0xbded8 (up to 3 trees x 4 package.png, no pop-in, <= 55 bodies)
struct XmasPackage {
    bool active;
    float size;
    int ownerTreeIdx;
    b2Body* body;
};

static const int MAX_PHYS_ICICLES = 6; // 2 clusters x 3 physical hanging icicles (<= 55 bodies budget)
struct IceShardItem {
    bool active;
    bool detached;
    bool ghosted;
    float x, y;
    float width, height;
    float fallenTimer;
    b2Body* body;
    b2RevoluteJoint* joint;
};

struct ForestTreePart {
    b2Body* body;
    b2RevoluteJoint* revJoint;
    b2DistanceJoint* distJoint;
    bool broken;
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

class Terrain {
public:
    Terrain(b2World* world, StageType stageType);
    ~Terrain();

    void Update(float playerX, float dt = 0.0166667f);
    void CapturePreviousTransforms();
    void UpdateForestTrees(float dt, const b2Vec2& carPos, const b2Vec2& carVel, b2Body* carChassis);
    void UpdateStageMechanics(float dt, const b2Vec2& carPos, b2Body* carChassis);
    void AdvanceVisualTime(float dt) { mAnimTime += dt; }
    void ProcessDeferredDestroy(float carX);
    void EnqueueDestroy(b2Body* body);
    b2Body* SpawnItem(float x, float y, int type, bool createBody = true);
    void CheckCollectibles(const b2Vec2& chassisPos, const b2Vec2& rearPos, const b2Vec2& frontPos, const b2Vec2& headPos, class GameListener* listener);
    void Render(float cameraX, float cameraY, float alpha = 1.0f);
    void RenderMudOverlay(float camX, float camY, float zoom = 1.0f);

    static void GetMudBasinRange(StageType st, float* out0, float* out1) {
        (void)st;
        *out0 = 18.0f; *out1 = 32.0f;
    }

    float GetHeightAtX(float x) const;
    float GetRawHeightAtX(float x) const;
    float GetBridgeOrTerrainHeightAtX(float x) const;
    float GetCeilingHeightAtX(float x) const;
    bool HasCeiling() const;
    inline bool IsInMudZone(float x) const {
        if (!mStageConfig || mStageConfig->has_mud_pools == 0) return false;
        if (x < 15.0f) return false;
        float modX = fmodf(x, 60.0f);
        if (modX < 0.0f) modX += 60.0f;
        float off0 = 18.0f, off1 = 32.0f;
        GetMudBasinRange(mStageType, &off0, &off1);
        return (modX >= off0 && modX <= off1);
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

    static const int MAX_OBST_TEX = 6;
    Texture mObstTextures[MAX_OBST_TEX];
    char mObstTexPaths[MAX_OBST_TEX][48];
    int mObstTexCount;
    Texture mTexBeltWheel;
    Texture mTexBeltEnd;
    StageObstacle mObstacles[MAX_STAGE_OBSTACLES];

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

    // Xmas physical package.png pool under nearest Christmas tree (exact 0xbded8: 0.8x0.8, density=0.05, no +1000 bonus)
    Texture mTexPresentRed;
    XmasPackage mPresents[MAX_XMAS_PACKAGES];

    // Arctic Cave dense hanging IceShard pool (non-lethal, revolute joint break at |angle| > 0.10 rad)
    Texture mTexIceShard;
    b2Body* mIceAnchorBody;
    IceShardItem mIceShards[MAX_PHYS_ICICLES];
    float mNextIceClusterX;
    float mIceCrackCooldown;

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

