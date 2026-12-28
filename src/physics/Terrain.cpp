#include "Terrain.h"
#include "PhysicsWorld.h"
#include "audio/AudioEngine.h"
#include "core/Config.h"
#include "graphics/ParticleSystem.h"
#include <math.h>
#include <stdio.h>

#if defined(__PSP__)
#include <psprtc.h>
static u64 sTotalChunkFullGenTicks = 0;
static int sCompletedChunkCount = 0;
static u64 sMaxPerFrameGenTicks = 0;
static u64 sTotalPerFrameGenTicks = 0;
static int sPerFrameGenCount = 0;
#endif

static inline float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// 1:1 libgame_x86.so Stage surface visual params:
// vt[0x38] = u_textureScale (s), vt[0x3c] = u_textureWidthScale (w), vt[0xc0] = u_heightOffset (off)
struct StageSurfaceVisualDef {
    float texScale;
    float texWidthScale;
    float heightOffset;
};

static const StageSurfaceVisualDef kStageSurfaceVisual[STAGE_COUNT] = {
    /* STAGE_COUNTRYSIDE   */ { 1.0f, 0.5f,  0.0f   },
    /* STAGE_DESERT        */ { 1.0f, 0.5f,  0.0f   },
    /* STAGE_ARCTIC        */ { 1.0f, 0.5f,  0.0f   },
    /* STAGE_MOON          */ { 1.0f, 0.5f,  0.0f   },
    /* STAGE_HIGHWAY       */ { 1.0f, 0.5f,  0.285f },
    /* STAGE_CAVE          */ { 0.5f, 0.5f, -0.115f },
    /* STAGE_MARS          */ { 0.5f, 0.5f, -0.115f },
    /* STAGE_FOREST        */ { 1.0f, 0.5f,  0.1f   },
    /* STAGE_MOUNTAIN      */ { 0.5f, 0.5f, -0.115f },
    /* STAGE_MUDPOOL       */ { 1.0f, 0.5f, -0.125f },
    /* STAGE_XMAS          */ { 2.0f, 1.0f,  0.0f   },
    /* STAGE_ALIENPLANET   */ { 0.5f, 0.5f, -0.125f },
    /* STAGE_ARCTICCAVE    */ { 1.0f, 0.5f,  0.0f   },
    /* STAGE_VOLCANO       */ { 0.5f, 0.5f, -0.115f },
    /* STAGE_BEACH         */ { 1.0f, 0.5f,  0.0f   },
    /* STAGE_ROLLERCOASTER */ { 3.0f, 3.0f,  0.56f  },
    /* STAGE_NIGHT         */ { 0.5f, 0.5f, -0.05f  },
    /* STAGE_ROOFTOPS      */ { 1.0f, 1.0f, -0.25f  },
    /* STAGE_HAUNTED       */ { 1.0f, 1.0f,  0.05f  },
    /* STAGE_NORTHPOLE     */ { 1.0f, 1.0f,  0.05f  }
};

static inline float GetLiquidPitStep(StageType st, float curX) {
    if (st == STAGE_BEACH) {
        return (sinf(curX / 10.0f) * 0.5f + 1.5f) * 70.0f; // vt[0x14] @ 0x1423fe (70..140m)
    }
    return (sinf(curX / 12.7621f) + 2.0f) * 70.0f; // vt[0x14] @ 0x142460 / 0x1424b2 (70..210m)
}

static inline float GetBridgeStep(float curX) {
    return (sinf(curX / 12.7621f) + 2.0f) * 70.0f; // vt[0x10] @ 0x142838 (70..210m)
}

bool Terrain::FindLiquidPitSpanAt(StageType st, float x, float* outStart, float* outEnd) {
    if (x < 110.0f) return false;
    float cur = 110.0f; // Exact libgame_x86.so GameComponentProvider @ 0x6daa0 (0x42dc0000)
    for (int i = 0; i < 256; ++i) {
        float width = 20.0f + 5.0f * sinf((float)i * 2.172f); // 15..25m @ 0x6dbfd..0x6dc2d
        if (x >= cur && x <= cur + width) {
            if (outStart) *outStart = cur;
            if (outEnd)   *outEnd   = cur + width;
            return true;
        }
        if (cur > x) return false;
        float step = GetLiquidPitStep(st, cur);
        if (step < 70.0f) step = 70.0f;
        cur += step;
    }
    return false;
}

bool Terrain::FindLiquidPitSpanInRange(StageType st, float startX, float endX, float* outStart, float* outEnd) {
    if (endX < 110.0f) return false;
    float cur = 110.0f; // Exact libgame_x86.so GameComponentProvider @ 0x6daa0
    for (int i = 0; i < 256; ++i) {
        float width = 20.0f + 5.0f * sinf((float)i * 2.172f); // 15..25m @ 0x6dbfd..0x6dc2d
        float s0 = cur;
        float s1 = cur + width;
        if (s0 > endX) return false;
        if (s1 >= startX && s0 <= endX) {
            if (outStart) *outStart = s0;
            if (outEnd)   *outEnd   = s1;
            return true;
        }
        float step = GetLiquidPitStep(st, cur);
        if (step < 70.0f) step = 70.0f;
        cur += step;
    }
    return false;
}

bool Terrain::FindBridgeSpanAt(float x, float* outStart, float* outEnd) {
    if (x < 120.0f) return false;
    float cur = 120.0f; // Exact libgame_x86.so GameComponentProvider @ 0x6da8f (0x42f00000)
    for (int i = 0; i < 256; ++i) {
        float width = 13.0f + 5.0f * sinf((float)i * 2.172f); // 8..18m @ 0x6dbc2..0x6dbf2
        if (x >= cur && x <= cur + width) {
            if (outStart) *outStart = cur;
            if (outEnd)   *outEnd   = cur + width;
            return true;
        }
        if (cur > x) return false;
        float step = GetBridgeStep(cur);
        if (step < 70.0f) step = 70.0f;
        cur += step;
    }
    return false;
}

bool Terrain::FindBridgeSpanInRange(float startX, float endX, float* outStart, float* outEnd) {
    if (endX < 120.0f) return false;
    float cur = 120.0f; // Exact libgame_x86.so GameComponentProvider @ 0x6da8f
    for (int i = 0; i < 256; ++i) {
        float width = 13.0f + 5.0f * sinf((float)i * 2.172f); // 8..18m @ 0x6dbc2..0x6dbf2
        float s0 = cur;
        float s1 = cur + width;
        if (s0 > endX) return false;
        if (s1 >= startX && s0 <= endX) {
            if (outStart) *outStart = s0;
            if (outEnd)   *outEnd   = s1;
            return true;
        }
        float step = GetBridgeStep(cur);
        if (step < 70.0f) step = 70.0f;
        cur += step;
    }
    return false;
}

static inline double ApplySpanChasmDip(float x, float s0, float s1, double h, double yStart, double yEnd) {
    if (x >= s0 && x <= s1 && s1 > s0) {
        double u = (double)(x - s0) / (double)(s1 - s0);
        double bridgeLine = yStart + (yEnd - yStart) * u;
        if (h > bridgeLine) h = bridgeLine;
        double s = sin(u * 3.14159265358979323846);
        h -= (s * s) * 12.0;
    }
    return h;
}

static inline double clampd(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline double ApplySpanLiquidBasinDip(float x, float s0, float s1, double h, double depth) {
    if (x >= s0 && x <= s1 && s1 > s0) {
        double u = (double)(x - s0) / (double)(s1 - s0);
        if (u <= 0.0 || u >= 1.0) return h;
        double s = sin(u * 3.1415);
        if (s <= 0.0) return h;
        double edge = pow(s, 2.75) * 9.0;
        if (edge > 1.0) edge = 1.0;
        double dip = depth * pow(s, 1.25) * edge;
        h -= dip;
    }
    return h;
}

// Exact libgame_x86.so Stage vtable coin & fuel parameters (all 20 stages)
static float GetStageCoinSpawnMult(int stageType) { // vt[0xa8]
    switch (stageType) {
        case STAGE_COUNTRYSIDE:   return 1.25f;
        case STAGE_DESERT:        return 1.75f;
        case STAGE_ARCTIC:        return 1.95f;
        case STAGE_MOON:          return 1.95f;
        case STAGE_HIGHWAY:       return 1.15f;
        case STAGE_CAVE:          return 1.70f;
        case STAGE_MARS:
        case STAGE_FOREST:
        case STAGE_MOUNTAIN:      return 1.70f;
        case STAGE_MUDPOOL:       return 1.25f;
        case STAGE_XMAS:          return 1.25f;
        case STAGE_ALIENPLANET:   return 1.15f;
        case STAGE_ARCTICCAVE:    return 1.70f;
        case STAGE_VOLCANO:       return 1.70f;
        case STAGE_BEACH:         return 1.15f;
        case STAGE_ROLLERCOASTER: return 1.25f;
        case STAGE_NIGHT:         return 1.25f;
        case STAGE_ROOFTOPS:      return 1.25f;
        case STAGE_HAUNTED:       return 1.50f;
        case STAGE_NORTHPOLE:     return 0.10f;
        default:                  return 1.25f;
    }
}

static float GetStageCoinSampleOffset(int stageType) { // vt[0xac]
    return (stageType == STAGE_ROOFTOPS) ? 1.50f : 0.75f;
}

static float GetStageCoinYOffset(int stageType) { // vt[0x120]
    switch (stageType) {
        case STAGE_CAVE:
        case STAGE_MARS:
        case STAGE_ARCTICCAVE:
        case STAGE_VOLCANO:    return -0.50f;
        case STAGE_ROOFTOPS:   return  2.00f;
        default:               return  0.0f;
    }
}

static int GetStageFuelIntervalSegs(int stageType, int n) { // vt[0xc4](n) in 30m segments
    int segs = 3;
    switch (stageType) {
        case STAGE_CAVE:
            segs = 5 - (n % 3); // 1:1 0x13f4e0
            break;
        case STAGE_ARCTIC:
        case STAGE_ARCTICCAVE:
        case STAGE_VOLCANO:
        case STAGE_BEACH:
            segs = (n >= 20) ? (n - 16) : 3;
            break;
        case STAGE_HIGHWAY:
        case STAGE_XMAS:
            segs = (n * 5) / 4 + 5;
            break;
        case STAGE_MOUNTAIN:
            segs = 3; // 1:1 0x13ee18
            break;
        case STAGE_MARS:
            segs = (n / 3) + 5;
            break;
        case STAGE_ALIENPLANET:
            segs = (n * 3) / 4 + 2;
            break;
        case STAGE_ROLLERCOASTER:
            segs = (n * 6) / 5 + 4;
            break;
        case STAGE_NIGHT:
            segs = (n * 5) / 4 + 6;
            break;
        case STAGE_ROOFTOPS:
            segs = (int)((float)(2 * n) / 3.0f + 3.0f); // 1:1 0x13ffbe
            break;
        case STAGE_HAUNTED:
        case STAGE_NORTHPOLE:
            segs = (int)((float)n * 0.4f + 3.0f);
            break;
        default:
            segs = 3;
            break;
    }
    return (segs < 1) ? 1 : segs;
}

Terrain::Terrain(b2World* world, StageType stageType)
    : mWorld(world), mStageType(stageType),
      mRearWallBody(NULL), mMudCacheNext(0), mItemCount(0), mLastItemSpawnX(30.0f),
      mFuelSpawnCount(0), mFuelSegCounter(0), mFuelIntervalSegments(3),
      mQueueHead(0), mQueueTail(0), mQueueCount(0),
      mStgParallaxCount(0), mStgZoneCount(0), mStgPropDefCount(0), mStgObstacleCount(0),
      mPropTexCount(0), mBestDistanceMeters(0.0f), mAnimTime(0.0f), mLavaSteamAccum(0.0f), mChimneySmokeAccum(0.0f),
      mObstTexCount(0), mTreeAnchorBody(NULL),
      mNextTreeSpawnX((stageType == STAGE_XMAS) ? 125.0f : 30.0f), // Exact libgame_x86.so vt[0xf4] (0x71c87)
      mTreeCrashCooldown(0.0f), mTreeSpawnCounter(0), mTreeClusterCount(0), mTreeClusterIndex(0),
      mIceAnchorBody(NULL), mNextIceClusterX(30.0f), mIceCrackCooldown(0.0f),
      mIceClusterCount(0), mIceClusterIndex(0), mIceSpawnOrdinal(0), mIceRngState(0x1337BEEFu) {
    for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
        mPresents[i].active = false;
        mPresents[i].size = 0.80f;
        mPresents[i].ownerTreeIdx = -1;
        mPresents[i].body = NULL;
    }
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        mIceShards[i].active = false;
        mIceShards[i].detached = false;
        mIceShards[i].ghosted = false;
        mIceShards[i].x = 0.0f;
        mIceShards[i].y = 0.0f;
        mIceShards[i].baseScale = 1.75f;
        mIceShards[i].segCount = 0;
        mIceShards[i].physSegCount = 0;
        for (int k = 0; k < 4; ++k) {
            mIceShards[i].segW[k] = 0.0f;
            mIceShards[i].segH[k] = 0.0f;
        }
        mIceShards[i].fallenTimer = 0.0f;
        mIceShards[i].body = NULL;
        mIceShards[i].joint = NULL;
    }
    for (int i = 0; i < MAX_MUD_BASIN_CACHE; ++i) {
        mMudCache[i].startX = -1e9f;
        mMudCache[i].count = 0;
        mMudCache[i].minFloorY = 0.0f;
    }
    mPitCount = 0;
    mNextPitX = 110.0f;
    mLoopCount = 0;
    mNextLoopX = 260.0f + ((sinf(260.0f / 7.76214f) + 2.0f) * 70.0f);
    mActiveLoopIdx = -1;
    mLoopExitState = false;
    mLoopTopReached = false;
    mPendingLoopBonusCoins = 0;
    mLoopBodyShared = NULL;
    mLoopBodyEntry = NULL;
    mLoopBodyExit = NULL;
    mBuildingCount = 0;
    mNextBuildingX = -20.0f;
    for (int i = 0; i < MAX_ACTIVE_BUILDINGS; ++i) {
        mActiveBuildings[i].buildingIdx = -1;
        mActiveBuildings[i].body = NULL;
        mActiveBuildings[i].rampBody = NULL;
    }
    for (int p = 0; p < MAX_ROOF_PLANKS; ++p) {
        mActivePlanks[p].buildingIdx = -1;
        mActivePlanks[p].body = NULL;
        mActivePlanks[p].x0 = mActivePlanks[p].y0 = mActivePlanks[p].x1 = mActivePlanks[p].y1 = 0.0f;
    }

    for (int i = 0; i < 8; ++i) mBrokenTreeBits[i] = 0ULL;
    for (int i = 0; i < MAX_FOREST_TREES; ++i) {
        mForestTrees[i].active = false;
        mForestTrees[i].isBackground = false;
        mForestTrees[i].physSlot = -1;
        mForestTrees[i].chunkIndex = -1;
        mForestTrees[i].partCount = 0;
        mForestTrees[i].spawnOrdinal = 0;
        mForestTrees[i].packagesSpawned = false;
        for (int p = 0; p < MAX_TREE_PARTS; ++p) {
            mForestTrees[i].parts[p].body = NULL;
            mForestTrees[i].parts[p].revJoint = NULL;
            mForestTrees[i].parts[p].distJoint = NULL;
            mForestTrees[i].parts[p].broken = false;
            mForestTrees[i].parts[p].fading = false;
            mForestTrees[i].parts[p].life = 0.0f;
        }
    }
    for (int s = 0; s < MAX_PHYS_TREES; ++s) {
        mTreePhysSlotUsed[s] = false;
        for (int p = 0; p < MAX_TREE_PARTS; ++p) {
            mTreeBodyPool[s][p] = NULL;
        }
    }

    for (int i = 0; i < DEFERRED_QUEUE_CAPACITY; ++i) {
        mDestroyQueue[i] = NULL;
    }
    for (int i = 0; i < STG_MAX_PROPS; ++i) {
        mProps[i].active = false;
        mProps[i].chunkIndex = -1;
        mProps[i].texSlot = -1;
    }
    for (int i = 0; i < MAX_STAGE_PROP_TEX; ++i) {
        mPropTexPaths[i][0] = '\0';
    }
    for (int i = 0; i < MAX_OBST_TEX; ++i) {
        mObstTexPaths[i][0] = '\0';
    }
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        mObstacles[i].active = false;
        mObstacles[i].bodyCreated = false;
        mObstacles[i].chunkIndex = -1;
        mObstacles[i].body = NULL;
        mObstacles[i].fixture = NULL;
        mObstacles[i].texSlot = -1;
    }

    // Load textures based on stage config
#if defined(__PSP__)
    u32 t0 = sceKernelGetSystemTimeLow();
#endif
    int stageIdx = (mStageType >= 0 && mStageType < STAGE_COUNT) ? mStageType : STAGE_COUNTRYSIDE;
    if (stageIdx < Config::StageCount) {
        mStageConfig = &Config::Stages[stageIdx];
    } else {
        mStageConfig = &Config::Stages[STAGE_COUNTRYSIDE];
    }

    mLastItemSpawnX = (mStageType == STAGE_ROOFTOPS) ? 61.0f : 30.0f; // Exact libgame_x86.so vt[0xb4] (0x71cd6)
    mFuelSpawnCount = 0;
    mFuelSegCounter = 0;
    mFuelIntervalSegments = GetStageFuelIntervalSegs(mStageType, 0);

    if (mStageConfig->ground_texture[0]) {
        mTexGround.LoadPNG(mStageConfig->ground_texture);
    } else {
        mTexGround.LoadPNG("assets/terrain-ground.png");
    }

    if (mStageConfig->surface_texture[0]) {
        mTexSurface.LoadPNG(mStageConfig->surface_texture);
    } else {
        mTexSurface.LoadPNG("assets/terrain-surface.png");
    }

    if (mStageConfig && mStageConfig->has_mud_pools != 0) {
        const char* liquidPath = "assets/mud.png";
        if (mStageType == STAGE_VOLCANO) {
            liquidPath = "assets/lava.png";
        } else if (mStageType == STAGE_BEACH) {
            liquidPath = "assets/water.png";
        }
        if (!mTexLiquid.LoadPNG(liquidPath)) {
            mTexLiquid.LoadPNG("assets/mud.png");
        }
    }

    // Collectibles & scenic record flag (Xmas & Northpole use chocolate coins @ 0x696d1)
    if (mStageType == STAGE_XMAS || mStageType == STAGE_NORTHPOLE) {
        if (!mTexCoin5.LoadPNG("assets/Coin5-xmas.png"))     mTexCoin5.LoadPNG("assets/Coin5.png");
        if (!mTexCoin25.LoadPNG("assets/Coin25-xmas.png"))   mTexCoin25.LoadPNG("assets/Coin25.png");
        if (!mTexCoin100.LoadPNG("assets/Coin100-xmas.png")) mTexCoin100.LoadPNG("assets/Coin100.png");
        if (!mTexCoin500.LoadPNG("assets/Coin500-xmas.png")) mTexCoin500.LoadPNG("assets/Coin500.png");
    } else {
        mTexCoin5.LoadPNG("assets/Coin5.png");
        mTexCoin25.LoadPNG("assets/Coin25.png");
        mTexCoin100.LoadPNG("assets/Coin100.png");
        mTexCoin500.LoadPNG("assets/Coin500.png");
    }
    mFuelTexPath[0] = '\0';
    if (mTexFuel.LoadPNG("assets/fuel-canister.png")) {
        snprintf(mFuelTexPath, sizeof(mFuelTexPath), "%s", "assets/fuel-canister.png");
    }
    mTexBridge.LoadPNG("assets/BridgeWoodBlock.png");
    mTexBestFlag.LoadPNG("assets/best-length.png");
    if (mStageType == STAGE_FOREST) {
        mTexTreeTrunk.LoadPNG("assets/tree-part1.png");
        mTexTreeBranch.LoadPNG("assets/tree-part2.png");
    } else if (mStageType == STAGE_XMAS) {
        // Exact libgame_x86.so Tree::TreePart (0x1597ac..0x1597e1) & PackageProp (0xbded8: package.png only)
        mTexTreeTrunk.LoadPNG("assets/tree-part1-christmas.png");
        mTexTreeBranch.LoadPNG("assets/tree-part2-christmas.png");
        mTexPresentRed.LoadPNG("assets/package.png");
    } else if (mStageType == STAGE_ARCTICCAVE) {
        mTexIceShard.LoadPNG("assets/iceshard.png");
    } else if (mStageType == STAGE_HAUNTED) {
        mTexHauntedAtlas.LoadPNG("assets/atlas/haunted.png");
        mTexSkeletonAtlas.LoadPNG("assets/atlas/skeleton.png");
        mTexHauntedLightning.LoadPNG("assets/haunted-lightning.png");
        mTexHauntedLightningTarget.LoadPNG("assets/haunted-lightning-target.png");
        mTexHauntedLightningTarget2.LoadPNG("assets/haunted-lightning-target2.png");
#ifndef HCR_HEADLESS_SNAPSHOT
        ParticleSystem::LoadPumpkinTexture();
#endif
    } else if (mStageType == STAGE_ROOFTOPS) {
        mTexBldgBody[0].LoadPNG("assets/building-01-body.png");
        mTexBldgEdge[0].LoadPNG("assets/building-01-edge.png");
        mTexBldgRoof[0].LoadPNG("assets/building-01-roof.png");
        mTexBldgRoofEdge[0].LoadPNG("assets/building-01-roof-edge.png");
        mTexBldgBody[1].LoadPNG("assets/building-02-body.png");
        mTexBldgEdge[1].LoadPNG("assets/building-02-edge.png");
        mTexBldgRoof[1].LoadPNG("assets/building-02-roof.png");
        mTexBldgRoofEdge[1].LoadPNG("assets/building-02-roof-edge.png");
        mTexBldgRamp.LoadPNG("assets/building-ramp.png");
        mTexBldgChimney.LoadPNG("assets/building-chimney.png");
        if (mTexBridge.GetWidth() <= 0) {
            mTexBridge.LoadPNG("assets/BridgeWoodBlock.png");
        }
    } else if (mStageType == STAGE_ROLLERCOASTER) {
        mTexLoopBlock.LoadPNG("assets/LoopBlock.png");
    } else if (mStageType == STAGE_NORTHPOLE) {
        mTexWorkshopIn.LoadPNG("assets/workshop-in.png");
        mTexWorkshopOut.LoadPNG("assets/workshop-out.png");
        mTexSignNorthpole.LoadPNG("assets/sign-northpole.png");
        mTexPackageRed.LoadPNG("assets/package.png");
        mTexPackageGreen.LoadPNG("assets/package_green.png");
        mTexBldgBody[0].LoadPNG("assets/building-01-body.png");
        mTexBldgEdge[0].LoadPNG("assets/building-01-edge.png");
        mTexBldgRoof[0].LoadPNG("assets/building-01-roof.png");
        mTexBldgRoofEdge[0].LoadPNG("assets/building-01-roof-edge.png");
        mTexBldgBody[1].LoadPNG("assets/building-02-body.png");
        mTexBldgEdge[1].LoadPNG("assets/building-02-edge.png");
        mTexBldgRoof[1].LoadPNG("assets/building-02-roof.png");
        mTexBldgRoofEdge[1].LoadPNG("assets/building-02-roof-edge.png");
        mTexBldgRamp.LoadPNG("assets/building-ramp.png");
        mTexBldgChimney.LoadPNG("assets/building-chimney.png");
        if (mTexBridge.GetWidth() <= 0) {
            mTexBridge.LoadPNG("assets/BridgeWoodBlock.png");
        }
    }
    LoadStageBinary();
#if defined(__PSP__)
    u32 t1 = sceKernelGetSystemTimeLow();
    printf("[PERF_ASSETS] Terrain textures loaded in %u us (%.2f ms)\n", (unsigned int)(t1 - t0), (float)(t1 - t0) / 1000.0f);
#endif

    InitChunkPool();
    InitBridgePool();
    InitForestTreePool();
    InitPresentPool();
    InitIceShardPool();
    InitRooftopsPool();
    InitHauntedPool();
    InitNorthpolePool();
    UpdateChunkWindow(0);
    // Synchronously generate initial loading window: chunks -1, 0, 1, 2
    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        if (mChunks[i].active && !mChunks[i].ready && mChunks[i].chunkIndex <= 2) {
            CompleteChunkImmediately(i);
        }
    }
#if defined(__PSP__)
    // Reset runtime stats so synchronous startup loading is not counted
    sMaxPerFrameGenTicks = 0;
    sTotalPerFrameGenTicks = 0;
    sPerFrameGenCount = 0;
#endif
}

static const char* GetObstacleTexPath(uint8_t type, StageType stageType) {
    (void)stageType;
    if (type == OBST_BOX_CARDBOARD) return "assets/box-cardboard.png";
    if (type == OBST_BARREL) return "assets/barrel.png";
    if (type == OBST_LOG) return "assets/log.png";
    if (type == OBST_SANDBAG) return "assets/sandbag.png";
    if (type == OBST_BEACHBALL) return "assets/beachball.png";
    if (type == OBST_ICICLE) return "assets/iceshard.png";
    if (type == OBST_BELT) return "assets/factoryline.png";
    if (type == OBST_GEYSER) return "assets/lavasteam.png";
    return "assets/box-wooden.png";
}

int Terrain::RegisterObstacleTexture(const char* path, bool allowLoad) {
    if (!path || !path[0]) return -1;
    for (int i = 0; i < mObstTexCount; ++i) {
        if (strcmp(mObstTexPaths[i], path) == 0) {
            return (mObstTextures[i].GetWidth() > 0) ? i : -1;
        }
    }
    if (!allowLoad) return -1;
    if (mObstTexCount >= MAX_OBST_TEX) return -1;
    int idx = mObstTexCount++;
    snprintf(mObstTexPaths[idx], sizeof(mObstTexPaths[0]), "%s", path);
    if (!mObstTextures[idx].LoadPNG(path)) {
        return -1;
    }
    return idx;
}

int Terrain::GetActiveObstacleCount() const {
    int count = 0;
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        if (mObstacles[i].active) count++;
    }
    return count;
}

void Terrain::ClearObstaclesForChunk(int chunkIndex) {
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        StageObstacle& ob = mObstacles[i];
        if (ob.active && ob.chunkIndex == chunkIndex) {
            ob.active = false;
            ob.chunkIndex = -1;
            if (ob.body) {
                ob.body->SetActive(false);
            }
        }
    }
}

void Terrain::SpawnObstaclesForChunk(int chunkIndex) {
    ClearObstaclesForChunk(chunkIndex);
    if (chunkIndex < 1 || mStgObstacleCount <= 0 || !mWorld) return;

    float chunkStart = (float)chunkIndex * CHUNK_WIDTH_METERS;
    float chunkEnd = chunkStart + CHUNK_WIDTH_METERS;
    const float period = 150.0f;
    int kMin = (int)floorf(chunkStart / period);
    int kMax = (int)floorf(chunkEnd / period);

    for (int k = kMin; k <= kMax; ++k) {
        for (int o = 0; o < mStgObstacleCount; ++o) {
            const StgObstacleDef& def = mStgObstacles[o];
            float wx = (float)k * period + def.x;
            if (wx < chunkStart || wx >= chunkEnd || wx < 20.0f) continue;
            if (mStageConfig && mStageConfig->has_bridges == 1) {
                float bs0 = 0.0f, bs1 = 0.0f;
                if (FindBridgeSpanInRange(wx - 1.5f, wx + 1.5f, &bs0, &bs1)) continue;
            }

            // Find an inactive obstacle slot (cap to preallocated 8-body pool to respect 55-body PSP budget)
            int slot = -1;
            int maxPool = (MAX_STAGE_OBSTACLES < 8) ? MAX_STAGE_OBSTACLES : 8;
            for (int s = 0; s < maxPool; ++s) {
                if (!mObstacles[s].active) {
                    slot = s;
                    break;
                }
            }
            if (slot < 0) return;

            if (def.type == OBST_ICICLE && !HasCeiling()) continue;

            // Body count guard: keep total active Box2D bodies strictly <= 55 under 2 bridges + 6 debris
            if (GetActiveBridgeCount() >= 2 && GetActiveObstacleCount() >= 3 && def.type != OBST_BELT) {
                continue;
            }

            const char* texPath = GetObstacleTexPath(def.type, mStageType);
            int texSlot = RegisterObstacleTexture(texPath, false);
            float gh = (def.type != OBST_ICICLE && mStageConfig && mStageConfig->has_bridges == 1)
                ? GetBridgeOrTerrainHeightAtX(wx)
                : GetHeightAtX(wx);
            float wy = gh + def.height * 0.52f + def.yOffset;
            float angle = 0.0f;
            if (def.type == OBST_ICICLE) {
                wy = GetCeilingHeightAtX(wx) - def.height * 0.55f;
            } else if (def.type == OBST_BELT) {
                wy = gh + def.height * 0.10f;
                angle = atan2f(GetHeightAtX(wx + 1.0f) - GetHeightAtX(wx - 1.0f), 2.0f);
            } else if (def.type == OBST_GEYSER) {
                wy = gh + def.height * 0.50f;
            }

            StageObstacle& ob = mObstacles[slot];
            ob.active = true;
            ob.chunkIndex = chunkIndex;
            bool reuseFixture = (ob.body != NULL && ob.fixture != NULL &&
                                 ob.type == def.type &&
                                 fabsf(ob.width - def.width) < 1e-3f &&
                                 fabsf(ob.height - def.height) < 1e-3f);
            ob.type = def.type;
            ob.isDynamic = (def.isDynamic != 0) && (def.type != OBST_ICICLE);
            ob.triggered = false;
            ob.x = wx;
            ob.y = wy;
            ob.width = def.width;
            ob.height = def.height;
            ob.param0 = def.param0;
            ob.texSlot = texSlot;

            b2BodyType bType = ob.isDynamic ? b2_dynamicBody : b2_staticBody;
            if (!ob.body) {
                b2BodyDef bd;
                bd.type = bType;
                bd.position.Set(wx, wy);
                bd.angle = angle;
                ob.body = mWorld->CreateBody(&bd);
                ob.bodyCreated = (ob.body != NULL);
            } else {
                if (!reuseFixture && ob.fixture) {
                    ob.body->DestroyFixture(ob.fixture);
                    ob.fixture = NULL;
                }
                ob.body->SetType(bType);
                ob.body->SetTransform(b2Vec2(wx, wy), angle);
                ob.body->SetLinearVelocity(b2Vec2(0.0f, 0.0f));
                ob.body->SetAngularVelocity(0.0f);
                ob.body->SetActive(true);
                ob.body->SetAwake(true);
            }

            if (ob.body && !ob.fixture) {
                b2FixtureDef fd;
                fd.filter.categoryBits = CAT_OBSTACLE;
                fd.filter.maskBits = CAT_TERRAIN | CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                fd.friction = 0.55f;
                fd.restitution = (def.type == OBST_BEACHBALL) ? 0.78f : 0.12f;
                fd.density = (def.type == OBST_BEACHBALL) ? 0.16f : ((def.type == OBST_BOX_CARDBOARD) ? 0.28f : ((def.type == OBST_SANDBAG) ? 1.4f : 0.65f));
                fd.isSensor = (def.type == OBST_GEYSER);
                if (def.type == OBST_BELT) {
                    fd.userData = (void*)(uintptr_t)0xFEEDB001u;
                    fd.friction = 0.90f;
                }
                // Note: OBST_ICICLE is strictly NON-LETHAL in original libgame_x86.so (no 0xDEAD0001u)

                if (def.type == OBST_BEACHBALL || def.type == OBST_LOG) {
                    b2CircleShape circle;
                    circle.m_radius = def.width * 0.46f;
                    fd.shape = &circle;
                    ob.fixture = ob.body->CreateFixture(&fd);
                } else {
                    b2PolygonShape box;
                    box.SetAsBox(def.width * 0.46f, def.height * 0.46f);
                    fd.shape = &box;
                    ob.fixture = ob.body->CreateFixture(&fd);
                }
            }
        }
    }
}

void Terrain::UpdateObstacles(float playerX, float dt) {
    (void)dt;
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        StageObstacle& ob = mObstacles[i];
        if (!ob.active || !ob.body) continue;
        if (ob.type == OBST_GEYSER) {
            // Pulsing lava/troll geyser eruption every ~2.2s
            float cycle = fmodf(mAnimTime + ob.x * 0.17f, 2.2f);
            ob.triggered = (cycle < 0.75f);
            if (ob.triggered) {
                for (b2ContactEdge* ce = ob.body->GetContactList(); ce; ce = ce->next) {
                    if (!ce->contact || !ce->contact->IsTouching()) continue;
                    b2Body* other = (ce->contact->GetFixtureA()->GetBody() == ob.body)
                        ? ce->contact->GetFixtureB()->GetBody()
                        : ce->contact->GetFixtureA()->GetBody();
                    if (other && other->GetType() == b2_dynamicBody) {
                        other->ApplyForceToCenter(b2Vec2(0.0f, 36.0f * other->GetMass()), true);
                    }
                }
            }
        }
    }
}

void Terrain::LoadStageBinary() {
    mStgParallaxCount = 0;
    mStgZoneCount = 0;
    mStgPropDefCount = 0;
    mStgObstacleCount = 0;
    if (!mStageConfig || !mStageConfig->id[0]) return;

    char path[128];
    snprintf(path, sizeof(path), "assets/stage_data/%s.stg", mStageConfig->id);
    FILE* f = fopen(path, "rb");
    if (!f) {
        snprintf(path, sizeof(path), "ms0:/PSP/GAME/HCR/assets/stage_data/%s.stg", mStageConfig->id);
        f = fopen(path, "rb");
    }
    if (!f) return;

    StgHeader hdr;
    if (fread(&hdr, sizeof(hdr), 1, f) != 1 || hdr.magic != STG_MAGIC || hdr.version != STG_VERSION) {
        fclose(f);
        return;
    }

    auto readSection = [&](void* dst, size_t elemSz, int count, int cap) -> int {
        int toRead = (count < cap) ? count : cap;
        int actual = 0;
        if (toRead > 0 && fread(dst, elemSz, (size_t)toRead, f) == (size_t)toRead) {
            actual = toRead;
        }
        int skip = count - toRead;
        if (skip > 0) fseek(f, (long)(skip * (int)elemSz), SEEK_CUR);
        return actual;
    };

    mStgParallaxCount = readSection(mStgParallax, sizeof(StgParallaxDef), (int)hdr.parallaxCount, STG_MAX_PARALLAX);
    mStgZoneCount     = readSection(mStgZones, sizeof(StgZoneDef), (int)hdr.zoneCount, STG_MAX_ZONES);
    mStgPropDefCount  = readSection(mStgPropDefs, sizeof(StgPropDef), (int)hdr.propCount, STG_MAX_PROPS);
    mStgObstacleCount = readSection(mStgObstacles, sizeof(StgObstacleDef), (int)hdr.obstacleCount, STG_MAX_OBSTACLES);
    fclose(f);

    if (mStageType == STAGE_MUDPOOL) {
        mStgObstacleCount = 0;
    } else if (mStageType == STAGE_MOUNTAIN) {
        mStgZoneCount = 0;
        mStgPropDefCount = 0;
        mStgObstacleCount = 0;
    }

    for (int i = 0; i < mStgPropDefCount; ++i) {
        RegisterPropTexture(mStgPropDefs[i].texture);
    }
    for (int i = 0; i < mStgObstacleCount; ++i) {
        if (mStgObstacles[i].type == OBST_ICICLE && !HasCeiling()) continue;
        RegisterObstacleTexture(GetObstacleTexPath(mStgObstacles[i].type, mStageType));
    }
    if (mStgObstacleCount > 0 && mWorld) {
        b2BodyDef obstBd;
        obstBd.type = b2_staticBody;
        obstBd.position.Set(0.0f, 0.0f);
        obstBd.active = false;
        int prealloc = (MAX_STAGE_OBSTACLES < 8) ? MAX_STAGE_OBSTACLES : 8;
        for (int i = 0; i < prealloc; ++i) {
            if (!mObstacles[i].body) {
                mObstacles[i].body = mWorld->CreateBody(&obstBd);
                mObstacles[i].bodyCreated = (mObstacles[i].body != NULL);
            }
        }
    }
    for (int z = 0; z < mStgZoneCount; ++z) {
        if (mStgZones[z].groundTex[0] &&
            (!mStageConfig || strcmp(mStgZones[z].groundTex, mStageConfig->ground_texture) != 0)) {
            mZoneGroundTex[z].LoadPNG(mStgZones[z].groundTex);
        }
        if (mStgZones[z].surfaceTex[0] &&
            (!mStageConfig || strcmp(mStgZones[z].surfaceTex, mStageConfig->surface_texture) != 0)) {
            mZoneSurfaceTex[z].LoadPNG(mStgZones[z].surfaceTex);
        }
    }
}

int Terrain::RegisterPropTexture(const char* path, bool allowLoad) {
    if (!path || !path[0]) return -1;
    for (int i = 0; i < mPropTexCount; ++i) {
        if (strcmp(mPropTexPaths[i], path) == 0) {
            return (mPropTextures[i].GetWidth() > 0) ? i : -1;
        }
    }
    if (!allowLoad) return -1;
    if (mPropTexCount >= MAX_STAGE_PROP_TEX) return -1;
    int idx = mPropTexCount++;
    snprintf(mPropTexPaths[idx], sizeof(mPropTexPaths[0]), "%s", path);
#if defined(__PSP__)
    if (strncmp(path, "assets/", 7) == 0 && strncmp(path + 7, "lowres-", 7) != 0) {
        char lowPath[96];
        snprintf(lowPath, sizeof(lowPath), "assets/lowres-%s", path + 7);
        if (mPropTextures[idx].LoadPNG(lowPath)) {
            return idx;
        }
    }
#endif
    if (!mPropTextures[idx].LoadPNG(path)) {
        return -1;
    }
    return idx;
}

void Terrain::SetBestDistance(float distMeters) {
    mBestDistanceMeters = distMeters;
}

int Terrain::GetStagePropCount() const {
    int n = 0;
    for (int i = 0; i < STG_MAX_PROPS; ++i) {
        if (mProps[i].active) n++;
    }
    return n;
}

void Terrain::ClearPropsForChunk(int chunkIndex) {
    for (int i = 0; i < STG_MAX_PROPS; ++i) {
        if (mProps[i].active && mProps[i].chunkIndex == chunkIndex) {
            mProps[i].active = false;
            mProps[i].chunkIndex = -1;
        }
    }
}

void Terrain::InitForestTreePool() {
    if ((mStageType != STAGE_FOREST && mStageType != STAGE_XMAS) || !mWorld) return;
    b2BodyDef abd;
    abd.type = b2_staticBody;
    abd.position.Set(0.0f, 0.0f);
    mTreeAnchorBody = mWorld->CreateBody(&abd);

    b2PolygonShape trunkBox;
    trunkBox.SetAsBox(0.225f, (mStageType == STAGE_XMAS) ? 0.85f : 0.425f);
    b2PolygonShape branchBox;
    branchBox.SetAsBox(0.225f, 0.425f);
    b2FixtureDef fd;
    fd.shape = &branchBox;
    fd.density = 0.80f;
    fd.friction = (mStageType == STAGE_XMAS) ? (0.15f * 0.60f) : 0.20f;
    fd.restitution = 0.01f;
    fd.filter.categoryBits = CAT_OBSTACLE;
    fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_TERRAIN | CAT_OBSTACLE;

    b2BodyDef dbd;
    dbd.type = b2_dynamicBody;
    dbd.position.Set(0.0f, -100.0f);
    dbd.active = false;
    dbd.awake = false;
    // Exact libgame_x86.so Tree::create @ 0x159307: angularDamping = 0.0f for both Forest & Xmas
    dbd.angularDamping = 0.0f;
    const int maxPhysTrees = (mStageType == STAGE_XMAS) ? 4 : MAX_PHYS_TREES;
    const int maxPhysParts = (mStageType == STAGE_XMAS) ? 3 : 2; // Option A: Forest 2 phys bodies (11x2=22 <= 55), Xmas 3 (4x3=12)
    for (int s = 0; s < MAX_PHYS_TREES; ++s) {
        mTreePhysSlotUsed[s] = false;
        for (int p = 0; p < MAX_TREE_PARTS; ++p) {
            b2Body* b = (s < maxPhysTrees && p < maxPhysParts) ? mWorld->CreateBody(&dbd) : NULL;
            if (b) {
                fd.shape = (p == 0) ? &trunkBox : &branchBox;
                // Rooted trunk (p==0) attaches to separate mTreeAnchorBody instead of the chunk body,
                // so exclude CAT_TERRAIN while intact (matches collideConnected=false vs groundBody in libgame_x86.so).
                fd.filter.maskBits = (p == 0)
                    ? (CAT_CHASSIS | CAT_WHEEL | CAT_OBSTACLE)
                    : (CAT_CHASSIS | CAT_WHEEL | CAT_TERRAIN | CAT_OBSTACLE);
                b->CreateFixture(&fd);
                b->SetActive(false);
                b->SetAwake(false);
            }
            mTreeBodyPool[s][p] = b;
        }
    }
}

void Terrain::DestroyForestTreePool() {
    for (int i = 0; i < MAX_FOREST_TREES; ++i) {
        ReleaseForestTree(i);
    }
    if (mWorld) {
        for (int s = 0; s < MAX_PHYS_TREES; ++s) {
            for (int p = 0; p < MAX_TREE_PARTS; ++p) {
                if (mTreeBodyPool[s][p]) {
                    mWorld->DestroyBody(mTreeBodyPool[s][p]);
                    mTreeBodyPool[s][p] = NULL;
                }
            }
            mTreePhysSlotUsed[s] = false;
        }
        if (mTreeAnchorBody) {
            mWorld->DestroyBody(mTreeAnchorBody);
            mTreeAnchorBody = NULL;
        }
    }
}

void Terrain::ReleaseForestTree(int idx) {
    if (idx < 0 || idx >= MAX_FOREST_TREES) return;
    ForestTree& tr = mForestTrees[idx];
    for (int p = 0; p < MAX_TREE_PARTS; ++p) {
        ForestTreePart& pt = tr.parts[p];
        if (mWorld) {
            if (pt.distJoint) { mWorld->DestroyJoint(pt.distJoint); pt.distJoint = NULL; }
            if (pt.revJoint)  { mWorld->DestroyJoint(pt.revJoint);  pt.revJoint  = NULL; }
        }
        if (pt.body) {
            pt.body->SetActive(false);
            pt.body->SetAwake(false);
            pt.body->SetLinearVelocity(b2Vec2_zero);
            pt.body->SetAngularVelocity(0.0f);
            pt.body = NULL;
        }
        pt.broken = false;
        pt.fading = false;
        pt.life = 0.0f;
    }
    if (tr.physSlot >= 0 && tr.physSlot < MAX_PHYS_TREES) {
        mTreePhysSlotUsed[tr.physSlot] = false;
    }
    tr.physSlot = -1;
    tr.active = false;
    tr.chunkIndex = -1;
}

void Terrain::ActivateForestTreePhysics(int idx) {
    if (idx < 0 || idx >= MAX_FOREST_TREES) return;
    ForestTree& tr = mForestTrees[idx];
    if (!tr.active || tr.isBackground || tr.physSlot >= 0 || !mWorld || !mTreeAnchorBody) return;

    const int maxPhysTrees = (mStageType == STAGE_XMAS) ? 4 : MAX_PHYS_TREES;
    int ps = -1;
    for (int s = 0; s < maxPhysTrees; ++s) {
        if (!mTreePhysSlotUsed[s]) { ps = s; break; }
    }
    if (ps < 0) return;

    mTreePhysSlotUsed[ps] = true;
    tr.physSlot = ps;

    b2Body* prevBody = mTreeAnchorBody;
    for (int i = 0; i < tr.partCount; ++i) {
        ForestTreePart& pt = tr.parts[i];
        b2Body* b = mTreeBodyPool[ps][i];
        pt.body = b;
        pt.revJoint = NULL;
        pt.distJoint = NULL;
        pt.broken = false;
        pt.fading = false;
        pt.life = 0.0f;
        if (!b) continue;

        b->SetTransform(pt.worldPos, 0.0f);
        b->SetLinearVelocity(b2Vec2_zero);
        b->SetAngularVelocity(0.0f);
        b->SetActive(true);
        b->SetAwake(true);
        if (b2Fixture* f = b->GetFixtureList()) {
            // Exact libgame_x86.so Tree::create @ 0x159285: Xmas friction = 0.15f * treeScale (0.60f)
            f->SetFriction((mStageType == STAGE_XMAS) ? (0.15f * 0.60f) : (0.20f * tr.scale));
            // Reset filter: rooted trunk (i==0) ignores terrain chunk until broken (collideConnected=false with groundBody)
            b2Filter flt = f->GetFilterData();
            flt.categoryBits = CAT_OBSTACLE;
            flt.maskBits = (i == 0)
                ? (CAT_CHASSIS | CAT_WHEEL | CAT_OBSTACLE)
                : (CAT_CHASSIS | CAT_WHEEL | CAT_TERRAIN | CAT_OBSTACLE);
            f->SetFilterData(flt);
        }
        pt.prevPos = pt.worldPos;
        pt.prevAngle = 0.0f;

        b2Vec2 anchorPt(pt.worldPos.x, pt.worldPos.y - pt.boxHalfH);
        b2RevoluteJointDef rjd;
        rjd.Initialize(prevBody, b, anchorPt);
        rjd.collideConnected = false;
        rjd.enableLimit = true;
        rjd.lowerAngle = -0.05f;
        rjd.upperAngle =  0.05f;
        pt.revJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);

        // Exact libgame_x86.so Tree::create @ 0x1595e2..0x15974b:
        // Zero-length rotational spring at offset -0.10m from revolute pivot (angle=0 equivalent of angle=pi local (-0.10, +halfH))
        b2DistanceJointDef djd;
        b2Vec2 aA = prevBody->GetWorldPoint(prevBody->GetLocalPoint(anchorPt) + b2Vec2(-0.10f, 0.0f));
        b2Vec2 aB = b->GetWorldPoint(b2Vec2(-0.10f, -pt.boxHalfH));
        djd.Initialize(prevBody, b, aA, aB);
        djd.length = 0.0f;
        djd.collideConnected = false;
        djd.frequencyHz = 6.1f;
        djd.dampingRatio = 0.05f;
        pt.distJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);

        prevBody = b;
    }
}

void Terrain::ClearForestTreesForChunk(int chunkIndex) {
    for (int i = 0; i < MAX_FOREST_TREES; ++i) {
        if (mForestTrees[i].active && mForestTrees[i].chunkIndex == chunkIndex) {
            ReleaseForestTree(i);
        }
    }
}

void Terrain::SpawnForestTreesForChunk(int chunkIndex) {
    // STAGE_FOREST uses the live camera-bounds cursor in UpdateForestTrees() (100% original step, zero pop-in)
    if (mStageType != STAGE_XMAS) return;
    ClearForestTreesForChunk(chunkIndex);
    if (chunkIndex < 0) return;
    if (mTexTreeTrunk.GetWidth() <= 0 || mTexTreeBranch.GetWidth() <= 0) return;

    float chunkStart = (float)chunkIndex * CHUNK_WIDTH_METERS;
    float chunkEnd = chunkStart + CHUNK_WIDTH_METERS;
    const float minStart = 125.0f; // Exact vt[0xf4]
    if (chunkEnd <= minStart) return;

    float wx = mNextTreeSpawnX;
    if (wx < minStart) wx = minStart;
    if (wx > chunkEnd) {
        if (wx <= chunkEnd + 65.0f) return;
        wx = fmaxf(minStart, chunkStart + 2.0f);
    }

    while (wx < chunkEnd) {
        // Exact StageChristmas @ 0x75a60..0x75ad4 (vt[0xf8]=0 -> +35.0f) + vt[0xfc] @ 0x1422f8
        float step = 35.0f + (cosf(wx / 20.0f + 1.0f) + 1.1f) * 8.0f;
        int brokenKey = ((int)floorf(wx * 0.1f)) & 511;
        if (mBrokenTreeBits[brokenKey >> 6] & (1ULL << (brokenKey & 63))) {
            wx += step;
            continue;
        }

        int slot = -1;
        for (int s = 0; s < MAX_FOREST_TREES; ++s) {
            if (!mForestTrees[s].active) { slot = s; break; }
        }
        if (slot < 0) break;

        bool isBg = false;
        float scale = 0.60f;
        // Exact libgame_x86.so @ 0x758ba: rootY = min3 - 0.15f
        float rootY = fminf(GetHeightAtX(wx), fminf(GetHeightAtX(wx - 0.35f), GetHeightAtX(wx + 0.35f))) - 0.15f;

        ForestTree& tr = mForestTrees[slot];
        tr.active = true;
        tr.isBackground = isBg;
        tr.physSlot = -1;
        tr.chunkIndex = chunkIndex;
        tr.rootX = wx;
        tr.rootY = rootY;
        tr.scale = scale;
        tr.partCount = MAX_TREE_PARTS;
        tr.spawnOrdinal = mTreeSpawnCounter++;
        tr.packagesSpawned = false;

        float curY = rootY;
        for (int i = 0; i < MAX_TREE_PARTS; ++i) {
            ForestTreePart& p = tr.parts[i];
            p.body = NULL;
            p.revJoint = NULL;
            p.distJoint = NULL;
            p.broken = false;
            p.fading = false;
            p.life = 0.0f;
            p.boxHalfW = 0.225f;
            // Exact libgame_x86.so Tree::create @ 0x159100..0x159928 (treeType=1, 5 tiers: 3 phys + 2 visual)
            if (i == 0) {
                p.boxHalfH = 0.85f;
                p.w = 1.305f;
                p.h = 2.890f;
                p.localStepY = 1.70f;
            } else {
                float p1c8 = 1.5f - 0.1f * (float)i;
                p.boxHalfH = 0.425f;
                p.w = (p1c8 * 1.45f - 0.20f * (float)i) * 1.8f;
                p.h = 1.70f * (p1c8 * 0.85f - 0.05f * (float)i);
                p.localStepY = 0.85f;
            }
            p.worldPos.Set(wx, curY + p.boxHalfH);
            p.prevPos = p.worldPos;
            p.angle = 0.0f;
            p.prevAngle = 0.0f;
            curY += p.localStepY;
        }
        wx += step;
    }
    if (wx > mNextTreeSpawnX) mNextTreeSpawnX = wx;
}

void Terrain::CapturePreviousTransforms() {
    for (int i = 0; i < MAX_FOREST_TREES; ++i) {
        ForestTree& tr = mForestTrees[i];
        if (!tr.active) continue;
        for (int p = 0; p < tr.partCount; ++p) {
            ForestTreePart& pt = tr.parts[p];
            if (pt.body) {
                pt.prevPos = pt.body->GetPosition();
                pt.prevAngle = pt.body->GetAngle();
            } else {
                pt.prevPos = pt.worldPos;
                pt.prevAngle = pt.angle;
            }
        }
    }
    for (int i = 0; i < MAX_HAUNTED_PUMPKINS; ++i) {
        HauntedPumpkinSlot& pk = mHauntedPumpkins[i];
        if (pk.active && pk.body) {
            pk.prevPos = pk.body->GetPosition();
            pk.prevAngle = pk.body->GetAngle();
        }
    }
    if (mActiveHauntedBridgeIdx >= 0) {
        for (int i = 0; i < mHauntedBridgePlankCount; ++i) {
            if (mHauntedBridgePlanks[i]) {
                mHauntedBridgePrevPos[i] = mHauntedBridgePlanks[i]->GetPosition();
                mHauntedBridgePrevAng[i] = mHauntedBridgePlanks[i]->GetAngle();
            }
        }
    }
    for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
        HauntedTreeSlot& tr = mHauntedTrees[t];
        if (!tr.active) continue;
        for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
            HauntedTreePart& pt = tr.parts[p];
            if (pt.body) {
                pt.prevPos = pt.body->GetPosition();
                pt.prevAngle = pt.body->GetAngle();
            } else {
                pt.prevPos = pt.worldPos;
                pt.prevAngle = pt.angle;
            }
        }
    }
    for (int z = 0; z < MAX_ZOMBIES; ++z) {
        HauntedZombieSlot& zm = mZombies[z];
        if (!zm.active) continue;
        for (int p = 0; p < ZOMBIE_PARTS; ++p) {
            if (zm.parts[p]) {
                zm.prevPos[p] = zm.parts[p]->GetPosition();
                zm.prevAngle[p] = zm.parts[p]->GetAngle();
            }
        }
    }
    if (mStageType == STAGE_NORTHPOLE) {
        for (int i = 0; i < MAX_NORTHPOLE_PRESENTS; ++i) {
            NorthpolePresentSlot& pr = mNpPresents[i];
            if (pr.active && pr.body) {
                pr.prevPos = pr.body->GetPosition();
                pr.prevAngle = pr.body->GetAngle();
            }
        }
    }
}

void Terrain::UpdateForestTrees(float dt, const b2Vec2& carPos, const b2Vec2& carVel, b2Body* carChassis) {
    (void)carVel;
    (void)carChassis;
    if ((mStageType != STAGE_FOREST && mStageType != STAGE_XMAS) || dt <= 0.0f) return;
    if (mTreeCrashCooldown > 0.0f) {
        mTreeCrashCooldown = fmaxf(0.0f, mTreeCrashCooldown - dt);
    }

    float zoom = Renderer2D::GetCameraZoom();
    float camX = Renderer2D::GetCameraX();
    if (zoom <= 0.05f) {
        zoom = 0.708333f;
        camX = carPos.x + 3.5f;
    }
    float halfVisW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * zoom);
    float viewLeft = camX - halfVisW;
    float viewRight = camX + halfVisW;

    // 1. FIRST release trees strictly behind left screen edge & update active/fading debris (0x83088..0x832b7)
    for (int t = 0; t < MAX_FOREST_TREES; ++t) {
        ForestTree& tr = mForestTrees[t];
        if (!tr.active) continue;

        float despawnX = (mStageType == STAGE_FOREST) ? (viewLeft - 3.0f) : fminf(viewLeft - 3.0f, carPos.x - 16.0f);
        if (tr.rootX < despawnX) {
            ReleaseForestTree(t);
            continue;
        }

        if (mStageType == STAGE_XMAS && !tr.isBackground && tr.physSlot < 0 &&
            tr.rootX >= despawnX && tr.rootX <= fmaxf(viewRight + 3.0f, carPos.x + 26.0f)) {
            ActivateForestTreePhysics(t);
        }

        if (tr.physSlot < 0) continue;

        int remainingBodies = 0;
        for (int i = 0; i < tr.partCount; ++i) {
            ForestTreePart& pt = tr.parts[i];
            if (!pt.body) continue;
            pt.worldPos = pt.body->GetPosition();
            pt.angle = pt.body->GetAngle();

            // Exact libgame_x86.so @ 0x830ae..0x83150: fade timer 4.0s -> ghost (maskBits=0) below 2.0s -> remove <= 0.0s
            if (pt.fading) {
                pt.life -= dt;
                if (pt.life <= 0.0f) {
                    if (mWorld) {
                        if (pt.distJoint) { mWorld->DestroyJoint(pt.distJoint); pt.distJoint = NULL; }
                        if (pt.revJoint)  { mWorld->DestroyJoint(pt.revJoint);  pt.revJoint  = NULL; }
                    }
                    pt.body->SetActive(false);
                    pt.body->SetAwake(false);
                    pt.body = NULL;
                    pt.fading = false;
                    continue;
                } else if (pt.life < 2.0f) {
                    if (b2Fixture* f = pt.body->GetFixtureList()) {
                        b2Filter flt = f->GetFilterData();
                        if (flt.categoryBits != 0 || flt.maskBits != 0 || flt.groupIndex != 0) {
                            flt.categoryBits = 0;
                            flt.maskBits = 0;
                            flt.groupIndex = 0;
                            f->SetFilterData(flt);
                        }
                    }
                }
            }

            remainingBodies++;
            if (pt.broken || !pt.revJoint) continue;

            // Exact libgame_x86.so Tree update @ 0x8316d..0x832b6: break at |jointAngle| > 0.05 rad, start 4.0s fade
            if (fabsf(pt.revJoint->GetJointAngle()) > 0.05f) {
                if (mWorld) {
                    if (pt.distJoint) { mWorld->DestroyJoint(pt.distJoint); pt.distJoint = NULL; }
                    if (pt.revJoint)  { mWorld->DestroyJoint(pt.revJoint);  pt.revJoint  = NULL; }
                }
                if (i == 0) {
                    if (b2Fixture* f = pt.body->GetFixtureList()) {
                        b2Filter flt = f->GetFilterData();
                        flt.maskBits |= CAT_TERRAIN;
                        f->SetFilterData(flt);
                    }
                }
                pt.broken = true;
                pt.fading = true;
                pt.life = 4.0f;
                {
                    int brokenKey = ((int)floorf(tr.rootX * 0.1f)) & 511;
                    mBrokenTreeBits[brokenKey >> 6] |= (1ULL << (brokenKey & 63));
                }
                // Mark attached upper tiers fading together so detached tops vanish cleanly (0x83269..0x832b2)
                for (int k = i + 1; k < tr.partCount; ++k) {
                    if (tr.parts[k].body && !tr.parts[k].fading) {
                        tr.parts[k].fading = true;
                        tr.parts[k].life = 4.0f;
                    }
                }
                if (mTreeCrashCooldown <= 0.0f) {
                    AudioEngine::PlaySFX(SFX_WOOD_CRACK);
                    mTreeCrashCooldown = 0.18f;
                }
            }
        }
        if (remainingBodies == 0) {
            ReleaseForestTree(t);
        }
    }

    // 2. For STAGE_FOREST: 100% original cluster step (0x14a1aa, 0x13f3bc, 0x75a60), strictly off-screen ahead
    if (mStageType == STAGE_FOREST && mTexTreeTrunk.GetWidth() > 0 && mTexTreeBranch.GetWidth() > 0) {
        if (mNextTreeSpawnX < 30.0f) mNextTreeSpawnX = 30.0f; // Exact vt[0xf4]
        if (mNextTreeSpawnX < carPos.x) {
            mNextTreeSpawnX = fmaxf(viewRight + 3.0f, carPos.x + 1.0f);
        }
        while (mNextTreeSpawnX <= viewRight + 3.0f) {
            float wx = mNextTreeSpawnX;
            float t = clampf((float)mTreeClusterIndex / 15.0f, 0.0f, 1.0f);
            float step = fmaxf(1.0f, (1.0f - t) + 1.75f
                               + 0.6f * cosf(wx * 1.7521f)
                               + 0.6f * sinf(wx * 2.157f)
                               + 0.75f * cosf(wx * 0.56f));
            float nextGap = step;
            int nextClusterCount = mTreeClusterCount + 1;
            int nextClusterIndex = mTreeClusterIndex;
            if (nextClusterCount > 5 * nextClusterIndex + 10) {
                nextClusterCount = 0;
                nextClusterIndex++;
                nextGap += 35.0f; // Exact 0x75a60
            }

            // Skip bridge span [wx - 2.0f, wx + 1.0f] (0x7571e..0x75776)
            float bs0 = 0.0f, bs1 = 0.0f;
            if (FindBridgeSpanInRange(wx - 2.0f, wx + 1.0f, &bs0, &bs1)) {
                mNextTreeSpawnX = wx + nextGap;
                mTreeClusterCount = nextClusterCount;
                mTreeClusterIndex = nextClusterIndex;
                continue;
            }

            int slot = -1;
            for (int s = 0; s < MAX_FOREST_TREES; ++s) {
                if (!mForestTrees[s].active) { slot = s; break; }
            }
            bool hasFreePhys = false;
            for (int ps = 0; ps < MAX_PHYS_TREES; ++ps) {
                if (!mTreePhysSlotUsed[ps]) { hasFreePhys = true; break; }
            }
            if (slot < 0 || !hasFreePhys) {
                // Avoid pop-in if pool is temporarily full while cursor enters visible screen
                if (wx <= viewRight + 0.5f) {
                    mNextTreeSpawnX = wx + nextGap;
                    mTreeClusterCount = nextClusterCount;
                    mTreeClusterIndex = nextClusterIndex;
                    continue;
                }
                break;
            }

            float rootY = fminf(GetHeightAtX(wx), fminf(GetHeightAtX(wx - 0.35f), GetHeightAtX(wx + 0.35f))) - 0.15f;
            ForestTree& tr = mForestTrees[slot];
            tr.active = true;
            tr.isBackground = false;
            tr.physSlot = -1;
            tr.chunkIndex = (int)floorf(wx / CHUNK_WIDTH_METERS);
            tr.rootX = wx;
            tr.rootY = rootY;
            tr.scale = 1.0f;
            tr.partCount = 2; // Option A: 2 physical bodies + 3 visual crown tiers
            tr.spawnOrdinal = mTreeSpawnCounter++;
            tr.packagesSpawned = false;

            float curY = rootY;
            for (int i = 0; i < 2; ++i) {
                ForestTreePart& p = tr.parts[i];
                p.body = NULL;
                p.revJoint = NULL;
                p.distJoint = NULL;
                p.broken = false;
                p.fading = false;
                p.life = 0.0f;
                p.boxHalfW = 0.225f;
                p.boxHalfH = 0.425f;
                if (i == 0) {
                    p.w = 1.45f * 1.4f;
                    p.h = 1.35f;
                    p.localStepY = 0.80f;
                } else {
                    p.w = fmaxf(0.85f, (1.45f - 0.20f) * 1.80f);
                    p.h = (0.95f - 0.05f) * 1.35f;
                    p.localStepY = 0.77f;
                }
                p.worldPos.Set(wx, curY + p.boxHalfH);
                p.prevPos = p.worldPos;
                p.angle = 0.0f;
                p.prevAngle = 0.0f;
                curY += p.localStepY;
            }
            for (int i = 2; i < MAX_TREE_PARTS; ++i) {
                tr.parts[i].body = NULL;
                tr.parts[i].revJoint = NULL;
                tr.parts[i].distJoint = NULL;
                tr.parts[i].broken = false;
                tr.parts[i].fading = false;
                tr.parts[i].life = 0.0f;
            }
            ActivateForestTreePhysics(slot);

            mNextTreeSpawnX = wx + nextGap;
            mTreeClusterCount = nextClusterCount;
            mTreeClusterIndex = nextClusterIndex;
        }
    }
}

void Terrain::SpawnPropsForChunk(int chunkIndex) {
    ClearPropsForChunk(chunkIndex);
    if (chunkIndex < 0 || mStgPropDefCount <= 0) return;

    float chunkStart = (float)chunkIndex * CHUNK_WIDTH_METERS;
    float chunkEnd = chunkStart + CHUNK_WIDTH_METERS;
    const float period = 120.0f;
    if (period <= 0.0f) return;

    int kMin = (int)floorf(chunkStart / period);
    int kMax = (int)floorf(chunkEnd / period);
    for (int k = kMin; k <= kMax; ++k) {
        for (int p = 0; p < mStgPropDefCount; ++p) {
            const StgPropDef& def = mStgPropDefs[p];
            float wx = (float)k * period + def.x;
            if (wx < chunkStart || wx >= chunkEnd || wx < 8.0f) continue;
            if (mStageConfig && mStageConfig->has_bridges == 1) {
                float bs0 = 0.0f, bs1 = 0.0f;
                if (FindBridgeSpanInRange(wx - 1.5f, wx + 1.5f, &bs0, &bs1)) continue;
            }

            int texSlot = RegisterPropTexture(def.texture, false);
            if (texSlot < 0) continue;

            for (int s = 0; s < STG_MAX_PROPS; ++s) {
                if (!mProps[s].active) {
                    float gh = (mStageConfig && mStageConfig->has_bridges == 1)
                        ? GetBridgeOrTerrainHeightAtX(wx)
                        : GetHeightAtX(wx);
                    mProps[s].active = true;
                    mProps[s].chunkIndex = chunkIndex;
                    mProps[s].x = wx;
                    mProps[s].width = def.width;
                    mProps[s].height = def.height;
                    mProps[s].angle = def.angle;
                    mProps[s].y = (def.onSurface ? (gh + def.height * 0.42f) : gh) + def.yOffset;
                    mProps[s].texSlot = texSlot;
                    break;
                }
            }
        }
    }
}

Terrain::~Terrain() {
    // 0. Destroy all active bridges, Forest/Xmas tree pool, Present pool & IceShard pool
    DestroyAllBridges();
    DestroyForestTreePool();
    DestroyPresentPool();
    DestroyIceShardPool();
    DestroyLoopPool();
    DestroyRooftopsPool();
    DestroyHauntedPool();
    DestroyNorthpolePool();
#ifndef HCR_HEADLESS_SNAPSHOT
    if (mStageType == STAGE_HAUNTED) {
        ParticleSystem::FreePumpkinTexture();
    }
#endif

    // 1. Destroy chunk pool bodies
    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        if (mChunks[i].fixture && mChunks[i].body) {
            mChunks[i].body->DestroyFixture(mChunks[i].fixture);
            mChunks[i].fixture = NULL;
        }
        if (mChunks[i].body) {
            mWorld->DestroyBody(mChunks[i].body);
            mChunks[i].body = NULL;
        }
        mChunks[i].active = false;
        mChunks[i].chunkIndex = -1;
    }

    // 2. Destroy rear wall body
    if (mRearWallBody) {
        mWorld->DestroyBody(mRearWallBody);
        mRearWallBody = NULL;
    }

    // 3. Clear deferred queue
    mQueueHead = 0;
    mQueueTail = 0;
    mQueueCount = 0;
    for (int i = 0; i < DEFERRED_QUEUE_CAPACITY; ++i) {
        mDestroyQueue[i] = NULL;
    }

    // 4. Destroy active item bodies
    for (int i = 0; i < mItemCount; ++i) {
        if (mItems[i].body) {
            mWorld->DestroyBody(mItems[i].body);
            mItems[i].body = NULL;
        }
    }
    // 5. Destroy pooled obstacle bodies
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        if (mObstacles[i].body && mWorld) {
            mWorld->DestroyBody(mObstacles[i].body);
            mObstacles[i].body = NULL;
            mObstacles[i].fixture = NULL;
        }
        mObstacles[i].active = false;
    }
}

b2Body* Terrain::SpawnItem(float x, float y, int type, bool createBody) {
    if (mItemCount >= MAX_COLLECTIBLES) return NULL;

    b2Body* b = NULL;
    if (createBody && mWorld) {
        b2BodyDef bd;
        bd.type = b2_staticBody;
        bd.position.Set(x, y);
        b = mWorld->CreateBody(&bd);

        b2CircleShape circle;
        circle.m_radius = (type >= 1000) ? 0.5f : 0.4f;

        b2FixtureDef fd;
        fd.shape = &circle;
        fd.isSensor = true;
        fd.filter.categoryBits = CAT_ITEM;
        fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER;
        fd.userData = (void*)(uintptr_t)type;

        b->CreateFixture(&fd);
        b->SetUserData(&mItems[mItemCount]);
    }

    mItems[mItemCount].x = x;
    mItems[mItemCount].y = y;
    mItems[mItemCount].type = type;
    mItems[mItemCount].body = b;
    mItems[mItemCount].collected = false;
    mItemCount++;

    return b;
}

void Terrain::CheckCollectibles(const b2Vec2& chassisPos, const b2Vec2& rearPos, const b2Vec2& frontPos, const b2Vec2& headPos, GameListener* listener) {
    for (int i = 0; i < mItemCount; ++i) {
        Collectible& it = mItems[i];
        if (it.collected || it.body != NULL) continue;
        float itemR = (it.type >= 1000) ? 0.62f : 0.62f;
        auto hitPoint = [&](const b2Vec2& p, float r) -> bool {
            float dx = it.x - p.x;
            float dy = it.y - p.y;
            float lim = r + itemR;
            return (dx * dx + dy * dy) <= (lim * lim);
        };
        if (hitPoint(chassisPos, 1.05f) || hitPoint(rearPos, 0.65f) || hitPoint(frontPos, 0.65f) || hitPoint(headPos, 0.45f)) {
            int val = it.type;
            it.collected = true;
            mItems[i] = mItems[mItemCount - 1];
            mItemCount--;
            if (i < mItemCount && mItems[i].body) {
                mItems[i].body->SetUserData(&mItems[i]);
            }
            i--;
            if (listener) {
                if (val >= 1000) listener->OnFuelCollected();
                else listener->OnCoinCollected(val);
            }
        }
    }
}

void Terrain::EnqueueDestroy(b2Body* body) {
    if (!body) return;
    if (mQueueCount >= DEFERRED_QUEUE_CAPACITY) return;

    for (int i = 0; i < mQueueCount; ++i) {
        int idx = (mQueueHead + i) % DEFERRED_QUEUE_CAPACITY;
        if (mDestroyQueue[idx] == body) return; // already queued
    }

    mDestroyQueue[mQueueTail] = body;
    mQueueTail = (mQueueTail + 1) % DEFERRED_QUEUE_CAPACITY;
    mQueueCount++;
}

void Terrain::ProcessDeferredDestroy(float carX) {
    // 1. Process deferred destruction ring buffer
    while (mQueueCount > 0) {
        b2Body* body = mDestroyQueue[mQueueHead];
        mQueueHead = (mQueueHead + 1) % DEFERRED_QUEUE_CAPACITY;
        mQueueCount--;

        if (body) {
            for (int i = 0; i < mItemCount; ++i) {
                if (mItems[i].body == body) {
                    mItems[i].body = NULL;
                    mItems[i].collected = true;
                    mItems[i] = mItems[mItemCount - 1];
                    mItemCount--;
                    if (i < mItemCount && mItems[i].body) {
                        mItems[i].body->SetUserData(&mItems[i]);
                    }
                    break;
                }
            }
            mWorld->DestroyBody(body);
        }
    }

    // 2. Despawn items behind carX - 40.0f
    float despawnX = carX - 40.0f;
    for (int i = 0; i < mItemCount; ++i) {
        if (mItems[i].x < despawnX) {
            if (mItems[i].body) {
                for (int q = 0; q < mQueueCount; ++q) {
                    int qIdx = (mQueueHead + q) % DEFERRED_QUEUE_CAPACITY;
                    if (mDestroyQueue[qIdx] == mItems[i].body) {
                        mDestroyQueue[qIdx] = NULL;
                    }
                }
                mWorld->DestroyBody(mItems[i].body);
                mItems[i].body = NULL;
            }
            mItems[i] = mItems[mItemCount - 1];
            mItemCount--;
            if (i < mItemCount && mItems[i].body) {
                mItems[i].body->SetUserData(&mItems[i]);
            }
            i--; // re-check swapped item
        }
    }
}

bool Terrain::HasCeiling() const {
    return (mStageConfig && mStageConfig->has_ceiling != 0);
}

float Terrain::GetStageFriction() const {
    if (mStageConfig) {
        return mStageConfig->friction;
    }
    int stageIdx = (mStageType >= 0 && mStageType < STAGE_COUNT) ? mStageType : STAGE_COUNTRYSIDE;
    if (stageIdx < Config::StageCount) {
        return Config::Stages[stageIdx].friction;
    }
    return Config::Stages[STAGE_COUNTRYSIDE].friction;
}

float Terrain::GetFrictionAtX(float x) const {
    for (int z = 0; z < mStgZoneCount; ++z) {
        const StgZoneDef& zd = mStgZones[z];
        float wx = x;
        if (zd.repeatPeriod > 0.0f) {
            wx = fmodf(x, zd.repeatPeriod);
            if (wx < 0.0f) wx += zd.repeatPeriod;
        }
        if (wx >= zd.startX && wx <= zd.endX) {
            if (strstr(zd.surfaceTex, "ice") != NULL || strstr(zd.groundTex, "ice") != NULL) {
                return 0.15f;
            }
        }
    }
    return GetStageFriction();
}

float Terrain::GetBeltSpeedForFixture(const b2Fixture* fix) const {
    if (!fix) return 5.5f;
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        if (mObstacles[i].active && mObstacles[i].type == OBST_BELT && mObstacles[i].fixture == fix) {
            return (fabsf(mObstacles[i].param0) > 0.01f) ? mObstacles[i].param0 : 5.5f;
        }
    }
    return 5.5f;
}

void Terrain::SetVehicleId(const char* vehicleId) {
    if (!vehicleId || !vehicleId[0]) return;
    const char* target = "assets/fuel-canister.png";
    if (strcmp(vehicleId, "onewheeler") == 0 || strcmp(vehicleId, "electric") == 0) {
        target = "assets/fuel-battery.png";
    }
    if (strcmp(mFuelTexPath, target) == 0 && mTexFuel.GetWidth() > 0) {
        return;
    }
    if (mTexFuel.LoadPNG(target)) {
        snprintf(mFuelTexPath, sizeof(mFuelTexPath), "%s", target);
    } else if (strcmp(mFuelTexPath, "assets/fuel-canister.png") != 0) {
        if (mTexFuel.LoadPNG("assets/fuel-canister.png")) {
            snprintf(mFuelTexPath, sizeof(mFuelTexPath), "%s", "assets/fuel-canister.png");
        }
    }
}

float Terrain::GetBridgeOrTerrainHeightAtX(float x) const {
    float bestY = GetHeightAtX(x);
    for (int b = 0; b < MAX_ACTIVE_BRIDGES; ++b) {
        const SuspensionBridge& br = mBridges[b];
        if (!br.active || x < br.startX || x > br.endX) continue;
        float span = br.endX - br.startX;
        if (span > 0.01f) {
            float t = (x - br.startX) / span;
            float by = (1.0f - t) * br.startY + t * br.endY;
            // Refine using closest active plank center if available
            float bestDist = 1e9f;
            for (int p = 0; p < br.plankCount; ++p) {
                if (br.planks[p]) {
                    float d = fabsf(br.planks[p]->GetPosition().x - x);
                    if (d < bestDist) {
                        bestDist = d;
                        by = br.planks[p]->GetPosition().y + BRIDGE_PLANK_HEIGHT * 0.5f;
                    }
                }
            }
            if (by > bestY) bestY = by;
        }
    }
    if (mStageType == STAGE_HAUNTED && x >= 45.0f) {
        EnsureHauntedCompsUpTo(x + 60.0f);
        for (int i = 0; i < mHauntedCompCount; ++i) {
            const CachedHauntedComp& hc = mHauntedComps[i];
            if (hc.subtype != 2) continue;
            if (x < hc.x0) break;
            if (x <= hc.x1 && hc.width > 0.01f) {
                float u = (x - hc.x0) / hc.width;
                float by = (1.0f - u) * (hc.y0 - 0.15f) + u * (hc.y1 - 0.15f);
                if (mActiveHauntedBridgeIdx == hc.index) {
                    float bestDist = 1e9f;
                    for (int p = 0; p < mHauntedBridgePlankCount; ++p) {
                        if (mHauntedBridgePlanks[p]) {
                            float d = fabsf(mHauntedBridgePlanks[p]->GetPosition().x - x);
                            if (d < bestDist) {
                                bestDist = d;
                                by = mHauntedBridgePlanks[p]->GetPosition().y + 0.25f;
                            }
                        }
                    }
                }
                if (by > bestY) bestY = by;
                break;
            }
        }
    }
    return bestY;
}

float Terrain::GetCoinMultiplier() const {
    if (mStageConfig) {
        return mStageConfig->coin_multiplier;
    }
    int stageIdx = (mStageType >= 0 && mStageType < STAGE_COUNT) ? mStageType : STAGE_COUNTRYSIDE;
    if (stageIdx < Config::StageCount) {
        return Config::Stages[stageIdx].coin_multiplier;
    }
    return Config::Stages[STAGE_COUNTRYSIDE].coin_multiplier;
}

void Terrain::EnsurePitsUpTo(float maxX) const {
    if (!mStageConfig || mStageConfig->has_mud_pools == 0) return;
    while (mPitCount < MAX_CACHED_PITS && mNextPitX <= maxX) {
        int i = mPitCount;
        float p0 = mNextPitX;
        float width = 20.0f + 5.0f * sinf((float)i * 2.172f); // 15..25m @ 0x6dbfd..0x6dc2d
        float p1 = p0 + width;
        float cumShift = (i == 0) ? 0.0f : (mPits[i - 1].cumShift + mPits[i - 1].width);
        // Exact 0x6e60a -> 0x706be: evaluate y0 with cumulative horizontal shift of all previous pits
        float y0 = GetRawHeightAtX(p0 - cumShift);
        mPits[i].p0 = p0;
        mPits[i].p1 = p1;
        mPits[i].width = width;
        mPits[i].y0 = y0;
        mPits[i].cumShift = cumShift;
        mPitCount++;
        float step = GetLiquidPitStep(mStageType, p0);
        if (step < 70.0f) step = 70.0f;
        mNextPitX = p0 + step;
    }
}

float Terrain::GetPoolSurfaceY(float x) const {
    if (!mStageConfig || mStageConfig->has_mud_pools == 0 || x < 110.0f) {
        return GetHeightAtX(x);
    }
    EnsurePitsUpTo(x);
    for (int i = 0; i < mPitCount; ++i) {
        if (x < mPits[i].p0) break;
        if (x <= mPits[i].p1) {
            return mPits[i].y0 - 0.12f; // Strictly horizontal water/lava/mud surface (y0 == y1)
        }
    }
    return GetHeightAtX(x);
}

// 1:1 mathematical reconstruction of Stage*::getHeightAtX(float) from libgame.so
float Terrain::GetRawHeightAtX(float x) const {
    float t = x * 1.5f + 10.0f;

    switch (mStageType) {
        case STAGE_DESERT: {
            double w1 = cos(sin((double)(t * 0.15243903f)) + (double)(t * 0.33333334f));
            float k1 = clampf(t * 0.0015f, 0.0f, 1.0f);
            double mod1 = cos((double)t + sin((double)(t * 0.175f)));
            double s = w1 * 0.35 + 0.30 * (double)k1 * mod1;

            double w2 = cos(sin((double)(t * 0.0515f)) + (double)(t * 0.11f));
            float k2 = clampf(t * 0.00075f, 0.0f, 1.0f);
            s += 2.5 * (double)k2 * w2;

            double w3 = sin(cos((double)(t * 0.0151f)) + (double)(t * 0.132f));
            float k3 = clampf(t * 0.00275f, 0.0f, 1.0f);
            s += 3.5 * (double)k3 * w3;

            double w4 = sin(cos((double)(t * 0.015590895f)) + (double)(t * 0.03333334f));
            float k4 = clampf(t * 0.00175f, 0.0f, 1.0f);
            s += 2.5 * (double)k4 * w4;

            float amp = 0.5f + clampf(t * 0.0005f, 0.0f, 1.5f);
            return (float)((s - 1.0) * (double)amp);
        }

        case STAGE_ARCTIC: {
            float ta = t;
            if (ta > 2190.0f) ta = (ta - 2190.0f) * 0.875f + 2190.0f;
            double w1 = 2.0 * cos((double)(ta * 0.10f));
            float k1 = clampf(ta * 0.0015f, 0.0f, 1.0f);
            double mod1 = cos((double)ta + sin((double)(ta * 0.3215f)));
            double s = w1 + 0.10 * (double)k1 * mod1;

            double w2 = cos(sin((double)(ta * 0.165f)) + (double)(ta * 0.180f));
            float k2 = clampf(ta * 0.00145f, 0.0f, 1.0f);
            s += 1.5 * (double)k2 * w2;

            double w3 = cos(sin((double)(ta * 0.115f)) + (double)(ta * 0.0952f));
            float k3 = clampf(ta * 0.00275f, 0.0f, 1.0f);
            s += 1.75 * (double)k3 * w3;

            double w4 = sin(cos((double)(ta * 0.03111388f)) + (double)(ta * 0.09090909f));
            s += 4.0 * (double)k2 * w4;

            float amp = 0.5f + clampf(ta * 0.000625f, 0.0f, 2.5f);
            return (float)s * amp;
        }

        case STAGE_MOON: {
            double w1 = 2.0 * cos((double)(t * 0.125f));
            float k1 = clampf(t * 0.0015f, 0.0f, 1.0f);
            double mod1 = cos((double)t + sin((double)(t * 0.25f + 1.0f)));
            double s = w1 + 0.20 * (double)k1 * mod1;

            double w2 = cos(sin((double)(t * 0.45f)) + (double)(t * 0.14f));
            float k2 = clampf(t * 0.00075f, 0.0f, 2.0f);
            s += 2.0 * (double)k2 * w2;

            double w3 = cos(sin((double)(t * 0.095f)) + (double)(t * 0.0752f));
            float k3 = clampf(t * 0.00275f, 0.0f, 1.0f);
            s += 2.0 * (double)k3 * w3;

            double w4 = sin(cos((double)(t * 0.04730369f)) + (double)(t * 0.03333334f));
            float k4 = clampf(t * 0.00275f, 0.0f, 2.0f);
            s += 4.0 * (double)k4 * w4;

            float amp = 0.5f + clampf(t * 0.00066667f, 0.0f, 1.5f);
            return (float)((s - 1.0) * (double)amp);
        }

        case STAGE_HIGHWAY: {
            double sx = (double)x + 3.0;
            double v2 = cos(((sx * 6.7) / 80.0 + 3.141592653589793) * 4.0);
            double v4 = cos((sx * 6.7) / 73.0 + 3.141592653589793) * 1.6;
            double v6 = cos(0.5 * ((sx * 6.7) / 57.0 + 3.141592653589793));
            double v8 = v6 * 1.6 * clampd((2.5 * sx) / 300.0, 0.0, 1.0);
            double v9 = v2 * 0.5 + v4 + v8;
            double v11 = cos(((sx * 6.7) / 78.0 + 3.141592653589793) / 3.0);
            double v13 = 1.6 * v11 * clampd((2.5 * sx) / 600.0, 0.0, 1.0);
            double v14 = cos(((sx * 6.7) / 57.0 + 3.141592653589793) / 7.0);
            double v16 = v14 * 2.6 * clampd((2.5 * sx) / 1200.0, 0.0, 1.0);
            double v18 = cos(((sx * 6.7) / 86.0 + 3.141592653589793) * 0.25);
            double v20 = v18 * 1.35 * clampd((2.5 * sx) / 1400.0, 0.0, 1.0);
            double v21 = v9 + v13 + v16 + v20;
            double v23 = sin(((sx * 6.7) / 67.0 + 3.141592653589793) * 0.25);
            double v25 = v23 * 1.25 * clampd((2.5 * sx) / 1500.0, 0.0, 1.0);
            double sum = v21 + v25;
            double v27 = pow(sin((2.5 * sx) / 225.0) * 0.5 + 0.5, 8.0);
            double v29 = clampd(v27, 0.0, 1.0) * (0.05 * sum - sum);
            return (float)((clampd((2.5 * sx) / 1350.0, 0.0, 2.25) + 1.35) * (v29 + sum));
        }

        case STAGE_CAVE: {
            double tc = (double)x * 1.5 + 10.0;
            double v3 = cos(tc / 7.21 + sin(tc / 17.0));
            double v5 = (sin(tc / 185.0) + 1.5) * v3;
            double v9 = cos(sin(tc * 0.1265) + tc) * 0.2 * sin(tc / 200.0);
            double v10 = clampd((double)x / 100.0, 0.0, 1.0) * v9;
            double v13 = cos(tc / 7.651 + sin(tc / 25.521));
            double v14 = (v13 + v13) * clampd((double)x / 900.0, 0.0, 1.0);
            double v17 = cos(tc / 11.518 + sin(tc / 15.412));
            double v18 = (v17 + v17) * clampd((double)x / 1900.0, 0.0, 1.0);
            double v19 = v18 + v14 + v10 + v5;
            double v22 = sin(tc / 35.0 + cos(tc / 42.14));
            double v23 = v22 * 5.0 * clampd((double)x / 2500.0, 0.0, 1.0);
            double base = v23 - 1.0 + v19;
            double v25 = clampd(pow(sin((double)x / 95.0) * 0.5 + 0.5, 8.0), 0.0, 1.0);
            double v29 = v25 * (base * 0.05 - base) + base;
            return (float)((clampd(tc / 1200.0, 0.0, 2.5) + 0.75) * v29); // 1:1 0x148b25 clamp 2.5
        }

        case STAGE_MARS: {
            double tm = (double)x * 1.75 + 10.0;
            double v3 = cos(tm / 9.21 + sin(tm / 67.0));
            double v5 = (sin(tm / 185.0) + 1.95) * v3;
            double v9 = cos(sin(tm * 0.1265) + tm) * 0.2 * sin(tm / 200.0);
            double v10 = clampd((double)x / 100.0, 0.0, 1.0) * v9;
            double v13 = cos(tm / 8.651 + sin(tm / 33.521));
            double v14 = v13 * 1.8 * clampd((double)x / 900.0, 0.0, 1.0);
            double v17 = cos(tm / 13.518 + sin(tm / 22.412));
            double v18 = v17 * 2.2 * clampd((double)x / 1900.0, 0.0, 1.0);
            double v19 = v18 + v14 + v10 + v5;
            double v22 = sin(tm / 42.5 + cos(tm / 64.14));
            double v23 = v22 * 5.0 * clampd((double)x / 2500.0, 0.0, 1.0);
            double base = v23 - 1.0 + v19;
            double v25 = clampd(pow(sin((double)x / 65.0) * 0.5 + 0.5, 8.0), 0.0, 1.0);
            double v29 = v25 * (base * 0.05 - base) + base;
            return (float)((clampd(tm / 1200.0, 0.0, 2.5) + 0.75) * v29);
        }

        case STAGE_FOREST: {
            double tf = (double)t;
            double v2 = 2.0 * cos(tf / 10.0);
            double v3 = tf * 0.215;
            double v6 = sin(tf + sin(v3)) * 0.2 * clampd(tf * 0.0015, 0.0, 1.0);
            double v9 = cos(tf * 0.25 + sin(tf * 0.515));
            double v10 = v9 * 0.25 * clampd(tf * 0.0015, 0.0, 1.0);
            double v13 = tf * 0.16 + sin(tf * 0.1515) + 2.411;
            double v15 = 2.0 * cos(v13) * clampd(tf * 0.00075, 0.0, 1.0);
            double v18 = tf * 0.0952 + sin(v3) + 5.6;
            double v20 = 2.0 * cos(v18) * clampd(tf * 0.00275, 0.0, 1.0);
            double v24 = sin(tf * 0.03125 + cos(tf / 31.14));
            double v25 = v24 * 4.0 * clampd(tf * 0.00075, 0.0, 1.0);
            double h = (clampd(tf / 2000.0, 0.0, 1.5) + 0.5) * (v2 + v6 + v10 + v15 + v20 + v25 - 1.0);
            return (float)h;
        }

        case STAGE_MOUNTAIN: {
            double tm = (double)t;
            double v3 = 2.0 * cos(tm / 6.41);
            double v7 = sin(sin(tm * 0.415) + tm) * 0.2 * clampd(tm * 0.0015, 0.0, 1.0);
            double v10 = cos(tm * 0.655 + sin(tm * 0.215));
            double v11 = v10 * 0.25 * clampd(tm * 0.0015, 0.0, 1.0);
            double v14 = tm * 0.16 + sin(tm * 0.3515) + 2.411;
            double v16 = 2.0 * cos(v14) * clampd(tm * 0.00075, 0.0, 1.0);
            double v20 = tm * 0.1952 + sin(tm * 1.215) + 5.6;
            double v22 = 2.0 * cos(v20) * clampd(tm * 0.00275, 0.0, 1.0);
            double sum = v3 + v7 + v11 + v16 + v22 + tm / 3.0;
            double h = sum * (0.2 + clampd(tm / 4000.0, 0.0, 1.8)); // 1:1 0x14676d clamp 1.8
            return (float)h;
        }

        case STAGE_MUDPOOL: {
            double tm = (double)t;
            double v2 = 2.0 * cos(tm / 10.0);
            double v3 = tm * 0.25;
            double v6 = cos(tm + sin(v3)) * 0.2 * clampd(tm * 0.0013, 0.0, 1.0);
            double v8 = cos(tm * 0.17 + sin(v3));
            double v10 = 2.0 * v8 * clampd(tm * 0.00035, 0.0, 1.0);
            double v13 = cos(tm * 0.0952 + sin(tm * 0.15));
            double v15 = 2.0 * v13 * clampd(tm * 0.00125, 0.0, 1.0);
            double v19 = sin(tm / 30.0 + cos(tm / 32.14));
            double v21 = v19 * 4.0 * clampd(tm * 0.0007, 0.0, 1.0);
            double h = (clampd(tm / 2000.0, 0.0, 1.5) + 0.5) * (v2 + v6 + v10 + v15 + v21 - 1.0);
            return (float)h;
        }

        case STAGE_XMAS: {
            float s = cosf(x / 37.0f + 1.13f) * clampf((x - 1000.0f) * 0.0073f, 0.0f, 5.0f);
            s += cosf(x / 43.0f + sinf(x * 0.023f)) * clampf((x - 1500.0f) * 0.0081f, 0.0f, 5.5f);
            s += (float)cos((double)(x / 29.0f + 0.53f) + sin((double)x * 0.21)) * clampf(x * 0.0051f, 0.0f, 3.0f);
            s += cosf(x / 31.0f + 0.91f) * clampf(x * 0.0063f, 0.0f, 3.5f);
            s *= clampf((x - 1000.0f) / 1000.0f, 1.0f, 2.0f);
            s += cosf(x / 11.0f) * 1.2f;
            s += cosf(x / 13.0f + sinf(x / 5.0f)) * 1.5f;
            s += cosf(x / 17.0f + sinf(x / 3.0f)) * clampf(x * 0.01f, 0.0f, 2.0f);
            s += cosf(x / 23.0f) * clampf(x * 0.005f, 0.0f, 2.5f);
            s *= (clampf(x / 2000.0f, 0.0f, 0.6f) + 0.4f);
            s += cosf(x + sinf(x * 0.25f)) * 0.2f;
            return s;
        }

        case STAGE_ALIENPLANET: {
            float tx = x + 3.0f;
            float u = tx * 22.7f;
            float v = tx * 2.5f;
            const float pi = 3.1415901f;
            float base = 0.5f * cosf((u / 80.0f + pi) * 0.45f);
            base += 1.6f * cosf((u / 73.0f + pi) * 0.81f);
            base += 1.6f * cosf((u / 57.0f + pi) / 2.126f) * clampf(v / 300.0f, 0.0f, 1.0f);
            base += 1.6f * cosf((u / 78.0f + pi) / 2.895f) * clampf(v / 600.0f, 0.0f, 1.0f);
            base += 2.6f * cosf((u / 57.0f + pi) / 4.721f) * clampf(v / 1200.0f, 0.0f, 1.0f);
            base += 1.35f * cosf((u / 86.0f + pi) / 4.791f) * clampf(v / 1400.0f, 0.0f, 1.0f);
            base += 1.25f * sinf((u / 67.0f + pi) / 3.971f) * clampf(v / 1500.0f, 0.0f, 1.0f);
            float alt = 0.5f * cosf((u / 95.1f + pi) * 0.35f);
            alt += 1.6f * cosf((u / 33.0f + pi) * 0.51f);
            alt += 1.6f * cosf((u / 87.0f + pi) / 3.126f) * clampf(v / 300.0f, 0.0f, 1.0f);
            alt += 1.6f * cosf((u / 84.2f + pi) / 1.895f) * clampf(v / 600.0f, 0.0f, 1.0f);
            alt += 2.6f * cosf((u / 77.7f + pi) / 5.721f) * clampf(v / 1200.0f, 0.0f, 1.0f);
            alt += 1.35f * cosf((u / 84.35f + pi) / 4.791f) * clampf(v / 1400.0f, 0.0f, 1.0f);
            alt += 1.25f * sinf((u / 96.7f + pi) / 3.971f) * clampf(v / 1500.0f, 0.0f, 1.0f);
            float m = sinf(v / 100.0f) * 0.5f + 0.5f;
            float s = base + m * (alt - base);
            return s * (clampf(v / 2050.0f, 0.0f, 2.25f) + 0.95f);
        }

        case STAGE_ARCTICCAVE: {
            float tx = 1.5f * x + 10.0f;
            if (tx > 1569.0f) tx = 1569.0f + (tx - 1569.0f) * 0.875f;
            float amp = fabsf((float)sin((double)x * 0.2 + (double)(cosf(x * 0.016f) * 10.0f)) * clampf(x / 1000.0f, 0.5f, 2.0f));
            float s = cosf(tx / 7.21f + sinf(tx / 17.0f)) * (sinf(tx / 185.0f) + 1.5f);
            s += 0.25f * cosf(tx + sinf(tx * 0.1565f)) * sinf(tx / 200.0f) * clampf(x / 100.0f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx / 8.651f + sinf(tx / 28.521f)) * clampf(x / 900.0f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx / 13.518f + sinf(tx / 14.412f)) * clampf(x / 1900.0f, 0.0f, 1.0f);
            s += 5.0f * sinf(tx / 37.0f + cosf(tx / 62.14f)) * clampf(x / 2500.0f, 0.0f, 1.0f) - 1.0f;
            s += amp;
            float p = clampf(powf(0.5f * sinf(x / 95.0f) + 0.5f, 8.0f), 0.0f, 1.0f);
            s = s + p * (0.05f * s - s);
            return s * (clampf(tx / 1200.0f, 0.0f, 2.5f) + 0.75f);
        }

        case STAGE_VOLCANO: {
            float tx = 1.5f * x + 10.0f;
            float amp = clampf(tx / 4000.0f, 0.0f, 1.8f);
            float s = 2.0f * cosf(tx / 6.41f);
            s += 0.2f * sinf(tx + sinf(tx * 0.415f)) * clampf(tx * 0.0015f, 0.0f, 1.0f);
            s += 0.25f * cosf(tx * 0.855f + sinf(tx * 0.215f)) * clampf(tx * 0.0015f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx * 0.30f + sinf(tx * 0.3515f) + 2.411f) * clampf(tx * 0.00075f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx * 0.2052f + sinf(tx * 1.215f) + 5.6f) * clampf(tx * 0.00275f, 0.0f, 0.1f);
            s += tx / 6.0f;
            return s * (0.2f + amp);
        }

        case STAGE_BEACH: {
            float tx = 1.3f * x + 10.0f;
            float s = 0.35f * cosf(tx * 0.25f + sinf(tx / 7.56f));
            s += 0.7f * 0.3f * cosf(tx + sinf(tx * 0.095f)) * clampf(tx * 0.0015f, 0.0f, 1.0f);
            s += 2.5f * 0.3f * cosf(tx * 0.11f + sinf(tx * 0.0315f)) * clampf(tx * 0.00075f, 0.0f, 1.0f);
            s += 3.5f * sinf(tx * 0.102f + cosf(tx * 0.0101f)) * clampf(tx * 0.00275f, 0.0f, 1.0f);
            s += 2.5f * sinf(tx / 50.0f + cosf(tx / 84.14f)) * clampf(tx * 0.00175f, 0.0f, 1.0f) - 1.0f;
            float k = clampf(tx * 0.001f, 0.0f, 1.0f);
            s += (10.0f * sinf(tx / 100.0f) * 2.5f + tx / 15.0f) * k;
            return s * (clampf(tx / 2000.0f, 0.0f, 1.5f) + 0.5f);
        }

        case STAGE_ROLLERCOASTER: {
            float a = clampf(sinf(x * 0.08f), 0.0f, 1.0f);
            float b = sinf(x * 0.03f);
            float s = clampf(x * 0.04f, 0.0f, 30.0f) * a * a;
            s += clampf(x * 0.08f, 0.0f, 30.0f) * b * b;
            float d = (x > 1000.0f) ? (x - 1000.0f) : 0.0f;
            s += (d * 0.1f) * sinf(d * 0.01f) + x / 10.0f;
            return s;
        }

        case STAGE_NIGHT: {
            float tx = x + 3.0f;
            float u = tx * 6.7f;
            float v = tx * 2.5f;
            const float pi = 3.1415901f;
            float s = cosf((u / 60.0f + pi) * 4.0f);
            s += 2.6f * cosf(u / 53.0f + pi);
            s += 2.2f * cosf((u / 37.0f + pi) * 0.5f) * clampf(v / 300.0f, 0.0f, 1.0f);
            s += 2.8f * cosf((u / 98.0f + pi) / 3.0f) * clampf(v / 600.0f, 0.0f, 1.0f);
            s += 2.6f * cosf((u / 87.0f + pi) / 7.0f) * clampf(v / 1200.0f, 0.0f, 1.0f);
            s += 2.35f * cosf((u / 56.0f + pi) * 0.25f) * clampf(v / 1400.0f, 0.0f, 1.0f);
            s += 3.25f * sinf((u / 27.0f + pi) * 0.25f) * clampf(v / 2000.0f, 0.0f, 1.0f);
            s += 6.25f * sinf((u / 110.0f + pi) * 0.25f) * clampf((tx - 2000.0f) / 2000.0f, 0.0f, 2.0f);
            s += 4.25f * sinf((u / 73.0f + pi) * 0.25f) * clampf((tx - 1500.0f) / 1500.0f, 0.0f, 4.0f);
            s += 5.25f * sinf((u / 62.0f + pi) * 0.25f) * clampf((tx - 4000.0f) / 1000.0f, 0.0f, 4.0f);
            float p = clampf(powf(0.5f * sinf(v / 225.0f) + 0.5f, 8.0f), 0.0f, 1.0f);
            s = s + p * (1.5f * s - s);
            s *= (clampf(v / 1350.0f, 0.0f, 2.25f) + 1.35f);
            s *= clampf(v / 500.0f, 0.0f, 1.0f);
            return s * 0.4f + u / 90.0f;
        }

        case STAGE_ROOFTOPS:
            return 0.0f;

        case STAGE_HAUNTED: {
            float tx = 1.3f * x + 10.0f;
            float sw = fabsf(sinf(x / 400.0f));
            float s = 2.0f * cosf(tx / 10.0f);
            s += 0.15f * cosf(tx + sinf(tx * 0.24f)) * clampf(tx * 0.0012f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx * 0.21f + sinf(tx * 0.15f)) * clampf(tx * 0.0008f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx * 0.11f + sinf(tx * 0.19f)) * clampf(tx * 0.00245f, 0.0f, 1.0f);
            s += 4.0f * sinf(tx / 26.0f + cosf(tx / 28.14f)) * clampf(tx * 0.00059f, 0.0f, 1.2f) - 1.0f;
            s *= (clampf(tx / 2000.0f, 0.0f, 1.5f) + 0.4f);
            s += 1.5f * sw * (sinf(tx * 0.25f) * cosf(tx / 9.0f) + cosf(tx * 0.25f));
            s += 60.0f * sinf(tx / 200.0f) * clampf(tx / 1500.0f, 0.0f, 1.0f);
            return s;
        }

        case STAGE_NORTHPOLE: {
            float tx = 1.3f * x + 10.0f;
            float sw = fabsf(sinf(x / 800.0f));
            float s = 2.0f * cosf(tx / 10.0f);
            s += 2.0f * cosf(tx * 0.01f + sinf(tx * 0.15f)) * clampf(tx * 0.0008f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx * 0.11f + sinf(tx * 0.09f)) * clampf(tx * 0.00045f, 0.0f, 1.0f);
            s += 2.0f * cosf(tx * 0.10f) * clampf(tx * 0.00145f, 0.0f, 1.0f) * clampf(500.0f / tx, 0.0f, 1.0f);
            s += 3.0f * sinf(tx / 26.0f + cosf(tx / 28.14f)) * clampf(tx * 0.00059f, 0.0f, 1.2f) - 1.0f;
            s *= (clampf(tx / 2000.0f, 0.0f, 1.5f) + 0.4f);
            if (tx > 2000.0f) {
                s += 1.2f * cosf(tx * 0.2f + sinf(tx * 0.24f)) * clampf((tx - 2000.0f) * 0.045f, 0.0f, 1.0f);
            }
            s += 0.5f * sw * cosf(tx * 0.25f);
            s += 65.0f * sinf(tx / 330.0f) * clampf(tx / 1700.0f, 0.0f, 1.0f);
            return s;
        }

        case STAGE_COUNTRYSIDE:
        default: {
            double w1 = 2.0 * cos((double)(t * 0.10f));
            float k1 = clampf(t * 0.0015f, 0.0f, 1.0f);
            double mod1 = cos((double)t + sin((double)(t * 0.25f)));
            double s = w1 + 0.20 * (double)k1 * mod1;

            double w2 = cos(sin((double)(t * 0.25f)) + (double)(t * 0.17f));
            float k2 = clampf(t * 0.00075f, 0.0f, 1.0f);
            s += 2.0 * (double)k2 * w2;

            double w3 = cos(sin((double)(t * 0.15f)) + (double)(t * 0.0952f));
            float k3 = clampf(t * 0.00275f, 0.0f, 1.0f);
            s += 2.0 * (double)k3 * w3;

            double w4 = sin(cos((double)(t * 0.03111388f)) + (double)(t * 0.03333334f));
            s += -1.0 + 4.0 * (double)k2 * w4;

            float amp = 0.5f + clampf(t * 0.0005f, 0.0f, 1.5f);
            return (float)(s * (double)amp);
        }
    }
}

float Terrain::GetHeightAtX(float x) const {
    double h = 0.0;
    if (mStageConfig && mStageConfig->has_mud_pools != 0) {
        // 1:1 libgame_x86.so horizontal Pit basins (0x6e66c..0x6e687, 0x6e099..0x6e0d4, 0x6ed03..0x6ed10, 0x706be..0x707b9)
        if (x >= 110.0f) {
            EnsurePitsUpTo(x);
        }
        float xShift = 0.0f;
        bool inPit = false;
        for (int i = 0; i < mPitCount; ++i) {
            const CachedPitDef& pd = mPits[i];
            if (x < pd.p0) break;
            if (x <= pd.p1) {
                double depth = (mStageType == STAGE_MUDPOOL) ? 2.0 : ((mStageType == STAGE_VOLCANO) ? 1.5 : 1.0);
                h = ApplySpanLiquidBasinDip(x, pd.p0, pd.p1, (double)pd.y0, depth);
                inPit = true;
                break;
            }
            xShift += pd.width;
        }
        if (!inPit) {
            h = (double)GetRawHeightAtX(x - xShift);
        }
    } else if (mStageType == STAGE_ROLLERCOASTER) {
        // 1:1 libgame_x86.so LoopBlock flat pads + cumulative -L xShift (0x6e2a1..0x6e2af, 0x6ed03..0x6ed10)
        if (x >= 260.0f) {
            EnsureLoopsUpTo(x);
        }
        float xShift = 0.0f;
        bool inLoop = false;
        for (int i = 0; i < mLoopCount; ++i) {
            const CachedLoopDef& ld = mLoops[i];
            if (x < ld.x0) break;
            if (x <= ld.x1) {
                h = (double)ld.y0;
                inLoop = true;
                break;
            }
            xShift += ld.length;
        }
        if (!inLoop) {
            h = (double)GetRawHeightAtX(x - xShift);
        }
    } else if (mStageType == STAGE_ROOFTOPS) {
        EnsureBuildingsUpTo(x + 60.0f);
        if (mBuildingCount <= 0) return 0.0f;
        for (int i = 0; i < mBuildingCount; ++i) {
            const CachedBuildingDef& b = mBuildings[i];
            if (x < b.x0) {
                if (i == 0) return (double)b.roofY;
                const CachedBuildingDef& prev = mBuildings[i - 1];
                float span = b.x0 - prev.x1;
                if (span > 0.01f) {
                    float t = (x - prev.x1) / span;
                    return (double)(prev.roofY + (b.roofY - prev.roofY) * t);
                }
                return (double)prev.roofY;
            }
            if (x <= b.x1) {
                return (double)b.roofY;
            }
        }
        return (double)mBuildings[mBuildingCount - 1].roofY;
    } else if (mStageType == STAGE_HAUNTED) {
        // 1:1 GameComponentProvider::getHeightAtX @ 0x6e2b9..0x6e327 + cumShift @ 0x6ed03..0x6ed10:
        // Subtypes 0 & 1 are strictly flat horizontal plateaus at frozen y0; subtype 2 dips -30*sin(PI*u) (k=1.0f).
        if (x < 45.0f) {
            return GetRawHeightAtX(x);
        }
        EnsureHauntedCompsUpTo(x + 60.0f);
        float shiftedX = x;
        for (int i = 0; i < mHauntedCompCount; ++i) {
            const CachedHauntedComp& hc = mHauntedComps[i];
            if (x < hc.x0) {
                break;
            }
            if (x <= hc.x1 && hc.width > 0.01f) {
                if (hc.subtype == 2) {
                    float u = (x - hc.x0) / hc.width;
                    return hc.y0 - 30.0f * sinf(3.14159265f * u);
                }
                return hc.y0;
            }
            shiftedX = x - (hc.cumShiftBefore + hc.width);
        }
        return GetRawHeightAtX(shiftedX);
    } else if (mStageType == STAGE_NORTHPOLE) {
        // 1:1 cumShift + permanent cumYShift (-10.0m after subtype 2 Village @ 0x707fd, 0x70874..0x708b0, 0xbad20)
        if (x < 45.0f) {
            return GetRawHeightAtX(x);
        }
        EnsureNorthpoleCompsUpTo(x + 60.0f);
        float shiftedX = x;
        float yShift = 0.0f;
        for (int i = 0; i < mNpCompCount; ++i) {
            const CachedNorthpoleComp& nc = mNpComps[i];
            if (x < nc.x0) break;
            if (x <= nc.x1) {
                if (nc.subtype == 0) return nc.y0;
                if (nc.subtype == 2) {
                    // Snow cliff extends flush to first building left wall (+0.15m overlap -> ZERO sky gap!),
                    // then drops permanently -10.0m underneath all houses and through exit x1 (no pit wall!)
                    float firstBldgX = nc.x0 + 5.5f;
                    if (x < firstBldgX + 0.15f) {
                        return nc.y0;
                    }
                    return nc.y0 - 10.0f;
                }
                return GetRawHeightAtX(x - nc.cumShiftBefore) + nc.cumYShiftBefore;
            }
            shiftedX = x - (nc.cumShiftBefore + ((nc.subtype == 0 || nc.subtype == 2) ? nc.width : 0.0f));
            yShift = nc.cumYShiftBefore + ((nc.subtype == 2) ? -10.0f : 0.0f);
        }
        return GetRawHeightAtX(shiftedX) + yShift;
    } else {
        h = (double)GetRawHeightAtX(x);
    }
    if (mStageConfig && mStageConfig->has_bridges == 1 && x >= 120.0f) {
        float s0 = 0.0f, s1 = 0.0f;
        if (FindBridgeSpanAt(x, &s0, &s1)) {
            double y0 = (double)GetRawHeightAtX(s0);
            double y1 = (double)GetRawHeightAtX(s1);
            h = ApplySpanChasmDip(x, s0, s1, h, y0, y1);
        }
    }
    return (float)h;
}

float Terrain::GetCeilingHeightAtX(float x) const {
    float floorY = GetRawHeightAtX(x);
    if (mStageType == STAGE_CAVE || mStageType == STAGE_MARS || mStageType == STAGE_ARCTICCAVE) {
        // 1:1 StageCave (0x14843c), StageMars (0x147292) & StageArcticCave (0x146a38) ceiling clearance
        float distFactor = powf(clampf(fabsf(x) / 50.0f, 0.0f, 1.0f), 0.15f);
        float caveWave = (cosf(x / 12.21f) + 1.0f) * 0.175f
                       + (cosf(sinf(x * 0.421f) + x * 0.0952f) + 1.0f) * 0.25f
                       + (cosf(sinf(x * 0.751f) + x * 0.127f) + 1.0f) * (1.0f - clampf(x / 1700.0f, 0.0f, 0.75f))
                       + (cosf(sinf(x * 0.21f) + x * 0.1952f) + 1.0f) * (1.0f - clampf(x / 1900.0f, 0.0f, 0.85f))
                       + (sinf(x / 25.0f + cosf(x / 19.14f)) + 1.0f) * 0.75f * (1.0f - clampf(x / 1000.0f, 0.0f, 1.0f));
        float openSkyLift = (mStageType == STAGE_MARS) ? clampf(sinf(x / 100.0f) * 50.0f, 0.0f, 50.0f) : 0.0f;
        float baseClear = (mStageType == STAGE_ARCTICCAVE) ? 4.0f : 3.0f;
        float rawClearance = baseClear + caveWave + openSkyLift;
        float clearance = (rawClearance - 50.0f) * distFactor + 50.0f;
        return floorY + clearance;
    }
    float offset = (mStageConfig && mStageConfig->ceiling_offset > 0.0f) ? mStageConfig->ceiling_offset : 6.5f;
    return floorY + offset;
}

void Terrain::InitBridgePool() {
    for (int i = 0; i < MAX_ACTIVE_BRIDGES; ++i) {
        mBridges[i].active = false;
        mBridges[i].chunkIndex = -1;
        mBridges[i].startX = 0.0f;
        mBridges[i].endX = 0.0f;
        mBridges[i].plankCount = 0;
        for (int p = 0; p < MAX_BRIDGE_PLANKS; ++p) {
            mBridges[i].planks[p] = NULL;
        }
        for (int j = 0; j <= MAX_BRIDGE_PLANKS; ++j) {
            mBridges[i].joints[j] = NULL;
        }
    }
}

int Terrain::GetActiveBridgeCount() const {
    int count = 0;
    for (int i = 0; i < MAX_ACTIVE_BRIDGES; ++i) {
        if (mBridges[i].active) count++;
    }
    return count;
}

void Terrain::DestroyBridge(int bridgeIdx) {
    if (bridgeIdx < 0 || bridgeIdx >= MAX_ACTIVE_BRIDGES) return;
    SuspensionBridge& b = mBridges[bridgeIdx];
    if (!b.active) return;

    for (int j = 0; j <= b.plankCount; ++j) {
        if (b.joints[j]) {
            mWorld->DestroyJoint(b.joints[j]);
            b.joints[j] = NULL;
        }
    }
    for (int p = 0; p < b.plankCount; ++p) {
        if (b.planks[p]) {
            mWorld->DestroyBody(b.planks[p]);
            b.planks[p] = NULL;
        }
    }

    b.active = false;
    b.chunkIndex = -1;
    b.plankCount = 0;
}

void Terrain::DestroyBridgeForChunk(int chunkIndex) {
    for (int i = 0; i < MAX_ACTIVE_BRIDGES; ++i) {
        if (mBridges[i].active && mBridges[i].chunkIndex == chunkIndex) {
            DestroyBridge(i);
        }
    }
}

void Terrain::DestroyAllBridges() {
    for (int i = 0; i < MAX_ACTIVE_BRIDGES; ++i) {
        DestroyBridge(i);
    }
}

bool Terrain::CreateBridge(int chunkIndex, float startX, float endX, float startY, float endY, b2Body* anchorBody) {
    if (!anchorBody) return false;

    int slot = -1;
    for (int i = 0; i < MAX_ACTIVE_BRIDGES; ++i) {
        if (!mBridges[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return false;

    SuspensionBridge& b = mBridges[slot];
    b.active = true;
    b.chunkIndex = chunkIndex;
    b.startX = startX;
    b.endX = endX;
    b.startY = startY;
    b.endY = endY;
    b.plankCount = 8; // 8 planks across 12m (plankW=1.5m): stiffer solver convergence + saves 2 Box2D bodies/bridge

    float dx = endX - startX;
    float dy = endY - startY;
    float spanLen = sqrtf(dx * dx + dy * dy);
    float slopeAngle = atan2f(dy, dx);
    float plankW = spanLen / (float)b.plankCount;
    b.plankWidth = plankW;

    // Shift plank centers along the plank local normal (-sin, cos) so every revolute joint
    // sits dead-center on the top edge of BOTH adjacent sloped planks (fixes crooked bridges)
    float halfH = BRIDGE_PLANK_HEIGHT * 0.5f;
    float normX = -sinf(slopeAngle);
    float normY =  cosf(slopeAngle);

    b2PolygonShape plankBox;
    plankBox.SetAsBox(plankW * 0.5f, halfH);

    b2FixtureDef pfd;
    pfd.shape = &plankBox;
    pfd.density = 1.0f;
    pfd.friction = 0.50f;
    pfd.restitution = 0.0f;
    pfd.filter.categoryBits = CAT_TERRAIN;
    pfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;

    for (int i = 0; i < b.plankCount; ++i) {
        float t = ((float)i + 0.5f) / (float)b.plankCount;
        float px = startX + t * dx - normX * halfH;
        float py = startY + t * dy - normY * halfH;

        b2BodyDef pbd;
        pbd.type = b2_dynamicBody;
        pbd.position.Set(px, py);
        pbd.angle = slopeAngle;
        pbd.linearDamping = 0.08f;
        pbd.angularDamping = 0.12f;
        b.planks[i] = mWorld->CreateBody(&pbd);
        b.planks[i]->CreateFixture(&pfd);
    }

    // 1:1 libgame_x86.so Bridge::create @ 0x5e831: collideConnected=false, NO angle limits
    b2RevoluteJointDef jd;
    jd.collideConnected = false;
    jd.enableLimit = false;

    // Left anchor (top edge 1:1 with 0x05e81c)
    jd.Initialize(anchorBody, b.planks[0], b2Vec2(startX, startY));
    b.joints[0] = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);

    // Intermediate joints (top edge)
    for (int i = 1; i < b.plankCount; ++i) {
        float t = (float)i / (float)b.plankCount;
        b2Vec2 anchor(startX + t * dx, startY + t * dy);
        jd.Initialize(b.planks[i - 1], b.planks[i], anchor);
        b.joints[i] = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);
    }

    // Right anchor (top edge)
    jd.Initialize(b.planks[b.plankCount - 1], anchorBody, b2Vec2(endX, endY));
    b.joints[b.plankCount] = (b2RevoluteJoint*)mWorld->CreateJoint(&jd);

    return true;
}

void Terrain::MaybeSpawnBridge(int slotIdx) {
    if (!mStageConfig || mStageConfig->has_bridges == 0) {
        return;
    }
    if (GetActiveBridgeCount() >= 2) {
        return;
    }
    TerrainChunk& chunk = mChunks[slotIdx];
    if (chunk.chunkIndex <= 0) return;

    float chunkStart = (float)chunk.chunkIndex * CHUNK_WIDTH_METERS;
    float chunkEnd = chunkStart + CHUNK_WIDTH_METERS;
    float x0 = 0.0f, x1 = 0.0f;
    if (FindBridgeSpanInRange(chunkStart, chunkEnd, &x0, &x1)) {
        for (int i = 0; i < MAX_ACTIVE_BRIDGES; ++i) {
            if (mBridges[i].active && fabsf(mBridges[i].startX - x0) < 0.5f) {
                return;
            }
        }
        float y0 = GetRawHeightAtX(x0);
        float y1 = GetRawHeightAtX(x1);
        CreateBridge(chunk.chunkIndex, x0, x1, y0, y1, chunk.body);
    }
}

void Terrain::InitChunkPool() {
    // 1. Rear boundary wall: dedicated static body
    b2BodyDef wallBd;
    wallBd.type = b2_staticBody;
    wallBd.position.Set(0.0f, 0.0f);
    mRearWallBody = mWorld->CreateBody(&wallBd);

    b2EdgeShape wall;
    wall.Set(b2Vec2(-20.0f, -15.0f), b2Vec2(-20.0f, 35.0f));
    b2FixtureDef wfd;
    wfd.shape = &wall;
    wfd.friction = 0.0f;
    wfd.filter.categoryBits = CAT_TERRAIN;
    wfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
    mRearWallBody->CreateFixture(&wfd);

    // 2. Chunk pool: static bodies
    b2BodyDef chunkBd;
    chunkBd.type = b2_staticBody;
    chunkBd.position.Set(0.0f, 0.0f);
    chunkBd.active = false;

    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        mChunks[i].chunkIndex = -1;
        mChunks[i].body = mWorld->CreateBody(&chunkBd);
        mChunks[i].fixture = NULL;
        mChunks[i].ceilingFixture = NULL;
        mChunks[i].active = false;
        mChunks[i].ready = false;
        mChunks[i].verticesComputed = 0;
        mChunks[i].accumulatedTicks = 0;
        for (int v = 0; v < VERTS_PER_CHUNK; ++v) {
            mChunks[i].vertices[v].SetZero();
            mChunks[i].ceilingVertices[v].SetZero();
        }
        mChunks[i].prevVertex.SetZero();
        mChunks[i].nextVertex.SetZero();
        mChunks[i].prevCeilingVertex.SetZero();
        mChunks[i].nextCeilingVertex.SetZero();
    }
}

void Terrain::GenerateChunkVertices(int chunkIndex, b2Vec2* outVerts, b2Vec2* outPrev, b2Vec2* outNext) const {
    float startX = (float)chunkIndex * CHUNK_WIDTH_METERS;
    for (int i = 0; i < VERTS_PER_CHUNK; ++i) {
        float x = startX + (float)i * CHUNK_STEP_METERS;
        outVerts[i].Set(x, GetHeightAtX(x));
    }
    if (outPrev) {
        float prevX = startX - CHUNK_STEP_METERS;
        outPrev->Set(prevX, GetHeightAtX(prevX));
    }
    if (outNext) {
        float nextX = startX + (float)(VERTS_PER_CHUNK - 1) * CHUNK_STEP_METERS + CHUNK_STEP_METERS;
        outNext->Set(nextX, GetHeightAtX(nextX));
    }
}



float Terrain::GetAverageChunkGenMs() {
#if defined(__PSP__)
    if (sCompletedChunkCount <= 0) return 0.0f;
    u32 res = sceRtcGetTickResolution();
    if (res == 0) res = 1000000;
    return (float)(((double)sTotalChunkFullGenTicks / (double)sCompletedChunkCount) * 1000.0 / (double)res);
#else
    return 0.0f;
#endif
}

float Terrain::GetMaxPerFrameGenMs() {
#if defined(__PSP__)
    u32 res = sceRtcGetTickResolution();
    if (res == 0) res = 1000000;
    return (float)(((double)sMaxPerFrameGenTicks) * 1000.0 / (double)res);
#else
    return 0.0f;
#endif
}

float Terrain::GetAveragePerFrameGenMs() {
#if defined(__PSP__)
    if (sPerFrameGenCount <= 0) return 0.0f;
    u32 res = sceRtcGetTickResolution();
    if (res == 0) res = 1000000;
    return (float)(((double)sTotalPerFrameGenTicks / (double)sPerFrameGenCount) * 1000.0 / (double)res);
#else
    return 0.0f;
#endif
}

int Terrain::GetChunkGenCount() {
#if defined(__PSP__)
    return sCompletedChunkCount;
#else
    return 0;
#endif
}

void Terrain::StartChunkGeneration(int slotIdx, int chunkIndex) {
    TerrainChunk& slot = mChunks[slotIdx];
    if (slot.active) {
        DestroyBridgeForChunk(slot.chunkIndex);
        ClearPropsForChunk(slot.chunkIndex);
        ClearForestTreesForChunk(slot.chunkIndex);
        ClearObstaclesForChunk(slot.chunkIndex);
    }
    if (slot.active && slot.body) {
        if (slot.fixture) {
            slot.body->DestroyFixture(slot.fixture);
            slot.fixture = NULL;
        }
        if (slot.ceilingFixture) {
            slot.body->DestroyFixture(slot.ceilingFixture);
            slot.ceilingFixture = NULL;
        }
    }
    slot.chunkIndex = chunkIndex;
    slot.active = true;
    slot.ready = false;
    slot.verticesComputed = 0;
    slot.accumulatedTicks = 0;
    if (slot.body) {
        slot.body->SetActive(true);
    }
}

bool Terrain::AdvanceGeneration(int slotIdx, int budget) {
    TerrainChunk& slot = mChunks[slotIdx];
    if (!slot.active || slot.ready) return true;

#if defined(__PSP__)
    u64 t0 = 0, t1 = 0;
    sceRtcGetCurrentTick(&t0);
#endif

    float startX = (float)slot.chunkIndex * CHUNK_WIDTH_METERS;

    // If starting vertex computation, also compute prevVertex (and ceiling)
    if (slot.verticesComputed == 0) {
        float prevX = startX - CHUNK_STEP_METERS;
        slot.prevVertex.Set(prevX, GetHeightAtX(prevX));
        if (HasCeiling()) {
            slot.prevCeilingVertex.Set(prevX, GetCeilingHeightAtX(prevX));
        }
    }

    int endIdx = slot.verticesComputed + budget;
    if (endIdx > VERTS_PER_CHUNK) {
        endIdx = VERTS_PER_CHUNK;
    }

    for (int i = slot.verticesComputed; i < endIdx; ++i) {
        float x = startX + (float)i * CHUNK_STEP_METERS;
        slot.vertices[i].Set(x, GetHeightAtX(x));
        if (HasCeiling()) {
            slot.ceilingVertices[i].Set(x, GetCeilingHeightAtX(x));
        }
    }
    slot.verticesComputed = endIdx;

    if (slot.verticesComputed >= VERTS_PER_CHUNK) {
        // Compute nextVertex
        float nextX = startX + (float)(VERTS_PER_CHUNK - 1) * CHUNK_STEP_METERS + CHUNK_STEP_METERS;
        slot.nextVertex.Set(nextX, GetHeightAtX(nextX));

        // Atomic b2ChainShape creation + fixture (skip continuous floor on STAGE_ROOFTOPS so gaps are true chasms)
        if (mStageType != STAGE_ROOFTOPS) {
            b2ChainShape chain;
            chain.CreateChain(slot.vertices, VERTS_PER_CHUNK);
            chain.SetPrevVertex(slot.prevVertex);
            chain.SetNextVertex(slot.nextVertex);

            float chunkFriction = GetFrictionAtX(startX + CHUNK_WIDTH_METERS * 0.5f);
            b2FixtureDef fd;
            fd.shape = &chain;
            fd.friction = chunkFriction;
            fd.restitution = 0.0f;
            fd.filter.categoryBits = CAT_TERRAIN;
            fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
            slot.fixture = slot.body->CreateFixture(&fd);

            if (HasCeiling()) {
                slot.nextCeilingVertex.Set(nextX, GetCeilingHeightAtX(nextX));
                b2ChainShape ceilChain;
                ceilChain.CreateChain(slot.ceilingVertices, VERTS_PER_CHUNK);
                ceilChain.SetPrevVertex(slot.prevCeilingVertex);
                ceilChain.SetNextVertex(slot.nextCeilingVertex);

                b2FixtureDef cfd;
                cfd.shape = &ceilChain;
                cfd.friction = chunkFriction;
                cfd.restitution = 0.0f;
                cfd.filter.categoryBits = CAT_TERRAIN;
                cfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                slot.ceilingFixture = slot.body->CreateFixture(&cfd);
            }
        }

        slot.ready = true;

#if defined(__PSP__)
        sceRtcGetCurrentTick(&t1);
        u64 sliceTicks = (t1 >= t0) ? (t1 - t0) : 0;
        slot.accumulatedTicks += sliceTicks;
        sTotalChunkFullGenTicks += slot.accumulatedTicks;
        sCompletedChunkCount++;
        u32 res = sceRtcGetTickResolution();
        if (res == 0) res = 1000000;
        double fullMs = ((double)slot.accumulatedTicks) * 1000.0 / (double)res;
        printf("[PERF] Chunk %d ready! Total CPU time: %.3f ms (avg: %.3f ms over %d chunks)\n",
               slot.chunkIndex, fullMs,
               ((double)sTotalChunkFullGenTicks / sCompletedChunkCount) * 1000.0 / (double)res,
               sCompletedChunkCount);
#endif

        // Spawn bridge FIRST so SpawnItemsAhead() queries the bridge deck instead of the 12m chasm pit
        if (mStageConfig && mStageConfig->has_bridges == 1) {
            MaybeSpawnBridge(slotIdx);
        }

        // Spawn items ahead for newly ready chunk
        float chunkStart = (float)slot.chunkIndex * CHUNK_WIDTH_METERS;
        float chunkEnd = chunkStart + CHUNK_WIDTH_METERS;
        if (chunkEnd >= mLastItemSpawnX) {
            SpawnItemsAhead(chunkStart, chunkEnd);
        }

        // Populate zero-Box2D decorative props, interactive Forest trees & pooled obstacles for this chunk
        SpawnPropsForChunk(slot.chunkIndex);
        SpawnForestTreesForChunk(slot.chunkIndex);
        SpawnObstaclesForChunk(slot.chunkIndex);

        return true;
    }

#if defined(__PSP__)
    sceRtcGetCurrentTick(&t1);
    u64 sliceTicks = (t1 >= t0) ? (t1 - t0) : 0;
    slot.accumulatedTicks += sliceTicks;
#endif

    return false;
}

void Terrain::CompleteChunkImmediately(int slotIdx) {
    TerrainChunk& slot = mChunks[slotIdx];
    if (!slot.active || slot.ready) return;
    AdvanceGeneration(slotIdx, VERTS_PER_CHUNK + 1);
}

void Terrain::UnloadChunk(int slotIdx) {
    TerrainChunk& slot = mChunks[slotIdx];
    if (slot.active) {
        DestroyBridgeForChunk(slot.chunkIndex);
        ClearPropsForChunk(slot.chunkIndex);
        ClearForestTreesForChunk(slot.chunkIndex);
        ClearObstaclesForChunk(slot.chunkIndex);
    }
    if (slot.active && slot.body) {
        if (slot.fixture) {
            slot.body->DestroyFixture(slot.fixture);
            slot.fixture = NULL;
        }
        if (slot.ceilingFixture) {
            slot.body->DestroyFixture(slot.ceilingFixture);
            slot.ceilingFixture = NULL;
        }
        slot.body->SetActive(false);
    }
    slot.chunkIndex = -1;
    slot.active = false;
    slot.ready = false;
    slot.verticesComputed = 0;
    slot.accumulatedTicks = 0;
}

void Terrain::UpdateChunkWindow(int currentChunk) {
    int minChunk = currentChunk - 1;
    if (minChunk < -1) minChunk = -1; // -1 covers [-30m, 0m] behind spawn
    int maxChunk = currentChunk + 3; // Proactive ahead chunks

    // 1. Unload chunks out of window
    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        if (mChunks[i].active) {
            if (mChunks[i].chunkIndex < minChunk || mChunks[i].chunkIndex > maxChunk) {
                UnloadChunk(i);
            }
        }
    }

    // 2. Start missing in-window chunks
    for (int c = minChunk; c <= maxChunk; ++c) {
        bool alreadyExists = false;
        for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
            if (mChunks[i].active && mChunks[i].chunkIndex == c) {
                alreadyExists = true;
                break;
            }
        }
        if (!alreadyExists) {
            int freeSlot = -1;
            for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
                if (!mChunks[i].active) {
                    freeSlot = i;
                    break;
                }
            }
            if (freeSlot >= 0) {
                StartChunkGeneration(freeSlot, c);
            }
        }
    }

    // 3. Safeguard: ensure current and next chunk are ready
    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        if (mChunks[i].active && !mChunks[i].ready) {
            if (mChunks[i].chunkIndex <= currentChunk + 1) {
                CompleteChunkImmediately(i);
            }
        }
    }
}

int Terrain::GetActiveChunkCount() const {
    int count = 0;
    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        if (mChunks[i].active) count++;
    }
    return count;
}

void Terrain::SpawnItemsAhead(float startX, float endX) {
    (void)startX;

    // Recycle expired zero-body items left far behind so coins & fuel NEVER stop spawning
    float cullX = endX - 150.0f;
    for (int i = 0; i < mItemCount; ++i) {
        if (mItems[i].body == NULL && (mItems[i].collected || mItems[i].x < cullX)) {
            mItems[i] = mItems[mItemCount - 1];
            mItemCount--;
            i--;
        }
    }

    const float coinMult  = GetStageCoinSpawnMult(mStageType);
    const float sampleOff = GetStageCoinSampleOffset(mStageType);
    const float coinYOff  = GetStageCoinYOffset(mStageType);
    const bool  bridges   = (mStageConfig && mStageConfig->has_bridges == 1);
    const bool  haunted   = (mStageType == STAGE_HAUNTED);
    const bool  mudPools  = (mStageConfig && mStageConfig->has_mud_pools != 0);
    const bool  ceilStage = HasCeiling();

    auto sampleItemSurfaceH = [&](float x) -> float {
        float h = (bridges || haunted) ? GetBridgeOrTerrainHeightAtX(x) : GetHeightAtX(x);
        if (bridges && x >= 120.0f) {
            float s0 = 0.0f, s1 = 0.0f;
            if (FindBridgeSpanAt(x, &s0, &s1) && s1 > s0) {
                float u = (x - s0) / (s1 - s0);
                float lineY = (1.0f - u) * GetRawHeightAtX(s0) + u * GetRawHeightAtX(s1);
                if (lineY > h) h = lineY;
            }
        }
        if (mudPools && x >= 110.0f) {
            float p0 = 0.0f, p1 = 0.0f;
            if (FindLiquidPitSpanAt(mStageType, x, &p0, &p1)) {
                float surfY = GetPoolSurfaceY(x);
                if (surfY > h) h = surfY;
            }
        }
        return h;
    };

    // Exact libgame_x86.so coin & fuel spawner @ 0x73e2a..0x751b4
    // Step strictly 30.0m per cluster (0x7502b)
    while (mLastItemSpawnX <= endX) {
        float spawnX = mLastItemSpawnX;

        if (mItemCount < MAX_COLLECTIBLES - 15) {
            int budget = (int)(spawnX * coinMult);
            int row = 1;
            int col = 0;

            while (budget > 0 && mItemCount < MAX_COLLECTIBLES) {
                int val = 0;
                if      (budget > 500) val = 500;
                else if (budget > 100) val = 100;
                else if (budget > 25)  val = 25;
                else if (budget > 5)   val = 5;
                else break;

                if (col > 6) {
                    if (row != 1) break;
                    row = 2;
                    col = 0;
                }

                // Exact libgame_x86.so coinX @ 0x7456a: spawnX + 4.5f + col * 1.5f (fuel sits before first coin)
                float cx = spawnX + 4.5f + (float)col * 1.5f;
                if (mStageType == STAGE_ROOFTOPS) {
                    float rTop = 0.0f;
                    if (!GetRooftopTopSurfaceY(cx, 0.55f, rTop)) { budget -= val; col++; continue; }
                    // 0x74584..0x745e1: NO +2.0f offset on Rooftops -> row 1 = +1.5m, row 2 = +3.0m
                    SpawnItem(cx, rTop + (float)row * 1.5f, val, false);
                    budget -= val;
                    col++;
                    continue;
                }
                if (mStageType == STAGE_NORTHPOLE) {
                    float h0 = sampleItemSurfaceH(cx);
                    float hL = sampleItemSurfaceH(cx - sampleOff);
                    float hR = sampleItemSurfaceH(cx + sampleOff);
                    float baseH = fmaxf(h0, fmaxf(hL, hR));
                    float npTop = 0.0f;
                    if (GetNorthpoleTopSurfaceY(cx, 0.55f, npTop) && npTop > baseH) baseH = npTop;
                    if (GetNorthpoleTopSurfaceY(cx - sampleOff, 0.55f, npTop) && npTop > baseH) baseH = npTop;
                    if (GetNorthpoleTopSurfaceY(cx + sampleOff, 0.55f, npTop) && npTop > baseH) baseH = npTop;
                    SpawnItem(cx, baseH + (float)row * 1.5f, val, false);
                    budget -= val;
                    col++;
                    continue;
                }
                float h0 = sampleItemSurfaceH(cx);
                float hL = sampleItemSurfaceH(cx - sampleOff);
                float hR = sampleItemSurfaceH(cx + sampleOff);
                float baseH = fmaxf(h0, fmaxf(hL, hR));
                float cy = baseH + coinYOff + (float)row * 1.5f;

                if (ceilStage) {
                    float ceilMax = GetCeilingHeightAtX(cx) - 0.9f;
                    if (cy > ceilMax) cy = ceilMax;
                }

                SpawnItem(cx, cy, val, false); // Coin (zero Box2D body)
                budget -= val;
                col++;
            }

            // Fuel spawn rule (0x748ec..0x7500e)
            if (mFuelIntervalSegments < 1) mFuelIntervalSegments = 1;
            mFuelSegCounter = (mFuelSegCounter + 1) % mFuelIntervalSegments;
            if (mFuelSegCounter == 0 && mItemCount < MAX_COLLECTIBLES) {
                float fuelX = spawnX + 4.5f + ((ceilStage || mStageType == STAGE_ROOFTOPS) ? -1.5f : -2.0f) * 1.5f; // 0x7492c..0x74936
                float fuelY = 0.0f;
                if (mStageType == STAGE_ROOFTOPS) {
                    float rTop = 0.0f;
                    bool onRoof = GetRooftopTopSurfaceY(fuelX, 0.65f, rTop);
                    if (!onRoof) {
                        EnsureBuildingsUpTo(fuelX + 40.0f);
                        int prevIdx = -1;
                        for (int bi = 0; bi < mBuildingCount; ++bi) {
                            if (mBuildings[bi].x1 < fuelX) prevIdx = bi;
                        }
                        if (prevIdx >= 0) {
                            // 0x74a4b..0x74a69: fallback onto previous roof edge when RayCast misses gap,
                            // re-queried through GetRooftopTopSurfaceY so fuel clears any launch ramp/chimney
                            fuelX = mBuildings[prevIdx].x1 - 1.5f;
                            onRoof = GetRooftopTopSurfaceY(fuelX, 0.65f, rTop);
                        }
                    }
                    fuelY = onRoof ? (rTop + 1.5f) : (GetHeightAtX(fuelX) + 1.5f);
                } else if (mStageType == STAGE_NORTHPOLE) {
                    float h0 = sampleItemSurfaceH(fuelX);
                    float hL = sampleItemSurfaceH(fuelX - sampleOff);
                    float hR = sampleItemSurfaceH(fuelX + sampleOff);
                    float baseH = fmaxf(h0, fmaxf(hL, hR));
                    float npTop = 0.0f;
                    bool onNpRoof = false;
                    if (GetNorthpoleTopSurfaceY(fuelX, 0.65f, npTop) && npTop > baseH) { baseH = npTop; onNpRoof = true; }
                    if (GetNorthpoleTopSurfaceY(fuelX - sampleOff, 0.65f, npTop) && npTop > baseH) { baseH = npTop; onNpRoof = true; }
                    if (GetNorthpoleTopSurfaceY(fuelX + sampleOff, 0.65f, npTop) && npTop > baseH) { baseH = npTop; onNpRoof = true; }
                    fuelY = baseH + (onNpRoof ? 1.5f : ((coinYOff + 1.0f) * 1.5f));
                } else {
                    float h0 = sampleItemSurfaceH(fuelX);
                    float hL = sampleItemSurfaceH(fuelX - sampleOff);
                    float hR = sampleItemSurfaceH(fuelX + sampleOff);
                    fuelY = fmaxf(h0, fmaxf(hL, hR)) + (coinYOff + 1.0f) * 1.5f; // 1:1 libgame_x86.so @ 0x74963..0x749a4
                }
                if (ceilStage) {
                    float ceilMax = GetCeilingHeightAtX(fuelX) - 1.1f;
                    if (fuelY > ceilMax) fuelY = ceilMax;
                }
                SpawnItem(fuelX, fuelY, 1000, false); // 1000 = Fuel (zero Box2D body)
                mFuelSpawnCount++;
                mFuelIntervalSegments = GetStageFuelIntervalSegs(mStageType, mFuelSpawnCount);
            }
        }

        mLastItemSpawnX += 30.0f;
    }
}

void Terrain::Update(float playerX, float dt) {
    mAnimTime += dt;
    int currentChunk = (int)floorf(playerX / CHUNK_WIDTH_METERS);
    UpdateChunkWindow(currentChunk);
    UpdateObstacles(playerX, dt);

#ifndef HCR_HEADLESS_SNAPSHOT
    // Lightweight lava steam particles over nearby volcano pits (0 heap allocs, ~6/s max)
    if (mStageType == STAGE_VOLCANO) {
        mLavaSteamAccum += dt;
        if (mLavaSteamAccum >= 0.16f) {
            mLavaSteamAccum = 0.0f;
            float p0 = 0.0f, p1 = 0.0f;
            if (FindLiquidPitSpanInRange(mStageType, playerX - 18.0f, playerX + 24.0f, &p0, &p1)) {
                float u = 0.15f + 0.70f * fmodf(mAnimTime * 1.37f, 1.0f);
                float px = p0 + (p1 - p0) * u;
                float py = GetPoolSurfaceY(px) + 0.05f;
                float vx = (fmodf(mAnimTime * 3.1f, 1.0f) - 0.5f) * 0.6f;
                ParticleSystem::SpawnParticle(px, py, vx, 1.4f, 0.9f, 0.35f, 1.15f, 0x55D8E0F0, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
            }
        }
    }
    // Rooftops continuous chimney smoke from dieselsmoke.plist @ 0x5f671..0x5f710, 0x5ef80..0x5f0cd (0 heap allocs)
    if (mStageType == STAGE_ROOFTOPS) {
        mChimneySmokeAccum += dt;
        if (mChimneySmokeAccum > 0.134f) mChimneySmokeAccum = 0.067f; // avoid burst after frame hitch
        if (mChimneySmokeAccum >= 0.067f) {
            mChimneySmokeAccum -= 0.067f; // ~15/s exact @ 0x5f072
            for (int s = 0; s < MAX_ACTIVE_BUILDINGS; ++s) {
                int bi = mActiveBuildings[s].buildingIdx;
                if (bi < 0 || bi >= mBuildingCount) continue;
                const CachedBuildingDef& b = mBuildings[bi];
                if (!b.hasChimney) continue;
                float r0 = fmodf(mAnimTime * 5.3f + (float)s * 0.43f, 1.0f);
                float r1 = fmodf(mAnimTime * 3.3f + (float)s * 0.71f, 1.0f);
                float r2 = fmodf(mAnimTime * 2.1f + (float)s * 0.37f, 1.0f);
                float sx = b.chimneyX + (r0 - 0.5f) * 0.40f;
                float sy = b.chimneyY + 0.50f; // exact 0x5f9be, hidden behind chimney cap (layer = 1 behind terrain)
                float vx = -0.35f + (r1 - 0.5f) * 0.9f;
                float vy = 2.0f + r2 * 0.7f;
                // gravityScale = -0.357f -> +3.5 m/s^2 upward buoyancy @ 0x5efc4 (worldGravityY = -9.8f)
                // Dark sooty chimney smoke (AUDIT_24): alternating 0xD8383838 / 0xD0585858, size 0.95 -> 4.8m, life = 1.25s
                uint32_t smokeCol = ((((int)(mAnimTime * 15.0f) + s) & 1) == 0) ? 0xD8383838u : 0xD0585858u;
                ParticleSystem::SpawnParticle(sx, sy, vx, vy, 1.25f, 0.95f, 4.8f, smokeCol, PARTICLE_EXHAUST, PTEX_SMOKE, -0.357f, 1);
            }
        }
    }
#endif

    // Amortized generation: advance highest-priority chunk (active, !ready, lowest chunkIndex)
    int candidateSlot = -1;
    int lowestChunkIndex = 999999;
    for (int i = 0; i < NUM_CHUNK_SLOTS; ++i) {
        if (mChunks[i].active && !mChunks[i].ready) {
            if (mChunks[i].chunkIndex < lowestChunkIndex) {
                lowestChunkIndex = mChunks[i].chunkIndex;
                candidateSlot = i;
            }
        }
    }

    if (candidateSlot >= 0) {
#if defined(__PSP__)
        u64 t0 = 0, t1 = 0;
        sceRtcGetCurrentTick(&t0);
#endif
        AdvanceGeneration(candidateSlot, CHUNK_GEN_BUDGET);
#if defined(__PSP__)
        sceRtcGetCurrentTick(&t1);
        u64 frameTicks = (t1 >= t0) ? (t1 - t0) : 0;
        if (frameTicks > sMaxPerFrameGenTicks) {
            sMaxPerFrameGenTicks = frameTicks;
        }
        sTotalPerFrameGenTicks += frameTicks;
        sPerFrameGenCount++;
#endif
    }
}

const Terrain::MudBasinCache* Terrain::GetOrBuildMudBasinCache(float p0, float p1) const {
    for (int i = 0; i < MAX_MUD_BASIN_CACHE; ++i) {
        if (mMudCache[i].count >= 2 && fabsf(mMudCache[i].startX - p0) < 0.01f) {
            return &mMudCache[i];
        }
    }
    MudBasinCache& c = mMudCache[mMudCacheNext];
    mMudCacheNext = (mMudCacheNext + 1) % MAX_MUD_BASIN_CACHE;

    float span = p1 - p0;
    int nPts = (int)ceilf(span / 0.5f) + 1;
    if (nPts < 2) nPts = 2;
    if (nPts > 32) nPts = 32;

    float y0 = GetHeightAtX(p0);
    float minFloorY = y0;
    for (int i = 0; i < nPts; ++i) {
        float u = (float)i / (float)(nPts - 1);
        float x = p0 + span * u;
        float fy = (i == 0 || i == nPts - 1) ? y0 : GetHeightAtX(x);
        if (fy < minFloorY) minFloorY = fy;
        c.xs[i] = x;
        c.floorY[i] = fy;
        c.baseSurfY[i] = y0 - 0.12f; // Strictly horizontal liquid surface (y0 == y1)
    }
    c.startX = p0;
    c.count = nPts;
    c.minFloorY = minFloorY;
    return &c;
}

void Terrain::EvalCachedMudSurface(const MudBasinCache* bc, float animTime, float* outSurfY) {
    int n = bc->count;
    for (int i = 0; i < n; ++i) {
        float u = (float)i / (float)(n - 1);
        float taper = sinf(u * 3.14159265f);
        float wave = 0.04f * sinf(bc->xs[i] * 1.9f + animTime * 4.2f) * taper;
        float sy = bc->baseSurfY[i] + wave;
        outSurfY[i] = (sy < bc->floorY[i]) ? bc->floorY[i] : sy;
    }
}

void Terrain::Render(float cameraX, float cameraY, float alpha) {
    float safeZoom = (Renderer2D::GetCameraZoom() > 0.05f) ? Renderer2D::GetCameraZoom() : 0.708333f;
    float visHalfW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * safeZoom) + 4.0f;
    float minVisX = cameraX - visHalfW;
    float maxVisX = cameraX + visHalfW;

    int startChunk = (int)floorf(minVisX / CHUNK_WIDTH_METERS);
    int endChunk = (int)floorf(maxVisX / CHUNK_WIDTH_METERS);

    int renderCount = 0;
    for (int c = startChunk; c <= endChunk; ++c) {
        for (int s = 0; s < NUM_CHUNK_SLOTS; ++s) {
            if (mChunks[s].active && mChunks[s].ready && mChunks[s].chunkIndex == c) {
                for (int i = 0; i < VERTS_PER_CHUNK; ++i) {
                    if (renderCount > 0 && mRenderX[renderCount - 1] == mChunks[s].vertices[i].x) {
                        continue; // skip duplicate border vertex
                    }
                    if (renderCount < MAX_RENDER_POINTS) {
                        mRenderX[renderCount] = mChunks[s].vertices[i].x;
                        mRenderY[renderCount] = mChunks[s].vertices[i].y;
                        if (HasCeiling()) {
                            mCeilRenderX[renderCount] = mChunks[s].ceilingVertices[i].x;
                            mCeilRenderY[renderCount] = mChunks[s].ceilingVertices[i].y;
                        }
                        renderCount++;
                    }
                }
                break;
            }
        }
    }

    if (renderCount >= 2) {
        // Visual mud / lava / beach water pools fitted along sloped basins (unified vt[0x14] helper)
        if (mTexLiquid.GetWidth() > 0 && mStageConfig && mStageConfig->has_mud_pools != 0) {
            float poolSurfY[32];
            float p0 = 0.0f, p1 = 0.0f;
            float searchX = minVisX;
            for (int pi = 0; pi < 4; ++pi) {
                if (!FindLiquidPitSpanInRange(mStageType, searchX, maxVisX, &p0, &p1)) break;
                const MudBasinCache* bc = GetOrBuildMudBasinCache(p0, p1);
                EvalCachedMudSurface(bc, mAnimTime, poolSurfY);
                Renderer2D::DrawTerrainFill(&mTexLiquid, bc->xs, poolSurfY, bc->count, bc->minFloorY - 0.5f, 0xFFFFFFFF, 0.0f, 0.0f, 0.10f);
                searchX = p1 + 1.0f;
            }
        }

        auto getTexturesAtX = [&](float x, Texture** outFill, Texture** outSurf) {
            *outFill = &mTexGround;
            *outSurf = &mTexSurface;
            for (int z = 0; z < mStgZoneCount; ++z) {
                const StgZoneDef& zd = mStgZones[z];
                float wx = x;
                if (zd.repeatPeriod > 0.0f) {
                    wx = fmodf(x, zd.repeatPeriod);
                    if (wx < 0.0f) wx += zd.repeatPeriod;
                }
                if (wx >= zd.startX && wx <= zd.endX) {
                    if (mZoneGroundTex[z].GetWidth() > 0) *outFill = &mZoneGroundTex[z];
                    if (mZoneSurfaceTex[z].GetWidth() > 0) *outSurf = &mZoneSurfaceTex[z];
                    break;
                }
            }
        };

        auto zoneKeyAtX = [&](float x) -> int {
            for (int z = 0; z < mStgZoneCount; ++z) {
                const StgZoneDef& zd = mStgZones[z];
                float wx = x;
                if (zd.repeatPeriod > 0.0f) {
                    wx = fmodf(x, zd.repeatPeriod);
                    if (wx < 0.0f) wx += zd.repeatPeriod;
                }
                if (wx >= zd.startX && wx <= zd.endX) return 100 + z;
            }
            return -1;
        };

        // Pass 0: Scenic Props & background Forest trees tucked behind foreground terrain slopes (zero Box2D bodies)
        for (int i = 0; i < STG_MAX_PROPS; ++i) {
            const StageProp& pr = mProps[i];
            if (pr.active && pr.texSlot >= 0 && pr.texSlot < mPropTexCount &&
                pr.x + pr.width * 0.5f >= minVisX && pr.x - pr.width * 0.5f <= maxVisX) {
                Renderer2D::DrawSprite(&mPropTextures[pr.texSlot], pr.x, pr.y, pr.width, pr.height, pr.angle);
            }
        }
        if ((mStageType == STAGE_FOREST || mStageType == STAGE_XMAS) && mTexTreeTrunk.GetWidth() > 0 && mTexTreeBranch.GetWidth() > 0) {
            for (int t = 0; t < MAX_FOREST_TREES; ++t) {
                const ForestTree& tr = mForestTrees[t];
                if (!tr.active || !tr.isBackground) continue;
                if (tr.rootX + 4.0f < minVisX || tr.rootX - 4.0f > maxVisX) continue;
                for (int i = 0; i < tr.partCount; ++i) {
                    const ForestTreePart& p = tr.parts[i];
                    Texture* tex = (i == 0) ? &mTexTreeTrunk : &mTexTreeBranch;
                    Renderer2D::DrawSprite(tex, p.worldPos.x, p.worldPos.y, p.w, p.h, p.angle, 0xFFD0D8D0);
                }
                const ForestTreePart& topP = tr.parts[tr.partCount - 1];
                if (mStageType == STAGE_XMAS) {
                    Renderer2D::DrawSprite(&mTexTreeBranch, topP.worldPos.x, topP.worldPos.y + topP.localStepY,
                                           topP.w * 0.72f, topP.h * 0.78f, topP.angle, 0xFFD0D8D0);
                    Renderer2D::DrawSprite(&mTexTreeBranch, topP.worldPos.x, topP.worldPos.y + topP.localStepY * 1.75f,
                                           topP.w * 0.44f, topP.h * 0.54f, topP.angle, 0xFFD0D8D0);
                } else {
                    Renderer2D::DrawSprite(&mTexTreeBranch, topP.worldPos.x, topP.worldPos.y + topP.localStepY,
                                           fmaxf(0.75f, topP.w * 0.72f), topP.h * 0.85f, topP.angle, 0xFFD0D8D0);
                }
            }
        }
        Renderer2D::FlushBatch();

        // Rollercoaster LoopBlock arcs (zOrder = 1, above background/props and behind foreground car @ 0xa597c)
        if (mStageType == STAGE_ROLLERCOASTER && mTexLoopBlock.GetWidth() > 0) {
            EnsureLoopsUpTo(maxVisX + 40.0f);
            const float kPi = 3.1415901f;
            const float segH = 0.3f * 1.95f; // 0.585f @ 0xa5933
            for (int i = 0; i < mLoopCount; ++i) {
                const CachedLoopDef& ld = mLoops[i];
                if (ld.x1 + 2.0f < minVisX || ld.x0 - 2.0f > maxVisX) continue;
                int N = (int)ld.length;
                if (N < 12) N = 12;
                float cx = 0.5f * (ld.x0 + ld.x1);
                float ringCy = ld.y0 + ld.radius - 0.15f; // 0xa56f3
                float segW = (2.0f * kPi * ld.radius / (float)(N - 1)) * 1.05f;
                for (int s = 0; s < N; ++s) {
                    float theta = (2.0f * kPi * (float)s) / (float)N;
                    float sx = cx + cosf(theta) * ld.radius;
                    float sy = ringCy + sinf(theta) * ld.radius;
                    Renderer2D::DrawSprite(&mTexLoopBlock, sx, sy, segW, segH, theta - 1.570795f);
                }
            }
            Renderer2D::FlushBatch();
        }

        float bottomY = cameraY - 18.0f;
        for (int i = 0; i < renderCount; ++i) {
            if (mRenderY[i] - 2.0f < bottomY) bottomY = mRenderY[i] - 2.0f;
        }
        // Rooftops buildings 1:1 with libgame_x86.so 0x5fde4..0x60d00
        if (mStageType == STAGE_ROOFTOPS) {
            EnsureBuildingsUpTo(maxVisX + 40.0f);
            // Pass 1: static building-chimney (zOrder = -1 @ 0x5f954 -> behind roof front lip! 128x128 * 0.02 = 2.56m)
            if (mTexBldgChimney.GetWidth() > 0) {
                for (int i = 0; i < mBuildingCount; ++i) {
                    const CachedBuildingDef& b = mBuildings[i];
                    if (!b.hasChimney) continue;
                    if (b.x1 + 3.0f < minVisX || b.x0 - 3.0f > maxVisX) continue;
                    Renderer2D::DrawSprite(&mTexBldgChimney, b.chimneyX, b.chimneyY, 2.56f, 2.56f, 0.0f);
                }
            }
            // Pass 2: building bodies, edges, roofs, corners, gap launch ramps
            const float halfVisH = (PSP_SCREEN_HEIGHT * 0.5f) / (PTM_RATIO * safeZoom);
            const float visMinY = cameraY - halfVisH - 2.0f;
            const float visMaxY = cameraY + halfVisH + 2.0f;
            for (int i = 0; i < mBuildingCount; ++i) {
                const CachedBuildingDef& b = mBuildings[i];
                if (b.x1 + 3.0f < minVisX || b.x0 - 3.0f > maxVisX) continue;
                int st = (b.style == 0) ? 0 : 1;
                float wallTop = b.roofBaseY;
                float minDrawY = fminf(b.roofBaseY - 30.0f, cameraY - halfVisH - 4.0f);
                // Building body at native texture aspect (01: 256x512 = 15x30m, 02: 512x512 = 15x15m) with Y-culling
                if (mTexBldgBody[st].GetWidth() > 0) {
                    const float bayW = 15.0f;
                    const float tileH = (st == 0) ? 30.0f : 15.0f;
                    const float maxU = mTexBldgBody[st].GetMaxU();
                    const float maxV = mTexBldgBody[st].GetMaxV();
                    for (float yTop = wallTop; yTop > minDrawY + 0.01f; yTop -= tileH) {
                        float yBot = yTop - tileH;
                        if (yBot > visMaxY || yTop < visMinY) continue;
                        for (float x = b.x0; x < b.x1; x += bayW) {
                            float xEnd = (x + bayW > b.x1) ? b.x1 : (x + bayW);
                            float segW = xEnd - x;
                            float u1 = maxU * (segW / bayW);
                            Renderer2D::DrawQuad(&mTexBldgBody[st], x, yTop, xEnd, yBot, 0.0f, 0.0f, u1, maxV, 0xFFFFFFFF);
                        }
                    }
                }
                // Side edges: 32x512 with opaque x=..30 (col 31 alpha=11 -> sample uMax*30/32)
                // Flush-aligned at b.x0 / b.x1 with 0.01m anti-seam overlap -> zero sky gap next to body!
                if (mTexBldgEdge[st].GetWidth() > 0) {
                    const float maxU = mTexBldgEdge[st].GetMaxU() * (30.0f / 32.0f);
                    const float maxV = mTexBldgEdge[st].GetMaxV();
                    const float edgeW = 0.60f;
                    const float edgeTileH = 30.0f;
                    for (float yTop = wallTop; yTop > minDrawY + 0.01f; yTop -= edgeTileH) {
                        float yBot = yTop - edgeTileH;
                        if (yBot > visMaxY || yTop < visMinY) continue;
                        Renderer2D::DrawQuad(&mTexBldgEdge[st], b.x0 - edgeW + 0.01f, yTop, b.x0 + 0.01f, yBot, 0.0f, 0.0f, maxU, maxV, 0xFFFFFFFF);
                        Renderer2D::DrawQuad(&mTexBldgEdge[st], b.x1 - 0.01f, yTop, b.x1 + edgeW - 0.01f, yBot, maxU, 0.0f, 0.0f, maxV, 0xFFFFFFFF);
                    }
                }
                // Roof band: 512x128 periodic native tile (10.24 x 2.56m) centered at roofBaseY + 1.05f
                if (mTexBldgRoof[st].GetWidth() > 0) {
                    const float roofTileW = 10.24f;
                    const float maxU = mTexBldgRoof[st].GetMaxU();
                    const float maxV = mTexBldgRoof[st].GetMaxV();
                    const float rTop = b.roofBaseY + 1.05f + 1.28f;
                    const float rBot = b.roofBaseY + 1.05f - 1.28f;
                    for (float x = b.x0; x < b.x1; x += roofTileW) {
                        float xEnd = (x + roofTileW > b.x1) ? b.x1 : (x + roofTileW);
                        float u1 = maxU * ((xEnd - x) / roofTileW);
                        Renderer2D::DrawQuad(&mTexBldgRoof[st], x, rTop, xEnd, rBot, 0.0f, 0.0f, u1, maxV, 0xFFFFFFFF);
                    }
                }
                // Roof corners: 128x128 (2.56 x 2.56m) flush at b.x0 / b.x1 (0.01m anti-seam overlap, zero sky gap)
                if (mTexBldgRoofEdge[st].GetWidth() > 0) {
                    const float maxU = mTexBldgRoofEdge[st].GetMaxU();
                    const float maxV = mTexBldgRoofEdge[st].GetMaxV();
                    float reTop = b.roofBaseY + 1.05f + 1.28f;
                    float reBot = b.roofBaseY + 1.05f - 1.28f;
                    Renderer2D::DrawQuad(&mTexBldgRoofEdge[st], b.x0 - 2.55f, reTop, b.x0 + 0.01f, reBot, 0.0f, 0.0f, maxU, maxV, 0xFFFFFFFF);
                    Renderer2D::DrawQuad(&mTexBldgRoofEdge[st], b.x1 - 0.01f, reTop, b.x1 + 2.55f, reBot, maxU, 0.0f, 0.0f, maxV, 0xFFFFFFFF);
                }
                // Branch A: launch ramp ONLY before gaps (0x5fb54: 5.0 x 2.42m at prev.x1-2.50, prev.roofBaseY+1.95)
                if (b.hasRamp && mTexBldgRamp.GetWidth() > 0) {
                    Renderer2D::DrawSprite(&mTexBldgRamp, b.x1 - 2.50f, b.roofBaseY + 1.95f + 1.31f, 5.0f, 2.42f, 0.0f);
                }
            }
            // Branch B: diagonal BridgeWoodBlock step planks (0x5ec60..0x5eebf; exact 0.32m height @ 0x5eeff)
            if (mTexBridge.GetWidth() > 0) {
                for (int p = 0; p < MAX_ROOF_PLANKS; ++p) {
                    const ActiveRoofPlankSlot& pk = mActivePlanks[p];
                    if (pk.buildingIdx < 0) continue;
                    float dx = pk.x1 - pk.x0;
                    float dy = pk.y1 - pk.y0;
                    float len = sqrtf(dx * dx + dy * dy);
                    float ang = atan2f(dy, dx);
                    Renderer2D::DrawSprite(&mTexBridge, 0.5f * (pk.x0 + pk.x1), 0.5f * (pk.y0 + pk.y1), len, 0.32f, ang);
                }
                // Chimney leaned BridgeWoodBlock ramp (0x5f9dd..0x5fa50 -> 0x5ec60; len*64*0.016 = 3.004m, h = 0.32m)
                const float chPlankAng = atan2f(1.45f, 2.55f);
                for (int i = 0; i < mBuildingCount; ++i) {
                    const CachedBuildingDef& b = mBuildings[i];
                    if (!b.hasChimney) continue;
                    if (b.x1 + 3.0f < minVisX || b.x0 - 3.0f > maxVisX) continue;
                    float x0 = b.chimneyX - 3.50f;
                    float y0 = b.chimneyY - 0.48f;
                    float x1 = b.chimneyX - 0.95f;
                    float y1 = b.chimneyY + 0.97f;
                    Renderer2D::DrawSprite(&mTexBridge, 0.5f * (x0 + x1), 0.5f * (y0 + y1), 3.004f, 0.32f, chPlankAng);
                }
            }
            Renderer2D::FlushBatch();
        } else {
        if (mStageType == STAGE_NORTHPOLE) {
            RenderNorthpoleBack(minVisX, maxVisX, cameraY, alpha);
        }
    if (mStageType == STAGE_HAUNTED) {
            // Chasm mist wall behind terrain slopes so left/right orange hills clip it cleanly (0x808d6..0x809f4)
            RenderHauntedBridgeMist(minVisX, maxVisX, cameraY);
            // Subtype 0 haunted houses sit slightly embedded behind terrain surface (0x84170: zOrder=5)
            RenderHauntedHouses(minVisX, maxVisX);
        }
        // Pass 1: Terrain Fill (split cleanly at biome boundaries)
        int segStart = 0;
        while (segStart < renderCount - 1) {
            int curKey = zoneKeyAtX(mRenderX[segStart] + 0.01f);
            int segEnd = segStart + 1;
            while (segEnd < renderCount && zoneKeyAtX(mRenderX[segEnd] + 0.01f) == curKey) {
                segEnd++;
            }
            int count = (segEnd < renderCount) ? (segEnd - segStart + 1) : (renderCount - segStart);
            Texture* fillTex = NULL;
            Texture* surfTex = NULL;
            getTexturesAtX(mRenderX[segStart] + 0.01f, &fillTex, &surfTex);
            if (mStageType == STAGE_ROOFTOPS && mTexRooftopWall.GetWidth() > 0) {
                fillTex = &mTexRooftopWall;
            }
            float fillUOff = 0.0f, fillVOff = 0.0f, fillScale = 0.10f; // 1:1 libgame_x86.so @ 0x1508bb / 0x1512c3 (1/10.0f)
            if (mStageType == STAGE_ALIENPLANET) {
                // Original HCR 1.30.0 signature animated bubbling alien slime terrain fill
                fillUOff = fmodf(mAnimTime * 0.055f, 1.0f);
                fillVOff = fmodf(mAnimTime * 0.030f, 1.0f);
            }
            // Strict single-pass terrain fill (no non-1:1 additive brighten pass on Xmas)
            Renderer2D::DrawTerrainFill(fillTex, mRenderX + segStart, mRenderY + segStart, count, bottomY, 0xFFFFFFFF, fillUOff, fillVOff, fillScale);
            segStart = (segEnd < renderCount) ? segEnd : renderCount;
        }

        // Pass 2: Terrain Surface rim (split identically at biome boundaries)
        segStart = 0;
        while (segStart < renderCount - 1) {
            int curKey = zoneKeyAtX(mRenderX[segStart] + 0.01f);
            int segEnd = segStart + 1;
            while (segEnd < renderCount && zoneKeyAtX(mRenderX[segEnd] + 0.01f) == curKey) {
                segEnd++;
            }
            int count = (segEnd < renderCount) ? (segEnd - segStart + 1) : (renderCount - segStart);
            Texture* fillTex = NULL;
            Texture* surfTex = NULL;
            getTexturesAtX(mRenderX[segStart] + 0.01f, &fillTex, &surfTex);
            const int stIdx = (mStageType >= 0 && mStageType < STAGE_COUNT) ? (int)mStageType : 0;
            const StageSurfaceVisualDef& sv = kStageSurfaceVisual[stIdx];
            const float surfThick = 1.1f * sv.texScale;
            const float surfUScale = 0.10f * (sv.texWidthScale / sv.texScale);
            if (mStageType == STAGE_ROOFTOPS && mTexStageDecor.GetWidth() > 0) {
                Renderer2D::DrawTerrainSurface(&mTexStageDecor, mRenderX + segStart, mRenderY + segStart, count, surfThick, 0xFFFFFFFF, false, sv.heightOffset, surfUScale);
            } else {
                Renderer2D::DrawTerrainSurface(surfTex, mRenderX + segStart, mRenderY + segStart, count, surfThick, 0xFFFFFFFF, false, sv.heightOffset, surfUScale);
            }
            segStart = (segEnd < renderCount) ? segEnd : renderCount;
        }

        // Draw Arctic Cave IceShards BEFORE ceiling fill/surface (1:1 libgame_x86.so: zOrder 2 < ceiling zOrder 5 @ 0x70dbe, 0x89776)
        if (mStageType == STAGE_ARCTICCAVE && mTexIceShard.GetWidth() > 0) {
            for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
                const IceShardItem& ic = mIceShards[i];
                if (!ic.active || !ic.body) continue;
                b2Vec2 bpos = ic.body->GetPosition();
                if (bpos.x + 3.0f < minVisX || bpos.x - 3.0f > maxVisX) continue;
                float bang = ic.body->GetAngle();
                b2Rot r(bang);
                float totalH = (float)ic.segCount * 0.75f;
                for (int k = 0; k < ic.segCount; ++k) {
                    float localY = (totalH * 0.5f) - 0.375f - (float)k * 0.75f;
                    b2Vec2 sp = bpos + b2Mul(r, b2Vec2(0.0f, localY));
                    Renderer2D::DrawSprite(&mTexIceShard, sp.x, sp.y, ic.segW[k], ic.segH[k], bang);
                }
            }
        }

        if (HasCeiling()) {
            float safeZoom = (Renderer2D::GetCameraZoom() > 0.05f) ? Renderer2D::GetCameraZoom() : 0.05f;
            float halfH = (PSP_SCREEN_HEIGHT * 0.5f) / (PTM_RATIO * safeZoom);
            float skipAboveY = cameraY + halfH + 3.0f;
            float topY = cameraY + halfH + 14.0f;
            for (int i = 0; i < renderCount; ++i) {
                if (mCeilRenderY[i] <= skipAboveY && mCeilRenderY[i] + 2.0f > topY) {
                    topY = mCeilRenderY[i] + 2.0f;
                }
            }
            int idx = 0;
            while (idx < renderCount - 1) {
                while (idx < renderCount - 1 && mCeilRenderY[idx] > skipAboveY && mCeilRenderY[idx + 1] > skipAboveY) {
                    idx++;
                }
                if (idx >= renderCount - 1) break;
                int segBegin = idx;
                while (idx < renderCount - 1 && (mCeilRenderY[idx] <= skipAboveY || mCeilRenderY[idx + 1] <= skipAboveY)) {
                    idx++;
                }
                int count = idx - segBegin + 1;
                if (count >= 2) {
                    const int stIdx = (mStageType >= 0 && mStageType < STAGE_COUNT) ? (int)mStageType : 0;
                    const StageSurfaceVisualDef& sv = kStageSurfaceVisual[stIdx];
                    Renderer2D::DrawTerrainFill(&mTexGround, mCeilRenderX + segBegin, mCeilRenderY + segBegin, count, topY, 0xFFFFFFFF, 0.0f, 0.0f, 0.10f);
                    Renderer2D::DrawTerrainSurface(&mTexSurface, mCeilRenderX + segBegin, mCeilRenderY + segBegin, count, 1.1f * sv.texScale, 0xFFFFFFFF, true, 0.0f, 0.10f * (sv.texWidthScale / sv.texScale));
                }
            }
        }
        } // end else (non-rooftops terrain)
    }

    // Pass 3: Interactive physical Forest trees, Xmas packages (zOrder 1 < trees 2..6 @ 0xbdf87, 0x159943) & Haunted bats
    if (mStageType == STAGE_XMAS && mTexPresentRed.GetWidth() > 0) {
        for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
            const XmasPackage& pr = mPresents[i];
            if (!pr.active || !pr.body) continue;
            b2Vec2 pos = pr.body->GetPosition();
            if (pos.x + pr.size < minVisX || pos.x - pr.size > maxVisX) continue;
            Renderer2D::DrawSprite(&mTexPresentRed, pos.x, pos.y, pr.size, pr.size, pr.body->GetAngle());
        }
    }
    if (mStageType == STAGE_NORTHPOLE) {
        RenderNorthpoleBuildings(minVisX, maxVisX, cameraY);
        for (int i = 0; i < MAX_NORTHPOLE_PRESENTS; ++i) {
            const NorthpolePresentSlot& pr = mNpPresents[i];
            if (!pr.active || !pr.body) continue;
            b2Vec2 pos = (1.0f - alpha) * pr.prevPos + alpha * pr.body->GetPosition();
            if (pos.x + 2.0f < minVisX || pos.x - 2.0f > maxVisX) continue;
            float ang = pr.prevAngle + alpha * (pr.body->GetAngle() - pr.prevAngle);
            Texture* tp = pr.green ? &mTexPackageGreen : &mTexPackageRed;
            if (tp->GetWidth() > 0) {
                Renderer2D::DrawSprite(tp, pos.x, pos.y, pr.size, pr.size, ang);
            }
        }
        Renderer2D::FlushBatch();
    }
    if (mStageType == STAGE_HAUNTED) {
        RenderHauntedBridge(minVisX, maxVisX, alpha);
        RenderHauntedBridgeMist(minVisX, maxVisX, cameraY, true); // zOrder=10 black mist visible over orange chasm & lower bones
        RenderHauntedTreesAndTombstones(minVisX, maxVisX, alpha);
        RenderHauntedZombies(minVisX, maxVisX, alpha);
        RenderHauntedPumpkins(minVisX, maxVisX, alpha);
        RenderHauntedBatsAndLightning(minVisX, maxVisX);
    }
    if ((mStageType == STAGE_FOREST || mStageType == STAGE_XMAS) && mTexTreeTrunk.GetWidth() > 0 && mTexTreeBranch.GetWidth() > 0) {
        for (int t = 0; t < MAX_FOREST_TREES; ++t) {
            const ForestTree& tr = mForestTrees[t];
            if (!tr.active || tr.isBackground) continue;
            if (tr.rootX + 4.0f < minVisX || tr.rootX - 4.0f > maxVisX) continue;
            for (int i = 0; i < tr.partCount; ++i) {
                const ForestTreePart& p = tr.parts[i];
                if (!p.body && tr.physSlot >= 0) continue; // faded out and destroyed
                uint32_t tint = 0xFFFFFFFF;
                if (p.fading && p.life < 2.0f) {
                    unsigned int a = (unsigned int)clampf((p.life / 2.0f) * 255.0f, 0.0f, 255.0f);
                    tint = (a << 24) | 0x00FFFFFF;
                }
                Texture* tex = (i == 0) ? &mTexTreeTrunk : &mTexTreeBranch;
                b2Vec2 drawPos = p.body ? ((1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition()) : p.worldPos;
                float drawAng = p.body ? (p.prevAngle + alpha * (p.body->GetAngle() - p.prevAngle)) : p.angle;
                // tree-part1-christmas.png has bottom roots at y=255/256; lift sprite +0.55m so roots sit in the snow cap, not teal dirt
                b2Vec2 sprPos = drawPos;
                if (mStageType == STAGE_XMAS && i == 0) {
                    sprPos += b2Mul(b2Rot(drawAng), b2Vec2(0.0f, 0.55f));
                }
                Renderer2D::DrawSprite(tex, sprPos.x, sprPos.y, p.w, p.h, drawAng, tint);
                if (i == tr.partCount - 1) {
                    b2Rot r(drawAng);
                    b2Vec2 tipPos = drawPos + b2Mul(r, b2Vec2(0.0f, p.localStepY));
                    if (mStageType == STAGE_XMAS) {
                        // Exact libgame_x86.so Tree::create parts 3 & 4 (i=3: 2.052x1.479, i=4: 1.431x1.250, step=0.85)
                        Renderer2D::DrawSprite(&mTexTreeBranch, tipPos.x, tipPos.y, 2.052f, 1.479f, drawAng, tint);
                        b2Vec2 tip2 = drawPos + b2Mul(r, b2Vec2(0.0f, p.localStepY * 2.0f));
                        Renderer2D::DrawSprite(&mTexTreeBranch, tip2.x, tip2.y, 1.431f, 1.250f, drawAng, tint);
                    } else {
                        // Option A: 3 visual crown tiers attached to top physical body i=1 (5-tier Forest silhouette)
                        Renderer2D::DrawSprite(&mTexTreeBranch, tipPos.x, tipPos.y,
                                               fmaxf(0.85f, p.w * 0.84f), p.h * 0.90f, drawAng, tint);
                        b2Vec2 tip2 = drawPos + b2Mul(r, b2Vec2(0.0f, p.localStepY * 1.92f));
                        Renderer2D::DrawSprite(&mTexTreeBranch, tip2.x, tip2.y,
                                               fmaxf(0.68f, p.w * 0.66f), p.h * 0.76f, drawAng, tint);
                        b2Vec2 tip3 = drawPos + b2Mul(r, b2Vec2(0.0f, p.localStepY * 2.75f));
                        Renderer2D::DrawSprite(&mTexTreeBranch, tip3.x, tip3.y,
                                               fmaxf(0.48f, p.w * 0.44f), p.h * 0.56f, drawAng, tint);
                    }
                }
            }
        }
    }

    // Personal Best Flag
    if (mBestDistanceMeters >= 20.0f && mTexBestFlag.GetWidth() > 0 &&
        mBestDistanceMeters >= minVisX && mBestDistanceMeters <= maxVisX) {
        float flagY = GetBridgeOrTerrainHeightAtX(mBestDistanceMeters) + 1.05f;
        Renderer2D::DrawSprite(&mTexBestFlag, mBestDistanceMeters, flagY, 1.3f, 2.1f, 0.0f);
    }

    // Draw Collectibles (only if within visible range)
    for (int i = 0; i < mItemCount; ++i) {
        if (!mItems[i].collected && mItems[i].x >= minVisX && mItems[i].x <= maxVisX) {
            Texture* tex = &mTexCoin5;
            if (mItems[i].type == 1000) tex = &mTexFuel;
            else if (mItems[i].type == 500) tex = &mTexCoin500;
            else if (mItems[i].type == 100) tex = &mTexCoin100;
            else if (mItems[i].type == 25)  tex = &mTexCoin25;

            // Exact libgame_x86.so Coin::create @ 0x6962b & Fuel::create @ 0x6d63c: both size = (1.50f, 1.50f)
            float size = 1.50f;
            Renderer2D::DrawSprite(tex, mItems[i].x, mItems[i].y, size, size);
        }
    }

    // Draw Suspension Bridges (batched)
    for (int b = 0; b < MAX_ACTIVE_BRIDGES; ++b) {
        if (mBridges[b].active) {
            float plankW = (mBridges[b].plankWidth > 0.0f) ? mBridges[b].plankWidth : BRIDGE_PLANK_WIDTH;
            for (int p = 0; p < mBridges[b].plankCount; ++p) {
                b2Body* plank = mBridges[b].planks[p];
                if (plank) {
                    b2Vec2 pos = plank->GetPosition();
                    float angle = plank->GetAngle();
                    Renderer2D::DrawSprite(&mTexBridge, pos.x, pos.y, plankW * 1.06f, BRIDGE_PLANK_HEIGHT * 1.95f, angle);
                }
            }
        }
    }

    // Draw Pooled Stage Obstacles (crates, barrels, beachballs, logs, falling icicles, conveyor belts, geysers)
    for (int i = 0; i < MAX_STAGE_OBSTACLES; ++i) {
        const StageObstacle& ob = mObstacles[i];
        if (!ob.active || !ob.body || ob.texSlot < 0 || ob.texSlot >= mObstTexCount) continue;
        b2Vec2 pos = ob.body->GetPosition();
        if (pos.x + ob.width < minVisX || pos.x - ob.width > maxVisX) continue;
        if (ob.type == OBST_GEYSER) {
            if (ob.triggered) {
                float gH = ob.height * (1.2f + 0.35f * sinf(mAnimTime * 14.0f));
                Renderer2D::DrawSprite(&mObstTextures[ob.texSlot], pos.x, pos.y + gH * 0.35f, ob.width, gH, 0.0f, 0xD03880FF);
            }
        } else {
            Renderer2D::DrawSprite(&mObstTextures[ob.texSlot], pos.x, pos.y, ob.width, ob.height, ob.body->GetAngle());
            if (ob.type == OBST_BELT && (mTexBeltWheel.GetWidth() > 0 || mTexBeltEnd.GetWidth() > 0)) {
                float bAng = ob.body->GetAngle();
                b2Vec2 axis(cosf(bAng), sinf(bAng));
                float wAng = -mAnimTime * 6.0f;
                float rOff = ob.width * 0.42f;
                b2Vec2 pL = pos - rOff * axis;
                b2Vec2 pR = pos + rOff * axis;
                if (mTexBeltEnd.GetWidth() > 0) {
                    b2Vec2 endOff = (ob.width * 0.49f) * axis;
                    Renderer2D::DrawSprite(&mTexBeltEnd, pos.x - endOff.x, pos.y - endOff.y, ob.height * 1.05f, ob.height * 1.05f, bAng);
                    Renderer2D::DrawSprite(&mTexBeltEnd, pos.x + endOff.x, pos.y + endOff.y, ob.height * 1.05f, ob.height * 1.05f, bAng + 3.14159265f);
                }
                if (mTexBeltWheel.GetWidth() > 0) {
                    Renderer2D::DrawSprite(&mTexBeltWheel, pL.x, pL.y, ob.height * 0.9f, ob.height * 0.9f, wAng);
                    Renderer2D::DrawSprite(&mTexBeltWheel, pR.x, pR.y, ob.height * 0.9f, ob.height * 0.9f, wAng);
                }
            }
        }
    }
}

void Terrain::InitPresentPool() {
    if (mStageType != STAGE_XMAS || !mWorld) return;
    b2PolygonShape box;
    box.SetAsBox(0.40f, 0.40f);
    b2FixtureDef fd;
    fd.shape = &box;
    // Exact PackageProp (libgame_x86.so @ 0xbded8..0xbdf66): 0.8x0.8m, density=0.05, friction=1.30, restitution=0.0
    fd.density = 0.05f;
    fd.friction = 1.30f;
    fd.restitution = 0.0f;
    fd.filter.categoryBits = CAT_OBSTACLE;
    // Exact PackageProp @ 0xbdf6f (mask=0x0048 vs Tree cat=0x0100): packages do NOT collide with trees or explode them on spawn!
    fd.filter.maskBits = CAT_TERRAIN | CAT_CHASSIS | CAT_WHEEL | CAT_DEBRIS;

    b2BodyDef bd;
    bd.type = b2_dynamicBody;
    bd.position.Set(0.0f, -100.0f);
    bd.active = false;
    bd.awake = false;
    for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
        mPresents[i].active = false;
        mPresents[i].size = 0.80f;
        mPresents[i].ownerTreeIdx = -1;
        mPresents[i].body = mWorld->CreateBody(&bd);
        if (mPresents[i].body) {
            mPresents[i].body->CreateFixture(&fd);
        }
    }
}

void Terrain::DestroyPresentPool() {
    for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
        if (mPresents[i].body && mWorld) {
            mWorld->DestroyBody(mPresents[i].body);
            mPresents[i].body = NULL;
        }
        mPresents[i].active = false;
        mPresents[i].ownerTreeIdx = -1;
    }
}

void Terrain::UpdatePresents(const b2Vec2& carPos, b2Body* carChassis) {
    (void)carChassis;
    if (mStageType != STAGE_XMAS || !mWorld) return;

    // Recycle package.png boxes left behind or fallen off-screen
    for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
        XmasPackage& pr = mPresents[i];
        if (!pr.active || !pr.body) continue;
        b2Vec2 p = pr.body->GetPosition();
        if (p.x < carPos.x - 16.0f || p.y < carPos.y - 40.0f) {
            pr.active = false;
            pr.ownerTreeIdx = -1;
            pr.body->SetActive(false);
            pr.body->SetAwake(false);
        }
    }

    // Spawn packages OFF-SCREEN ahead on active Xmas trees in left-to-right order (closest trees always get boxes first)
    while (true) {
        int bestTree = -1;
        float bestX = 1e9f;
        for (int t = 0; t < MAX_FOREST_TREES; ++t) {
            const ForestTree& tr = mForestTrees[t];
            if (!tr.active || tr.isBackground || tr.packagesSpawned) continue;
            if (tr.rootX < carPos.x - 10.0f || tr.rootX > carPos.x + 65.0f) continue;
            if (tr.rootX < bestX) {
                bestX = tr.rootX;
                bestTree = t;
            }
        }
        if (bestTree < 0) break;

        ForestTree& tr = mForestTrees[bestTree];
        // Exact libgame_x86.so @ 0x75951..0x75a2f: n = (ordinal % 3) + 1; loop p = 0..n (2..4 boxes)
        int n = (tr.spawnOrdinal % 3) + 1;
        int half = n / 2;
        int toSpawn = n + 1;

        int freeCount = 0;
        for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
            if (!mPresents[i].active && mPresents[i].body) freeCount++;
        }
        if (freeCount < toSpawn) break;

        tr.packagesSpawned = true;
        for (int p = 0; p < toSpawn; ++p) {
            int slot = -1;
            for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
                if (!mPresents[i].active && mPresents[i].body) { slot = i; break; }
            }
            if (slot < 0) break;
            float px = tr.rootX - (float)half * 0.80f + (float)p * 0.80f;
            float py = fmaxf(tr.rootY, GetHeightAtX(px)) + 0.40f;
            XmasPackage& pr = mPresents[slot];
            pr.active = true;
            pr.ownerTreeIdx = bestTree;
            pr.body->SetTransform(b2Vec2(px, py), 0.0f);
            pr.body->SetLinearVelocity(b2Vec2_zero);
            pr.body->SetAngularVelocity(0.0f);
            pr.body->SetActive(true);
            pr.body->SetAwake(true);
        }
    }
}

void Terrain::InitIceShardPool() {
    if (mStageType != STAGE_ARCTICCAVE || !mWorld) return;
    b2BodyDef abd;
    abd.type = b2_staticBody;
    abd.position.Set(0.0f, 0.0f);
    mIceAnchorBody = mWorld->CreateBody(&abd);

    // 1 full-height dynamic body per icicle (MAX_PHYS_ICICLES=14 => 14 bodies <= 55 budget, 100% tip-to-root collision)
    // Exact libgame_x86.so halfW = 0.225f @ 0x89476, density = 0.80f @ 0x894f2, mask = 0x0078 (no CAT_TERRAIN)
    b2PolygonShape box;
    box.SetAsBox(0.225f, 0.75f); // default 2-segment height (1.50m); resized on spawn to segCount * 0.75m
    b2FixtureDef fd;
    fd.shape = &box;
    fd.density = 0.80f;
    fd.friction = 0.20f;
    fd.restitution = 0.05f;
    fd.filter.categoryBits = CAT_OBSTACLE;
    fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS;

    b2BodyDef dbd;
    dbd.type = b2_dynamicBody;
    dbd.position.Set(0.0f, 100.0f);
    dbd.active = false;
    dbd.awake = false;
    dbd.angularDamping = 0.15f;

    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        ic.active = false;
        ic.detached = false;
        ic.ghosted = false;
        ic.fallenTimer = 0.0f;
        ic.segCount = 0;
        ic.physSegCount = 2;
        ic.joint = NULL;
        ic.body = mWorld->CreateBody(&dbd);
        if (ic.body) {
            ic.body->CreateFixture(&fd);
        }
    }
}

void Terrain::DestroyIceShardPool() {
    // Pass 1: destroy all joints first (DestroyBody automatically frees attached joints in Box2D)
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        if (ic.joint && mWorld) {
            mWorld->DestroyJoint(ic.joint);
            ic.joint = NULL;
        }
    }
    // Pass 2: destroy bodies once no dangling joint pointers remain
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        if (ic.body && mWorld) {
            mWorld->DestroyBody(ic.body);
            ic.body = NULL;
        }
        ic.active = false;
        ic.detached = false;
        ic.ghosted = false;
        ic.segCount = 0;
        ic.physSegCount = 0;
    }
    if (mIceAnchorBody && mWorld) {
        mWorld->DestroyBody(mIceAnchorBody);
        mIceAnchorBody = NULL;
    }
}

void Terrain::UpdateIceShards(float dt, const b2Vec2& carPos) {
    if (mStageType != STAGE_ARCTICCAVE || !mWorld || !mIceAnchorBody) return;
    if (mIceCrackCooldown > 0.0f) {
        mIceCrackCooldown = fmaxf(0.0f, mIceCrackCooldown - dt);
    }

    float zoom = Renderer2D::GetCameraZoom();
    float camX = Renderer2D::GetCameraX();
    if (zoom <= 0.05f) {
        zoom = 0.708333f;
        camX = carPos.x + 3.5f;
    }
    float halfVisW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * zoom);
    float viewLeft = camX - halfVisW;
    float viewRight = camX + halfVisW;

    auto releaseShard = [&](IceShardItem& ic) {
        if (ic.joint) {
            mWorld->DestroyJoint(ic.joint);
            ic.joint = NULL;
        }
        if (ic.body) {
            ic.body->SetActive(false);
            ic.body->SetAwake(false);
            ic.body->SetLinearVelocity(b2Vec2_zero);
            ic.body->SetAngularVelocity(0.0f);
        }
        ic.active = false;
        ic.detached = false;
        ic.ghosted = false;
        ic.fallenTimer = 0.0f;
        ic.segCount = 0;
    };

    // 1. Recycle icicles behind left edge or expired (> 4.0s @ 0x89016) BEFORE spawning new ones
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        if (!ic.active) continue;
        if (ic.x < viewLeft - 3.0f) {
            releaseShard(ic);
            continue;
        }
        if (!ic.detached) {
            if (ic.joint && fabsf(ic.joint->GetJointAngle()) > 0.10f) {
                // Exact 0x88f0d..0x88fb8: break joint on impact, play crack.ogg (0.25s cooldown, random pitch/vol)
                mWorld->DestroyJoint(ic.joint);
                ic.joint = NULL;
                ic.detached = true;
                ic.fallenTimer = 0.0f;
                if (ic.body) ic.body->SetAwake(true);
                if (mIceCrackCooldown <= 0.0f) {
                    mIceRngState = mIceRngState * 1664525u + 1013904223u;
                    float r1 = (float)((mIceRngState >> 16) & 0xFFFFu) / 65535.0f;
                    mIceRngState = mIceRngState * 1664525u + 1013904223u;
                    float r2 = (float)((mIceRngState >> 16) & 0xFFFFu) / 65535.0f;
                    float vol = 0.75f + 0.30f * r1;   // 0x88f7c..0x88f88
                    float pitch = 0.80f + 0.30f * r2; // 0x88f9a..0x88fa6
                    AudioEngine::PlaySFXVolPitch(SFX_CRACK, vol, pitch);
                    mIceCrackCooldown = 0.25f;        // 0x59747
                }
            }
        } else {
            ic.fallenTimer += dt;
            if (!ic.ghosted && ic.fallenTimer > 1.0f) {
                // Exact 0x88fcc..0x89008: zero b2Filter after 1.0s
                b2Filter zeroFlt;
                zeroFlt.categoryBits = 0;
                zeroFlt.maskBits = 0;
                zeroFlt.groupIndex = 0;
                if (ic.body) {
                    if (b2Fixture* f = ic.body->GetFixtureList()) {
                        f->SetFilterData(zeroFlt);
                    }
                }
                ic.ghosted = true;
            }
            if (ic.fallenTimer > 4.0f) {
                releaseShard(ic);
            }
        }
    }

    // 2. Original cluster spawn (0x75ad5..0x75dbe, 0x13f3bc, 0x14a1aa, 0x75a60), strictly off-screen ahead
    if (mNextIceClusterX < 30.0f) mNextIceClusterX = 30.0f;
    if (mNextIceClusterX < carPos.x) {
        mNextIceClusterX = fmaxf(viewRight + 3.0f, carPos.x + 1.0f);
    }
    while (mNextIceClusterX <= viewRight + 3.0f) {
        float wx = mNextIceClusterX;
        float t = clampf((float)mIceClusterIndex / 15.0f, 0.0f, 1.0f);
        float step = fmaxf(1.0f, (1.0f - t) + 1.75f
                           + 0.6f * cosf(wx * 1.7521f)
                           + 0.6f * sinf(wx * 2.157f)
                           + 0.75f * cosf(wx * 0.56f));
        float nextGap = step;
        int nextClusterCount = mIceClusterCount + 1;
        int nextClusterIndex = mIceClusterIndex;
        if (nextClusterCount > 5 * nextClusterIndex + 10) {
            nextClusterCount = 0;
            nextClusterIndex++;
            nextGap += 35.0f;
        }

        // Skip bridge spans [wx - 2.0f, wx + 1.0f]
        float bs0 = 0.0f, bs1 = 0.0f;
        if (FindBridgeSpanInRange(wx - 2.0f, wx + 1.0f, &bs0, &bs1)) {
            mNextIceClusterX = wx + nextGap;
            mIceClusterCount = nextClusterCount;
            mIceClusterIndex = nextClusterIndex;
            continue;
        }

        int slot = -1;
        for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
            if (!mIceShards[i].active && mIceShards[i].body) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            if (wx <= viewRight + 0.5f) {
                mNextIceClusterX = wx + nextGap;
                mIceClusterCount = nextClusterCount;
                mIceClusterIndex = nextClusterIndex;
                continue;
            }
            break;
        }

        IceShardItem& ic = mIceShards[slot];
        int segCount = (int)(sinf((float)mIceSpawnOrdinal * 0.75f) + 3.5f); // 2..4 segments (0x75b87..0x75c35)
        if (segCount < 2) segCount = 2;
        if (segCount > 4) segCount = 4;
        mIceSpawnOrdinal++;

        // Exact 0x70a2c..0x70b86 + 0x75beb: max of 4 ceiling samples in +-2m, embedded +0.35m upward into ceiling
        float ceilY = fmaxf(
            fmaxf(GetCeilingHeightAtX(wx - 2.0f), GetCeilingHeightAtX(wx - 0.5f)),
            fmaxf(GetCeilingHeightAtX(wx + 0.5f), GetCeilingHeightAtX(wx + 2.0f))
        );
        float anchorY = ceilY + 0.35f;
        float totalH = (float)segCount * 0.75f;
        float centerY = anchorY - totalH * 0.5f;

        ic.active = true;
        ic.detached = false;
        ic.ghosted = false;
        ic.x = wx;
        ic.y = anchorY;
        ic.baseScale = 1.75f;
        ic.segCount = segCount;
        ic.fallenTimer = 0.0f;

        // Exact libgame_x86.so IceShard::create @ 0x8946b..0x897e7:
        // sprite = (0.90 * sc) x 0.95625 m (0xbf74cccd @ 0x89747 => ~27% overlap over 0.75 m step)
        float sc = 1.75f;
        for (int k = 0; k < 4; ++k) {
            ic.segW[k] = 0.90f * sc;
            ic.segH[k] = 0.95625f;
            sc *= 0.70f;
        }

        b2Filter activeFlt;
        activeFlt.categoryBits = CAT_OBSTACLE;
        activeFlt.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS;
        activeFlt.groupIndex = 0;

        b2Body* b = ic.body;
        if (ic.physSegCount != segCount) {
            while (b2Fixture* oldF = b->GetFixtureList()) {
                b->DestroyFixture(oldF);
            }
            b2PolygonShape box;
            box.SetAsBox(0.225f, totalH * 0.5f);
            b2FixtureDef fd;
            fd.shape = &box;
            fd.density = 0.80f;
            fd.friction = 0.20f;
            fd.restitution = 0.05f;
            fd.filter = activeFlt;
            b->CreateFixture(&fd);
            ic.physSegCount = segCount;
        } else if (b2Fixture* f = b->GetFixtureList()) {
            f->SetFilterData(activeFlt);
        }

        b->SetTransform(b2Vec2(wx, centerY), 0.0f);
        b->SetLinearVelocity(b2Vec2_zero);
        b->SetAngularVelocity(0.0f);
        b->SetActive(true);
        b->SetAwake(false);

        b2RevoluteJointDef rjd;
        rjd.Initialize(mIceAnchorBody, b, b2Vec2(wx, anchorY));
        rjd.collideConnected = false;
        rjd.enableLimit = true;
        rjd.lowerAngle = -0.15f; // 0xbe19999a
        rjd.upperAngle =  0.15f; // 0x3e19999a
        ic.joint = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);

        mNextIceClusterX = wx + nextGap;
        mIceClusterCount = nextClusterCount;
        mIceClusterIndex = nextClusterIndex;
    }
}

static float GetLoopStep(float x) {
    // Exact StageRollercoaster::vt[0x018] @ 0x1423ac: (sinf(x / 7.76214f) + 2.0f) * 70.0f (70..210 m)
    return (sinf(x / 7.76214f) + 2.0f) * 70.0f;
}

void Terrain::EnsureLoopsUpTo(float maxX) const {
    if (mStageType != STAGE_ROLLERCOASTER) return;
    while (mLoopCount < MAX_CACHED_LOOPS && mNextLoopX <= maxX) {
        int i = mLoopCount;
        float x0 = mNextLoopX;
        float L = (float)((int)(30.0f + 9.0f * sinf((float)i * 2.115f))); // 21..39 m @ 0x6dc33..0x6dc69
        if (L < 21.0f) L = 21.0f;
        float x1 = x0 + L;
        float radius = 0.5f * L;
        float cumShift = (i == 0) ? 0.0f : (mLoops[i - 1].cumShift + mLoops[i - 1].length);
        float y0 = GetRawHeightAtX(x0 - cumShift);
        mLoops[i].x0 = x0;
        mLoops[i].x1 = x1;
        mLoops[i].length = L;
        mLoops[i].radius = radius;
        mLoops[i].y0 = y0;
        mLoops[i].cumShift = cumShift;
        mLoops[i].awarded = false;
        mLoopCount++;
        mNextLoopX = x1 + GetLoopStep(x1);
    }
}

void Terrain::DestroyLoopPool() {
    if (mWorld) {
        if (mLoopBodyShared) mWorld->DestroyBody(mLoopBodyShared);
        if (mLoopBodyEntry)  mWorld->DestroyBody(mLoopBodyEntry);
        if (mLoopBodyExit)   mWorld->DestroyBody(mLoopBodyExit);
    }
    mLoopBodyShared = NULL;
    mLoopBodyEntry = NULL;
    mLoopBodyExit = NULL;
    mBuildingCount = 0;
    mNextBuildingX = -20.0f;
    for (int i = 0; i < MAX_ACTIVE_BUILDINGS; ++i) {
        mActiveBuildings[i].buildingIdx = -1;
        mActiveBuildings[i].body = NULL;
        mActiveBuildings[i].rampBody = NULL;
    }
    for (int p = 0; p < MAX_ROOF_PLANKS; ++p) {
        mActivePlanks[p].buildingIdx = -1;
        mActivePlanks[p].body = NULL;
        mActivePlanks[p].x0 = mActivePlanks[p].y0 = mActivePlanks[p].x1 = mActivePlanks[p].y1 = 0.0f;
    }
    mActiveLoopIdx = -1;
    mLoopExitState = false;
    mLoopTopReached = false;
}

void Terrain::SetLoopState(bool exitState) {
    if (mLoopExitState == exitState && mLoopBodyEntry && mLoopBodyExit) return;
    mLoopExitState = exitState;
    if (!exitState) {
        // enterLeft @ 0xa519e: enable entry ramp (i==0 || i>0.75*N), open exit wall (0.40*N<i<0.75*N)
        if (mLoopBodyEntry) mLoopBodyEntry->SetActive(true);
        if (mLoopBodyExit)  mLoopBodyExit->SetActive(false);
    } else {
        // enterRight @ 0xa5108: enable exit ramp (0.40*N<i<0.75*N), open entry wall (i==0 || i>0.75*N)
        if (mLoopBodyExit)  mLoopBodyExit->SetActive(true);
        if (mLoopBodyEntry) mLoopBodyEntry->SetActive(false);
    }
}

void Terrain::BuildLoopBodies(int loopIdx) {
    DestroyLoopPool();
    if (!mWorld || loopIdx < 0 || loopIdx >= mLoopCount) return;

    const CachedLoopDef& ld = mLoops[loopIdx];
    const float kPi = 3.1415901f;
    const float kHalfPi = 1.570795f;
    int N = (int)ld.length; // low-res original segment count (21..39 @ 0xa55ff..0xa5616)
    if (N < 12) N = 12;
    float cx = 0.5f * (ld.x0 + ld.x1);
    float ringCy = ld.y0 + ld.radius - 0.15f; // 0xa56f3: cy - 0.5f * 0.3f

    b2BodyDef bd;
    bd.type = b2_staticBody;
    bd.position.Set(cx, ringCy);
    mLoopBodyShared = mWorld->CreateBody(&bd);
    mLoopBodyEntry  = mWorld->CreateBody(&bd);
    mLoopBodyExit   = mWorld->CreateBody(&bd);

    float segHalfW = (2.0f * kPi * ld.radius / (float)(N - 1)) * 0.5f;
    float segHalfH = 0.3f * 0.5f;
    float nF = (float)N;

    for (int i = 0; i < N; ++i) {
        float theta = (2.0f * kPi * (float)i) / nF;
        float sx = cosf(theta) * ld.radius;
        float sy = sinf(theta) * ld.radius;
        b2PolygonShape shape;
        shape.SetAsBox(segHalfW, segHalfH, b2Vec2(sx, sy), theta - kHalfPi);

        b2FixtureDef fd;
        fd.shape = &shape;
        fd.density = 1.0f;
        fd.friction = 0.5f;    // Exact libgame_x86.so @ 0xa5690, 0xa5714 (NOT 0.0f!)
        fd.restitution = 0.0f; // Exact 0xa571d
        fd.filter.categoryBits = CAT_TERRAIN;
        fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO;

        float iF = (float)i;
        bool isEntry = (i == 0) || (iF > 0.75f * nF);              // 0xa5046
        bool isExit  = (iF > 0.40f * nF) && (iF < 0.75f * nF);     // 0xa50a6
        b2Body* target = isEntry ? mLoopBodyEntry : (isExit ? mLoopBodyExit : mLoopBodyShared);
        target->CreateFixture(&fd);
    }

    mActiveLoopIdx = loopIdx;
    mLoopExitState = true; // force apply enterLeft
    SetLoopState(false);
}

void Terrain::UpdateLoops(const b2Vec2& carPos, const b2Vec2& carVel) {
    if (mStageType != STAGE_ROLLERCOASTER || !mWorld) return;
    EnsureLoopsUpTo(carPos.x + 80.0f);

    int bestIdx = -1;
    for (int i = 0; i < mLoopCount; ++i) {
        const CachedLoopDef& ld = mLoops[i];
        if (carPos.x >= ld.x0 - 30.0f && carPos.x <= ld.x1 + 30.0f) {
            bestIdx = i;
            break;
        }
    }

    if (bestIdx != mActiveLoopIdx) {
        if (bestIdx >= 0) {
            BuildLoopBodies(bestIdx);
        } else {
            DestroyLoopPool();
        }
    }
    if (mActiveLoopIdx < 0) return;

    const CachedLoopDef& ld = mLoops[mActiveLoopIdx];
    if (carPos.x < ld.x0 - 0.5f) {
        SetLoopState(false); // enterLeft @ 0xa5292..0xa52bb
        mLoopTopReached = false;
        return;
    }
    if (carPos.x > ld.x1 + 0.5f) {
        if (mLoopTopReached && !mLoops[mActiveLoopIdx].awarded) {
            mLoops[mActiveLoopIdx].awarded = true;
            mPendingLoopBonusCoins += 1000; // Exact libgame_x86.so @ 0x79afe..0x79beb
        }
        mLoopTopReached = false;
        SetLoopState(true);  // enterRight @ 0xa52c0..0xa52d7
        return;
    }

    // Contact-zone angular trigger @ 0xa535a..0xa54cc
    float cx = 0.5f * (ld.x0 + ld.x1);
    float ringCy = ld.y0 + ld.radius - 0.15f;
    float dx = carPos.x - cx;
    float dy = carPos.y - ringCy;
    float rLim = ld.radius + 0.5f;
    if (dx * dx + dy * dy <= rLim * rLim) {
        const float kTwoPi = 6.2831802f;
        float ang = atan2f(dy, dx);
        if (ang < 0.0f) ang += kTwoPi;
        float frac = ang / kTwoPi;
        if (frac >= 0.15f && frac <= 0.35f && carVel.x < 0.0f) {
            mLoopTopReached = true;
        }
        if (frac >= 0.20f && frac <= 0.30f && carVel.x < 0.0f) {
            SetLoopState(true);  // enterRight @ 0xa5453..0xa5467
        } else if (frac >= 0.10f && frac < 0.20f && carVel.x > 0.0f) {
            SetLoopState(false); // enterLeft @ 0xa548a..0xa549a
        }
    }
}

static float ComputeRooftopY(int i) {
    // Exact StageRoofTops::vt[0x024] @ 0x142108..0x1422f6 (shifted -350.0f so building 0 starts near y=0)
    double fi = (double)i;
    double s = 1.8 * sin(3.1 * fi)
             + 2.0 * sin(4.8 * fi)
             + 2.0 * sin(2.1 * fi + 2.0)
             + 1.2 * sin(1.3 * fi + 1.0)
             + 1.6 * sin(1.1 * fi + 1.0);
    s *= (fi / 100.0);
    double off = (i > 109)
        ? (350.0 + (double)(i - 100) * 0.6)
        : (350.0 - 30.0 * fabs(sin(0.03 * fi)));
    return (float)((int)(off + s - 350.0)); // Exact 0x1422f2 cvttss2si eax, xmm0 (eliminates all 0<dH<0.5m micro-steps!)
}

void Terrain::EnsureBuildingsUpTo(float maxX) const {
    if (mStageType != STAGE_ROOFTOPS) return;
    while (mBuildingCount < MAX_CACHED_BUILDINGS && mNextBuildingX <= maxX) {
        int i = mBuildingCount;
        float w = 40.0f; // vt[0x020] @ 0x1436a2
        if (i > 0) {
            int r = ((int)(sin((double)i) * 1000.0)) % 3;
            if (r < 0) r = -r;
            w = (float)(15 + r * 5); // 15, 20, or 25 m
        }
        int m = i % 12;
        // Exact StageRoofTops::vt[0x01c] @ 0x13ff4a..0x13ffb2: gap is BEFORE building i!
        float gapBefore = 0.0f;
        if (i > 0 && (m == 0 || m == 4 || m == 6 || m == 9)) {
            gapBefore = (float)((int)(5.0f + 5.0f * (float)i / 45.0f));
        }
        int style = (m == 1 || m == 4 || m == 5 || m == 7 || m == 10 || m == 11) ? 0 : 1; // vt[0x028] @ 0x13feb8
        float baseY = ComputeRooftopY(i);

        // Exact 0x5ffad..0x6008a height clamps relative to previous building
        if (i >= 1) {
            const CachedBuildingDef& prev = mBuildings[i - 1];
            if (gapBefore > 2.0f) {
                float cap = prev.roofBaseY + (float)(i / 20 - 3);
                if (baseY > cap) baseY = cap;
            } else if (fabsf(baseY - prev.roofBaseY) < 0.01f) {
                baseY = prev.roofBaseY + 3.0f;
            }
            if (baseY - prev.roofBaseY > 10.0f) {
                baseY = prev.roofBaseY + 10.0f;
            }
        }

        CachedBuildingDef& b = mBuildings[i];
        b.x0 = mNextBuildingX + gapBefore;
        b.x1 = b.x0 + w;
        b.width = w;
        b.gapBefore = gapBefore;
        b.roofBaseY = baseY;
        b.roofY = baseY + 2.35f; // Physical top surface @ 0x6019e
        b.style = style;
        b.hasRamp = false;
        b.hasPlank = false;
        b.plankX0 = b.plankY0 = b.plankX1 = b.plankY1 = 0.0f;
        b.hasChimney = false;
        b.chimneyX = 0.0f;
        b.chimneyY = 0.0f;

        // Exact 3 mutually exclusive branches @ 0x6082e..0x60a66
        if (i >= 1) {
            CachedBuildingDef& prev = mBuildings[i - 1];
            float dH = b.roofBaseY - prev.roofBaseY;
            if (gapBefore > 2.0f) {
                // Branch A (0x60843..0x608fe): launch ramp ONLY before gaps
                if (gapBefore > 11.0f || dH > -2.0f) {
                    prev.hasRamp = true;
                }
            } else if (dH > 0.0f) {
                // Branch B (0x60903..0x609c7): diagonal BridgeWoodBlock step plank (0x5ec60)
                float yLow  = prev.roofY;
                float yHigh = b.roofY + 0.05f;
                float dY = yHigh - yLow;
                float xStart = b.x0 - 3.0f - (dY > 5.0f ? 1.5f : 0.0f) - (dY > 7.0f ? 1.0f : 0.0f);
                prev.hasPlank = true;
                prev.plankX0 = xStart;
                prev.plankY0 = yLow;
                prev.plankX1 = b.x0 - 0.5f;
                prev.plankY1 = yHigh;
            } else if (b.width > 10.0f && (i % 7 == 6)) {
                // Branch C (0x609cc..0x60a66): static chimney + leaned plank on prev roof (edx = i % 6 @ 0x609fe/0x60a44)
                float prevCx = 0.5f * (prev.x0 + prev.x1);
                float chX = prevCx - 4.0f + 2.0f * (float)(i % 6);
                if (chX < prev.x0 + 4.0f) chX = prev.x0 + 4.0f;
                if (chX > prev.x1 - 1.5f) chX = prev.x1 - 1.5f;
                prev.hasChimney = true;
                prev.chimneyX = chX;
                prev.chimneyY = prev.roofY + 0.51f; // Exact 0x60a36 (+2.86f -> bottom -0.24m, top +1.26m)
            }
        }
        mBuildingCount++;
        mNextBuildingX = b.x1;
    }
}

bool Terrain::GetRooftopTopSurfaceY(float x, float itemHalfW, float& outTopY) const {
    if (mStageType != STAGE_ROOFTOPS) return false;
    EnsureBuildingsUpTo(x + itemHalfW + 40.0f);

    const float qL = x - itemHalfW;
    const float qR = x + itemHalfW;
    bool centerOnSurface = false;
    float topY = -1e9f;

    for (int i = 0; i < mBuildingCount; ++i) {
        const CachedBuildingDef& b = mBuildings[i];
        if (b.x0 > qR + 6.0f) break;
        if (b.x1 + 6.0f < qL) continue;

        // 1. Building roof (and adjacent taller building wall protection within [qL, qR])
        if (b.x1 >= qL && b.x0 <= qR) {
            if (b.roofY > topY) topY = b.roofY;
            if (x >= b.x0 && x <= b.x1) centerOnSurface = true;
        }

        // 2. Branch A: launch ramp trapezoid (x1-5.0 .. x1, baseY = roofBaseY + 1.95f)
        if (b.hasRamp) {
            const float rx0 = b.x1 - 5.0f;
            const float rx1 = b.x1;
            if (rx1 >= qL && rx0 <= qR) {
                const float baseY = b.roofBaseY + 1.95f;
                const float sx = fminf(qR, rx1);
                const float rxTopStart = b.x1 - 1.60f;
                float ry = baseY + 2.52f;
                if (sx < rxTopStart) {
                    float t = (sx - rx0) / 3.40f;
                    if (t < 0.0f) t = 0.0f;
                    ry = baseY + 0.10f + t * 2.42f;
                }
                if (ry > topY) topY = ry;
                if (x >= rx0 && x <= rx1) centerOnSurface = true;
            }
        }

        // 3. Branch B: diagonal BridgeWoodBlock step plank
        if (b.hasPlank) {
            const float px0 = b.plankX0;
            const float px1 = b.plankX1;
            if (px1 >= qL && px0 <= qR && px1 > px0 + 0.001f) {
                const float dx = px1 - px0;
                const float dy = b.plankY1 - b.plankY0;
                const float invCos = sqrtf(dx * dx + dy * dy) / dx;
                const float sx = fminf(qR, px1);
                float t = (sx - px0) / dx;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                float py = b.plankY0 + t * dy + 0.16f * invCos;
                if (py > topY) topY = py;
                if (x >= px0 && x <= px1) centerOnSurface = true;
            }
        }

        // 4. Branch C: static chimney box & leaned BridgeWoodBlock ramp
        if (b.hasChimney) {
            const float chL = b.chimneyX - 1.0f;
            const float chR = b.chimneyX + 1.0f;
            if (chR >= qL && chL <= qR) {
                float cy = b.chimneyY + 0.75f;
                if (cy > topY) topY = cy;
                if (x >= chL && x <= chR) centerOnSurface = true;
            }
            const float px0 = b.chimneyX - 3.50f;
            const float py0 = b.chimneyY - 0.48f;
            const float px1 = b.chimneyX - 0.95f;
            const float py1 = b.chimneyY + 0.97f;
            if (px1 >= qL && px0 <= qR) {
                const float dx = px1 - px0;
                const float dy = py1 - py0;
                const float invCos = sqrtf(dx * dx + dy * dy) / dx;
                const float sx = fminf(qR, px1);
                float t = (sx - px0) / dx;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                float py = py0 + t * dy + 0.16f * invCos;
                if (py > topY) topY = py;
                if (x >= px0 && x <= px1) centerOnSurface = true;
            }
        }
    }

    if (!centerOnSurface) return false;
    outTopY = topY;
    return true;
}

float Terrain::GetRooftopFallLimitY(float x) const {
    if (mStageType != STAGE_ROOFTOPS) return -1e6f;
    EnsureBuildingsUpTo(x + 20.0f);
    float refY = 0.0f;
    for (int i = 0; i < mBuildingCount; ++i) {
        if (x < mBuildings[i].x0) {
            refY = (i > 0 && mBuildings[i - 1].roofY < mBuildings[i].roofY) ? mBuildings[i - 1].roofY : mBuildings[i].roofY;
            break;
        }
        refY = mBuildings[i].roofY;
        if (x <= mBuildings[i].x1) break;
    }
    return refY - 19.0f;
}

void Terrain::InitRooftopsPool() {
    if (mStageType != STAGE_ROOFTOPS) return;
    EnsureBuildingsUpTo(120.0f);
    UpdateRooftops(0.0f);
}

void Terrain::DestroyRooftopsPool() {
    for (int i = 0; i < MAX_ACTIVE_BUILDINGS; ++i) {
        if (mWorld) {
            if (mActiveBuildings[i].rampBody) mWorld->DestroyBody(mActiveBuildings[i].rampBody);
            if (mActiveBuildings[i].body)     mWorld->DestroyBody(mActiveBuildings[i].body);
        }
        mActiveBuildings[i].rampBody = NULL;
        mActiveBuildings[i].body = NULL;
        mActiveBuildings[i].buildingIdx = -1;
    }
    for (int p = 0; p < MAX_ROOF_PLANKS; ++p) {
        if (mWorld && mActivePlanks[p].body) {
            mWorld->DestroyBody(mActivePlanks[p].body);
        }
        mActivePlanks[p].body = NULL;
        mActivePlanks[p].buildingIdx = -1;
    }
}

void Terrain::UpdateRooftops(float carX) {
    if (mStageType != STAGE_ROOFTOPS || !mWorld) return;
    EnsureBuildingsUpTo(carX + 80.0f);
    const float winL = carX - 30.0f;
    const float winR = carX + 55.0f;

    // 1. Evict buildings & planks outside active window (chimneys/ramps on buildingBody destroy with it)
    for (int s = 0; s < MAX_ACTIVE_BUILDINGS; ++s) {
        int bi = mActiveBuildings[s].buildingIdx;
        if (bi < 0) continue;
        if (mBuildings[bi].x1 < winL || mBuildings[bi].x0 > winR) {
            if (mActiveBuildings[s].rampBody) mWorld->DestroyBody(mActiveBuildings[s].rampBody);
            if (mActiveBuildings[s].body)     mWorld->DestroyBody(mActiveBuildings[s].body);
            mActiveBuildings[s].rampBody = NULL;
            mActiveBuildings[s].body = NULL;
            mActiveBuildings[s].buildingIdx = -1;
        }
    }
    for (int p = 0; p < MAX_ROOF_PLANKS; ++p) {
        int bi = mActivePlanks[p].buildingIdx;
        if (bi < 0) continue;
        if (mBuildings[bi].x1 < winL || mBuildings[bi].x0 > winR) {
            if (mActivePlanks[p].body) mWorld->DestroyBody(mActivePlanks[p].body);
            mActivePlanks[p].body = NULL;
            mActivePlanks[p].buildingIdx = -1;
        }
    }

    // 2. Spawn missing buildings in window (<= 8 buildings + <= 4 ramps + <= 6 planks, 0 extra bodies for chimneys)
    for (int i = 0; i < mBuildingCount; ++i) {
        const CachedBuildingDef& b = mBuildings[i];
        if (b.x1 < winL) continue;
        if (b.x0 > winR) break;
        bool already = false;
        for (int s = 0; s < MAX_ACTIVE_BUILDINGS; ++s) {
            if (mActiveBuildings[s].buildingIdx == i) { already = true; break; }
        }
        if (already) continue;
        int freeSlot = -1;
        for (int s = 0; s < MAX_ACTIVE_BUILDINGS; ++s) {
            if (mActiveBuildings[s].buildingIdx < 0) { freeSlot = s; break; }
        }
        if (freeSlot < 0) break;

        // Building static box: hx = 0.5*w + 0.10f, top = b.roofY (roofBaseY + 2.35f), hy = 35m (70m deep so falling cars cannot go underneath)
        b2BodyDef bd;
        bd.type = b2_staticBody;
        bd.position.Set(0.5f * (b.x0 + b.x1), b.roofY - 35.0f);
        b2Body* body = mWorld->CreateBody(&bd);
        b2PolygonShape box;
        box.SetAsBox(b.width * 0.5f + 0.10f, 35.0f);
        b2FixtureDef fd;
        fd.shape = &box;
        fd.friction = 0.5f; // Hardcoded 0x6026c (0x3f000000)
        fd.restitution = 0.0f;
        fd.filter.categoryBits = CAT_TERRAIN;
        fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
        body->CreateFixture(&fd);

        // Branch A (0x5fb54): launch ramp ONLY before gaps (5.0 x 2.42m trapezoid)
        b2Body* rampBody = NULL;
        if (b.hasRamp) {
            b2BodyDef rbd;
            rbd.type = b2_staticBody;
            rbd.position.Set(b.x1 - 2.50f, b.roofBaseY + 1.95f);
            rampBody = mWorld->CreateBody(&rbd);
            b2Vec2 verts[4];
            verts[0].Set(-2.50f, 0.10f);
            verts[1].Set( 2.50f, 0.10f);
            verts[2].Set( 2.50f, 2.52f);
            verts[3].Set( 0.90f, 2.52f);
            b2PolygonShape trap;
            trap.Set(verts, 4);
            b2FixtureDef rfd;
            rfd.shape = &trap;
            rfd.friction = 0.5f; // Exact 0x5fcac
            rfd.restitution = 0.0f;
            rfd.density = 1.0f;
            rfd.filter.categoryBits = CAT_TERRAIN;
            rfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
            rampBody->CreateFixture(&rfd);
        }

        // Branch B (0x5ec60): diagonal BridgeWoodBlock plank on step-ups without gap
        if (b.hasPlank) {
            int freePk = -1;
            for (int p = 0; p < MAX_ROOF_PLANKS; ++p) {
                if (mActivePlanks[p].buildingIdx < 0) { freePk = p; break; }
            }
            if (freePk >= 0) {
                float dx = b.plankX1 - b.plankX0;
                float dy = b.plankY1 - b.plankY0;
                float len = sqrtf(dx * dx + dy * dy);
                float ang = atan2f(dy, dx);
                b2BodyDef pbd;
                pbd.type = b2_staticBody;
                pbd.position.Set(0.5f * (b.plankX0 + b.plankX1), 0.5f * (b.plankY0 + b.plankY1));
                pbd.angle = ang;
                b2Body* pkBody = mWorld->CreateBody(&pbd);
                b2PolygonShape pbox;
                pbox.SetAsBox(len * 0.5f, 0.16f); // Exact 0.32m height @ 0x5eeff (BridgeWoodBlock 64x32 * 0.01f)
                b2FixtureDef pfd;
                pfd.shape = &pbox;
                pfd.friction = 0.5f; // Exact 0x5edd2
                pfd.restitution = 0.0f;
                pfd.filter.categoryBits = CAT_TERRAIN;
                pfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                pkBody->CreateFixture(&pfd);
                mActivePlanks[freePk].buildingIdx = i;
                mActivePlanks[freePk].body = pkBody;
                mActivePlanks[freePk].x0 = b.plankX0;
                mActivePlanks[freePk].y0 = b.plankY0;
                mActivePlanks[freePk].x1 = b.plankX1;
                mActivePlanks[freePk].y1 = b.plankY1;
            }
        }

        // Branch C (0x5f63a..0x5fa50): static chimney fixture + leaned BridgeWoodBlock ramp on buildingBody (0 extra bodies!)
        if (b.hasChimney) {
            float bCenterX = 0.5f * (b.x0 + b.x1);
            float bCenterY = b.roofY - 35.0f;

            // Chimney static box fixture: 2.0 x 1.5m (hx=1.0, hy=0.75 @ 0x5f73e..0x5f884)
            b2PolygonShape cbox;
            cbox.SetAsBox(1.0f, 0.75f, b2Vec2(b.chimneyX - bCenterX, b.chimneyY - bCenterY), 0.0f);
            b2FixtureDef cfd;
            cfd.shape = &cbox;
            cfd.density = 1.0f;
            cfd.friction = 0.5f;
            cfd.restitution = 0.0f;
            cfd.filter.categoryBits = CAT_TERRAIN;
            cfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
            body->CreateFixture(&cfd);

            // Leaned BridgeWoodBlock ramp fixture (0x5f9dd..0x5fa50 -> 0x5ec60)
            float rx0 = b.chimneyX - 3.50f;
            float ry0 = b.chimneyY - 0.48f;
            float rx1 = b.chimneyX - 0.95f;
            float ry1 = b.chimneyY + 0.97f;
            float rdx = rx1 - rx0;
            float rdy = ry1 - ry0;
            float rlen = sqrtf(rdx * rdx + rdy * rdy);
            float rang = atan2f(rdy, rdx);
            b2Vec2 rmid(0.5f * (rx0 + rx1) - bCenterX, 0.5f * (ry0 + ry1) - bCenterY);
            b2PolygonShape rpbox;
            rpbox.SetAsBox(rlen * 0.5f, 0.16f, rmid, rang);
            b2FixtureDef rpfd;
            rpfd.shape = &rpbox;
            rpfd.density = 1.0f;
            rpfd.friction = 0.5f;
            rpfd.restitution = 0.0f;
            rpfd.filter.categoryBits = CAT_TERRAIN;
            rpfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
            body->CreateFixture(&rpfd);
        }

        mActiveBuildings[freeSlot].buildingIdx = i;
        mActiveBuildings[freeSlot].body = body;
        mActiveBuildings[freeSlot].rampBody = rampBody;
    }
}

void Terrain::UpdateStageMechanics(float dt, const b2Vec2& carPos, b2Body* carChassis) {
    if (mStageType == STAGE_XMAS) {
        UpdatePresents(carPos, carChassis);
    } else if (mStageType == STAGE_ARCTICCAVE) {
        UpdateIceShards(dt, carPos);
    } else if (mStageType == STAGE_ROLLERCOASTER) {
        b2Vec2 carVel = carChassis ? carChassis->GetLinearVelocity() : b2Vec2_zero;
        UpdateLoops(carPos, carVel);
    } else if (mStageType == STAGE_ROOFTOPS) {
        UpdateRooftops(carPos.x);
    } else if (mStageType == STAGE_HAUNTED) {
        UpdateHaunted(dt, carPos, carChassis);
    } else if (mStageType == STAGE_NORTHPOLE) {
        UpdateNorthpole(dt, carPos, carChassis);
    }
}

void Terrain::RenderMudOverlay(float camX, float camY, float zoom) {
    (void)camY;
    if (!mStageConfig || mStageConfig->has_mud_pools == 0 || mTexLiquid.GetWidth() <= 0) return;

    float safeZoom = (zoom > 0.05f) ? zoom : 0.05f;
    float halfW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * safeZoom);
    float minVisX = camX - halfW - 2.0f;
    float maxVisX = camX + halfW + 2.0f;

    float poolSurfY[32];
    float p0 = 0.0f, p1 = 0.0f;
    float searchX = minVisX;
    for (int pi = 0; pi < 4; ++pi) {
        if (!FindLiquidPitSpanInRange(mStageType, searchX, maxVisX, &p0, &p1)) break;
        const MudBasinCache* bc = GetOrBuildMudBasinCache(p0, p1);
        EvalCachedMudSurface(bc, mAnimTime, poolSurfY);
        uint32_t liquidCol = (mStageType == STAGE_VOLCANO) ? 0xE8FFFFFF : ((mStageType == STAGE_BEACH) ? 0xA8FFFFFF : 0xB8FFFFFF);
        Renderer2D::DrawTexturedRibbon(&mTexLiquid, bc->xs, poolSurfY, bc->floorY, bc->count, liquidCol, 0.10f);
        searchX = p1 + 1.0f;
    }
}

// ============================================================================
// StageHaunted (stage #19, type = 7) 1:1 implementation
// References: libgame_x86.so @ 0x142f00, 0x14305c, 0x143110, 0x6db0e,
//             0x80a32 (HauntedBridge), 0x8202a (HauntedGraveyard), 0x84a26 (Pumpkin)
// ============================================================================

struct HauntedAtlasFrame {
    float x, y, w, h; // upright sprite w x h; if rotated==true, atlas rect is h x w
    bool rotated;
};

enum HauntedFrameId {
    HF_BAT0 = 0, HF_BAT1, HF_BAT2, HF_BAT3, HF_BAT4, HF_BAT5, HF_BAT6,
    HF_BRIDGE,
    HF_HOUSE,
    HF_MIST,
    HF_PUMPKIN1, HF_PUMPKIN2, HF_PUMPKIN3, HF_PUMPKIN4, HF_PUMPKIN5,
    HF_PUMPKIN_WHOLE,
    HF_TREE_BRANCH0, HF_TREE_BRANCH1, HF_TREE_BRANCH2, HF_TREE_BRANCH3,
    HF_TREE_ROOT,
    HF_TREE0, HF_TREE1, HF_TREE2,
    HF_TOMB1, HF_TOMB2, HF_TOMB3,
    HF_COUNT
};

// Exact rects from assets/atlas/haunted.plist (512x512)
static const HauntedAtlasFrame kHauntedFrames[HF_COUNT] = {
    /* HF_BAT0 */         { 260.0f,  26.0f,  40.0f,  12.0f, false },
    /* HF_BAT1 */         { 260.0f,  40.0f,  34.0f,  15.0f, false },
    /* HF_BAT2 */         { 129.0f, 427.0f,  29.0f,  25.0f, false },
    /* HF_BAT3 */         {  83.0f, 434.0f,  44.0f,  16.0f, false },
    /* HF_BAT4 */         { 260.0f,   2.0f,  40.0f,  22.0f, false },
    /* HF_BAT5 */         {  38.0f, 434.0f,  43.0f,  19.0f, false },
    /* HF_BAT6 */         { 358.0f, 270.0f,  32.0f,  21.0f, false },
    /* HF_BRIDGE */       { 306.0f, 294.0f, 128.0f,  64.0f, true  },
    /* HF_HOUSE */        {   2.0f,   2.0f, 256.0f, 290.0f, false },
    /* HF_MIST */         {   2.0f, 294.0f, 160.0f,  34.0f, true  },
    /* HF_PUMPKIN1 */     {   2.0f, 456.0f,  72.0f,  53.0f, false },
    /* HF_PUMPKIN2 */     {  76.0f, 455.0f,  50.0f,  70.0f, true  },
    /* HF_PUMPKIN3 */     { 388.0f, 426.0f,  48.0f,  66.0f, false },
    /* HF_PUMPKIN4 */     { 431.0f, 336.0f,  88.0f,  69.0f, true  },
    /* HF_PUMPKIN5 */     { 388.0f,   2.0f, 118.0f,  48.0f, false },
    /* HF_PUMPKIN_WHOLE */{ 260.0f, 164.0f, 128.0f,  96.0f, true  },
    /* HF_TREE_BRANCH0 */ { 160.0f, 427.0f, 113.0f,  80.0f, false },
    /* HF_TREE_BRANCH1 */ { 388.0f,  52.0f, 112.0f, 117.0f, true  },
    /* HF_TREE_BRANCH2 */ {  96.0f, 294.0f, 131.0f,  90.0f, true  },
    /* HF_TREE_BRANCH3 */ { 388.0f, 166.0f, 102.0f, 116.0f, true  },
    /* HF_TREE_ROOT */    {  38.0f, 294.0f, 138.0f,  56.0f, true  },
    /* HF_TREE0 */        { 275.0f, 424.0f,  80.0f, 111.0f, true  },
    /* HF_TREE1 */        { 372.0f, 336.0f,  70.0f,  57.0f, true  },
    /* HF_TREE2 */        { 306.0f,   2.0f,  79.0f,  94.0f, false },
    /* HF_TOMB1 */        { 188.0f, 294.0f, 116.0f, 128.0f, false },
    /* HF_TOMB2 */        { 260.0f,  98.0f,  64.0f, 124.0f, true  },
    /* HF_TOMB3 */        { 392.0f, 270.0f, 104.0f,  64.0f, false },
};

static inline void DrawHauntedFrame(Texture* atlas, int frameId, float cx, float cy,
                                    float worldW, float worldH, float angle = 0.0f,
                                    unsigned int color = 0xFFFFFFFFu) {
    if (!atlas || atlas->GetWidth() <= 0 || frameId < 0 || frameId >= HF_COUNT) return;
    const HauntedAtlasFrame& f = kHauntedFrames[frameId];
    const float invAtlas = 1.0f / 512.0f;
    const float aw = f.rotated ? f.h : f.w;
    const float ah = f.rotated ? f.w : f.h;
    float u0 = f.x * invAtlas;
    float v0 = f.y * invAtlas;
    float u1 = (f.x + aw) * invAtlas;
    float v1 = (f.y + ah) * invAtlas;
    Renderer2D::DrawSpriteUV(atlas, cx, cy, worldW, worldH, u0, v0, u1, v1, f.rotated, angle, color);
}

enum SkeletonFrameId {
    SK_HEAD = 0, SK_BODY, SK_ARM, SK_HAND, SK_LEG1, SK_LEG2, SK_FOOT,
    SK_COUNT
};

// Exact rects from assets/atlas/skeleton.plist (128x256)
static const HauntedAtlasFrame kSkeletonFrames[SK_COUNT] = {
    /* SK_HEAD */ {   2.0f,  30.0f, 71.0f,  86.0f, true  },
    /* SK_BODY */ {   2.0f, 119.0f, 58.0f, 128.0f, false },
    /* SK_ARM  */ {   2.0f, 103.0f, 14.0f,  68.0f, true  },
    /* SK_HAND */ {   2.0f,   2.0f, 26.0f,  98.0f, true  },
    /* SK_LEG1 */ {  90.0f,  86.0f, 26.0f,  79.0f, false },
    /* SK_LEG2 */ { 102.0f,   2.0f, 22.0f,  82.0f, false },
    /* SK_FOOT */ {  62.0f, 167.0f, 64.0f,  26.0f, false },
};

static inline void DrawSkeletonFrame(Texture* atlas, int frameId, float cx, float cy,
                                     float worldW, float worldH, float angle = 0.0f,
                                     unsigned int color = 0xFFFFFFFFu, bool flipX = true) {
    if (!atlas || atlas->GetWidth() <= 0 || frameId < 0 || frameId >= SK_COUNT) return;
    const HauntedAtlasFrame& f = kSkeletonFrames[frameId];
    const float invW = 1.0f / 128.0f;
    const float invH = 1.0f / 256.0f;
    const float aw = f.rotated ? f.h : f.w;
    const float ah = f.rotated ? f.w : f.h;
    float u0 = f.x * invW;
    float v0 = f.y * invH;
    float u1 = (f.x + aw) * invW;
    float v1 = (f.y + ah) * invH;
    if (flipX) {
        if (f.rotated) {
            float tmp = v0; v0 = v1; v1 = tmp; // horizontal flip under CCW_90 mapping
        } else {
            float tmp = u0; u0 = u1; u1 = tmp; // horizontal flip under upright mapping
        }
    }
    Renderer2D::DrawSpriteUV(atlas, cx, cy, worldW, worldH, u0, v0, u1, v1, f.rotated, angle, color);
}

static inline int HauntedSubtypeForIndex(int i) {
    // Exact libgame_x86.so @ 0x142f00 (r = i % 14)
    int r = i % 14;
    if (r == 0 || r == 4 || r == 7 || r == 10) return 0; // Pumpkin
    if (r == 2 || r == 5 || r == 9 || r == 13) return 1; // HauntedGraveyard
    return 2;                                            // HauntedBridge
}

void Terrain::InitHauntedPool() {
    mHauntedCompCount = 0;
    mNextHauntedX = 45.0f;
    mHauntedCumShift = 0.0f;
    mActiveHauntedBridgeIdx = -1;
    mHauntedBridgeStartX = mHauntedBridgeEndX = 0.0f;
    mHauntedBridgeStartY = mHauntedBridgeEndY = 0.0f;
    mHauntedBridgePlankW = 0.0f;
    mHauntedBridgePlankCount = 0;
    mHauntedBridgeAnchor = NULL;
    for (int i = 0; i < MAX_HAUNTED_BRIDGE_PLANKS; ++i) {
        mHauntedBridgePlanks[i] = NULL;
        mHauntedBridgePrevPos[i].SetZero();
        mHauntedBridgePrevAng[i] = 0.0f;
    }
    for (int i = 0; i <= MAX_HAUNTED_BRIDGE_PLANKS; ++i) {
        mHauntedBridgeJoints[i] = NULL;
    }
    for (int i = 0; i < MAX_HAUNTED_PUMPKINS; ++i) {
        mHauntedPumpkins[i].active = false;
        mHauntedPumpkins[i].smashed = false;
        mHauntedPumpkins[i].compIndex = -1;
        mHauntedPumpkins[i].subIdx = 0;
        mHauntedPumpkins[i].radius = 0.34f;
        mHauntedPumpkins[i].x = mHauntedPumpkins[i].y = 0.0f;
        mHauntedPumpkins[i].body = NULL;
        mHauntedPumpkins[i].prevPos.SetZero();
        mHauntedPumpkins[i].prevAngle = 0.0f;
    }
    for (int i = 0; i < MAX_PUMPKIN_SHARDS; ++i) {
        mPumpkinShards[i].active = false;
        mPumpkinShards[i].partIdx = 0;
        mPumpkinShards[i].x = mPumpkinShards[i].y = 0.0f;
        mPumpkinShards[i].vx = mPumpkinShards[i].vy = 0.0f;
        mPumpkinShards[i].angle = mPumpkinShards[i].angVel = 0.0f;
        mPumpkinShards[i].life = mPumpkinShards[i].maxLife = 0.0f;
    }
    for (int z = 0; z < MAX_ZOMBIES; ++z) {
        mZombies[z].active = false;
        mZombies[z].disturbed = false;
        mZombies[z].compIndex = -1;
        mZombies[z].minX = mZombies[z].maxX = 0.0f;
        mZombies[z].walkPhase = 0.0f;
        mZombies[z].dir = -1.0f;
        mZombies[z].groundY = 0.0f;
        mZombies[z].age = 0.0f;
        mZombies[z].fadeTimer = 0.0f;
        mZombies[z].spawnX = 0.0f;
        for (int p = 0; p < ZOMBIE_PARTS; ++p) {
            mZombies[z].parts[p] = NULL;
            mZombies[z].prevPos[p].SetZero();
            mZombies[z].prevAngle[p] = 0.0f;
        }
        for (int j = 0; j < ZOMBIE_JOINTS; ++j) {
            mZombies[z].joints[j] = NULL;
            mZombies[z].jointBroken[j] = false;
        }
    }
    mHauntedTreeAnchor = NULL;
    for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
        mHauntedTrees[t].active = false;
        mHauntedTrees[t].compIndex = -1;
        mHauntedTrees[t].treeOrd = 0;
        mHauntedTrees[t].rootX = mHauntedTrees[t].rootY = 0.0f;
        for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
            mHauntedTrees[t].parts[p].body = NULL;
            mHauntedTrees[t].parts[p].revJoint = NULL;
            mHauntedTrees[t].parts[p].distJoint = NULL;
            mHauntedTrees[t].parts[p].broken = false;
            mHauntedTrees[t].parts[p].ghosted = false;
            mHauntedTrees[t].parts[p].fadeTimer = 0.0f;
            mHauntedTrees[t].parts[p].prevPos.SetZero();
            mHauntedTrees[t].parts[p].prevAngle = 0.0f;
            mHauntedTrees[t].parts[p].worldPos.SetZero();
            mHauntedTrees[t].parts[p].angle = 0.0f;
        }
    }
    for (int i = 0; i < MAX_HAUNTED_BATS; ++i) {
        mHauntedBats[i].active = false;
        mHauntedBats[i].scattered = false;
        mHauntedBats[i].compIndex = -1;
        mHauntedBats[i].x = mHauntedBats[i].y = 0.0f;
        mHauntedBats[i].vx = mHauntedBats[i].vy = 0.0f;
        mHauntedBats[i].animTime = 0.0f;
        mHauntedBats[i].frameInterval = 0.055f;
        mHauntedBats[i].scale = 1.0f;
    }
    mHauntedBatCompIdx = -1;
    mHauntedLightningCompIdx = -1;
    mHauntedLightningTimer = 0.0f;
    mHauntedLightningDuration = 0.55f;
    mHauntedLightningCooldown = 0.0f;
    mHauntedLightningX = mHauntedLightningY = 0.0f;
    mHauntedFlashAlpha = 0.0f;
    mPumpkinSplatCooldown = 0.0f;
    mBoneCrackCooldown = 0.0f;
    if (mStageType == STAGE_HAUNTED) {
        if (mWorld) {
            b2BodyDef abd;
            abd.type = b2_staticBody;
            abd.position.Set(0.0f, 0.0f);
            mHauntedTreeAnchor = mWorld->CreateBody(&abd);
        }
        EnsureHauntedCompsUpTo(300.0f);
    }
}

void Terrain::DestroyHauntedBridge() {
    if (!mWorld) return;
    // Strict two-pass teardown: ALL joints first, THEN ALL bodies
    for (int i = 0; i <= MAX_HAUNTED_BRIDGE_PLANKS; ++i) {
        if (mHauntedBridgeJoints[i]) {
            mWorld->DestroyJoint(mHauntedBridgeJoints[i]);
            mHauntedBridgeJoints[i] = NULL;
        }
    }
    for (int i = 0; i < MAX_HAUNTED_BRIDGE_PLANKS; ++i) {
        if (mHauntedBridgePlanks[i]) {
            mWorld->DestroyBody(mHauntedBridgePlanks[i]);
            mHauntedBridgePlanks[i] = NULL;
        }
    }
    if (mHauntedBridgeAnchor) {
        mWorld->DestroyBody(mHauntedBridgeAnchor);
        mHauntedBridgeAnchor = NULL;
    }
    mHauntedBridgePlankCount = 0;
    mActiveHauntedBridgeIdx = -1;
}

void Terrain::ReleaseHauntedTree(int slotIdx) {
    if (slotIdx < 0 || slotIdx >= MAX_HAUNTED_TREES) return;
    HauntedTreeSlot& tr = mHauntedTrees[slotIdx];
    // Strict two-pass teardown: ALL joints first, THEN ALL bodies
    if (mWorld) {
        for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
            if (tr.parts[p].distJoint) { mWorld->DestroyJoint(tr.parts[p].distJoint); tr.parts[p].distJoint = NULL; }
            if (tr.parts[p].revJoint)  { mWorld->DestroyJoint(tr.parts[p].revJoint);  tr.parts[p].revJoint  = NULL; }
        }
        for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
            if (tr.parts[p].body) { mWorld->DestroyBody(tr.parts[p].body); tr.parts[p].body = NULL; }
        }
    }
    tr.active = false;
    tr.compIndex = -1;
}

void Terrain::SpawnHauntedTree(int compIdx, float rootX, int treeOrd) {
    if (!mWorld || !mHauntedTreeAnchor) return;
    int freeSlot = -1;
    for (int s = 0; s < MAX_HAUNTED_TREES; ++s) {
        if (!mHauntedTrees[s].active) { freeSlot = s; break; }
    }
    if (freeSlot < 0) return;

    float rootY = fminf(GetHeightAtX(rootX), fminf(GetHeightAtX(rootX - 0.35f), GetHeightAtX(rootX + 0.35f))) - 0.15f;
    HauntedTreeSlot& tr = mHauntedTrees[freeSlot];
    tr.active = true;
    tr.compIndex = compIdx;
    tr.treeOrd = treeOrd;
    tr.rootX = rootX;
    tr.rootY = rootY;

    const float halfH[MAX_HAUNTED_TREE_PARTS] = { 1.15f, 0.95f };
    const float halfW[MAX_HAUNTED_TREE_PARTS] = { 0.26f, 0.24f };
    const float dens[MAX_HAUNTED_TREE_PARTS]  = { 0.50f, 0.40f };
    float curY = rootY;
    b2Body* prevBody = mHauntedTreeAnchor;

    for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
        HauntedTreePart& pt = tr.parts[p];
        pt.body = NULL;
        pt.revJoint = NULL;
        pt.distJoint = NULL;
        pt.broken = false;
        pt.ghosted = false;
        pt.fadeTimer = 0.0f;

        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position.Set(rootX, curY + halfH[p]);
        bd.linearDamping = 0.05f;
        bd.angularDamping = 0.05f;
        b2Body* b = mWorld->CreateBody(&bd);
        if (!b) break;

        b2PolygonShape box;
        box.SetAsBox(halfW[p], halfH[p]);
        b2FixtureDef fd;
        fd.shape = &box;
        fd.density = dens[p];
        fd.friction = 0.8f; // 0x819b1: 0.8f
        fd.restitution = 0.05f;
        fd.filter.categoryBits = CAT_OBSTACLE;
        // Rooted lower trunk excludes CAT_TERRAIN while intact (added back on break so debris lands on ground)
        fd.filter.maskBits = (p == 0)
            ? (CAT_CHASSIS | CAT_WHEEL | CAT_OBSTACLE)
            : (CAT_CHASSIS | CAT_WHEEL | CAT_TERRAIN | CAT_OBSTACLE);
        b->CreateFixture(&fd);

        pt.body = b;
        pt.worldPos = b->GetPosition();
        pt.prevPos = pt.worldPos;
        pt.angle = 0.0f;
        pt.prevAngle = 0.0f;

        // 0x8148f: b2RevoluteJoint + 0x81563: b2DistanceJoint spring (limit > break threshold 0.06 rad!)
        b2Vec2 anchorPt(rootX, curY);
        b2RevoluteJointDef rjd;
        rjd.Initialize(prevBody, b, anchorPt);
        rjd.collideConnected = false;
        rjd.enableLimit = true;
        rjd.lowerAngle = -0.09f;
        rjd.upperAngle =  0.09f;
        pt.revJoint = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);

        b2DistanceJointDef djd;
        b2Vec2 aA = prevBody->GetWorldPoint(prevBody->GetLocalPoint(anchorPt) + b2Vec2(-0.14f, 0.0f));
        b2Vec2 aB = b->GetWorldPoint(b2Vec2(-0.14f, -halfH[p]));
        djd.Initialize(prevBody, b, aA, aB);
        djd.length = 0.0f;
        djd.collideConnected = false;
        djd.frequencyHz = 5.5f;
        djd.dampingRatio = 0.08f;
        pt.distJoint = (b2DistanceJoint*)mWorld->CreateJoint(&djd);

        prevBody = b;
        curY += halfH[p] * 2.0f;
    }
}

void Terrain::SpawnPumpkinShards(float x, float y, float baseVx, float baseVy) {
    // Spawn all 5 shattered pumpkin pieces (haunted-pumpkin1..5) that bounce, roll on ground, and fade after 4.0s
    static const float kShardVx[5] = {  0.2f, -2.4f,  2.6f, -1.2f,  1.4f };
    static const float kShardVy[5] = {  4.0f,  3.1f,  3.3f,  2.0f,  1.6f };
    static const float kShardAv[5] = {  4.2f, -5.8f,  6.1f, -3.5f,  3.2f };
    for (int p = 0; p < 5; ++p) {
        int slot = -1;
        for (int i = 0; i < MAX_PUMPKIN_SHARDS; ++i) {
            if (!mPumpkinShards[i].active) { slot = i; break; }
        }
        if (slot < 0) slot = p % MAX_PUMPKIN_SHARDS;
        HauntedPumpkinShard& sh = mPumpkinShards[slot];
        sh.active = true;
        sh.partIdx = (uint8_t)p;
        sh.x = x + kShardVx[p] * 0.07f;
        sh.y = y + (p == 0 ? 0.24f : 0.04f);
        sh.vx = baseVx * 0.35f + kShardVx[p];
        sh.vy = baseVy * 0.22f + kShardVy[p];
        sh.angle = (float)(p - 2) * 0.25f;
        sh.angVel = kShardAv[p];
        sh.maxLife = 4.0f;
        sh.life = sh.maxLife;
    }
}

void Terrain::ReleaseHauntedZombie(int slotIdx) {
    if (slotIdx < 0 || slotIdx >= MAX_ZOMBIES) return;
    HauntedZombieSlot& zm = mZombies[slotIdx];
    if (mWorld) {
        // Strict two-pass teardown: ALL joints first, THEN ALL bodies
        for (int j = 0; j < ZOMBIE_JOINTS; ++j) {
            if (zm.joints[j]) {
                mWorld->DestroyJoint(zm.joints[j]);
                zm.joints[j] = NULL;
            }
            zm.jointBroken[j] = false;
        }
        for (int p = 0; p < ZOMBIE_PARTS; ++p) {
            if (zm.parts[p]) {
                mWorld->DestroyBody(zm.parts[p]);
                zm.parts[p] = NULL;
            }
        }
    }
    zm.active = false;
    zm.disturbed = false;
    zm.compIndex = -1;
}

void Terrain::SpawnHauntedZombie(int compIdx, float x, float groundY, float minX, float maxX) {
    if (!mWorld) return;
    int freeZ = -1;
    for (int s = 0; s < MAX_ZOMBIES; ++s) {
        if (!mZombies[s].active) { freeZ = s; break; }
    }
    if (freeZ < 0) return;

    HauntedZombieSlot& zm = mZombies[freeZ];
    zm.active = true;
    zm.disturbed = false;
    zm.compIndex = compIdx;
    zm.minX = minX;
    zm.maxX = maxX;
    zm.walkPhase = 0.0f;
    zm.dir = -1.0f;
    zm.groundY = groundY;
    zm.age = 0.0f;
    zm.fadeTimer = 4.5f;
    zm.spawnX = x;
    for (int p = 0; p < ZOMBIE_PARTS; ++p) zm.parts[p] = NULL;
    for (int j = 0; j < ZOMBIE_JOINTS; ++j) { zm.joints[j] = NULL; zm.jointBroken[j] = false; }

    // 6 dynamic bodies matching Zombie::create @ 0x163e52..0x165517 (~3.3m upright with clean neck seam)
    // Parts: 0=body, 1=head, 2=leg1(front), 3=leg2(back), 4=arm1(front), 5=arm2(back)
    const float bx[ZOMBIE_PARTS] = { x,               x - 0.06f,       x - 0.06f,       x + 0.12f,       x - 0.56f,       x - 0.44f };
    const float by[ZOMBIE_PARTS] = { groundY + 1.82f, groundY + 2.78f, groundY + 0.76f, groundY + 0.76f, groundY + 2.02f, groundY + 1.92f };
    const float hw[ZOMBIE_PARTS] = { 0.30f, 0.33f, 0.17f, 0.16f, 0.58f, 0.56f };
    const float hh[ZOMBIE_PARTS] = { 0.50f, 0.33f, 0.64f, 0.64f, 0.12f, 0.11f };

    for (int p = 0; p < ZOMBIE_PARTS; ++p) {
        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position.Set(bx[p], by[p]);
        bd.linearDamping = 0.45f;
        bd.angularDamping = 1.6f;
        b2Body* b = mWorld->CreateBody(&bd);
        if (!b) break;
        b2PolygonShape box;
        b2CircleShape circle;
        b2FixtureDef fd;
        if (p == 1) {
            circle.m_radius = 0.33f; // 0x163fbd: head circle r=0.33m
            fd.shape = &circle;
        } else {
            box.SetAsBox(hw[p], hh[p]); // torso 0.30x0.50 @ 0x163f3f..0x163f47
            fd.shape = &box;
        }
        fd.density = 0.10f;       // 0x164004: density=0.10f (AUDIT_22 correction)
        fd.friction = 0.75f;      // 0x16400e: friction=0.75f
        fd.restitution = 0.0f;    // 0x163fe3: restitution=0.0f
        fd.filter.categoryBits = CAT_OBSTACLE; // collides with PlayerCar maskBits 0x0091 (no PlayerCar.cpp edit)
        fd.filter.maskBits = CAT_TERRAIN | CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_OBSTACLE;
        fd.filter.groupIndex = -17; // prevent internal limb self-collision
        b->CreateFixture(&fd);
        zm.parts[p] = b;
        zm.prevPos[p] = b->GetPosition();
        zm.prevAngle[p] = b->GetAngle();
    }

    // 5 revolute joints: 0=neck, 1=hip1, 2=hip2, 3=shoulder1, 4=shoulder2
    if (zm.parts[0]) {
        const int childIdx[ZOMBIE_JOINTS] = { 1, 2, 3, 4, 5 };
        const float ax[ZOMBIE_JOINTS] = { x - 0.03f,       x - 0.04f,       x + 0.10f,       x - 0.12f,       x + 0.02f };
        const float ay[ZOMBIE_JOINTS] = { groundY + 2.34f, groundY + 1.36f, groundY + 1.36f, groundY + 2.06f, groundY + 1.96f };
        const float lo[ZOMBIE_JOINTS] = { -0.40f, -0.45f, -0.45f, -0.35f, -0.35f }; // neck [-0.40,+0.40] @ 0x16417f
        const float hi[ZOMBIE_JOINTS] = {  0.40f,  0.45f,  0.45f,  0.35f,  0.35f };
        for (int j = 0; j < ZOMBIE_JOINTS; ++j) {
            b2Body* ch = zm.parts[childIdx[j]];
            if (!ch) continue;
            b2RevoluteJointDef rjd;
            rjd.Initialize(zm.parts[0], ch, b2Vec2(ax[j], ay[j]));
            rjd.collideConnected = false;
            rjd.enableLimit = true;
            rjd.lowerAngle = lo[j];
            rjd.upperAngle = hi[j];
            zm.joints[j] = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);
        }
    }
}

void Terrain::DestroyHauntedPool() {
    DestroyHauntedBridge();
    for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
        ReleaseHauntedTree(t);
    }
    for (int z = 0; z < MAX_ZOMBIES; ++z) {
        ReleaseHauntedZombie(z);
    }
    if (mWorld) {
        if (mHauntedTreeAnchor) {
            mWorld->DestroyBody(mHauntedTreeAnchor);
            mHauntedTreeAnchor = NULL;
        }
        for (int i = 0; i < MAX_HAUNTED_PUMPKINS; ++i) {
            if (mHauntedPumpkins[i].body) {
                mWorld->DestroyBody(mHauntedPumpkins[i].body);
                mHauntedPumpkins[i].body = NULL;
            }
            mHauntedPumpkins[i].active = false;
            mHauntedPumpkins[i].smashed = false;
        }
    }
    for (int i = 0; i < MAX_PUMPKIN_SHARDS; ++i) {
        mPumpkinShards[i].active = false;
    }
    mTexHauntedAtlas.Free();
    mTexSkeletonAtlas.Free();
    mTexHauntedLightning.Free();
    mTexHauntedLightningTarget.Free();
    mTexHauntedLightningTarget2.Free();
}

void Terrain::EnsureHauntedCompsUpTo(float maxX) const {
    if (mStageType != STAGE_HAUNTED) return;
    while (mHauntedCompCount < MAX_HAUNTED_COMPS && mNextHauntedX <= maxX) {
        int i = mHauntedCompCount;
        int subtype = HauntedSubtypeForIndex(i);
        float w = 7.0f;
        if (subtype == 1) {
            w = ((i % 5) <= 0) ? 10.0f : 20.0f; // 0x143132..0x143148
        } else if (subtype == 2) {
            w = (float)(30 + 5 * (i % 3));     // 0x14314f..0x143163: 30/35/40 m
        }
        float x0 = mNextHauntedX;
        float x1 = x0 + w;
        const float baseY = GetRawHeightAtX(x0 - mHauntedCumShift);
        mHauntedComps[i].index = i;
        mHauntedComps[i].subtype = subtype;
        mHauntedComps[i].x0 = x0;
        mHauntedComps[i].x1 = x1;
        mHauntedComps[i].width = w;
        mHauntedComps[i].y0 = baseY;
        mHauntedComps[i].y1 = baseY;
        mHauntedComps[i].cumShiftBefore = mHauntedCumShift;
        mHauntedComps[i].zombiesSpawned = false;
        mHauntedComps[i].treeBroken = false;
        mHauntedComps[i].lightningState = 0;
        mHauntedComps[i].lightningTimer = 0.0f;
        mHauntedComps[i].lightningX = 0.0f;
        mHauntedComps[i].lightningY = 0.0f;
        mHauntedCumShift += w;
        mHauntedCompCount++;
        // Exact GameComponentProvider step for type=7 @ 0x6db0e..0x6db27 (40.0f gap)
        mNextHauntedX = x1 + 40.0f;
    }
}

void Terrain::BuildHauntedBridge(int compIdx) {
    if (!mWorld || compIdx < 0 || compIdx >= mHauntedCompCount) return;
    DestroyHauntedBridge();
    const CachedHauntedComp& hc = mHauntedComps[compIdx];
    if (hc.subtype != 2) return;

    const float x0 = hc.x0;
    const float y0 = hc.y0 - 0.15f; // Flush with left ground edge (no +1.5m protrusion)
    const float x1 = hc.x1;
    const float y1 = hc.y1 - 0.15f; // Flush with right ground edge (diagonal allowed when y0 != y1)
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float spanLen = sqrtf(dx * dx + dy * dy);
    const float baseAng = atan2f(dy, dx);

    // Budget cap: 10..12 dynamic planks (<= 13 Box2D bodies total including 1 static anchor)
    int plankCount = 10 + (hc.index % 3);
    if (plankCount > MAX_HAUNTED_BRIDGE_PLANKS) plankCount = MAX_HAUNTED_BRIDGE_PLANKS;
    const float plankW = spanLen / (float)plankCount;
    const float stepX = dx / (float)plankCount;
    const float stepY = dy / (float)plankCount;

    b2BodyDef abd;
    abd.type = b2_staticBody;
    abd.position.Set(0.0f, 0.0f);
    mHauntedBridgeAnchor = mWorld->CreateBody(&abd);
    if (!mHauntedBridgeAnchor) return;

    b2PolygonShape shape;
    shape.SetAsBox(plankW * 0.52f, 0.22f);

    b2FixtureDef fd;
    fd.shape = &shape;
    fd.density = 1.0f;
    fd.friction = 0.8f; // 0x805c9: 0.8f
    fd.restitution = 0.0f;
    fd.filter.categoryBits = CAT_TERRAIN;
    fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;

    b2Body* prevBody = mHauntedBridgeAnchor;
    for (int i = 0; i < plankCount; ++i) {
        b2BodyDef bd;
        bd.type = b2_dynamicBody;
        bd.position.Set(x0 + ((float)i + 0.5f) * stepX, y0 + ((float)i + 0.5f) * stepY);
        bd.angle = baseAng;
        bd.linearDamping = 2.0f;    // 0x80579: 2.0f
        bd.angularDamping = 100.0f; // 0x80568: 100.0f (0x42c80000)
        b2Body* plank = mWorld->CreateBody(&bd);
        if (!plank) break;
        fd.friction = (i == 0) ? 0.0f : 0.8f; // 0x805c4..0x805d0
        plank->CreateFixture(&fd);
        mHauntedBridgePlanks[i] = plank;
        mHauntedBridgePrevPos[i] = plank->GetPosition();
        mHauntedBridgePrevAng[i] = plank->GetAngle();

        b2RevoluteJointDef rjd;
        b2Vec2 anchorWorld(x0 + (float)i * stepX, y0 + (float)i * stepY);
        rjd.Initialize(prevBody, plank, anchorWorld);
        rjd.collideConnected = false;
        mHauntedBridgeJoints[i] = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);
        prevBody = plank;
    }
    if (plankCount > 0 && mHauntedBridgePlanks[plankCount - 1]) {
        b2RevoluteJointDef rjd;
        rjd.Initialize(mHauntedBridgePlanks[plankCount - 1], mHauntedBridgeAnchor, b2Vec2(x1, y1));
        rjd.collideConnected = false;
        mHauntedBridgeJoints[plankCount] = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);
    }

    mActiveHauntedBridgeIdx = compIdx;
    mHauntedBridgeStartX = x0;
    mHauntedBridgeEndX = x1;
    mHauntedBridgeStartY = y0;
    mHauntedBridgeEndY = y1;
    mHauntedBridgePlankW = plankW;
    mHauntedBridgePlankCount = plankCount;
}

void Terrain::UpdateHaunted(float dt, const b2Vec2& carPos, b2Body* carChassis) {
    if (mStageType != STAGE_HAUNTED || !mWorld) return;
    EnsureHauntedCompsUpTo(carPos.x + 120.0f);

    // Decay screen flash & audio cooldowns
    mHauntedFlashAlpha = 0.0f;
    if (mPumpkinSplatCooldown > 0.0f) mPumpkinSplatCooldown = fmaxf(0.0f, mPumpkinSplatCooldown - dt);
    if (mBoneCrackCooldown > 0.0f)    mBoneCrackCooldown    = fmaxf(0.0f, mBoneCrackCooldown - dt);

    // 1. HauntedBridge sliding window (strictly <= 1 active bridge)
    int bestBridge = -1;
    float bestDist = 1e9f;
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 2) continue;
        if (hc.x1 < carPos.x - 28.0f) continue;
        if (hc.x0 > carPos.x + 68.0f) break;
        float cx = 0.5f * (hc.x0 + hc.x1);
        float d = fabsf(cx - carPos.x);
        if (d < bestDist) {
            bestDist = d;
            bestBridge = i;
        }
    }
    if (bestBridge != mActiveHauntedBridgeIdx) {
        if (bestBridge >= 0) {
            BuildHauntedBridge(bestBridge);
        } else {
            DestroyHauntedBridge();
        }
    }

    // 2. Breakable Pumpkins pool (subtype 0 = House + Pumpkins @ 0x84170, 0x1374cd..0x13766c, <= 4 dynamic bodies)
    for (int i = 0; i < MAX_HAUNTED_PUMPKINS; ++i) {
        HauntedPumpkinSlot& pk = mHauntedPumpkins[i];
        if (!pk.active) continue;
        if (pk.x < carPos.x - 30.0f || pk.x > carPos.x + 75.0f) {
            if (pk.body) {
                mWorld->DestroyBody(pk.body);
                pk.body = NULL;
            }
            pk.active = false;
            continue;
        }
        if (pk.smashed || !pk.body) continue;
        b2Vec2 ppos = pk.body->GetPosition();
        pk.x = ppos.x;
        pk.y = ppos.y;
        // Smash STRICTLY on real Box2D contact with car chassis or wheel (NO |angVel| self-explosion on slopes!)
        bool shouldSmash = false;
        for (b2ContactEdge* ce = pk.body->GetContactList(); ce; ce = ce->next) {
            if (!ce->contact || !ce->contact->IsTouching() || !ce->other) continue;
            b2Fixture* of = (ce->contact->GetFixtureA()->GetBody() == ce->other)
                ? ce->contact->GetFixtureA() : ce->contact->GetFixtureB();
            if (of && (of->GetFilterData().categoryBits & (CAT_CHASSIS | CAT_WHEEL))) {
                shouldSmash = true;
                break;
            }
        }
        if (shouldSmash) {
            pk.smashed = true;
            mWorld->DestroyBody(pk.body);
            pk.body = NULL;
            if (mPumpkinSplatCooldown <= 0.0f) {
                float pitch = 0.80f + 0.01f * (float)(rand() % 20); // 0x13758f..0x13759e
                AudioEngine::PlaySFXVolPitch(SFX_SPLAT, 0.35f, pitch); // 0x137575: vol=0.35f
                mPumpkinSplatCooldown = 0.50f; // 0x137551: 0.50s cooldown (AUDIT_22 correction)
            }
            b2Vec2 cv = carChassis ? carChassis->GetLinearVelocity() : b2Vec2_zero;
            SpawnPumpkinShards(ppos.x, ppos.y, cv.x, cv.y);
#ifndef HCR_HEADLESS_SNAPSHOT
            for (int k = 0; k < 8; ++k) {
                float ang = (float)k * 0.785398f + (float)(rand() % 100) * 0.005f;
                float spd = 2.4f + (float)(rand() % 45) * 0.10f;
                ParticleSystem::SpawnParticle(
                    ppos.x, ppos.y + 0.08f,
                    cosf(ang) * spd + cv.x * 0.25f,
                    fabsf(sinf(ang)) * spd + 1.8f,
                    0.65f + (float)(rand() % 30) * 0.015f,
                    0.32f, 0.10f,
                    0xFFFF9830u,
                    PARTICLE_DIRT, PTEX_PUMPKIN_DIRT, 1.0f, 0);
            }
#endif
        }
    }
    // Update ground-colliding bouncing/rolling pumpkin shards (0 Box2D bodies, 0 heap allocs, 4.0s fadeout)
    for (int i = 0; i < MAX_PUMPKIN_SHARDS; ++i) {
        HauntedPumpkinShard& sh = mPumpkinShards[i];
        if (!sh.active) continue;
        sh.life -= dt;
        if (sh.life <= 0.0f) {
            sh.active = false;
            continue;
        }
        sh.vy -= 9.8f * dt;
        sh.x += sh.vx * dt;
        sh.y += sh.vy * dt;
        sh.angle += sh.angVel * dt;
        const float shardR = (sh.partIdx == 4) ? 0.14f : 0.17f;
        const float gy = GetHeightAtX(sh.x) + shardR;
        if (sh.y < gy) {
            sh.y = gy;
            if (sh.vy < -0.55f) {
                sh.vy = -sh.vy * 0.32f;
                sh.vx *= 0.80f;
                sh.angVel = -sh.vx / fmaxf(0.10f, shardR);
            } else {
                sh.vy = 0.0f;
                sh.vx *= fmaxf(0.0f, 1.0f - 4.2f * dt);
                sh.angVel = -sh.vx / fmaxf(0.10f, shardR);
                if (fabsf(sh.vx) < 0.08f) {
                    sh.vx = 0.0f;
                    sh.angVel = 0.0f;
                }
            }
        }
    }
    // Spawn up to 4 intact pumpkins flanking BOTH sides of nearby subtype 0 houses (0x842db..0x84550)
    // Original shifts += 11.0f at edi==3 over the 7m house with 2.5m spacing.
    static const float kPumpkinOffsets[4] = { -8.5f, -6.0f, 8.0f, 10.5f };
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 0) continue;
        if (hc.x1 + 14.0f < carPos.x - 24.0f) continue;
        if (hc.x0 - 14.0f > carPos.x + 70.0f) break;
        const float jitter = (float)(hc.index % 5) * 0.15f;
        for (int pIdx = 0; pIdx < 4; ++pIdx) {
            bool alreadyHave = false;
            for (int s = 0; s < MAX_HAUNTED_PUMPKINS; ++s) {
                if (mHauntedPumpkins[s].active && mHauntedPumpkins[s].compIndex == i && mHauntedPumpkins[s].subIdx == pIdx) {
                    alreadyHave = true;
                    break;
                }
            }
            if (alreadyHave) continue;
            int freeSlot = -1;
            for (int s = 0; s < MAX_HAUNTED_PUMPKINS; ++s) {
                if (!mHauntedPumpkins[s].active) { freeSlot = s; break; }
            }
            if (freeSlot < 0) break;
            HauntedPumpkinSlot& pk = mHauntedPumpkins[freeSlot];
            pk.active = true;
            pk.smashed = false;
            pk.compIndex = i;
            pk.subIdx = pIdx;
            pk.radius = 0.48f; // flat box half-height (1.50 x 1.12 m sprite, original bbox 1.47x1.41 m, 128x96/80=1.60x1.20 m)
            pk.x = hc.x0 + kPumpkinOffsets[pIdx] + jitter;
            float gyCenter = GetHeightAtX(pk.x);
            float slopeAng = atan2f(GetHeightAtX(pk.x + 0.45f) - GetHeightAtX(pk.x - 0.45f), 0.90f);
            pk.y = gyCenter + pk.radius * 0.96f;
            b2BodyDef bd;
            bd.type = b2_dynamicBody;
            bd.position.Set(pk.x, pk.y);
            bd.angle = slopeAng;
            bd.fixedRotation = true; // never roll/self-tip on slopes before car impact
            bd.linearDamping = 1.2f;
            bd.angularDamping = 1.0f;
            b2Body* b = mWorld->CreateBody(&bd);
            if (b) {
                b2PolygonShape box;
                box.SetAsBox(0.56f, pk.radius);
                b2FixtureDef fd;
                fd.shape = &box;
                fd.density = 0.65f;
                fd.friction = 0.95f;    // rock-solid on hills
                fd.restitution = 0.0f;
                fd.filter.categoryBits = CAT_OBSTACLE; // collides with PlayerCar maskBits 0x0091 (no PlayerCar.cpp edit)
                fd.filter.maskBits = CAT_TERRAIN | CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_OBSTACLE;
                b->CreateFixture(&fd);
                pk.body = b;
                pk.prevPos = b->GetPosition();
                pk.prevAngle = b->GetAngle();
            }
        }
    }

    // 2b. Destructible HauntedTree pool (subtype 1 @ 0x812fc..0x81fd6, <= 2 trees x 2 bodies = <= 4 dynamic + 1 anchor)
    for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
        HauntedTreeSlot& tr = mHauntedTrees[t];
        if (!tr.active) continue;
        if (tr.rootX < carPos.x - 28.0f || tr.rootX > carPos.x + 80.0f) {
            ReleaseHauntedTree(t);
            continue;
        }
        int liveBodies = 0;
        for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
            HauntedTreePart& pt = tr.parts[p];
            if (!pt.body) continue;
            pt.worldPos = pt.body->GetPosition();
            pt.angle = pt.body->GetAngle();
            if (pt.broken) {
                pt.fadeTimer -= dt;
                if (pt.fadeTimer <= 0.0f) {
                    if (pt.distJoint) { mWorld->DestroyJoint(pt.distJoint); pt.distJoint = NULL; }
                    if (pt.revJoint)  { mWorld->DestroyJoint(pt.revJoint);  pt.revJoint  = NULL; }
                    mWorld->DestroyBody(pt.body);
                    pt.body = NULL;
                    continue;
                }
                if (!pt.ghosted && pt.fadeTimer < 3.0f) { // ghost after 1.0s on ground
                    if (b2Fixture* f = pt.body->GetFixtureList()) {
                        b2Filter flt;
                        flt.categoryBits = 0;
                        flt.maskBits = 0;
                        flt.groupIndex = 0;
                        f->SetFilterData(flt);
                    }
                    pt.ghosted = true;
                }
            } else if (pt.revJoint && fabsf(pt.revJoint->GetJointAngle()) > 0.06f) {
                if (pt.distJoint) { mWorld->DestroyJoint(pt.distJoint); pt.distJoint = NULL; }
                if (pt.revJoint)  { mWorld->DestroyJoint(pt.revJoint);  pt.revJoint  = NULL; }
                if (p == 0) {
                    if (b2Fixture* f = pt.body->GetFixtureList()) {
                        b2Filter flt = f->GetFilterData();
                        flt.maskBits |= CAT_TERRAIN;
                        f->SetFilterData(flt);
                    }
                }
                pt.broken = true;
                pt.fadeTimer = 4.0f;
                if (tr.compIndex >= 0 && tr.compIndex < mHauntedCompCount) {
                    mHauntedComps[tr.compIndex].treeBroken = true;
                }
                for (int k = p + 1; k < MAX_HAUNTED_TREE_PARTS; ++k) {
                    if (tr.parts[k].body && !tr.parts[k].broken) {
                        if (tr.parts[k].distJoint) { mWorld->DestroyJoint(tr.parts[k].distJoint); tr.parts[k].distJoint = NULL; }
                        if (tr.parts[k].revJoint)  { mWorld->DestroyJoint(tr.parts[k].revJoint);  tr.parts[k].revJoint  = NULL; }
                        tr.parts[k].broken = true;
                        tr.parts[k].fadeTimer = 4.0f;
                    }
                }
                AudioEngine::PlaySFX(SFX_WOOD_CRACK);
            }
            liveBodies++;
        }
        if (liveBodies == 0) {
            ReleaseHauntedTree(t);
        }
    }
    // Spawn 1 destructible tree per nearby subtype 1 graveyard (never respawn broken trees)
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 1 || hc.treeBroken) continue;
        if (hc.x1 < carPos.x - 18.0f) continue;
        if (hc.x0 > carPos.x + 68.0f) break;
        bool alreadyHave = false;
        for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
            if (mHauntedTrees[t].active && mHauntedTrees[t].compIndex == i) {
                alreadyHave = true;
                break;
            }
        }
        if (!alreadyHave) {
            float tx = hc.x0 + hc.width * 0.50f;
            SpawnHauntedTree(i, tx, i);
        }
    }

    // 2c. HauntedGraveyard Zombie full 6-body jointed ragdoll (1:1 libgame_x86.so @ 0x163e52..0x16508d)
    for (int z = 0; z < MAX_ZOMBIES; ++z) {
        HauntedZombieSlot& zm = mZombies[z];
        if (!zm.active) continue;
        b2Body* torso = zm.parts[0];
        if (!torso) { ReleaseHauntedZombie(z); continue; }
        b2Vec2 tpos = torso->GetPosition();
        if (tpos.x < carPos.x - 40.0f || tpos.x > carPos.x + 120.0f) {
            ReleaseHauntedZombie(z);
            continue;
        }
        zm.age += dt;
        // Detect real car contact on ANY bone -> stop upright walking controller so ragdoll reacts physically
        if (!zm.disturbed) {
            for (int p = 0; p < ZOMBIE_PARTS; ++p) {
                b2Body* b = zm.parts[p];
                if (!b) continue;
                for (b2ContactEdge* ce = b->GetContactList(); ce; ce = ce->next) {
                    if (!ce->contact || !ce->contact->IsTouching() || !ce->other) continue;
                    b2Fixture* of = (ce->contact->GetFixtureA()->GetBody() == ce->other)
                        ? ce->contact->GetFixtureA() : ce->contact->GetFixtureB();
                    if (of && (of->GetFilterData().categoryBits & (CAT_CHASSIS | CAT_WHEEL))) {
                        zm.disturbed = true;
                        for (int k = 0; k < ZOMBIE_PARTS; ++k) {
                            if (zm.parts[k]) {
                                zm.parts[k]->SetLinearDamping(0.18f);
                                zm.parts[k]->SetAngularDamping(0.35f);
                            }
                        }
                        break;
                    }
                }
                if (zm.disturbed) break;
            }
        }
        // Check joint stretch (1:1 0x163b5b, VA 0x345334: break ONLY the stretched joint when dist > 0.10 m)
        int intactJoints = 0;
        if (zm.age > 0.25f) {
            for (int j = 0; j < ZOMBIE_JOINTS; ++j) {
                if (!zm.joints[j]) continue;
                b2Vec2 aA = zm.joints[j]->GetAnchorA();
                b2Vec2 aB = zm.joints[j]->GetAnchorB();
                if ((aA - aB).LengthSquared() > 0.10f * 0.10f) {
                    mWorld->DestroyJoint(zm.joints[j]);
                    zm.joints[j] = NULL;
                    zm.jointBroken[j] = true;
                    zm.disturbed = true;
                    if (mBoneCrackCooldown <= 0.0f) {
                        float pitch = 0.80f + 0.01f * (float)(rand() % 21); // 0x163b99..0x163bf3
                        AudioEngine::PlaySFXVolPitch(SFX_BONE_CRACK, 1.0f, pitch);
                        mBoneCrackCooldown = 0.08f;
                    }
                } else {
                    intactJoints++;
                }
            }
        } else {
            for (int j = 0; j < ZOMBIE_JOINTS; ++j) {
                if (zm.joints[j]) intactJoints++;
            }
        }
        // Upright walking drive while intact & undisturbed: walk freely LEFT along terrain (no invisible wall!)
        if (!zm.disturbed && intactJoints >= 4) {
            zm.walkPhase += dt * 4.8f;
            zm.dir = -1.0f;
            float groundHere = GetHeightAtX(tpos.x);
            zm.groundY = groundHere;
            float targetY = groundHere + 1.82f + fabsf(sinf(zm.walkPhase)) * 0.05f;
            b2Vec2 tv = torso->GetLinearVelocity();
            float vx = tv.x + (-1.15f - tv.x) * clampf(dt * 6.0f, 0.0f, 1.0f);
            float vy = (targetY - tpos.y) * 14.0f;
            torso->SetLinearVelocity(b2Vec2(vx, vy));
            torso->SetAngularVelocity(clampf(-torso->GetAngle() * 9.0f, -4.0f, 4.0f));
            // Gentle walking swing on legs
            if (zm.parts[2] && !zm.jointBroken[1]) {
                float legTgt = sinf(zm.walkPhase) * 0.28f;
                zm.parts[2]->SetAngularVelocity(clampf((legTgt - zm.parts[2]->GetAngle()) * 8.0f, -4.0f, 4.0f));
            }
            if (zm.parts[3] && !zm.jointBroken[2]) {
                float legTgt = -sinf(zm.walkPhase) * 0.28f;
                zm.parts[3]->SetAngularVelocity(clampf((legTgt - zm.parts[3]->GetAngle()) * 8.0f, -4.0f, 4.0f));
            }
            if (zm.parts[1] && !zm.jointBroken[0]) {
                float headTgt = 0.08f * sinf(zm.walkPhase);
                zm.parts[1]->SetAngularVelocity(clampf((headTgt - zm.parts[1]->GetAngle()) * 7.0f, -3.5f, 3.5f));
            }
            if (zm.parts[4] && !zm.jointBroken[3]) {
                float armTgt = 0.08f * cosf(zm.walkPhase);
                zm.parts[4]->SetAngularVelocity(clampf((armTgt - zm.parts[4]->GetAngle()) * 7.0f, -3.5f, 3.5f));
            }
            if (zm.parts[5] && !zm.jointBroken[4]) {
                float armTgt = -0.07f * cosf(zm.walkPhase);
                zm.parts[5]->SetAngularVelocity(clampf((armTgt - zm.parts[5]->GetAngle()) * 7.0f, -3.5f, 3.5f));
            }
        } else if (zm.disturbed) {
            zm.fadeTimer -= dt;
            if (zm.fadeTimer <= 0.0f) {
                ReleaseHauntedZombie(z);
                continue;
            }
        }
    }
    for (int i = 0; i < mHauntedCompCount; ++i) {
        CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 1 || hc.zombiesSpawned) continue;
        float cx = 0.5f * (hc.x0 + hc.x1);
        if (fabsf(cx - carPos.x) >= 28.0f) continue; // spawn closer so zombie enters screen actively walking toward car
        // Only spawn if slot available (MAX_ZOMBIES = 1 keeps total Box2D bodies <= 46 / 55)
        bool hasFree = false;
        for (int s = 0; s < MAX_ZOMBIES; ++s) { if (!mZombies[s].active) { hasFree = true; break; } }
        if (!hasFree) continue;
        hc.zombiesSpawned = true;
        float zx = clampf(cx - 2.5f, hc.x0 + 1.5f, hc.x1 - 1.5f);
        SpawnHauntedZombie(i, zx, hc.y0, hc.x0 + 1.2f, hc.x1 - 1.2f);
    }

    // 3. HauntedGraveyard animated bats (subtype 1 @ 0x826ae..0x828e3) & one-shot lightning (0x82e7e, 0x8394c)
    for (int i = 0; i < mHauntedCompCount; ++i) {
        CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype == 2) continue;
        float cx = 0.5f * (hc.x0 + hc.x1);
        float dist = fabsf(carPos.x - cx);
        if (hc.subtype == 1 && dist < 42.0f && i > mHauntedBatCompIdx) {
            mHauntedBatCompIdx = i;
            float gy = hc.y0;
            int numBats = 5 + (i % 6);
            if (numBats > MAX_HAUNTED_BATS) numBats = MAX_HAUNTED_BATS;
            for (int b = 0; b < MAX_HAUNTED_BATS; ++b) {
                HauntedBat& bt = mHauntedBats[b];
                if (b < numBats) {
                    bt.active = true;
                    bt.scattered = false;
                    bt.compIndex = i;
                    bt.x = cx - 4.0f + (float)(b * 13 % 9) * 1.1f;
                    bt.y = gy + 3.8f + (float)(b % 4) * 0.85f;
                    bt.vx = 0.0f;
                    bt.vy = 0.0f;
                    bt.animTime = (float)(b * 7 % 10) * 0.04f;
                    bt.frameInterval = 0.05f + 0.002f * (float)(b % 10); // 0x8272f..0x82737
                    bt.scale = 0.85f + 0.08f * (float)(b % 5);
                } else {
                    bt.active = false;
                }
            }
        }
        // Per-component one-shot lightning state machine
        if (hc.subtype == 0 && (hc.index % 5) > 0) {
            // House (Pumpkin @ 0x8394c..0x84005, 0x84571..0x845d3):
            // Only index%5 > 0 (80% of houses); random target pumpkin X; random buildup 2.50..3.67s -> strike 0.30s -> fadeout 0.45s
            static const float kHouseBoltOff[4] = { -8.5f, -6.0f, 8.0f, 10.5f };
            if (hc.lightningState == 0 && dist < 40.0f) {
                hc.lightningState = 1;
                hc.lightningTimer = 2.50f + 0.13f * (float)((hc.index * 7 + 3) % 10);
                int pick = (hc.index * 3 + 1) & 3;
                float lx = hc.x0 + kHouseBoltOff[pick] + (float)(hc.index % 5) * 0.15f;
                hc.lightningX = lx;
                hc.lightningY = GetHeightAtX(lx);
            } else if (hc.lightningState == 1) {
                hc.lightningTimer -= dt;
                if (hc.lightningTimer <= 0.0f) {
                    hc.lightningState = 2;
                    hc.lightningTimer = 0.30f; // 0x83bfc
                    AudioEngine::PlaySFX(SFX_LIGHTNING);
                    // Exact libgame_x86.so @ 0x83c7c..0x83c85: lightning strike smashes targeted pumpkin!
                    for (int s = 0; s < MAX_HAUNTED_PUMPKINS; ++s) {
                        HauntedPumpkinSlot& pk = mHauntedPumpkins[s];
                        if (!pk.active || pk.smashed || !pk.body) continue;
                        if (fabsf(pk.x - hc.lightningX) < 1.25f) {
                            b2Vec2 ppos = pk.body->GetPosition();
                            pk.smashed = true;
                            mWorld->DestroyBody(pk.body);
                            pk.body = NULL;
                            SpawnPumpkinShards(ppos.x, ppos.y, 0.0f, 2.5f);
                            break;
                        }
                    }
                }
            } else if (hc.lightningState == 2) {
                hc.lightningTimer -= dt;
                float fl = clampf(hc.lightningTimer / 0.30f, 0.0f, 1.0f) * 0.28f;
                if (fl > mHauntedFlashAlpha) mHauntedFlashAlpha = fl;
                if (hc.lightningTimer <= 0.0f) {
                    hc.lightningState = 3;
                    hc.lightningTimer = 0.45f;
                }
            } else if (hc.lightningState == 3) {
                hc.lightningTimer -= dt;
                if (hc.lightningTimer <= 0.0f) {
                    hc.lightningState = 4;
                    hc.lightningTimer = 0.0f;
                }
            }
        } else if (hc.subtype == 1 && hc.width >= 15.0f && (hc.index & 1)) {
            // Graveyard (0x817dc..0x81894, 0x82e7e..0x83076): odd 20m graveyards ONLY.
            // Instant one-shot bolt (0.30s) on |carX - hc.x0| < 3.0f, NO black storm cloud, NO target sparks.
            if (hc.lightningState == 0 && fabsf(carPos.x - hc.x0) < 3.0f) {
                hc.lightningState = 2;
                hc.lightningTimer = 0.30f; // 0x82edf: 0.30s
                hc.lightningX = cx;
                hc.lightningY = hc.y0;
                AudioEngine::PlaySFX(SFX_LIGHTNING);
                // Immediately shatter this graveyard's HauntedTree (0x82f2a..0x83010)
                hc.treeBroken = true;
                for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
                    HauntedTreeSlot& tr = mHauntedTrees[t];
                    if (!tr.active || tr.compIndex != i) continue;
                    hc.lightningX = tr.rootX;
                    for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
                        HauntedTreePart& pt = tr.parts[p];
                        if (!pt.body) continue;
                        if (pt.distJoint) { mWorld->DestroyJoint(pt.distJoint); pt.distJoint = NULL; }
                        if (pt.revJoint)  { mWorld->DestroyJoint(pt.revJoint);  pt.revJoint  = NULL; }
                        if (p == 0) {
                            if (b2Fixture* f = pt.body->GetFixtureList()) {
                                b2Filter flt = f->GetFilterData();
                                flt.maskBits |= CAT_TERRAIN;
                                f->SetFilterData(flt);
                            }
                        }
                        pt.broken = true;
                        pt.fadeTimer = 4.0f;
                        float rvx = ((float)(rand() % 100) - 50.0f) * 0.08f;
                        b2Vec2 lv = pt.body->GetLinearVelocity();
                        pt.body->SetLinearVelocity(b2Vec2(lv.x + rvx, lv.y + 4.5f));
                        pt.body->SetAngularVelocity((p == 0) ? -2.2f : 3.4f);
                    }
                    AudioEngine::PlaySFX(SFX_WOOD_CRACK);
                }
            } else if (hc.lightningState == 2) {
                hc.lightningTimer -= dt;
                float fl = clampf(hc.lightningTimer / 0.30f, 0.0f, 1.0f) * 0.28f;
                if (fl > mHauntedFlashAlpha) mHauntedFlashAlpha = fl;
                if (hc.lightningTimer <= 0.0f) {
                    hc.lightningState = 4;
                    hc.lightningTimer = 0.0f;
                }
            }
        }
    }
    // Update bat animation & scatter flight
    for (int b = 0; b < MAX_HAUNTED_BATS; ++b) {
        HauntedBat& bt = mHauntedBats[b];
        if (!bt.active) continue;
        bt.animTime += dt;
        if (!bt.scattered && fabsf(carPos.x - bt.x) < 22.0f) {
            bt.scattered = true;
            bt.vx = ((b & 1) ? 1.0f : -0.6f) * (3.5f + (float)(b % 4) * 0.9f);
            bt.vy = 4.2f + (float)(b % 3) * 1.1f;
        }
        if (bt.scattered) {
            bt.x += bt.vx * dt;
            bt.y += (bt.vy + sinf(bt.animTime * 9.0f + (float)b) * 1.8f) * dt;
            if (bt.y > carPos.y + 24.0f || fabsf(bt.x - carPos.x) > 55.0f) {
                bt.active = false;
            }
        } else {
            bt.y += sinf(bt.animTime * 3.5f + (float)b) * 0.35f * dt;
        }
    }
}

void Terrain::RenderHauntedHouses(float minVisX, float maxVisX) {
    if (mTexHauntedAtlas.GetWidth() <= 0) return;
    // Subtype 0 (0x84170): haunted-house at x0 + 3.0f, y + 5.5f behind surface rim
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 0) continue;
        if (hc.x1 + 14.0f < minVisX || hc.x0 - 14.0f > maxVisX) continue;
        const float hx = hc.x0 + 3.0f;
        const float hy = GetHeightAtX(hx);
        const float houseW = 8.4f;
        const float houseH = houseW * (290.0f / 256.0f);
        DrawHauntedFrame(&mTexHauntedAtlas, HF_HOUSE, hx, hy + houseH * 0.44f, houseW, houseH);
    }
}

void Terrain::RenderHauntedTreesAndTombstones(float minVisX, float maxVisX, float alpha) {
    if (mTexHauntedAtlas.GetWidth() <= 0) return;

    // 1. Subtype 1 tombstones (0x81662..0x817c1: 2 groups x 5 = 10 on 20m graveyard, 5 on 10m graveyard)
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 1) continue;
        if (hc.x1 + 10.0f < minVisX || hc.x0 - 10.0f > maxVisX) continue;
        const int numGroups = (hc.width >= 15.0f) ? 2 : 1;
        const int totalTombs = numGroups * 5;
        const float margin = 1.2f;
        const float step = (totalTombs > 1) ? ((hc.width - margin * 2.0f) / (float)(totalTombs - 1)) : 0.0f;
        for (int t = 0; t < totalTombs; ++t) {
            float sx = hc.x0 + margin + (float)t * step;
            float sy = hc.y0; // Strictly flat horizontal plateau
            int tf = HF_TOMB1 + ((i + t) % 3);
            const HauntedAtlasFrame& f = kHauntedFrames[tf];
            float th = (tf == HF_TOMB3) ? 1.25f : 1.95f;
            float tw = th * (f.w / f.h);
            float ySink = (tf == HF_TOMB3) ? -0.5f : -0.15f; // 0x81729..0x81746: tomb3 lowered -0.5f
            DrawHauntedFrame(&mTexHauntedAtlas, tf, sx, sy + th * 0.42f + ySink, tw, th);
        }
    }

    // 2. Destructible dead trees (HauntedTree @ 0x812fc..0x81fd6, 2 physical bodies + visual branches)
    for (int t = 0; t < MAX_HAUNTED_TREES; ++t) {
        const HauntedTreeSlot& tr = mHauntedTrees[t];
        if (!tr.active) continue;
        if (tr.rootX + 6.0f < minVisX || tr.rootX - 6.0f > maxVisX) continue;
        for (int p = 0; p < MAX_HAUNTED_TREE_PARTS; ++p) {
            const HauntedTreePart& pt = tr.parts[p];
            if (!pt.body) continue;
            uint32_t tint = 0xFFFFFFFFu;
            if (pt.broken && pt.fadeTimer < 2.0f) {
                unsigned int a = (unsigned int)clampf((pt.fadeTimer / 2.0f) * 255.0f, 0.0f, 255.0f);
                tint = (a << 24) | 0x00FFFFFFu;
            }
            b2Vec2 pos = (1.0f - alpha) * pt.prevPos + alpha * pt.body->GetPosition();
            float ang = pt.prevAngle + alpha * (pt.body->GetAngle() - pt.prevAngle);
            b2Rot rot(ang);
            if (p == 0) {
                b2Vec2 rootPos = pos + b2Mul(rot, b2Vec2(0.0f, -0.78f));
                DrawHauntedFrame(&mTexHauntedAtlas, HF_TREE_ROOT, rootPos.x, rootPos.y, 2.7f, 1.1f, ang, tint);
                DrawHauntedFrame(&mTexHauntedAtlas, HF_TREE0, pos.x, pos.y, 1.9f, 2.65f, ang, tint);
            } else {
                DrawHauntedFrame(&mTexHauntedAtlas, HF_TREE2, pos.x, pos.y, 1.75f, 2.1f, ang, tint);
                int bL = HF_TREE_BRANCH0 + (tr.treeOrd % 4);
                int bR = HF_TREE_BRANCH0 + ((tr.treeOrd + 2) % 4);
                b2Vec2 pL = pos + b2Mul(rot, b2Vec2(-0.95f, 0.45f));
                b2Vec2 pR = pos + b2Mul(rot, b2Vec2( 0.90f, 0.65f));
                DrawHauntedFrame(&mTexHauntedAtlas, bL, pL.x, pL.y, 2.25f, 1.65f, ang, tint);
                DrawHauntedFrame(&mTexHauntedAtlas, bR, pR.x, pR.y, 2.10f, 1.55f, ang, tint);
            }
        }
    }
}

void Terrain::RenderHauntedBridge(float minVisX, float maxVisX, float alpha) {
    if (mTexHauntedAtlas.GetWidth() <= 0) return;

    // Active physics bridge planks (0x80751: width * 1.2f); chasm mist moved to RenderHauntedBridgeMist (zOrder=10)
    if (mActiveHauntedBridgeIdx < 0) return;
    if (mHauntedBridgeEndX + 4.0f < minVisX || mHauntedBridgeStartX - 4.0f > maxVisX) return;
    for (int i = 0; i < mHauntedBridgePlankCount; ++i) {
        b2Body* p = mHauntedBridgePlanks[i];
        if (!p) continue;
        b2Vec2 pos = (1.0f - alpha) * mHauntedBridgePrevPos[i] + alpha * p->GetPosition();
        float ang = mHauntedBridgePrevAng[i] + alpha * (p->GetAngle() - mHauntedBridgePrevAng[i]);
        DrawHauntedFrame(&mTexHauntedAtlas, HF_BRIDGE, pos.x, pos.y - 0.15f, mHauntedBridgePlankW * 1.20f, 1.50f, ang);
    }
}

void Terrain::RenderHauntedBridgeMist(float minVisX, float maxVisX, float camY, bool blackOnly) {
    (void)camY;
    if (mTexHauntedAtlas.GetWidth() <= 0) return;
    // 1:1 AUDIT_23 / 0x808a0..0x809f4: ONLY textured HF_MIST (160x34, RGBA4444, bell-curve alpha 0..205,
    // constant RGB 191,191,191). Pass 0 (blackOnly=false) renders green/white behind terrain slopes;
    // Pass 1 (blackOnly=true, zOrder=10 @ 0x809e9) renders black mist over orange chasm walls & lower bones
    // so black smoke does not vanish into the near-black sky background.
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype != 2) continue;
        if (hc.x1 + 10.0f < minVisX || hc.x0 - 10.0f > maxVisX) continue;
        const int colMode = hc.index % 4;
        if (blackOnly ? (colMode != 0) : (colMode == 0)) continue;
        unsigned int rgb = 0x00FFFFFFu; // 50%: white (untinted 191,191,191)
        if (colMode == 0)      rgb = 0x00000000u; // 25%: black (0,0,0)
        else if (colMode == 1) rgb = 0x00C8FFC8u; // 25%: pale green ABGR (200,255,200)
        const float cx = 0.5f * (hc.x0 + hc.x1);
        if (blackOnly) {
            const float widths[2]  = { hc.width + 6.0f, hc.width + 10.0f };
            const float heights[2] = { 9.0f,            13.5f };
            const float cyOff[2]   = { -3.2f,           -7.6f };
            const unsigned int alphas[2] = { 0xD8u, 0xF8u };
            for (int layer = 0; layer < 2; ++layer) {
                float drift = sinf(mAnimTime * (0.28f + 0.09f * (float)layer) + (float)(i * 3 + layer * 2)) * 1.4f;
                unsigned int col = (alphas[layer] << 24) | rgb;
                DrawHauntedFrame(&mTexHauntedAtlas, HF_MIST, cx + drift, hc.y0 + cyOff[layer],
                                 widths[layer], heights[layer], 0.0f, col);
            }
        } else {
            const float widths[3]  = { hc.width + 6.0f, hc.width + 8.0f, hc.width + 10.0f };
            const float heights[3] = { 10.0f,           12.5f,           15.0f };
            const float cyOff[3]   = { -4.0f,           -7.5f,           -11.2f };
            const unsigned int alphas[3] = { 0xE8u, 0xF4u, 0xFFu };
            for (int layer = 0; layer < 3; ++layer) {
                float drift = sinf(mAnimTime * (0.28f + 0.09f * (float)layer) + (float)(i * 3 + layer * 2)) * 1.4f;
                unsigned int col = (alphas[layer] << 24) | rgb;
                DrawHauntedFrame(&mTexHauntedAtlas, HF_MIST, cx + drift, hc.y0 + cyOff[layer],
                                 widths[layer], heights[layer], 0.0f, col);
            }
        }
        Renderer2D::FlushBatch();
    }
}

void Terrain::RenderHauntedZombies(float minVisX, float maxVisX, float alpha) {
    if (mTexSkeletonAtlas.GetWidth() <= 0) return;
    // Active 6-body jointed skeleton ragdoll (ppm = 89.0f, ~2.8-3.0m tall in walking pose, facing LEFT)
    for (int z = 0; z < MAX_ZOMBIES; ++z) {
        const HauntedZombieSlot& zm = mZombies[z];
        if (!zm.active) continue;
        unsigned int baseA = 255u;
        if (zm.disturbed && zm.fadeTimer < 1.25f) {
            baseA = (unsigned int)clampf((zm.fadeTimer / 1.25f) * 255.0f, 0.0f, 255.0f);
        }
        const unsigned int tint = (baseA << 24) | 0x00FFFFFFu;
        const unsigned int backTint = (baseA << 24) | 0x00C8C8C8u;
        const bool flipX = true; // Always face LEFT toward approaching car

        b2Vec2 ipPos[ZOMBIE_PARTS];
        float ipAng[ZOMBIE_PARTS];
        bool ipOk[ZOMBIE_PARTS];
        for (int p = 0; p < ZOMBIE_PARTS; ++p) {
            b2Body* b = zm.parts[p];
            if (b) {
                ipPos[p] = (1.0f - alpha) * zm.prevPos[p] + alpha * b->GetPosition();
                ipAng[p] = zm.prevAngle[p] + alpha * (b->GetAngle() - zm.prevAngle[p]);
                ipOk[p] = true;
            } else {
                ipPos[p].SetZero();
                ipAng[p] = 0.0f;
                ipOk[p] = false;
            }
        }
        // Visibility cull off torso
        if (ipOk[0] && (ipPos[0].x + 5.0f < minVisX || ipPos[0].x - 5.0f > maxVisX)) continue;
        // Back arm (part 5): NEGATIVE angle rotates bottom (elbow/fingers) LEFT! (AUDIT_22 Sec 2.1)
        if (ipOk[5]) {
            b2Rot rot(ipAng[5]);
            b2Vec2 armP = ipPos[5] + b2Mul(rot, b2Vec2( 0.22f,  0.02f));
            b2Vec2 hndP = ipPos[5] + b2Mul(rot, b2Vec2(-0.54f, -0.02f));
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_ARM,  armP.x, armP.y, 0.16f, 0.76f, ipAng[5] - 1.56f, backTint, flipX);
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_HAND, hndP.x, hndP.y, 0.29f, 1.10f, ipAng[5] - 1.64f, backTint, flipX);
        }
        // Back leg: thigh (SK_LEG1) + shin (SK_LEG2) + foot (SK_FOOT) joined smoothly down to groundY
        if (ipOk[3]) {
            b2Rot rot(ipAng[3]);
            b2Vec2 thP = ipPos[3] + b2Mul(rot, b2Vec2( 0.00f,  0.26f));
            b2Vec2 shP = ipPos[3] + b2Mul(rot, b2Vec2( 0.06f, -0.22f));
            b2Vec2 ftP = ipPos[3] + b2Mul(rot, b2Vec2(-0.14f, -0.61f));
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_LEG1, thP.x, thP.y, 0.29f, 0.89f, ipAng[3], backTint, flipX);
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_LEG2, shP.x, shP.y, 0.25f, 0.92f, ipAng[3], backTint, flipX);
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_FOOT, ftP.x, ftP.y, 0.72f, 0.29f, ipAng[3], backTint, flipX);
        }
        // Torso (part 0): 0.65 x 1.44 m (58x128 / 89), original offY = -13px / 89 (~-0.11m) for clean neck seam
        if (ipOk[0]) {
            b2Rot rot(ipAng[0]);
            b2Vec2 bodyDrawP = ipPos[0] + b2Mul(rot, b2Vec2(0.0f, -0.11f));
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_BODY, bodyDrawP.x, bodyDrawP.y, 0.65f, 1.44f, ipAng[0], tint, flipX);
        }
        // Front leg: thigh (SK_LEG1) + shin (SK_LEG2) + foot (SK_FOOT)
        if (ipOk[2]) {
            b2Rot rot(ipAng[2]);
            b2Vec2 thP = ipPos[2] + b2Mul(rot, b2Vec2( 0.00f,  0.26f));
            b2Vec2 shP = ipPos[2] + b2Mul(rot, b2Vec2( 0.06f, -0.22f));
            b2Vec2 ftP = ipPos[2] + b2Mul(rot, b2Vec2(-0.14f, -0.61f));
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_LEG1, thP.x, thP.y, 0.29f, 0.89f, ipAng[2], tint, flipX);
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_LEG2, shP.x, shP.y, 0.25f, 0.92f, ipAng[2], tint, flipX);
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_FOOT, ftP.x, ftP.y, 0.72f, 0.29f, ipAng[2], tint, flipX);
        }
        // Skull head (part 1): 0.80 x 0.97 m (71x86 / 89)
        if (ipOk[1]) {
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_HEAD, ipPos[1].x, ipPos[1].y, 0.80f, 0.97f, ipAng[1], tint, flipX);
        }
        // Front outstretched arm (part 4): NEGATIVE angle keeps shoulder RIGHT at torso and fingers pointing LEFT!
        if (ipOk[4]) {
            b2Rot rot(ipAng[4]);
            b2Vec2 armP = ipPos[4] + b2Mul(rot, b2Vec2( 0.22f,  0.02f));
            b2Vec2 hndP = ipPos[4] + b2Mul(rot, b2Vec2(-0.56f, -0.02f));
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_ARM,  armP.x, armP.y, 0.16f, 0.76f, ipAng[4] - 1.44f, tint, flipX);
            DrawSkeletonFrame(&mTexSkeletonAtlas, SK_HAND, hndP.x, hndP.y, 0.29f, 1.10f, ipAng[4] - 1.54f, tint, flipX);
        }
    }
}

void Terrain::RenderHauntedPumpkins(float minVisX, float maxVisX, float alpha) {
    if (mTexHauntedAtlas.GetWidth() <= 0) return;
    // Intact whole pumpkins (1.50 x 1.12 m, matching original /80 px/m scale: 1.60x1.20 m, 5-part bbox 1.47x1.41 m)
    for (int i = 0; i < MAX_HAUNTED_PUMPKINS; ++i) {
        const HauntedPumpkinSlot& pk = mHauntedPumpkins[i];
        if (!pk.active || pk.smashed || !pk.body) continue;
        b2Vec2 pos = (1.0f - alpha) * pk.prevPos + alpha * pk.body->GetPosition();
        if (pos.x + 2.5f < minVisX || pos.x - 2.5f > maxVisX) continue;
        float ang = pk.prevAngle + alpha * (pk.body->GetAngle() - pk.prevAngle);
        DrawHauntedFrame(&mTexHauntedAtlas, HF_PUMPKIN_WHOLE, pos.x, pos.y, 1.50f, 1.12f, ang);
    }
    // Bouncing/rolling shattered pieces (haunted-pumpkin1..5.png, 0 Box2D bodies, ~1/80 px/m, fade last 1.0s)
    for (int i = 0; i < MAX_PUMPKIN_SHARDS; ++i) {
        const HauntedPumpkinShard& sh = mPumpkinShards[i];
        if (!sh.active) continue;
        if (sh.x + 2.0f < minVisX || sh.x - 2.0f > maxVisX) continue;
        unsigned int a = (unsigned int)(clampf(sh.life / 1.0f, 0.0f, 1.0f) * 255.0f);
        int fid = HF_PUMPKIN1 + (sh.partIdx % 5);
        const HauntedAtlasFrame& f = kHauntedFrames[fid];
        float sw = f.w * 0.0120f;
        float shH = f.h * 0.0120f;
        DrawHauntedFrame(&mTexHauntedAtlas, fid, sh.x, sh.y, sw, shH, sh.angle, (a << 24) | 0x00FFFFFFu);
    }
}

void Terrain::RenderHauntedBatsAndLightning(float minVisX, float maxVisX) {
    // Subtle ground mist hugging flat houses & graveyards
    if (mTexHauntedAtlas.GetWidth() > 0) {
        for (int i = 0; i < mHauntedCompCount; ++i) {
            const CachedHauntedComp& hc = mHauntedComps[i];
            if (hc.subtype == 2) continue;
            if (hc.x1 + 10.0f < minVisX || hc.x0 - 10.0f > maxVisX) continue;
            float cx = 0.5f * (hc.x0 + hc.x1) + sinf(mAnimTime * 0.55f + (float)i) * 1.2f;
            if (hc.subtype == 0) {
                DrawHauntedFrame(&mTexHauntedAtlas, HF_MIST, cx, hc.y0 + 0.55f, 12.5f, 2.3f, 0.0f, 0x70D8EED0u);
            } else {
                DrawHauntedFrame(&mTexHauntedAtlas, HF_MIST, cx, hc.y0 + 0.48f, hc.width * 0.72f, 2.1f, 0.0f, 0x60D0E8C8u);
            }
        }

        // 7-frame animated bat flock (bat0..6)
        for (int b = 0; b < MAX_HAUNTED_BATS; ++b) {
            const HauntedBat& bt = mHauntedBats[b];
            if (!bt.active) continue;
            if (bt.x + 2.0f < minVisX || bt.x - 2.0f > maxVisX) continue;
            int frameIdx = ((int)(bt.animTime / bt.frameInterval)) % 7;
            const HauntedAtlasFrame& f = kHauntedFrames[HF_BAT0 + frameIdx];
            float bw = (f.w / 32.0f) * bt.scale;
            float bh = (f.h / 32.0f) * bt.scale;
            DrawHauntedFrame(&mTexHauntedAtlas, HF_BAT0 + frameIdx, bt.x, bt.y, bw, bh, 0.0f, 0xEEFFFFFFu);
        }
    }

    // Per-component one-shot lightning bolts, targets & storm cloud (0x817dc, 0x82e7e, 0x8394c..0x84005, 0x846ba)
    for (int i = 0; i < mHauntedCompCount; ++i) {
        const CachedHauntedComp& hc = mHauntedComps[i];
        if (hc.subtype == 2 || hc.lightningState == 0 || hc.lightningState == 4) continue;
        if (hc.lightningX + 16.0f < minVisX || hc.lightningX - 16.0f > maxVisX) continue;
        const float lx = hc.lightningX;
        const float ly = hc.lightningY;
        if (hc.subtype == 0) {
            // House (Pumpkin @ 0x8394c..0x84005, 0x84796..0x84980):
            // buildup (2.50..3.67s) shows target/target2 with exact aspect ratios -> hidden on strike (0.30s) -> cloud fadeout (0.45s)
            float cloudA = 0.0f;
            float targetP = 0.0f;
            float boltA = 0.0f;
            float rotAng = 0.0f;
            if (hc.lightningState == 1) {
                float dur = 2.50f + 0.13f * (float)((hc.index * 7 + 3) % 10);
                targetP = clampf(1.0f - hc.lightningTimer / dur, 0.0f, 1.0f);
                cloudA = targetP;
                rotAng = hc.lightningTimer * 25.0f * 0.01745329f; // 0x83b53: 25 deg/s
            } else if (hc.lightningState == 2) {
                cloudA = 1.0f;
                boltA = clampf(hc.lightningTimer / 0.30f, 0.0f, 1.0f);
            } else if (hc.lightningState == 3) {
                cloudA = clampf(hc.lightningTimer / 0.45f, 0.0f, 1.0f);
            }
            if (boltA > 0.01f && mTexHauntedLightning.GetWidth() > 0) {
                unsigned int boltCol = ((unsigned int)(boltA * 255.0f) << 24) | 0x00FFFFFFu;
                Renderer2D::DrawSprite(&mTexHauntedLightning, lx, ly + 4.3f, 7.0f, 9.0f, 0.0f, boltCol);
            }
            if (hc.lightningState == 1 && targetP > 0.02f) {
                // Hidden immediately on strike (0x83c13, 0x83c29, 0x83c3f). Additive crisp sparks at exact texture aspects!
                unsigned int glowCol = ((unsigned int)(clampf(targetP * 1.15f, 0.0f, 1.0f) * 200.0f) << 24) | 0x00FFFFFFu;
                Renderer2D::SetAdditiveBlend(true);
                if (mTexHauntedLightningTarget.GetWidth() > 0) {
                    // 64x128 (1:2 tall vertical spark column, never squashed into a giant ball!)
                    float tw = 0.85f + 0.45f * targetP;
                    float th = tw * 2.0f;
                    Renderer2D::DrawSprite(&mTexHauntedLightningTarget, lx - 0.20f, ly + 0.50f + th * 0.35f, tw, th, 0.0f, glowCol);
                }
                if (mTexHauntedLightningTarget2.GetWidth() > 0) {
                    // Two counter-rotating 64x21 (3:1 thin horizontal ground arcs @ 0x84850..0x8497f)
                    float hw = 1.90f + 0.70f * targetP;
                    float hh = hw * (21.0f / 64.0f);
                    Renderer2D::DrawSprite(&mTexHauntedLightningTarget2, lx - 0.20f, ly + 0.32f, hw, hh,  rotAng, glowCol);
                    Renderer2D::DrawSprite(&mTexHauntedLightningTarget2, lx - 0.20f, ly + 0.32f, hw, hh, -rotAng, glowCol);
                }
                Renderer2D::SetAdditiveBlend(false);
            }
            if (cloudA > 0.01f && mTexHauntedAtlas.GetWidth() > 0) {
                // Pure black storm cloud RGB(0,0,0), zOrder=6 (no artificial underside glow)
                unsigned int cloudCol = ((unsigned int)(cloudA * 245.0f) << 24) | 0x00000000u;
                DrawHauntedFrame(&mTexHauntedAtlas, HF_MIST, lx, ly + 7.8f, 22.0f, 4.6f, 0.0f, cloudCol);
            }
        } else if (hc.subtype == 1 && hc.lightningState == 2) {
            // Graveyard (0x817dc..0x81894, 0x82e7e): bolt ONLY (0.30s), NO black storm cloud, NO target sparks
            float boltA = clampf(hc.lightningTimer / 0.30f, 0.0f, 1.0f);
            if (boltA > 0.01f && mTexHauntedLightning.GetWidth() > 0) {
                unsigned int boltCol = ((unsigned int)(boltA * 255.0f) << 24) | 0x00FFFFFFu;
                Renderer2D::DrawSprite(&mTexHauntedLightning, lx, ly + 4.8f, 7.0f, 9.6f, 0.0f, boltCol);
            }
        }
    }
}

// ============================================================================
// StageNorthpole (stage #20, id 0x1a, type = 8) 1:1 implementation
// References: libgame_x86.so @ 0x143198, 0x1433cc, 0x14351a, 0xbaade,
//             0xbaf92..0xbb79a, 0xbbedc..0xbc47f, 0x137204, 0x15a2d0
// ============================================================================

static inline int NorthpoleSubtypeForIndex(int i) {
    int r = i % 14;
    if (r == 0 || r == 4 || r == 7 || r == 10) return 0; // Workshop (17m)
    if (r == 2 || r == 5 || r == 9 || r == 13) return 1; // Sign (10/20m)
    return 2;                                            // Village (76/100/124m)
}

int Terrain::ConsumeSantaBonusCoins() {
    int v = mPendingSantaBonusCoins;
    mPendingSantaBonusCoins = 0;
    return v;
}

int Terrain::ConsumeLoopBonusCoins() {
    int v = mPendingLoopBonusCoins;
    mPendingLoopBonusCoins = 0;
    return v;
}

void Terrain::InitNorthpolePool() {
    mNpCompCount = 0;
    mNextNpX = 45.0f;
    mNpCumShift = 0.0f;
    mNpCumYShift = 0.0f;
    mPendingSantaBonusCoins = 0;
    for (int i = 0; i < MAX_NP_BUILDINGS; ++i) {
        mNpBuildings[i].compIdx = -1;
        mNpBuildings[i].localIdx = -1;
        mNpBuildings[i].body = NULL;
    }
    for (int i = 0; i < MAX_NORTHPOLE_PRESENTS; ++i) {
        mNpPresents[i].active = false;
        mNpPresents[i].compIdx = -1;
        mNpPresents[i].body = NULL;
        mNpPresents[i].ttl = 0.0f;
    }
    if (mStageType == STAGE_NORTHPOLE) {
        EnsureNorthpoleCompsUpTo(320.0f);
    }
}

void Terrain::DestroyNorthpolePool() {
    if (mWorld) {
        for (int i = 0; i < MAX_NP_BUILDINGS; ++i) {
            if (mNpBuildings[i].body) {
                mWorld->DestroyBody(mNpBuildings[i].body);
                mNpBuildings[i].body = NULL;
            }
            mNpBuildings[i].compIdx = -1;
        }
        for (int i = 0; i < MAX_NORTHPOLE_PRESENTS; ++i) {
            if (mNpPresents[i].body) {
                mWorld->DestroyBody(mNpPresents[i].body);
                mNpPresents[i].body = NULL;
            }
            mNpPresents[i].active = false;
        }
    }
    mTexWorkshopIn.Free();
    mTexWorkshopOut.Free();
    mTexSignNorthpole.Free();
    mTexPackageRed.Free();
    mTexPackageGreen.Free();
    if (mStageType == STAGE_NORTHPOLE) {
        mTexBldgBody[0].Free();
        mTexBldgEdge[0].Free();
        mTexBldgRoof[0].Free();
        mTexBldgRoofEdge[0].Free();
        mTexBldgBody[1].Free();
        mTexBldgEdge[1].Free();
        mTexBldgRoof[1].Free();
        mTexBldgRoofEdge[1].Free();
        mTexBldgRamp.Free();
        mTexBldgChimney.Free();
    }
}

void Terrain::EnsureNorthpoleCompsUpTo(float maxX) const {
    if (mStageType != STAGE_NORTHPOLE) return;
    while (mNpCompCount < MAX_NORTHPOLE_COMPS && mNextNpX <= maxX) {
        int i = mNpCompCount;
        int subtype = NorthpoleSubtypeForIndex(i);
        float w = 17.0f;
        int bCount = 0;
        if (subtype == 1) {
            w = ((i % 4) == 0) ? 10.0f : 20.0f;
        } else if (subtype == 2) {
            w = 76.0f + 24.0f * (float)(i % 3); // 76 / 100 / 124 m
            bCount = (int)((w - 10.0f) / 24.0f); // exact 0xbb428: 2 / 3 / 4 buildings spaced 24m apart
        }
        float x0 = mNextNpX;
        float x1 = x0 + w;
        float y0 = GetRawHeightAtX(x0 - mNpCumShift) + mNpCumYShift;
        CachedNorthpoleComp& nc = mNpComps[i];
        nc.index = i;
        nc.subtype = subtype;
        nc.x0 = x0;
        nc.x1 = x1;
        nc.width = w;
        nc.y0 = y0;
        nc.y1 = (subtype == 2) ? (y0 - 10.0f) : y0;
        nc.cumShiftBefore = mNpCumShift;
        nc.cumYShiftBefore = mNpCumYShift;
        nc.presentsSpawned = false;
        nc.bldgCount = bCount;
        nc.santaTriggered = 0;
        if (subtype == 0 || subtype == 2) {
            mNpCumShift += w;
        }
        if (subtype == 2) {
            mNpCumYShift -= 10.0f; // Exact Village::vt[0x138] @ 0xbad20 permanent drop -> exit jump onto lower snow
        }
        mNpCompCount++;
        // Exact vt[0x180] @ 0x14351a: after subtype 2 -> 45.0f, else 90.0f
        mNextNpX = x1 + ((subtype == 2) ? 45.0f : 90.0f);
    }
}

bool Terrain::GetNorthpoleTopSurfaceY(float x, float itemHalfW, float& outTopY) const {
    if (mStageType != STAGE_NORTHPOLE) return false;
    EnsureNorthpoleCompsUpTo(x + 60.0f);
    const float qL = x - itemHalfW;
    const float qR = x + itemHalfW;
    for (int i = 0; i < mNpCompCount; ++i) {
        const CachedNorthpoleComp& nc = mNpComps[i];
        if (nc.subtype != 2) continue;
        if (qR < nc.x0 || qL > nc.x1) continue;
        float best = -1e9f;
        bool hit = false;
        // 1. Exact entrance ramp 7.25 x 3.51 m trapezoid centered at (nc.x0 + 2.8, nc.y0 - 0.2)
        // Shifted 1.4m left so flat top [4.205..6.525] meets left roof edge bx0 (5.5) with 1.025m overlap
        const float rcx = nc.x0 + 2.8f;
        const float rcy = nc.y0 - 0.2f;
        const float rx0 = rcx - 3.525f;
        const float rxSlopeEnd = rcx + 1.405f;
        const float rx1 = rcx + 3.725f;
        const float ryBot = rcy - 1.755f;
        const float ryTop = rcy + 1.754f;
        if (qR >= rx0 && qL <= rx1) {
            float sx0 = fmaxf(qL, rx0);
            float sx1 = fminf(qR, rx1);
            if (sx1 >= rxSlopeEnd) {
                if (ryTop > best) { best = ryTop; hit = true; }
            } else {
                float t = (sx1 - rx0) / (rxSlopeEnd - rx0);
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                float ry = ryBot + t * (ryTop - ryBot);
                if (ry > best) { best = ry; hit = true; }
            }
            (void)sx0;
        }
        // 2. Village buildings, leaned BridgeWoodBlock planks, and static chimneys
        const float bldgBaseY = nc.y0 - 16.2f;
        const float roofBaseY = nc.y0 - 1.2f;
        const float roofTopY = roofBaseY + 2.35f; // ~nc.y0 + 1.15f
        const float chY = bldgBaseY + 17.5f;      // = nc.y0 + 1.30f
        const float plankHalfThickY = 0.16f / cosf(atan2f(1.45f, 2.55f));
        for (int b = 0; b < nc.bldgCount; ++b) {
            const float bx0 = nc.x0 + 5.5f + (float)b * 24.0f; // Exact 0xbb41a: rampX + 1.3 = nc.x0 + 5.5f
            const float bx1 = bx0 + 23.0f;
            if (qR >= bx0 - 0.5f && qL <= bx1 + 0.5f) {
                if (roofTopY > best) { best = roofTopY; hit = true; }
            }
            // Leaned BridgeWoodBlock ramp onto chimney: (chX - 3.50, chY - 0.48) -> (chX - 0.95, chY + 0.97)
            const float chX = bx0 + 11.0f;
            const float px0 = chX - 3.50f;
            const float px1 = chX - 0.95f;
            if (qR >= px0 && qL <= px1) {
                float sx = fminf(qR, px1);
                float t = (sx - px0) / (px1 - px0);
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                float py = (chY - 0.48f) + t * 1.45f + plankHalfThickY;
                if (py > best) { best = py; hit = true; }
            }
            // Static chimney box [chX - 1.0, chX + 1.0], top at chY + 0.75
            if (qR >= chX - 1.0f && qL <= chX + 1.0f) {
                float chTop = chY + 0.75f;
                if (chTop > best) { best = chTop; hit = true; }
            }
        }
        if (hit) {
            outTopY = best;
            return true;
        }
    }
    return false;
}

void Terrain::UpdateNorthpole(float dt, const b2Vec2& carPos, b2Body* carChassis) {
    if (mStageType != STAGE_NORTHPOLE || !mWorld) return;
    EnsureNorthpoleCompsUpTo(carPos.x + 120.0f);
    const float winL = carPos.x - 36.0f;
    const float winR = carPos.x + 64.0f;

    // 1. Evict distant village building static bodies
    for (int s = 0; s < MAX_NP_BUILDINGS; ++s) {
        NorthpoleBuildingSlot& bs = mNpBuildings[s];
        if (bs.compIdx < 0) continue;
        if (bs.x1 < winL || bs.x0 > winR) {
            if (bs.body) mWorld->DestroyBody(bs.body);
            bs.body = NULL;
            bs.compIdx = -1;
            bs.localIdx = -1;
        }
    }

    // 2. Evict / tick dynamic workshop presents (0x137204: 0.7x0.7m, CAT_OBSTACLE)
    // Do NOT evict ahead of car (winR) or immediately when workshop leaves screen; allow full delivery run!
    for (int i = 0; i < MAX_NORTHPOLE_PRESENTS; ++i) {
        NorthpolePresentSlot& pr = mNpPresents[i];
        if (!pr.active) continue;
        pr.ttl -= dt;
        b2Vec2 p = pr.body ? pr.body->GetPosition() : b2Vec2_zero;
        if (!pr.body || pr.ttl <= 0.0f || p.x < carPos.x - 50.0f) {
            if (pr.body) mWorld->DestroyBody(pr.body);
            pr.body = NULL;
            pr.active = false;
        }
    }

    // 3. Spawn nearby subtype 0 workshop presents (4 boxes per workshop @ 0xbc1aa..0xbc2e1)
    for (int i = 0; i < mNpCompCount; ++i) {
        CachedNorthpoleComp& nc = mNpComps[i];
        if (nc.x1 < winL) continue;
        if (nc.x0 > winR) break;

        if (nc.subtype == 0 && !nc.presentsSpawned) {
            nc.presentsSpawned = true;
            for (int k = 0; k < 4; ++k) {
                int slot = -1;
                for (int s = 0; s < MAX_NORTHPOLE_PRESENTS; ++s) {
                    if (!mNpPresents[s].active) { slot = s; break; }
                }
                if (slot < 0) break;
                // Exact 0xbc1aa..0xbc2e1: VERTICAL COLUMN of 4 presents at single X in workshop window
                float px = nc.x0 + 3.6f;
                float py = nc.y0 + 0.36f + 0.71f * (float)k;
                b2BodyDef bd;
                bd.type = b2_dynamicBody;
                bd.position.Set(px, py);
                b2Body* body = mWorld->CreateBody(&bd);
                b2PolygonShape box;
                box.SetAsBox(0.35f, 0.35f);
                b2FixtureDef fd;
                fd.shape = &box;
                fd.density = 0.75f;
                fd.friction = 0.3f;
                fd.restitution = 0.25f;
                fd.filter.categoryBits = CAT_OBSTACLE; // Guaranteed car collision (PlayerCar mask 0x0091)
                fd.filter.maskBits = CAT_TERRAIN | CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_OBSTACLE;
                body->CreateFixture(&fd);
                NorthpolePresentSlot& pr = mNpPresents[slot];
                pr.active = true;
                pr.compIdx = i;
                pr.green = ((i + k) & 1) == 0;
                pr.size = 0.70f;
                pr.ttl = 45.0f; // Generous TTL so presents survive the drive from workshop to village chimneys
                pr.body = body;
                pr.prevPos = bd.position;
                pr.prevAngle = 0.0f;
            }
        } else if (nc.subtype == 2) {
            for (int b = 0; b < nc.bldgCount; ++b) {
                float bx0 = nc.x0 + 5.5f + (float)b * 24.0f; // Exact 0xbb41a: rampX + 1.3 = nc.x0 + 5.5f
                float bx1 = bx0 + 23.0f;
                if (bx1 < winL || bx0 > winR) continue;
                bool exists = false;
                for (int s = 0; s < MAX_NP_BUILDINGS; ++s) {
                    if (mNpBuildings[s].compIdx == i && mNpBuildings[s].localIdx == b) { exists = true; break; }
                }
                if (exists) continue;
                int freeSlot = -1;
                for (int s = 0; s < MAX_NP_BUILDINGS; ++s) {
                    if (mNpBuildings[s].compIdx < 0) { freeSlot = s; break; }
                }
                if (freeSlot < 0) break;

                float bldgBaseY = nc.y0 - 16.2f;       // Exact 0xbb428..0xbb4a1: walls buried beneath snow
                float roofBaseY = nc.y0 - 1.2f;
                float roofY = roofBaseY + 2.35f;       // ~nc.y0 + 1.15f (only roof protrudes above snow)
                float bCenterX = 0.5f * (bx0 + bx1);
                float bCenterY = roofY - 7.5f;         // 24.0 x 15.0m seamless collider (no 1m wheel notch)
                float chX = bx0 + 11.0f;               // Exact 0xbb023 / 0xbb56e / 0xbb6a1
                float chY = bldgBaseY + 17.5f;         // = nc.y0 + 1.30f

                b2BodyDef bd;
                bd.type = b2_staticBody;
                bd.position.Set(bCenterX, bCenterY);
                b2Body* body = mWorld->CreateBody(&bd);

                b2PolygonShape box;
                box.SetAsBox(12.0f, 7.5f); // 24.0m step-wide seamless roof collision between adjacent houses
                b2FixtureDef fd;
                fd.shape = &box;
                fd.friction = 0.5f;
                fd.restitution = 0.0f;
                fd.filter.categoryBits = CAT_TERRAIN;
                fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                body->CreateFixture(&fd);

                // Chimney static fixture directly on building body (0 extra bodies)
                b2PolygonShape chBox;
                chBox.SetAsBox(1.0f, 0.75f, b2Vec2(chX - bCenterX, chY - bCenterY), 0.0f);
                b2FixtureDef cfd;
                cfd.shape = &chBox;
                cfd.friction = 0.5f;
                cfd.restitution = 0.0f;
                cfd.filter.categoryBits = CAT_TERRAIN;
                cfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                body->CreateFixture(&cfd);

                // Leaned BridgeWoodBlock ramp onto chimney (0 extra bodies)
                {
                    float rx0 = chX - 3.50f, ry0 = chY - 0.48f;
                    float rx1 = chX - 0.95f, ry1 = chY + 0.97f;
                    float rdx = rx1 - rx0, rdy = ry1 - ry0;
                    float rlen = sqrtf(rdx * rdx + rdy * rdy);
                    float rang = atan2f(rdy, rdx);
                    b2PolygonShape rpbox;
                    rpbox.SetAsBox(rlen * 0.5f, 0.16f, b2Vec2(0.5f * (rx0 + rx1) - bCenterX, 0.5f * (ry0 + ry1) - bCenterY), rang);
                    b2FixtureDef rpfd;
                    rpfd.shape = &rpbox;
                    rpfd.friction = 0.5f;
                    rpfd.restitution = 0.0f;
                    rpfd.filter.categoryBits = CAT_TERRAIN;
                    rpfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                    body->CreateFixture(&rpfd);
                }

                // Exact entrance ramp 7.25 x 3.51 m trapezoid @ 0xbb0c4..0xbb414 (shifted 1.4m left to align with bx0=5.5)
                if (b == 0) {
                    float rcx = nc.x0 + 2.8f;
                    float rcy = nc.y0 - 0.2f;
                    b2Vec2 verts[4];
                    verts[0].Set(rcx - 3.525f - bCenterX, rcy - 1.755f - bCenterY);
                    verts[1].Set(rcx + 3.725f - bCenterX, rcy - 1.755f - bCenterY);
                    verts[2].Set(rcx + 3.725f - bCenterX, rcy + 1.754f - bCenterY);
                    verts[3].Set(rcx + 1.405f - bCenterX, rcy + 1.754f - bCenterY);
                    b2PolygonShape trap;
                    trap.Set(verts, 4);
                    b2FixtureDef rfd;
                    rfd.shape = &trap;
                    rfd.friction = 0.5f;
                    rfd.restitution = 0.0f;
                    rfd.filter.categoryBits = CAT_TERRAIN;
                    rfd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_DRIVER | CAT_TORSO | CAT_DEBRIS | CAT_OBSTACLE;
                    body->CreateFixture(&rfd);
                }

                NorthpoleBuildingSlot& bs = mNpBuildings[freeSlot];
                bs.compIdx = i;
                bs.localIdx = b;
                bs.body = body;
                bs.x0 = bx0;
                bs.x1 = bx1;
                bs.roofY = roofY;
                bs.roofBaseY = roofBaseY;
                bs.chimneyX = chX;
                bs.chimneyY = chY;
                bs.style = ((i + b) & 1);
            }
        }
    }

    // 4. Continuous chimney smoke behind village chimneys + one-shot Santa bonus trigger (0x15a2d0..0x15a33c)
#ifndef HCR_HEADLESS_SNAPSHOT
    mChimneySmokeAccum += dt;
    if (mChimneySmokeAccum > 0.134f) mChimneySmokeAccum = 0.067f;
    bool emitSmoke = false;
    if (mChimneySmokeAccum >= 0.067f) {
        mChimneySmokeAccum -= 0.067f;
        emitSmoke = true;
    }
#endif
    (void)carChassis;
    for (int s = 0; s < MAX_NP_BUILDINGS; ++s) {
        const NorthpoleBuildingSlot& bs = mNpBuildings[s];
        if (bs.compIdx < 0) continue;
#ifndef HCR_HEADLESS_SNAPSHOT
        if (emitSmoke) {
            float r0 = fmodf(mAnimTime * 5.3f + (float)s * 0.43f, 1.0f);
            float r1 = fmodf(mAnimTime * 3.3f + (float)s * 0.71f, 1.0f);
            float r2 = fmodf(mAnimTime * 2.1f + (float)s * 0.37f, 1.0f);
            uint32_t smokeCol = ((((int)(mAnimTime * 15.0f) + s) & 1) == 0) ? 0xD8383838u : 0xD0585858u;
            ParticleSystem::SpawnParticle(bs.chimneyX + (r0 - 0.5f) * 0.40f, bs.chimneyY + 0.50f,
                                          -0.35f + (r1 - 0.5f) * 0.9f, 2.0f + r2 * 0.7f,
                                          1.25f, 0.95f, 4.8f, smokeCol, PARTICLE_EXHAUST, PTEX_SMOKE, -0.357f, 1);
        }
#endif
        // Exact Obj_159d42 @ 0x159d42..0x15a37c: ONLY active presents entering responsive 2.4x2.4m box at chimney mouth
        CachedNorthpoleComp& nc = mNpComps[bs.compIdx];
        uint8_t bit = (uint8_t)(1u << (bs.localIdx & 7));
        for (int p = 0; p < MAX_NORTHPOLE_PRESENTS; ++p) {
            NorthpolePresentSlot& pr = mNpPresents[p];
            if (!pr.active || !pr.body) continue;
            b2Vec2 pPos = pr.body->GetPosition();
            if (fabsf(pPos.x - bs.chimneyX) <= 1.2f && fabsf(pPos.y - (bs.chimneyY + 0.75f)) <= 1.2f) {
                mWorld->DestroyBody(pr.body);
                pr.body = NULL;
                pr.active = false;
#ifndef HCR_HEADLESS_SNAPSHOT
                for (int k = 0; k < 22; ++k) {
                    float spread = ((float)k / 21.0f - 0.5f) * 2.1f;
                    float ang = 1.5707963f + spread; // Upward fountain from chimney
                    float spd = 4.5f + 4.5f * fmodf((float)k * 0.37f, 1.0f);
                    unsigned int sc = (k & 1) ? 0xFF33DDFFu : 0xFFFFFFFFu; // Bright gold & white stars
                    ParticleSystem::SpawnParticle(bs.chimneyX, bs.chimneyY + 0.85f,
                                                  cosf(ang) * spd, sinf(ang) * spd + 2.0f,
                                                  1.0f, 0.85f, 0.45f, sc, PARTICLE_EXHAUST, PTEX_WEATHER_SNOW, 0.2f, 0);
                }
#endif
                if (!(nc.santaTriggered & bit)) {
                    nc.santaTriggered |= bit;
                    mPendingSantaBonusCoins += 1000;
                    AudioEngine::PlaySFXVolPitch(SFX_HOHOHOU, 0.8f, 1.0f);
                }
            }
        }
    }
}

void Terrain::RenderNorthpoleBack(float minVisX, float maxVisX, float camY, float alpha) {
    (void)camY;
    (void)alpha;
    if (mStageType != STAGE_NORTHPOLE) return;

    // Drawn BEFORE Pass 1/2 snow (zOrder = -1 @ 0xbac0d, 0xbb405):
    // Workshop interior glow, subtype 1 NORTH POLE sign, and subtype 2 village entrance ramp
    for (int i = 0; i < mNpCompCount; ++i) {
        const CachedNorthpoleComp& nc = mNpComps[i];
        if (nc.x1 + 12.0f < minVisX || nc.x0 - 12.0f > maxVisX) continue;
        if (nc.subtype == 0 && mTexWorkshopIn.GetWidth() > 0) {
            Renderer2D::DrawSprite(&mTexWorkshopIn, nc.x0 + 4.0f, nc.y0 + 3.35f, 8.96f, 8.96f, 0.0f);
        } else if (nc.subtype == 1 && mTexSignNorthpole.GetWidth() > 0) {
            float sx = nc.x0 + 3.0f;
            float sy = GetHeightAtX(sx);
            Renderer2D::DrawSprite(&mTexSignNorthpole, sx, sy + 2.89f, 3.68f, 6.28f, 0.0f);
        } else if (nc.subtype == 2 && mTexBldgRamp.GetWidth() > 0) {
            // Exact 0xbb405: zOrder = -1 BEHIND snow cliff & left house roof (shifted 1.4m left to nc.x0 + 2.8)
            Renderer2D::DrawSprite(&mTexBldgRamp, nc.x0 + 2.8f, nc.y0 - 0.2f, 7.25f, 3.51f, 0.0f);
        }
    }
    Renderer2D::FlushBatch();
}

void Terrain::RenderNorthpoleBuildings(float minVisX, float maxVisX, float camY) {
    if (mStageType != STAGE_NORTHPOLE) return;
    float safeZoom = (Renderer2D::GetCameraZoom() > 0.05f) ? Renderer2D::GetCameraZoom() : 0.05f;
    float halfVisH = (PSP_SCREEN_HEIGHT * 0.5f) / (PTM_RATIO * safeZoom);
    float visMinY = camY - halfVisH - 2.0f;
    float visMaxY = camY + halfVisH + 2.0f;

    // Village buildings drawn AFTER Pass 1/2 snow so brick walls/windows show cleanly below roofs
    for (int s = 0; s < MAX_NP_BUILDINGS; ++s) {
        const NorthpoleBuildingSlot& bs = mNpBuildings[s];
        if (bs.compIdx < 0) continue;
        if (bs.x1 + 4.0f < minVisX || bs.x0 - 12.0f > maxVisX) continue;
        int st = (bs.style == 0) ? 0 : 1;
        // Pass 1: chimney behind roof front lip
        if (mTexBldgChimney.GetWidth() > 0) {
            Renderer2D::DrawSprite(&mTexBldgChimney, bs.chimneyX, bs.chimneyY, 2.56f, 2.56f, 0.0f);
        }
        // Body
        float wallTop = bs.roofBaseY;
        float botY = fminf(bs.roofBaseY - 16.0f, camY - halfVisH - 2.0f);
        if (mTexBldgBody[st].GetWidth() > 0) {
            const float bayW = 15.0f;
            const float tileH = (st == 0) ? 30.0f : 15.0f;
            const float maxU = mTexBldgBody[st].GetMaxU();
            const float maxV = mTexBldgBody[st].GetMaxV();
            for (float yTop = wallTop; yTop > botY + 0.01f; yTop -= tileH) {
                float yBot = yTop - tileH;
                if (yBot > visMaxY || yTop < visMinY) continue;
                for (float x = bs.x0; x < bs.x1; x += bayW) {
                    float xEnd = (x + bayW > bs.x1) ? bs.x1 : (x + bayW);
                    float u1 = maxU * ((xEnd - x) / bayW);
                    Renderer2D::DrawQuad(&mTexBldgBody[st], x, yTop, xEnd, yBot, 0.0f, 0.0f, u1, maxV, 0xFFFFFFFF);
                }
            }
        }
        if (mTexBldgEdge[st].GetWidth() > 0) {
            const float maxU = mTexBldgEdge[st].GetMaxU() * (30.0f / 32.0f);
            const float maxV = mTexBldgEdge[st].GetMaxV();
            for (float yTop = wallTop; yTop > botY + 0.01f; yTop -= 30.0f) {
                float yBot = yTop - 30.0f;
                if (yBot > visMaxY || yTop < visMinY) continue;
                Renderer2D::DrawQuad(&mTexBldgEdge[st], bs.x0 - 0.60f, yTop, bs.x0 + 0.02f, yBot, 0.0f, 0.0f, maxU, maxV, 0xFFFFFFFF);
                Renderer2D::DrawQuad(&mTexBldgEdge[st], bs.x1 - 0.02f, yTop, bs.x1 + 0.60f, yBot, maxU, 0.0f, 0.0f, maxV, 0xFFFFFFFF);
            }
        }
        if (mTexBldgRoof[st].GetWidth() > 0) {
            const float roofTileW = 10.24f;
            const float maxU = mTexBldgRoof[st].GetMaxU();
            const float maxV = mTexBldgRoof[st].GetMaxV();
            const float rTop = bs.roofBaseY + 2.33f;
            const float rBot = bs.roofBaseY - 0.23f;
            for (float x = bs.x0; x < bs.x1; x += roofTileW) {
                float xEnd = (x + roofTileW > bs.x1) ? bs.x1 : (x + roofTileW);
                float u1 = maxU * ((xEnd - x) / roofTileW);
                Renderer2D::DrawQuad(&mTexBldgRoof[st], x, rTop, xEnd, rBot, 0.0f, 0.0f, u1, maxV, 0xFFFFFFFF);
            }
        }
        if (mTexBldgRoofEdge[st].GetWidth() > 0) {
            const float maxU = mTexBldgRoofEdge[st].GetMaxU();
            const float maxV = mTexBldgRoofEdge[st].GetMaxV();
            const float rTop = bs.roofBaseY + 2.33f;
            const float rBot = bs.roofBaseY - 0.23f;
            Renderer2D::DrawQuad(&mTexBldgRoofEdge[st], bs.x0 - 2.55f, rTop, bs.x0 + 0.01f, rBot, 0.0f, 0.0f, maxU, maxV, 0xFFFFFFFF);
            Renderer2D::DrawQuad(&mTexBldgRoofEdge[st], bs.x1 - 0.01f, rTop, bs.x1 + 2.55f, rBot, maxU, 0.0f, 0.0f, maxV, 0xFFFFFFFF);
        }
        if (mTexBridge.GetWidth() > 0) {
            float rx0 = bs.chimneyX - 3.50f, ry0 = bs.chimneyY - 0.48f;
            float rx1 = bs.chimneyX - 0.95f, ry1 = bs.chimneyY + 0.97f;
            Renderer2D::DrawSprite(&mTexBridge, 0.5f * (rx0 + rx1), 0.5f * (ry0 + ry1), 3.004f, 0.32f, atan2f(ry1 - ry0, rx1 - rx0));
        }
    }
}

void Terrain::RenderForeground(float cameraX, float cameraY, float alpha) {
    (void)cameraY;
    (void)alpha;
    if (mStageType != STAGE_NORTHPOLE || mTexWorkshopOut.GetWidth() <= 0) return;
    float safeZoom = (Renderer2D::GetCameraZoom() > 0.05f) ? Renderer2D::GetCameraZoom() : 0.05f;
    float halfW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * safeZoom);
    float minVisX = cameraX - halfW - 10.0f;
    float maxVisX = cameraX + halfW + 10.0f;
    for (int i = 0; i < mNpCompCount; ++i) {
        const CachedNorthpoleComp& nc = mNpComps[i];
        if (nc.subtype != 0) continue;
        if (nc.x1 + 10.0f < minVisX || nc.x0 - 10.0f > maxVisX) continue;
        // Front facade arch (10.24x10.24m) drawn AFTER car, lowered 0.85m so snow corners seat firmly in snow
        Renderer2D::DrawSprite(&mTexWorkshopOut, nc.x0 + 4.0f, nc.y0 + 3.88f, 10.24f, 10.24f, 0.0f);
    }
    Renderer2D::FlushBatch();
}
