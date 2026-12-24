#include "Terrain.h"
#include "PhysicsWorld.h"
#include "audio/AudioEngine.h"
#include "core/Config.h"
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

static inline double ApplyBridgeChasmDip(float x, double h, double depth, double yStart, double yEnd) {
    float modX = fmodf(x, 120.0f);
    if (modX < 0.0f) modX += 120.0f;
    if (x >= 30.0f && modX >= 39.0f && modX <= 51.0f) {
        double u = (double)(modX - 39.0f) / 12.0;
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

static inline double ApplyMudBasinDip(float x, double h, float startOff, float endOff, double depth) {
    float modX = fmodf(x, 60.0f);
    if (modX < 0.0f) modX += 60.0f;
    if (x >= 15.0f && modX >= startOff && modX <= endOff) {
        double u = (double)(modX - startOff) / (double)(endOff - startOff);
        h -= sin(u * 3.14159265358979323846) * depth;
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
        case STAGE_CAVE:          return 0.40f;
        case STAGE_MARS:          return 1.70f;
        case STAGE_FOREST:        return 1.70f;
        case STAGE_MOUNTAIN:      return 1.70f;
        case STAGE_MUDPOOL:       return 1.25f;
        case STAGE_XMAS:          return 1.25f;
        case STAGE_ALIENPLANET:   return 1.15f;
        case STAGE_ARCTICCAVE:    return 1.70f;
        case STAGE_VOLCANO:       return 1.70f;
        case STAGE_BEACH:         return 1.15f;
        case STAGE_ROLLERCOASTER: return 1.25f;
        case STAGE_NIGHT:         return 1.25f;
        case STAGE_ROOFTOPS:      return 1.40f;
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
        case STAGE_CAVE:       return 1.70f;
        case STAGE_MARS:
        case STAGE_MOUNTAIN:
        case STAGE_ARCTICCAVE:
        case STAGE_VOLCANO:    return -0.50f;
        default:               return 0.0f;
    }
}

static int GetStageFuelIntervalSegs(int stageType, int n) { // vt[0xc4](n) in 30m segments
    int segs = 3;
    switch (stageType) {
        case STAGE_CAVE:
            segs = (n <= 9) ? 4 : (int)((float)n * 0.2f + 4.0f);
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
            segs = 5 - (n / 3);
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
            segs = (int)((float)n / 3.0f + 3.0f);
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
      mPropTexCount(0), mBestDistanceMeters(0.0f), mAnimTime(0.0f),
      mObstTexCount(0), mTreeAnchorBody(NULL), mNextTreeSpawnX(22.0f), mTreeCrashCooldown(0.0f), mTreeSpawnCounter(0),
      mIceAnchorBody(NULL), mNextIceClusterX(32.0f), mIceCrackCooldown(0.0f) {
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
        mIceShards[i].width = 0.55f;
        mIceShards[i].height = 1.45f;
        mIceShards[i].fallenTimer = 0.0f;
        mIceShards[i].body = NULL;
        mIceShards[i].joint = NULL;
    }
    for (int i = 0; i < MAX_MUD_BASIN_CACHE; ++i) {
        mMudCache[i].startX = -1e9f;
        mMudCache[i].count = 0;
        mMudCache[i].minFloorY = 0.0f;
    }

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

    mLastItemSpawnX = 30.0f; // Exact libgame_x86.so init @ 0x71cd6 (carStartX + vt[0xb4])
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

    // Collectibles & scenic record flag (Xmas uses chocolate coins extracted 1:1 from APK atlas/coins.png)
    if (mStageType == STAGE_XMAS) {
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
        mTexStageDecor.LoadPNG("assets/bat0.png");
    } else if (mStageType == STAGE_ROOFTOPS) {
        mTexRooftopWall.LoadPNG("assets/building-01-body.png");
        mTexStageDecor.LoadPNG("assets/building-01-roof.png");
    } else if (mStageType == STAGE_ROLLERCOASTER) {
        mTexStageDecor.LoadPNG("assets/terrain-rollercoaster.png");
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
            if (mStageConfig && mStageConfig->has_bridges == 1 && wx >= 30.0f) {
                float bm = fmodf(wx, 120.0f);
                if (bm < 0.0f) bm += 120.0f;
                if (bm >= 37.5f && bm <= 52.5f) continue;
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
    // Exact libgame_x86.so Tree::create @ 0x159307: angularDamping = 0.0f
    dbd.angularDamping = (mStageType == STAGE_XMAS) ? 0.0f : 0.25f;
    for (int s = 0; s < MAX_PHYS_TREES; ++s) {
        mTreePhysSlotUsed[s] = false;
        for (int p = 0; p < MAX_TREE_PARTS; ++p) {
            b2Body* b = mWorld->CreateBody(&dbd);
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

    int ps = -1;
    for (int s = 0; s < MAX_PHYS_TREES; ++s) {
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
    ClearForestTreesForChunk(chunkIndex);
    if ((mStageType != STAGE_FOREST && mStageType != STAGE_XMAS) || chunkIndex < 0) return;
    if (mTexTreeTrunk.GetWidth() <= 0 || mTexTreeBranch.GetWidth() <= 0) return;

    float chunkStart = (float)chunkIndex * CHUNK_WIDTH_METERS;
    float chunkEnd = chunkStart + CHUNK_WIDTH_METERS;
    if (chunkEnd <= 22.0f) return;

    float wx = mNextTreeSpawnX;
    if (wx < 22.0f) wx = 22.0f;
    // If jumping to a new distant chunk (e.g. snapshot tools), start from chunkStart + 2m;
    // if next tree simply lies in a subsequent chunk (normal Xmas 36-52m spacing), leave mNextTreeSpawnX intact.
    if (wx > chunkEnd) {
        if (mStageType == STAGE_XMAS && wx <= chunkEnd + 65.0f) return;
        wx = fmaxf(22.0f, chunkStart + 2.0f);
    }

    while (wx < chunkEnd) {
        // Exact StageChristmas @ 0x75a60..0x75ad4 (vt[0xf8]=0 -> +35.0f) + vt[0xfc] @ 0x1422f8: (cosf(x/20 + 1) + 1.1) * 8
        float step = (mStageType == STAGE_XMAS)
            ? (35.0f + (cosf(wx / 20.0f + 1.0f) + 1.1f) * 8.0f)
            : fmaxf(8.5f, 11.5f + 3.5f * cosf(wx * 0.17f) + 2.5f * sinf(wx * 0.41f));
        if (mStageType != STAGE_XMAS) {
            float bm = fmodf(wx, 120.0f);
            if (bm < 0.0f) bm += 120.0f;
            if (bm >= 34.0f && bm <= 56.0f) {
                wx += step;
                continue;
            }
        }

        int slot = -1;
        for (int s = 0; s < MAX_FOREST_TREES; ++s) {
            if (!mForestTrees[s].active) { slot = s; break; }
        }
        if (slot < 0) break;

        unsigned int h = (unsigned int)(wx * 13.7f) * 2654435761u;
        // Original Xmas has no background pine silhouettes (verified in StageChristmas & gameplay screenshots)
        bool isBg = (mStageType == STAGE_XMAS) ? false : ((h % 100u) < 40u);
        float scale = 0.85f + (float)((h >> 8) & 0xFFu) / 255.0f * 0.45f;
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
            p.boxHalfW = 0.225f;
            if (mStageType == STAGE_XMAS) {
                // Exact libgame_x86.so Tree::create @ 0x159100..0x159928 (treeType=1, 5 tiers: 3 phys + 2 visual)
                if (i == 0) {
                    p.boxHalfH = 0.85f;
                    p.w = 1.305f;     // (1.0 * 0.725 - 0.0) * 1.8
                    p.h = 2.890f;     // (2.0 * 1.70) * (1.0 * 0.85 - 0.0)
                    p.localStepY = 1.70f;
                } else {
                    float p1c8 = 1.5f - 0.1f * (float)i;
                    p.boxHalfH = 0.425f;
                    p.w = (p1c8 * 1.45f - 0.20f * (float)i) * 1.8f; // i=1: 3.294, i=2: 2.673
                    p.h = 1.70f * (p1c8 * 0.85f - 0.05f * (float)i); // i=1: 1.938, i=2: 1.709
                    p.localStepY = 0.85f;
                }
            } else if (i == 0) {
                p.boxHalfH = 0.425f * scale;
                p.w = 1.45f * scale * 1.4f;
                p.h = 1.35f * scale;
                p.localStepY = 0.80f * scale;
            } else {
                p.boxHalfH = 0.425f * scale;
                p.w = fmaxf(0.85f, (1.45f * scale - 0.20f * (float)i) * 1.80f);
                p.h = (0.95f * scale - 0.05f * (float)i) * 1.35f;
                p.localStepY = (0.82f - 0.05f * (float)i) * scale;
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
}

void Terrain::UpdateForestTrees(float dt, const b2Vec2& carPos, const b2Vec2& carVel, b2Body* carChassis) {
    (void)carVel;
    (void)carChassis;
    if ((mStageType != STAGE_FOREST && mStageType != STAGE_XMAS) || dt <= 0.0f) return;
    if (mTreeCrashCooldown > 0.0f) {
        mTreeCrashCooldown = fmaxf(0.0f, mTreeCrashCooldown - dt);
    }

    for (int t = 0; t < MAX_FOREST_TREES; ++t) {
        ForestTree& tr = mForestTrees[t];
        if (!tr.active) continue;

        if (tr.rootX < carPos.x - 18.0f) {
            ReleaseForestTree(t);
            continue;
        }

        if (!tr.isBackground && tr.physSlot < 0 &&
            tr.rootX >= carPos.x - 16.0f && tr.rootX <= carPos.x + 28.0f) {
            ActivateForestTreePhysics(t);
        }

        if (tr.physSlot < 0) continue;

        for (int i = 0; i < tr.partCount; ++i) {
            ForestTreePart& pt = tr.parts[i];
            if (!pt.body) continue;
            pt.worldPos = pt.body->GetPosition();
            pt.angle = pt.body->GetAngle();
            if (pt.broken || !pt.revJoint) continue;

            // Exact libgame_x86.so Tree update @ 0x8316d..0x83252:
            // Break ONLY when |revJoint->GetJointAngle()| > 0.05 rad (no overForce threshold),
            // and destroy ONLY joint i so upper tiers stay attached as an intact piece.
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
                if (mTreeCrashCooldown <= 0.0f) {
                    AudioEngine::PlaySFX(SFX_WOOD_CRACK);
                    mTreeCrashCooldown = 0.18f;
                }
            }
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
            if (mStageConfig && mStageConfig->has_bridges == 1 && wx >= 30.0f) {
                float bm = fmodf(wx, 120.0f);
                if (bm < 0.0f) bm += 120.0f;
                if (bm >= 37.5f && bm <= 52.5f) continue;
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

float Terrain::GetPoolSurfaceY(float x) const {
    float cyc = floorf(x / 60.0f);
    float off0 = 18.0f, off1 = 32.0f;
    GetMudBasinRange(mStageType, &off0, &off1);
    float p0 = cyc * 60.0f + off0;
    float p1 = cyc * 60.0f + off1;
    float u = (p1 > p0) ? ((x - p0) / (p1 - p0)) : 0.0f;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    float y0 = GetHeightAtX(p0);
    float y1 = GetHeightAtX(p1);
    return y0 + (y1 - y0) * u - 0.12f;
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
    double h = (double)GetRawHeightAtX(x);
    if (mStageType == STAGE_MUDPOOL) {
        h = ApplyMudBasinDip(x, h, 18.0f, 32.0f, 1.8);
    }
    if (mStageConfig && mStageConfig->has_bridges == 1 && x >= 30.0f) {
        float modX = fmodf(x, 120.0f);
        if (modX < 0.0f) modX += 120.0f;
        if (modX >= 39.0f && modX <= 51.0f) {
            float x0 = x - (modX - 39.0f);
            float x1 = x0 + 12.0f;
            double y0 = (double)GetRawHeightAtX(x0);
            double y1 = (double)GetRawHeightAtX(x1);
            h = ApplyBridgeChasmDip(x, h, 16.0, y0, y1);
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

    b2RevoluteJointDef jd;
    jd.collideConnected = false;
    jd.enableLimit = true;
    jd.lowerAngle = -0.25f;
    jd.upperAngle = 0.25f;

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
    if (chunk.chunkIndex > 0 && (chunk.chunkIndex % 4 == 1)) {
        float chunkStart = (float)chunk.chunkIndex * CHUNK_WIDTH_METERS;
        float x0 = chunkStart + 9.0f;
        float x1 = chunkStart + 21.0f;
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

        // Atomic b2ChainShape creation + fixture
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
    const bool  ceilStage = HasCeiling();

    auto sampleItemSurfaceH = [&](float x) -> float {
        float h = bridges ? GetBridgeOrTerrainHeightAtX(x) : GetHeightAtX(x);
        if (bridges && x >= 30.0f) {
            float modX = fmodf(x, 120.0f);
            if (modX < 0.0f) modX += 120.0f;
            if (modX >= 39.0f && modX <= 51.0f) {
                float x0 = x - (modX - 39.0f);
                float x1 = x0 + 12.0f;
                float u = (modX - 39.0f) / 12.0f;
                float lineY = (1.0f - u) * GetRawHeightAtX(x0) + u * GetRawHeightAtX(x1);
                if (lineY > h) h = lineY;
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

                // Exact libgame_x86.so coinX @ 0x7456a: spawnX + 4.5f + col * 1.5f (fuel sits 3.0m before first coin!)
                float cx = spawnX + 4.5f + (float)col * 1.5f;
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
                float fuelX = spawnX + 4.5f + (ceilStage ? -1.5f : -2.0f) * 1.5f;
                float h0 = sampleItemSurfaceH(fuelX);
                float hL = sampleItemSurfaceH(fuelX - sampleOff);
                float hR = sampleItemSurfaceH(fuelX + sampleOff);
                float fuelY = fmaxf(h0, fmaxf(hL, hR)) + 1.5f;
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
    float y1 = GetHeightAtX(p1);
    float minFloorY = y0;
    for (int i = 0; i < nPts; ++i) {
        float u = (float)i / (float)(nPts - 1);
        float x = p0 + span * u;
        float fy = (i == 0) ? y0 : ((i == nPts - 1) ? y1 : GetHeightAtX(x));
        if (fy < minFloorY) minFloorY = fy;
        c.xs[i] = x;
        c.floorY[i] = fy;
        c.baseSurfY[i] = y0 + (y1 - y0) * u - 0.12f;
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
    float minVisX = cameraX - 15.0f;
    float maxVisX = cameraX + 22.0f;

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
        // Visual mud / lava / nuclear-slime / beach water pools fitted along sloped basins
        if (mTexLiquid.GetWidth() > 0 && mStageConfig && mStageConfig->has_mud_pools != 0) {
            float off0 = 18.0f, off1 = 32.0f;
            GetMudBasinRange(mStageType, &off0, &off1);
            int cycStart = (int)floorf(minVisX / 60.0f);
            int cycEnd = (int)floorf(maxVisX / 60.0f);
            float poolSurfY[32];
            for (int c = cycStart; c <= cycEnd; ++c) {
                float p0 = (float)c * 60.0f + off0;
                float p1 = (float)c * 60.0f + off1;
                if (p0 < 15.0f || p1 < minVisX || p0 > maxVisX) continue;

                const MudBasinCache* bc = GetOrBuildMudBasinCache(p0, p1);
                EvalCachedMudSurface(bc, mAnimTime, poolSurfY);
                Renderer2D::DrawTerrainFill(&mTexLiquid, bc->xs, poolSurfY, bc->count, bc->minFloorY - 0.5f, 0xFFFFFFFF);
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

        float bottomY = cameraY - 18.0f;
        for (int i = 0; i < renderCount; ++i) {
            if (mRenderY[i] - 2.0f < bottomY) bottomY = mRenderY[i] - 2.0f;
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
            float fillUOff = 0.0f, fillVOff = 0.0f, fillScale = 0.25f;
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
            if (mStageType == STAGE_HIGHWAY) {
                Renderer2D::DrawTerrainSurface(surfTex, mRenderX + segStart, mRenderY + segStart, count, 0.72f, 0xFFFFFFFF, false, 0.28f, 0.14f);
            } else if (mStageType == STAGE_ROOFTOPS && mTexStageDecor.GetWidth() > 0) {
                Renderer2D::DrawTerrainSurface(&mTexStageDecor, mRenderX + segStart, mRenderY + segStart, count, 0.75f, 0xFFFFFFFF);
            } else if (mStageType == STAGE_ROLLERCOASTER) {
                // Visual coaster trestle supports & vertical pillars beneath the exact 1:1 rail curve (zero Box2D bodies)
                for (int ri = segStart; ri < segStart + count; ri += 4) {
                    float px = mRenderX[ri];
                    float py = mRenderY[ri];
                    float colH = py - bottomY;
                    if (colH > 0.5f) {
                        Renderer2D::DrawFilledRect(px - 0.18f, bottomY, 0.36f, colH, 0xD0403028);
                        if (ri + 4 < segStart + count) {
                            float nx = mRenderX[ri + 4];
                            float ny = mRenderY[ri + 4];
                            float midY = 0.5f * (fminf(py, ny) + bottomY);
                            Renderer2D::DrawFilledRect(px, midY - 0.10f, nx - px, 0.20f, 0xB8503828);
                        }
                    }
                }
                Renderer2D::DrawTerrainSurface(surfTex, mRenderX + segStart, mRenderY + segStart, count, 0.68f, 0xFFFFFFFF);
            } else if (mStageType == STAGE_ALIENPLANET) {
                // Exact libgame_x86.so StageAlienPlanet [48] surfaceOffsetY = -0.125f
                Renderer2D::DrawTerrainSurface(surfTex, mRenderX + segStart, mRenderY + segStart, count, 0.58f, 0xFFFFFFFF, false, -0.125f);
            } else if (mStageType == STAGE_XMAS) {
                // Exact StageChristmas snow cap thickness (1.25f)
                Renderer2D::DrawTerrainSurface(surfTex, mRenderX + segStart, mRenderY + segStart, count, 1.25f);
            } else {
                Renderer2D::DrawTerrainSurface(surfTex, mRenderX + segStart, mRenderY + segStart, count, 0.6f);
            }
            segStart = (segEnd < renderCount) ? segEnd : renderCount;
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
                    Renderer2D::DrawTerrainFill(&mTexGround, mCeilRenderX + segBegin, mCeilRenderY + segBegin, count, topY);
                    Renderer2D::DrawTerrainSurface(&mTexSurface, mCeilRenderX + segBegin, mCeilRenderY + segBegin, count, 0.6f, 0xFFFFFFFF, true);
                }
            }
        }
    }

    // Pass 3: Interactive physical Forest trees & animated Haunted bats (zero Box2D bodies for bats)
    if (mStageType == STAGE_HAUNTED && mTexStageDecor.GetWidth() > 0) {
        int bStart = (int)floorf((minVisX - 6.0f) / 28.0f);
        int bEnd = (int)ceilf((maxVisX + 6.0f) / 28.0f);
        for (int bi = bStart; bi <= bEnd; ++bi) {
            if (bi < 1) continue;
            float baseX = (float)bi * 28.0f + sinf(mAnimTime * 0.9f + (float)bi * 1.7f) * 3.5f;
            float baseY = GetHeightAtX(baseX) + 3.6f + 1.1f * sinf(mAnimTime * 4.5f + (float)bi * 2.3f);
            float flap = 0.72f + 0.28f * sinf(mAnimTime * 16.0f + (float)bi);
            Renderer2D::DrawSprite(&mTexStageDecor, baseX, baseY, 1.35f, 0.85f * flap, 0.12f * sinf(mAnimTime * 3.0f + (float)bi), 0xE8FFFFFF);
        }
    }
    if ((mStageType == STAGE_FOREST || mStageType == STAGE_XMAS) && mTexTreeTrunk.GetWidth() > 0 && mTexTreeBranch.GetWidth() > 0) {
        for (int t = 0; t < MAX_FOREST_TREES; ++t) {
            const ForestTree& tr = mForestTrees[t];
            if (!tr.active || tr.isBackground) continue;
            if (tr.rootX + 4.0f < minVisX || tr.rootX - 4.0f > maxVisX) continue;
            for (int i = 0; i < tr.partCount; ++i) {
                const ForestTreePart& p = tr.parts[i];
                Texture* tex = (i == 0) ? &mTexTreeTrunk : &mTexTreeBranch;
                b2Vec2 drawPos = p.body ? ((1.0f - alpha) * p.prevPos + alpha * p.body->GetPosition()) : p.worldPos;
                float drawAng = p.body ? (p.prevAngle + alpha * (p.body->GetAngle() - p.prevAngle)) : p.angle;
                // tree-part1-christmas.png has bottom roots at y=255/256; lift sprite +0.55m so roots sit in the snow cap, not teal dirt
                b2Vec2 sprPos = drawPos;
                if (mStageType == STAGE_XMAS && i == 0) {
                    sprPos += b2Mul(b2Rot(drawAng), b2Vec2(0.0f, 0.55f));
                }
                Renderer2D::DrawSprite(tex, sprPos.x, sprPos.y, p.w, p.h, drawAng);
                if (i == tr.partCount - 1) {
                    b2Rot r(drawAng);
                    b2Vec2 tipPos = drawPos + b2Mul(r, b2Vec2(0.0f, p.localStepY));
                    if (mStageType == STAGE_XMAS) {
                        // Exact libgame_x86.so Tree::create parts 3 & 4 (i=3: 2.052x1.479, i=4: 1.431x1.250, step=0.85)
                        Renderer2D::DrawSprite(&mTexTreeBranch, tipPos.x, tipPos.y, 2.052f, 1.479f, drawAng);
                        b2Vec2 tip2 = drawPos + b2Mul(r, b2Vec2(0.0f, p.localStepY * 2.0f));
                        Renderer2D::DrawSprite(&mTexTreeBranch, tip2.x, tip2.y, 1.431f, 1.250f, drawAng);
                    } else {
                        Renderer2D::DrawSprite(&mTexTreeBranch, tipPos.x, tipPos.y,
                                               fmaxf(0.75f, p.w * 0.72f), p.h * 0.85f, drawAng);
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

    // Draw Xmas physical package.png boxes under nearest tree BEFORE collectibles (original draws coins in front of packages & trees)
    if (mStageType == STAGE_XMAS && mTexPresentRed.GetWidth() > 0) {
        for (int i = 0; i < MAX_XMAS_PACKAGES; ++i) {
            const XmasPackage& pr = mPresents[i];
            if (!pr.active || !pr.body) continue;
            b2Vec2 pos = pr.body->GetPosition();
            if (pos.x + pr.size < minVisX || pos.x - pr.size > maxVisX) continue;
            Renderer2D::DrawSprite(&mTexPresentRed, pos.x, pos.y, pr.size, pr.size, pr.body->GetAngle());
        }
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

    // Draw Arctic Cave dense hanging IceShard clusters (physical breakable center shards + scenic flanking rows)
    if (mStageType == STAGE_ARCTICCAVE && mTexIceShard.GetWidth() > 0) {
        for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
            const IceShardItem& ic = mIceShards[i];
            if (!ic.active || !ic.body || ic.ghosted) continue;
            b2Vec2 pos = ic.body->GetPosition();
            if (pos.x + 2.0f < minVisX || pos.x - 2.0f > maxVisX) continue;
            Renderer2D::DrawSprite(&mTexIceShard, pos.x, pos.y, ic.width, ic.height, ic.body->GetAngle());
            if (!ic.detached) {
                // Flanking visual icicles hang right alongside each physical shard to form dense rows on the ceiling
                float flX = ic.x + 0.30f;
                float flH = ic.height * 0.76f;
                float flY = GetCeilingHeightAtX(flX) - flH * 0.45f;
                Renderer2D::DrawSprite(&mTexIceShard, flX, flY, ic.width * 0.78f, flH, 3.14159265f);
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

    b2PolygonShape box;
    box.SetAsBox(0.18f, 0.65f);
    b2FixtureDef fd;
    fd.shape = &box;
    fd.density = 0.65f;
    fd.friction = 0.20f;
    fd.restitution = 0.05f;
    // NON-LETHAL: never tagged 0xDEAD0001u; does not kill Bill (exact libgame_x86.so IceShard)
    fd.filter.categoryBits = CAT_OBSTACLE;
    fd.filter.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_TERRAIN | CAT_DEBRIS;

    b2BodyDef dbd;
    dbd.type = b2_dynamicBody;
    dbd.position.Set(0.0f, 100.0f);
    dbd.active = false;
    dbd.awake = false;
    dbd.angularDamping = 0.35f;

    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        ic.active = false;
        ic.detached = false;
        ic.ghosted = false;
        ic.fallenTimer = 0.0f;
        ic.joint = NULL;
        ic.body = mWorld->CreateBody(&dbd);
        if (ic.body) {
            ic.body->CreateFixture(&fd);
        }
    }
}

void Terrain::DestroyIceShardPool() {
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        if (ic.joint && mWorld) {
            mWorld->DestroyJoint(ic.joint);
            ic.joint = NULL;
        }
        if (ic.body && mWorld) {
            mWorld->DestroyBody(ic.body);
            ic.body = NULL;
        }
        ic.active = false;
        ic.detached = false;
        ic.ghosted = false;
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

    // Recycle clusters behind player
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        if (!ic.active) continue;
        if (ic.x < carPos.x - 16.0f) {
            if (ic.joint) {
                mWorld->DestroyJoint(ic.joint);
                ic.joint = NULL;
            }
            if (ic.body) {
                ic.body->SetActive(false);
                ic.body->SetAwake(false);
            }
            ic.active = false;
            ic.detached = false;
            ic.ghosted = false;
            ic.fallenTimer = 0.0f;
        }
    }

    // Spawn dense hanging clusters ahead (2 clusters x 3 physical shards + flanking visual rows = 6..12 icicles visible)
    if (mNextIceClusterX < carPos.x + 10.0f) {
        mNextIceClusterX = carPos.x + 16.0f;
    }
    while (mNextIceClusterX <= carPos.x + 38.0f) {
        int freeIdx[3] = { -1, -1, -1 };
        int found = 0;
        for (int i = 0; i < MAX_PHYS_ICICLES && found < 3; ++i) {
            if (!mIceShards[i].active && mIceShards[i].body) {
                freeIdx[found++] = i;
            }
        }
        if (found < 3) break;

        float baseX = mNextIceClusterX;
        for (int k = 0; k < 3; ++k) {
            IceShardItem& ic = mIceShards[freeIdx[k]];
            float sx = baseX + ((float)k - 1.0f) * 0.62f;
            float ceilY = GetCeilingHeightAtX(sx);
            float h = 1.35f + 0.25f * sinf(sx * 1.9f + (float)k);
            float w = 0.56f;
            float cy = ceilY - h * 0.48f;

            ic.active = true;
            ic.detached = false;
            ic.ghosted = false;
            ic.x = sx;
            ic.y = cy;
            ic.width = w;
            ic.height = h;
            ic.fallenTimer = 0.0f;

            // Upside down (pi rad) 1:1 with libgame_x86.so @ 0x89768
            ic.body->SetTransform(b2Vec2(sx, cy), 3.14159265f);
            ic.body->SetLinearVelocity(b2Vec2_zero);
            ic.body->SetAngularVelocity(0.0f);
            ic.body->SetActive(true);
            ic.body->SetAwake(false);

            if (b2Fixture* f = ic.body->GetFixtureList()) {
                b2Filter flt;
                flt.categoryBits = CAT_OBSTACLE;
                flt.maskBits = CAT_CHASSIS | CAT_WHEEL | CAT_TERRAIN | CAT_DEBRIS;
                f->SetFilterData(flt);
            }

            // Exact libgame_x86.so IceShard revolute joint @ 0x896dd..0x89715: enableLimit=true, [-0.15, +0.15] rad
            b2RevoluteJointDef rjd;
            rjd.Initialize(mIceAnchorBody, ic.body, b2Vec2(sx, ceilY - 0.05f));
            rjd.collideConnected = false;
            rjd.enableLimit = true;
            rjd.lowerAngle = -0.15f;
            rjd.upperAngle =  0.15f;
            ic.joint = (b2RevoluteJoint*)mWorld->CreateJoint(&rjd);
        }
        mNextIceClusterX += 32.0f;
    }

    // Exact libgame_x86.so IceShard update @ 0x88ef3..0x89008:
    // NO auto-fall before impact! Detach ONLY when bumped past |jointAngle| > 0.10 rad;
    // then clear fixture mask after 1.0s fallenTimer so shards don't clutter physics.
    for (int i = 0; i < MAX_PHYS_ICICLES; ++i) {
        IceShardItem& ic = mIceShards[i];
        if (!ic.active || !ic.body) continue;
        if (!ic.detached && ic.joint) {
            if (fabsf(ic.joint->GetJointAngle()) > 0.10f) {
                mWorld->DestroyJoint(ic.joint);
                ic.joint = NULL;
                ic.detached = true;
                ic.fallenTimer = 0.0f;
                ic.body->SetAwake(true);
                if (mIceCrackCooldown <= 0.0f) {
                    AudioEngine::PlaySFX(SFX_CRACK);
                    mIceCrackCooldown = 0.16f;
                }
            }
        } else if (ic.detached && !ic.ghosted) {
            ic.fallenTimer += dt;
            if (ic.fallenTimer > 1.0f) {
                if (b2Fixture* f = ic.body->GetFixtureList()) {
                    b2Filter zeroFlt;
                    zeroFlt.categoryBits = 0;
                    zeroFlt.maskBits = 0;
                    zeroFlt.groupIndex = 0;
                    f->SetFilterData(zeroFlt);
                }
                ic.ghosted = true;
            }
        }
    }
}

void Terrain::UpdateStageMechanics(float dt, const b2Vec2& carPos, b2Body* carChassis) {
    if (mStageType == STAGE_XMAS) {
        UpdatePresents(carPos, carChassis);
    } else if (mStageType == STAGE_ARCTICCAVE) {
        UpdateIceShards(dt, carPos);
    }
}

void Terrain::RenderMudOverlay(float camX, float camY, float zoom) {
    (void)camY;
    if (!mStageConfig || mStageConfig->has_mud_pools == 0 || mTexLiquid.GetWidth() <= 0) return;

    float safeZoom = (zoom > 0.05f) ? zoom : 0.05f;
    float halfW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * safeZoom);
    float minVisX = camX - halfW - 2.0f;
    float maxVisX = camX + halfW + 2.0f;

    float off0 = 18.0f, off1 = 32.0f;
    GetMudBasinRange(mStageType, &off0, &off1);
    int cycStart = (int)floorf(minVisX / 60.0f);
    int cycEnd = (int)floorf(maxVisX / 60.0f);

    float poolSurfY[32];
    for (int c = cycStart; c <= cycEnd; ++c) {
        float p0 = (float)c * 60.0f + off0;
        float p1 = (float)c * 60.0f + off1;
        if (p0 < 15.0f || p1 < minVisX || p0 > maxVisX) continue;

        const MudBasinCache* bc = GetOrBuildMudBasinCache(p0, p1);
        EvalCachedMudSurface(bc, mAnimTime, poolSurfY);
        uint32_t liquidCol = (mStageType == STAGE_VOLCANO) ? 0xE8FFFFFF : ((mStageType == STAGE_BEACH) ? 0xA8FFFFFF : 0xB8FFFFFF);
        Renderer2D::DrawTexturedRibbon(&mTexLiquid, bc->xs, poolSurfY, bc->floorY, bc->count, liquidCol, 0.25f);
    }
}
