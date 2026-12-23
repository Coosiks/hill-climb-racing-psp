#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#ifdef _WIN32
#include <direct.h>
#define hcr_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define hcr_mkdir(p) mkdir(p, 0755)
#endif

#include "Box2D/Box2D.h"
#include "core/GameConstants.h"
#include "core/Config.h"
#include "audio/AudioEngine.h"
#include "graphics/Renderer2D.h"
#include "graphics/StageParallax.h"
#include "graphics/Font.cpp"
#include "core/Game.h"
#include "physics/PhysicsWorld.h"
#include "physics/Terrain.h"
#include "physics/PlayerCar.h"

void AudioEngine::PlaySFX(SoundEffect sfx) {
    (void)sfx;
}

void AudioEngine::PlaySFXVolPitch(SoundEffect sfx, float vol, float pitch) {
    (void)sfx;
    (void)vol;
    (void)pitch;
}

// ============================================================================
// Zero-dependency RGBA8888 PNG Writer (uncompressed zlib DEFLATE stored blocks)
// ============================================================================
static uint32_t gCrcTable[256];
static bool gCrcTableInit = false;

static void InitCrcTable() {
    if (gCrcTableInit) return;
    for (uint32_t n = 0; n < 256; ++n) {
        uint32_t c = n;
        for (int k = 0; k < 8; ++k) {
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        gCrcTable[n] = c;
    }
    gCrcTableInit = true;
}

static uint32_t UpdateCrc32(uint32_t crc, const uint8_t* buf, size_t len) {
    InitCrcTable();
    uint32_t c = crc ^ 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c = gCrcTable[(c ^ buf[i]) & 0xFFu] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

static void WriteBE32(FILE* f, uint32_t v) {
    uint8_t b[4] = {
        (uint8_t)((v >> 24) & 0xFF),
        (uint8_t)((v >> 16) & 0xFF),
        (uint8_t)((v >> 8) & 0xFF),
        (uint8_t)(v & 0xFF)
    };
    fwrite(b, 1, 4, f);
}

static void WriteChunk(FILE* f, const char type[4], const uint8_t* data, uint32_t len) {
    WriteBE32(f, len);
    fwrite(type, 1, 4, f);
    if (len > 0 && data) {
        fwrite(data, 1, len, f);
    }
    uint32_t crc = UpdateCrc32(0, (const uint8_t*)type, 4);
    if (len > 0 && data) {
        crc = UpdateCrc32(crc, data, len);
    }
    WriteBE32(f, crc);
}

static bool WritePNG_RGBA(const char* path, const uint8_t* rgba, int width, int height) {
    if (!path || !rgba || width <= 0 || height <= 0) return false;
    FILE* f = fopen(path, "wb");
    if (!f) return false;

    static const uint8_t kPngSig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(kPngSig, 1, 8, f);

    uint8_t ihdr[13];
    ihdr[0] = (uint8_t)((width >> 24) & 0xFF);
    ihdr[1] = (uint8_t)((width >> 16) & 0xFF);
    ihdr[2] = (uint8_t)((width >> 8) & 0xFF);
    ihdr[3] = (uint8_t)(width & 0xFF);
    ihdr[4] = (uint8_t)((height >> 24) & 0xFF);
    ihdr[5] = (uint8_t)((height >> 16) & 0xFF);
    ihdr[6] = (uint8_t)((height >> 8) & 0xFF);
    ihdr[7] = (uint8_t)(height & 0xFF);
    ihdr[8] = 8;  // bit depth
    ihdr[9] = 6;  // RGBA
    ihdr[10] = 0; // compression
    ihdr[11] = 0; // filter
    ihdr[12] = 0; // interlace
    WriteChunk(f, "IHDR", ihdr, 13);

    size_t rowBytes = (size_t)width * 4 + 1;
    size_t rawSize = rowBytes * (size_t)height;
    uint8_t* raw = (uint8_t*)malloc(rawSize);
    if (!raw) {
        fclose(f);
        return false;
    }

    uint32_t s1 = 1, s2 = 0;
    for (int y = 0; y < height; ++y) {
        uint8_t* dst = raw + (size_t)y * rowBytes;
        dst[0] = 0; // filter type 0 (None)
        memcpy(dst + 1, rgba + (size_t)y * (size_t)width * 4, (size_t)width * 4);
        for (size_t i = 0; i < rowBytes; ++i) {
            s1 += dst[i];
            if (s1 >= 65521u) s1 -= 65521u;
            s2 += s1;
            if (s2 >= 65521u) s2 %= 65521u;
        }
    }
    uint32_t adler = ((s2 & 0xFFFFu) << 16) | (s1 & 0xFFFFu);

    const size_t maxBlock = 65535;
    size_t numBlocks = (rawSize + maxBlock - 1) / maxBlock;
    if (numBlocks == 0) numBlocks = 1;
    size_t zlibSize = 2 + rawSize + numBlocks * 5 + 4;
    uint8_t* zlibBuf = (uint8_t*)malloc(zlibSize);
    if (!zlibBuf) {
        free(raw);
        fclose(f);
        return false;
    }

    size_t pos = 0;
    zlibBuf[pos++] = 0x78; // CMF
    zlibBuf[pos++] = 0x01; // FLG (no dict, fastest)

    size_t offset = 0;
    while (offset < rawSize) {
        size_t chunk = rawSize - offset;
        if (chunk > maxBlock) chunk = maxBlock;
        bool isLast = (offset + chunk >= rawSize);
        zlibBuf[pos++] = isLast ? 0x01 : 0x00;
        uint16_t len = (uint16_t)chunk;
        uint16_t nlen = (uint16_t)(~len);
        zlibBuf[pos++] = (uint8_t)(len & 0xFF);
        zlibBuf[pos++] = (uint8_t)((len >> 8) & 0xFF);
        zlibBuf[pos++] = (uint8_t)(nlen & 0xFF);
        zlibBuf[pos++] = (uint8_t)((nlen >> 8) & 0xFF);
        memcpy(zlibBuf + pos, raw + offset, chunk);
        pos += chunk;
        offset += chunk;
    }

    zlibBuf[pos++] = (uint8_t)((adler >> 24) & 0xFF);
    zlibBuf[pos++] = (uint8_t)((adler >> 16) & 0xFF);
    zlibBuf[pos++] = (uint8_t)((adler >> 8) & 0xFF);
    zlibBuf[pos++] = (uint8_t)(adler & 0xFF);

    WriteChunk(f, "IDAT", zlibBuf, (uint32_t)pos);
    WriteChunk(f, "IEND", NULL, 0);

    free(zlibBuf);
    free(raw);
    fclose(f);
    return true;
}

static void EnsureDirectories() {
    hcr_mkdir("snapshots");
    hcr_mkdir("snapshots/vehicles");
    hcr_mkdir("snapshots/stages");
    hcr_mkdir("snapshots/ui");
}

// ============================================================================
// Box2D Debug Overlay
// ============================================================================
static void DrawBox2DDebugOverlay(b2World* world, const PlayerCar* car) {
    if (!world) return;
    b2Body* headBody = car ? car->GetDriverHeadBody() : NULL;

    for (b2Body* b = world->GetBodyList(); b; b = b->GetNext()) {
        b2Transform xf = b->GetTransform();
        for (b2Fixture* f = b->GetFixtureList(); f; f = f->GetNext()) {
            uint16_t cat = f->GetFilterData().categoryBits;
            uint32_t col = 0xAAFFFFFF;
            if (cat & CAT_CHASSIS) {
                col = 0xFF00FF00; // Green
            } else if (cat & CAT_WHEEL) {
                col = 0xFFFFFF00; // Cyan (ABGR)
            } else if ((cat & CAT_DRIVER) || (cat & CAT_TORSO)) {
                col = (b == headBody) ? 0xFF0000FF : 0xFF00FFFF; // Red head, Yellow torso/limbs
            } else if (cat & CAT_TERRAIN) {
                col = 0x90FFFFFF; // Semi-transparent white
            } else if (cat & CAT_OBSTACLE) {
                col = 0xFF00A5FF; // Orange
            } else {
                col = 0xAA88FF88;
            }

            b2Shape::Type st = f->GetType();
            if (st == b2Shape::e_circle) {
                const b2CircleShape* cs = (const b2CircleShape*)f->GetShape();
                b2Vec2 c = b2Mul(xf, cs->m_p);
                Renderer2D::DebugDrawCircle(c.x, c.y, cs->m_radius, b->GetAngle(), col);
            } else if (st == b2Shape::e_polygon) {
                const b2PolygonShape* ps = (const b2PolygonShape*)f->GetShape();
                float pts[b2_maxPolygonVertices * 2];
                int vc = ps->m_count;
                for (int i = 0; i < vc; ++i) {
                    b2Vec2 wp = b2Mul(xf, ps->m_vertices[i]);
                    pts[i * 2 + 0] = wp.x;
                    pts[i * 2 + 1] = wp.y;
                }
                Renderer2D::DebugDrawPolygon(pts, vc, col);
            } else if (st == b2Shape::e_edge) {
                const b2EdgeShape* es = (const b2EdgeShape*)f->GetShape();
                b2Vec2 p1 = b2Mul(xf, es->m_vertex1);
                b2Vec2 p2 = b2Mul(xf, es->m_vertex2);
                Renderer2D::DebugDrawLine(p1.x, p1.y, p2.x, p2.y, col);
            } else if (st == b2Shape::e_chain) {
                const b2ChainShape* chs = (const b2ChainShape*)f->GetShape();
                int edgeCount = chs->GetChildCount();
                for (int e = 0; e < edgeCount; ++e) {
                    b2EdgeShape edge;
                    chs->GetChildEdge(&edge, e);
                    b2Vec2 p1 = b2Mul(xf, edge.m_vertex1);
                    b2Vec2 p2 = b2Mul(xf, edge.m_vertex2);
                    Renderer2D::DebugDrawLine(p1.x, p1.y, p2.x, p2.y, col);
                }
            }
        }
    }

    // Joint anchors in magenta
    const uint32_t kMagenta = 0xFFFF00FF;
    for (b2Joint* j = world->GetJointList(); j; j = j->GetNext()) {
        b2Vec2 a = j->GetAnchorA();
        b2Vec2 b = j->GetAnchorB();
        Renderer2D::DebugDrawLine(a.x, a.y, b.x, b.y, kMagenta);
        Renderer2D::DebugDrawCircle(a.x, a.y, 0.05f, 0.0f, kMagenta);
        Renderer2D::DebugDrawCircle(b.x, b.y, 0.05f, 0.0f, kMagenta);
    }
}

static void BlitCellDownsample2x(const uint8_t* src960x544, uint8_t* dstSheet, int sheetW, int col, int row) {
    const int cellW = 480;
    const int cellH = 272;
    const int srcW = Renderer2D::SNAPSHOT_WIDTH;
    int dstX0 = col * cellW;
    int dstY0 = row * cellH;
    for (int y = 0; y < cellH; ++y) {
        int sy = y * 2;
        for (int x = 0; x < cellW; ++x) {
            int sx = x * 2;
            const uint8_t* p00 = src960x544 + ((sy + 0) * srcW + (sx + 0)) * 4;
            const uint8_t* p10 = src960x544 + ((sy + 0) * srcW + (sx + 1)) * 4;
            const uint8_t* p01 = src960x544 + ((sy + 1) * srcW + (sx + 0)) * 4;
            const uint8_t* p11 = src960x544 + ((sy + 1) * srcW + (sx + 1)) * 4;
            uint8_t* dp = dstSheet + ((dstY0 + y) * sheetW + (dstX0 + x)) * 4;
            dp[0] = (uint8_t)((p00[0] + p10[0] + p01[0] + p11[0]) >> 2);
            dp[1] = (uint8_t)((p00[1] + p10[1] + p01[1] + p11[1]) >> 2);
            dp[2] = (uint8_t)((p00[2] + p10[2] + p01[2] + p11[2]) >> 2);
            dp[3] = 255;
        }
    }
}

// ============================================================================
// Vehicle & Stage Snapshot Runners
// ============================================================================
static bool RenderVehicleSnapshot(const VehicleConfig& vc, int frames, float zoom, bool throttle, int lvl,
                                  uint8_t* outSheetClean, uint8_t* outSheetDebug, int sheetIdx, bool deadMode = false, bool detachMode = false, bool hideDoors = false, bool cutawayMode = false) {
    const StageConfig* stg = Config::GetStage(STAGE_COUNTRYSIDE);
    float gravity = stg ? stg->gravity : GRAVITY_EARTH;
    uint32_t skyTop = stg ? stg->sky_color_top : 0xFFD87820;
    uint32_t skyBot = stg ? stg->sky_color_bottom : 0xFFF8E8C8;

    PhysicsWorld phys(gravity, NULL, NULL);
    Terrain terrain(phys.GetWorld(), STAGE_COUNTRYSIDE);
    phys.SetTerrain(&terrain);
    for (int u = 0; u < 24; ++u) {
        terrain.Update(0.0f, FIXED_TIMESTEP);
    }

    float rearR = (vc.rear_wheel_radius > 0.0f) ? vc.rear_wheel_radius : vc.wheel_radius;
    float frontR = (vc.front_wheel_radius > 0.0f) ? vc.front_wheel_radius : vc.wheel_radius;
    float minWheelOffY = fminf(vc.rear_wheel_offset[1], vc.front_wheel_offset[1]);
    float groundY = terrain.GetHeightAtX(0.0f);
    float startY = groundY - minWheelOffY + fmaxf(rearR, frontR) + 0.15f;

    PlayerCar car(phys.GetWorld(), b2Vec2(0.0f, startY), lvl, lvl, lvl, lvl, &vc, &terrain);
    for (int f = 0; f < frames; ++f) {
        car.CapturePreviousTransforms();
        if (throttle) car.Accelerate();
        else car.Idle();
        car.Update(FIXED_TIMESTEP);
        terrain.Update(car.GetPosition().x, FIXED_TIMESTEP);
        phys.Step(FIXED_TIMESTEP);
    }

    if (detachMode) {
        car.ForceDetachAllForTest();
        for (int f = 0; f < 30; ++f) {
            car.CapturePreviousTransforms();
            car.Idle();
            car.Update(FIXED_TIMESTEP);
            terrain.Update(car.GetPosition().x, FIXED_TIMESTEP);
            phys.Step(FIXED_TIMESTEP);
        }
    }

    if (deadMode) {
        car.Kill();
        if (car.GetChassisBody()) {
            car.GetChassisBody()->ApplyAngularImpulse(8.0f, true);
        }
        for (int f = 0; f < 45; ++f) {
            car.CapturePreviousTransforms();
            car.Idle();
            car.Update(FIXED_TIMESTEP);
            terrain.Update(car.GetPosition().x, FIXED_TIMESTEP);
            phys.Step(FIXED_TIMESTEP);
        }
    }

    b2Vec2 cPos = car.GetPosition();
    float camX = cPos.x;
    float camY = cPos.y + 0.35f;

    Renderer2D::Init();
    Renderer2D::ClearSoftwareBuffer(0xFF000000);
    Renderer2D::SetupScreenSpace();
    Renderer2D::DrawGradientRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT, skyTop, skyBot);

    if (hideDoors) {
        car.SetHideFrontAttachments(true);
    }
    if (cutawayMode) {
        car.SetPatientCutaway(true);
    }

    Renderer2D::SetupCamera(camX, camY, zoom);
    terrain.Render(camX, camY, 1.0f);
    car.Render(1.0f);
    Renderer2D::FlushBatch();

    char cleanPath[256];
    char debugPath[256];
    if (detachMode) {
        car.ForceDetachAllForTest();
        for (int f = 0; f < 30; ++f) {
            car.CapturePreviousTransforms();
            car.Idle();
            car.Update(FIXED_TIMESTEP);
            terrain.Update(car.GetPosition().x, FIXED_TIMESTEP);
            phys.Step(FIXED_TIMESTEP);
        }
    }

    if (deadMode) {
        snprintf(cleanPath, sizeof(cleanPath), "snapshots/vehicles/%s_dead.png", vc.id);
        snprintf(debugPath, sizeof(debugPath), "snapshots/vehicles/%s_dead_debug.png", vc.id);
    } else if (cutawayMode) {
        snprintf(cleanPath, sizeof(cleanPath), "snapshots/vehicles/%s_patient_cutaway.png", vc.id);
        snprintf(debugPath, sizeof(debugPath), "snapshots/vehicles/%s_patient_cutaway_debug.png", vc.id);
    } else if (detachMode || hideDoors) {
        snprintf(cleanPath, sizeof(cleanPath), "snapshots/vehicles/%s_open.png", vc.id);
        snprintf(debugPath, sizeof(debugPath), "snapshots/vehicles/%s_open_debug.png", vc.id);
    } else {
        snprintf(cleanPath, sizeof(cleanPath), "snapshots/vehicles/%s.png", vc.id);
        snprintf(debugPath, sizeof(debugPath), "snapshots/vehicles/%s_debug.png", vc.id);
    }

    const uint8_t* fb = Renderer2D::GetSoftwareBuffer();
    WritePNG_RGBA(cleanPath, fb, Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
    if (outSheetClean && sheetIdx >= 0) {
        BlitCellDownsample2x(fb, outSheetClean, 960, sheetIdx % 2, sheetIdx / 2);
    }

    if (!cutawayMode) {
        DrawBox2DDebugOverlay(phys.GetWorld(), &car);
        WritePNG_RGBA(debugPath, fb, Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
        if (outSheetDebug && sheetIdx >= 0) {
            BlitCellDownsample2x(fb, outSheetDebug, 960, sheetIdx % 2, sheetIdx / 2);
        }
    }

    if (strcmp(vc.id, "ambulance") == 0) {
        const char* pnames[5] = { "torso", "head", "leg-cast", "arm", "hand-cast" };
        b2Rot invC(-car.GetAngle());
        for (int pi = 0; pi < 5; ++pi) {
            b2Body* pb = car.GetAmbPatientBody(pi);
            if (pb) {
                b2Vec2 rel = b2Mul(invC, pb->GetPosition() - cPos);
                float deg = pb->GetAngle() * (180.0f / 3.1415926535f);
                printf("  [AMB_PAT] %-9s world=(%6.3f,%6.3f) local=(%6.3f,%6.3f) ang=%7.2f deg\n",
                       pnames[pi], pb->GetPosition().x, pb->GetPosition().y, rel.x, rel.y, deg);
            }
        }
    }

    float angleDeg = car.GetAngle() * (180.0f / 3.1415926535f);
    b2Vec2 rwPos = car.GetRearWheelBody() ? car.GetRearWheelBody()->GetPosition() : b2Vec2(0, 0);
    b2Vec2 fwPos = car.GetFrontWheelBody() ? car.GetFrontWheelBody()->GetPosition() : b2Vec2(0, 0);
    b2Vec2 headPos = car.GetDriverHeadBody() ? car.GetDriverHeadBody()->GetPosition() : b2Vec2(0, 0);
    int bodyCount = phys.GetWorld()->GetBodyCount();

    printf("%-14s | (%6.2f, %6.2f) | %7.2f deg | RW(%5.2f,%5.2f) FW(%5.2f,%5.2f) | Head(%5.2f,%5.2f) | bodies=%2d | %s\n",
           vc.id, cPos.x, cPos.y, angleDeg, rwPos.x, rwPos.y, fwPos.x, fwPos.y,
           headPos.x, headPos.y, bodyCount, cleanPath);

    const DriverRig& rig = car.GetDriverRig();
    if (rig.GetNeckJoint() && rig.GetTorsoBody() && rig.GetHeadBody()) {
        const float kRadToDeg = 180.0f / 3.1415926535f;
        const float kPi = 3.1415926535f;
        float cAng = car.GetAngle();
        float tRel = (rig.GetTorsoBody()->GetAngle() - kPi) - cAng;
        float hRel = (rig.GetHeadBody()->GetAngle() - kPi) - cAng;
        while (tRel > kPi) tRel -= 2.0f * kPi;
        while (tRel < -kPi) tRel += 2.0f * kPi;
        while (hRel > kPi) hRel -= 2.0f * kPi;
        while (hRel < -kPi) hRel += 2.0f * kPi;
        float p0Rel = 0.0f;
        if (rig.GetPassengerCount() > 0 && rig.GetPassenger(0) && rig.GetPassenger(0)->headBody) {
            p0Rel = (rig.GetPassenger(0)->headBody->GetAngle() - kPi) - cAng;
            while (p0Rel > kPi) p0Rel -= 2.0f * kPi;
            while (p0Rel < -kPi) p0Rel += 2.0f * kPi;
        }
        float drvNeckSep = b2Distance(rig.GetNeckJoint()->GetAnchorA(), rig.GetNeckJoint()->GetAnchorB());
        float maxPassSep = 0.0f;
        for (int p = 0; p < rig.GetPassengerCount(); ++p) {
            const PassengerSlot* ps = rig.GetPassenger(p);
            if (ps && ps->neckJoint) {
                float d = b2Distance(ps->neckJoint->GetAnchorA(), ps->neckJoint->GetAnchorB());
                if (d > maxPassSep) maxPassSep = d;
            }
        }
        printf("  [NECK_SEP] driver_neck_sep=%.4fm max_passenger_neck_sep=%.4fm | torso_rel=%.2f deg head_rel=%.2f deg pass0_rel=%.2f deg\n",
               drvNeckSep, maxPassSep, tRel * kRadToDeg, hRel * kRadToDeg, p0Rel * kRadToDeg);
    }
    return true;
}

static bool RenderStageSnapshot(int stageIdx, float camXArg, float zoom, bool hasExplicitX, const char* suffix, bool throttle = false, int frames = 60, const VehicleConfig* customVehicle = NULL, bool withHud = false, int hudCoins = 12450, float hudFuel = 0.78f) {
    const StageConfig* stg = Config::GetStage(stageIdx);
    const VehicleConfig* vc = customVehicle ? customVehicle : Config::GetVehicle(0);
    if (!stg || !vc) return false;

    PhysicsWorld phys(stg->gravity, NULL, NULL);
    Terrain terrain(phys.GetWorld(), (StageType)stageIdx);
    phys.SetTerrain(&terrain);
    for (int u = 0; u < 40; ++u) {
        terrain.Update(0.0f, FIXED_TIMESTEP);
    }
    if (camXArg > 30.0f) {
        for (float sx = 30.0f; sx < camXArg; sx += 30.0f) {
            for (int u = 0; u < 12; ++u) {
                terrain.Update(sx, FIXED_TIMESTEP);
            }
        }
    }
    for (int u = 0; u < 40; ++u) {
        terrain.Update(camXArg, FIXED_TIMESTEP);
    }

    float rearR = (vc->rear_wheel_radius > 0.0f) ? vc->rear_wheel_radius : vc->wheel_radius;
    float frontR = (vc->front_wheel_radius > 0.0f) ? vc->front_wheel_radius : vc->wheel_radius;
    float minWheelOffY = fminf(vc->rear_wheel_offset[1], vc->front_wheel_offset[1]);
    bool spawnAtCamX = hasExplicitX || (camXArg > 20.0f);
    float carSpawnX = spawnAtCamX ? camXArg : 0.0f;
    float maxGroundY = terrain.GetBridgeOrTerrainHeightAtX(carSpawnX);
    float minCeilY = terrain.HasCeiling() ? terrain.GetCeilingHeightAtX(carSpawnX) : 1000.0f;
    for (float sx = carSpawnX - 2.2f; sx <= carSpawnX + 2.201f; sx += 0.25f) {
        float gy = terrain.GetBridgeOrTerrainHeightAtX(sx);
        if (gy > maxGroundY) maxGroundY = gy;
        if (terrain.HasCeiling()) {
            float cy = terrain.GetCeilingHeightAtX(sx);
            if (cy < minCeilY) minCeilY = cy;
        }
    }
    float startY = maxGroundY - minWheelOffY + fmaxf(rearR, frontR) + 0.15f;
    if (startY < maxGroundY + 1.0f) startY = maxGroundY + 1.0f;
    if (terrain.HasCeiling()) {
        float maxCeilY = minCeilY - 1.5f;
        if (startY > maxCeilY) {
            startY = maxCeilY;
        }
    }

    PlayerCar car(phys.GetWorld(), b2Vec2(carSpawnX, startY), 0, 0, 0, 0, vc, &terrain);
    int simFrames = throttle ? ((frames > 0) ? frames : 90) : 60;
    for (int f = 0; f < simFrames; ++f) {
        car.CapturePreviousTransforms();
        terrain.CapturePreviousTransforms();
        if (throttle) car.Accelerate();
        else car.Idle();
        car.Update(FIXED_TIMESTEP);
        float trackX = throttle ? car.GetPosition().x : camXArg;
        terrain.Update(trackX, FIXED_TIMESTEP);
        {
            b2Body* ch = car.GetChassisBody();
            b2Vec2 carVel = ch ? ch->GetLinearVelocity() : b2Vec2_zero;
            terrain.UpdateForestTrees(FIXED_TIMESTEP, car.GetPosition(), carVel, ch);
            terrain.UpdateStageMechanics(FIXED_TIMESTEP, car.GetPosition(), ch);
        }
        phys.Step(FIXED_TIMESTEP);
    }

    float camX = (throttle || withHud) ? (car.GetPosition().x + (withHud ? Config::Physics.camera_lead_x : 0.0f)) : camXArg;
    float camY = withHud ? (car.GetPosition().y + Config::Physics.camera_lead_y) : (terrain.GetBridgeOrTerrainHeightAtX(camX) + 1.2f);

    StageParallax parallax;
    parallax.LoadForStage(stageIdx, stg, terrain.GetStgParallax(), terrain.GetStgParallaxCount());

    Renderer2D::Init();
    Renderer2D::ClearSoftwareBuffer(0xFF000000);
    Renderer2D::SetupScreenSpace();
    Renderer2D::DrawGradientRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT,
                                 stg->sky_color_top, stg->sky_color_bottom);
    if (withHud) {
        uint32_t fogTop = (stg->sky_color_bottom & 0x00FFFFFF);
        uint32_t fogBot = (stg->sky_color_bottom & 0x00FFFFFF) | 0x28000000;
        Renderer2D::DrawGradientRect(0.0f, 150.0f, (float)PSP_SCREEN_WIDTH, 122.0f, fogTop, fogBot);
    }
    parallax.Render(camX, camY, zoom);

    Renderer2D::SetupCamera(camX, camY, zoom);
    terrain.Render(camX, camY, 1.0f);
    car.Render(1.0f);
    terrain.RenderMudOverlay(camX, camY, zoom);

    if (withHud) {
        Font font;
        if (!font.Load("assets/fonts/gamefont.fnt", "assets/fonts/gamefont_0.png")) {
            font.Load("assets/fonts/gamefont_lowres.fnt", "assets/fonts/gamefont_lowres_0.png");
        }
        Texture texCoinIcon, texFuelIcon, texFuelWarning, texProgressBg, texProgressBar;
        Texture texMeterRpm, texMeterBoost, texMeterNeedle;
        Texture texPedalGas, texPedalGasPressed, texPedalBrake, texPedalBrakePressed;

        texCoinIcon.LoadPNG("assets/coin-icon.png");
        texFuelIcon.LoadPNG("assets/fuel-icon.png");
        texFuelWarning.LoadPNG("assets/fuel-warning.png");
        texProgressBg.LoadPNG("assets/progressbar-bg.png");
        texProgressBar.LoadPNG("assets/progressbar.png");
        texMeterRpm.LoadPNG("assets/lowres-meter-rpm.png");
        texMeterBoost.LoadPNG("assets/lowres-meter-boost.png");
        texMeterNeedle.LoadPNG("assets/meter-needle.png");
        texPedalGas.LoadPNG("assets/pedal-gas-normal.png");
        texPedalGasPressed.LoadPNG("assets/pedal-gas-pressed.png");
        texPedalBrake.LoadPNG("assets/pedal-brake-normal.png");
        texPedalBrakePressed.LoadPNG("assets/pedal-brake-pressed.png");

        HudTextures tex;
        tex.coinIcon = &texCoinIcon;
        tex.fuelIcon = &texFuelIcon;
        tex.fuelWarning = &texFuelWarning;
        tex.progressBg = &texProgressBg;
        tex.progressBar = &texProgressBar;
        tex.meterRpm = &texMeterRpm;
        tex.meterBoost = &texMeterBoost;
        tex.meterNeedle = &texMeterNeedle;
        tex.pedalGas = &texPedalGas;
        tex.pedalGasPressed = &texPedalGasPressed;
        tex.pedalBrake = &texPedalBrake;
        tex.pedalBrakePressed = &texPedalBrakePressed;

        int distM = (int)fmaxf(0.0f, car.GetPosition().x);
        float spd = car.GetSpeedKmH() / 45.0f;
        if (spd < 0.20f) spd = 0.20f;
        if (spd > 0.85f) spd = 0.85f;
        HudState hud = {};
        hud.fuelPct = hudFuel;
        hud.distanceMeters = distM;
        hud.bestMeters = distM + 340;
        hud.coins = hudCoins;
        hud.rpmSmooth = throttle ? 0.68f : 0.28f;
        hud.boostSmooth = spd;
        hud.hudTime = 1.2f;
        hud.gasPressed = throttle;
        hud.brakePressed = false;
        hud.stuntTimer = 0.0f;
        hud.stuntName = NULL;
        hud.stuntCoins = 0;
        Game::RenderHUDOverlay(hud, font, tex);
        Renderer2D::FlushBatch();
    } else {
        Renderer2D::FlushBatch();
    }

    char cleanPath[256];
    char debugPath[256];
    if (suffix && suffix[0]) {
        snprintf(cleanPath, sizeof(cleanPath), "snapshots/stages/%s_%s.png", stg->id, suffix);
        snprintf(debugPath, sizeof(debugPath), "snapshots/stages/%s_%s_debug.png", stg->id, suffix);
    } else {
        snprintf(cleanPath, sizeof(cleanPath), "snapshots/stages/%s.png", stg->id);
        snprintf(debugPath, sizeof(debugPath), "snapshots/stages/%s_debug.png", stg->id);
    }

    const uint8_t* fb = Renderer2D::GetSoftwareBuffer();
    WritePNG_RGBA(cleanPath, fb, Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);

    DrawBox2DDebugOverlay(phys.GetWorld(), &car);
    WritePNG_RGBA(debugPath, fb, Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);

    b2Vec2 cPos = car.GetPosition();
    float angDeg = car.GetAngle() * (180.0f / 3.1415926535f);
    printf("[STAGE_SNAP] %s | x=%.2f | bodies=%d | car=(%.2f,%.2f) ang=%.2f\n",
           stg->id, camX, phys.GetWorld()->GetBodyCount(), cPos.x, cPos.y, angDeg);
    return true;
}

static bool RenderUiHudSnapshots() {
    const StageConfig* stg = &Config::Stages[0];
    const VehicleConfig* vc = &Config::Vehicles[0];

    PhysicsWorld phys(stg->gravity);
    Terrain terrain(phys.GetWorld(), STAGE_COUNTRYSIDE);
    float carSpawnX = 15.0f;
    float maxGroundY = terrain.GetBridgeOrTerrainHeightAtX(carSpawnX);
    float rearR = (vc->rear_wheel_radius > 0.0f) ? vc->rear_wheel_radius : vc->wheel_radius;
    float frontR = (vc->front_wheel_radius > 0.0f) ? vc->front_wheel_radius : vc->wheel_radius;
    float minWheelOffY = fminf(vc->rear_wheel_offset[1], vc->front_wheel_offset[1]);
    float startY = maxGroundY - minWheelOffY + fmaxf(rearR, frontR) + 0.15f;
    if (startY < maxGroundY + 1.0f) startY = maxGroundY + 1.0f;

    PlayerCar car(phys.GetWorld(), b2Vec2(carSpawnX, startY), 0, 0, 0, 0, vc, &terrain);
    for (int f = 0; f < 90; ++f) {
        car.CapturePreviousTransforms();
        terrain.CapturePreviousTransforms();
        car.Accelerate();
        car.Update(FIXED_TIMESTEP);
        terrain.Update(car.GetPosition().x, FIXED_TIMESTEP);
        phys.Step(FIXED_TIMESTEP);
    }

    float camX = car.GetPosition().x + 3.0f;
    float camY = car.GetPosition().y + 1.0f;
    float zoom = 0.85f;

    StageParallax parallax;
    parallax.LoadForStage(0, stg, terrain.GetStgParallax(), terrain.GetStgParallaxCount());

    Font font;
    if (!font.Load("assets/fonts/gamefont.fnt", "assets/fonts/gamefont_0.png")) {
        font.Load("assets/fonts/gamefont_lowres.fnt", "assets/fonts/gamefont_lowres_0.png");
    }

    Texture texCoinIcon, texFuelIcon, texFuelWarning, texProgressBg, texProgressBar;
    Texture texMeterRpm, texMeterBoost, texMeterNeedle;
    Texture texPedalGas, texPedalGasPressed, texPedalBrake, texPedalBrakePressed;

    texCoinIcon.LoadPNG("assets/coin-icon.png");
    texFuelIcon.LoadPNG("assets/fuel-icon.png");
    texFuelWarning.LoadPNG("assets/fuel-warning.png");
    texProgressBg.LoadPNG("assets/progressbar-bg.png");
    texProgressBar.LoadPNG("assets/progressbar.png");
    texMeterRpm.LoadPNG("assets/lowres-meter-rpm.png");
    texMeterBoost.LoadPNG("assets/lowres-meter-boost.png");
    texMeterNeedle.LoadPNG("assets/meter-needle.png");
    texPedalGas.LoadPNG("assets/pedal-gas-normal.png");
    texPedalGasPressed.LoadPNG("assets/pedal-gas-pressed.png");
    texPedalBrake.LoadPNG("assets/pedal-brake-normal.png");
    texPedalBrakePressed.LoadPNG("assets/pedal-brake-pressed.png");

    HudTextures tex;
    tex.coinIcon = &texCoinIcon;
    tex.fuelIcon = &texFuelIcon;
    tex.fuelWarning = &texFuelWarning;
    tex.progressBg = &texProgressBg;
    tex.progressBar = &texProgressBar;
    tex.meterRpm = &texMeterRpm;
    tex.meterBoost = &texMeterBoost;
    tex.meterNeedle = &texMeterNeedle;
    tex.pedalGas = &texPedalGas;
    tex.pedalGasPressed = &texPedalGasPressed;
    tex.pedalBrake = &texPedalBrake;
    tex.pedalBrakePressed = &texPedalBrakePressed;

    Renderer2D::Init();

    auto renderOne = [&](const char* outPath, const HudState& hud) {
        Renderer2D::ClearSoftwareBuffer(0xFF000000);
        Renderer2D::SetupScreenSpace();
        Renderer2D::DrawGradientRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT,
                                     stg->sky_color_top, stg->sky_color_bottom);
        parallax.Render(camX, camY, zoom);
        Renderer2D::SetupCamera(camX, camY, zoom);
        terrain.Render(camX, camY, 1.0f);
        car.Render(1.0f);
        terrain.RenderMudOverlay(camX, camY, zoom);
        Game::RenderHUDOverlay(hud, font, tex);
        Renderer2D::FlushBatch();
        WritePNG_RGBA(outPath, Renderer2D::GetSoftwareBuffer(), Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
        printf("[UI_SNAP] Wrote %s\n", outPath);
    };

    HudState normal = {};
    normal.fuelPct = 0.72f;
    normal.distanceMeters = 148;
    normal.bestMeters = 420;
    normal.coins = 12450;
    normal.rpmSmooth = 0.75f;
    normal.boostSmooth = 0.65f;
    normal.hudTime = 1.2f;
    normal.gasPressed = true;
    normal.brakePressed = false;
    normal.stuntTimer = 1.6f;
    normal.stuntName = "AIR TIME!";
    normal.stuntCoins = 1000;
    renderOne("snapshots/ui/hud_normal.png", normal);

    HudState lowFuel = {};
    lowFuel.fuelPct = 0.12f;
    lowFuel.distanceMeters = 312;
    lowFuel.bestMeters = 420;
    lowFuel.coins = 12450;
    lowFuel.rpmSmooth = 0.25f;
    lowFuel.boostSmooth = 0.10f;
    lowFuel.hudTime = 0.2f;
    lowFuel.gasPressed = false;
    lowFuel.brakePressed = true;
    renderOne("snapshots/ui/hud_lowfuel.png", lowFuel);

    return true;
}

static bool RenderUiGarageSnapshots() {
    Font font;
    if (!font.Load("assets/fonts/gamefont.fnt", "assets/fonts/gamefont_0.png")) {
        font.Load("assets/fonts/gamefont_lowres.fnt", "assets/fonts/gamefont_lowres_0.png");
    }

    Texture texMenuTitlebar, texButtonSmall, texButtonSmallBlue;
    Texture texWideButtonBg, texWideButtonBgFocus;
    Texture texIconPrev, texIconNext, texIconStart, texIconLock, texStar, texCoinIcon;
    Texture texUpgradeItemBg, texUpgradeLevelBg, texUpgradeArrow;
    Texture texUpgEngine, texUpgSusp, texUpgTires, texUpgAWD;
    Texture texStageCarousel[3], texVehicleCarousel[3];

    texMenuTitlebar.LoadPNG("assets/menu-titlebar.png");
    texButtonSmall.LoadPNG("assets/button-small.png");
    texButtonSmallBlue.LoadPNG("assets/button-small-blue.png");
    texWideButtonBg.LoadPNG("assets/wide-button-bg.png");
    texWideButtonBgFocus.LoadPNG("assets/wide-button-bg_focus.png");
    texIconPrev.LoadPNG("assets/icon-previous.png");
    texIconNext.LoadPNG("assets/icon-next.png");
    texIconStart.LoadPNG("assets/icon-start.png");
    texIconLock.LoadPNG("assets/icon-lock.png");
    texStar.LoadPNG("assets/star.png");
    texCoinIcon.LoadPNG("assets/coin-icon.png");
    texUpgradeItemBg.LoadPNG("assets/upgrade-item-bg.png");
    texUpgradeLevelBg.LoadPNG("assets/upgrade-level-bg.png");
    texUpgradeArrow.LoadPNG("assets/upgrade-arrow.png");

    texUpgEngine.LoadPNG("assets/MainMenuUpgradeEngine.png");
    texUpgSusp.LoadPNG("assets/MainMenuUpgradeSuspension.png");
    texUpgTires.LoadPNG("assets/MainMenuUpgradeTires.png");
    texUpgAWD.LoadPNG("assets/MainMenuUpgradeAWD.png");

    // Stage 0 (countryside) selected: prev = mudpool (9), cur = countryside (0), next = desert (1)
    texStageCarousel[0].LoadPNG("assets/lowres-stage-icon-mud.png");
    texStageCarousel[1].LoadPNG("assets/lowres-stage-icon-countryside.png");
    texStageCarousel[2].LoadPNG("assets/lowres-stage-icon-desert.png");

    // Vehicle 0 (jeep) selected: prev = screwfinger (9), cur = jeep (0), next = motocross (1)
    texVehicleCarousel[0].LoadPNG("assets/car-icon-screw-finger.png");
    texVehicleCarousel[1].LoadPNG("assets/car-icon-jeep.png");
    texVehicleCarousel[2].LoadPNG("assets/car-icon-motocross-bike.png");

    GarageTextures tex = {};
    tex.menuTitlebar = &texMenuTitlebar;
    tex.buttonSmall = &texButtonSmall;
    tex.buttonSmallBlue = &texButtonSmallBlue;
    tex.wideButtonBg = &texWideButtonBg;
    tex.wideButtonBgFocus = &texWideButtonBgFocus;
    tex.iconPrevious = &texIconPrev;
    tex.iconNext = &texIconNext;
    tex.iconStart = &texIconStart;
    tex.iconLock = &texIconLock;
    tex.star = &texStar;
    tex.coinIcon = &texCoinIcon;
    tex.upgradeItemBg = &texUpgradeItemBg;
    tex.upgradeLevelBg = &texUpgradeLevelBg;
    tex.upgradeArrow = &texUpgradeArrow;
    for (int i = 0; i < 3; ++i) {
        tex.stageCarousel[i] = &texStageCarousel[i];
        tex.vehicleCarousel[i] = &texVehicleCarousel[i];
    }
    tex.upgIcons[0] = &texUpgEngine;
    tex.upgIcons[1] = &texUpgSusp;
    tex.upgIcons[2] = &texUpgTires;
    tex.upgIcons[3] = &texUpgAWD;

    const StageConfig* stg = (Config::StageCount > 0) ? &Config::Stages[0] : NULL;
    const VehicleConfig* veh = (Config::VehicleCount > 0) ? &Config::Vehicles[0] : NULL;

    GarageState g = {};
    g.coins = 45000;
    g.canStartRace = true;

    g.stageName = stg ? stg->name : "COUNTRYSIDE";
    g.stageUnlocked = true;
    g.stagePrevUnlocked = false; // mudpool locked
    g.stageNextUnlocked = true;  // desert unlocked
    g.stageBestMeters = 420;
    g.stageUnlockCost = stg ? stg->unlock_cost : 0;
    g.stageCount = (Config::StageCount > 16) ? 16 : (Config::StageCount > 0 ? Config::StageCount : 10);
    g.currentStage = 0;
    g.stageUnlockedList[0] = true; // countryside
    g.stageUnlockedList[1] = true; // desert
    g.stageUnlockedList[2] = true; // arctic

    g.vehicleName = veh ? veh->name : "JEEP";
    g.vehicleUnlocked = true;
    g.vehiclePrevUnlocked = false; // screwfinger locked
    g.vehicleNextUnlocked = true;  // motocross unlocked
    g.vehicleUnlockCost = veh ? veh->unlock_cost : 0;
    g.vehicleCount = (Config::VehicleCount > 16) ? 16 : (Config::VehicleCount > 0 ? Config::VehicleCount : 11);
    g.currentVehicle = 0;
    g.vehicleUnlockedList[0] = true; // jeep
    g.vehicleUnlockedList[1] = true; // motocross

    g.selectedUpgradeSlot = 0;
    g.maxUpgradeLevel = veh ? veh->max_upgrade_level : 20;
    g.upgradeNames[0] = "ENGINE";
    g.upgradeNames[1] = "SUSPENSION";
    g.upgradeNames[2] = "TIRES";
    g.upgradeNames[3] = "4WD";
    const int lvls[4] = { 4, 3, 5, 2 };
    for (int i = 0; i < 4; ++i) {
        g.upgradeLevels[i] = lvls[i];
        g.maxUpgradeLevels[i] = Config::GetVehicleMaxUpgradeLevel(veh, i);
        g.upgradeCosts[i] = GetUpgradeCost(lvls[i], Config::GetVehicleBaseUpgradeCost(veh, i));
    }

    Renderer2D::Init();

    auto renderTab = [&](int tab, const char* outPath) {
        g.garageTab = tab;
        Renderer2D::ClearSoftwareBuffer(0xFF000000);
        Game::RenderGarageOverlay(g, font, tex);
        Renderer2D::FlushBatch();
        WritePNG_RGBA(outPath, Renderer2D::GetSoftwareBuffer(), Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
        printf("[UI_SNAP] Wrote %s\n", outPath);
    };

    renderTab(0, "snapshots/ui/garage_stages.png");
    renderTab(1, "snapshots/ui/garage_vehicles.png");
    renderTab(2, "snapshots/ui/garage_tune.png");

    return true;
}

static bool RenderUiOverlaysSnapshots() {
    const StageConfig* stg = Config::GetStage(STAGE_COUNTRYSIDE);
    const VehicleConfig* vc = Config::FindVehicleById("jeep");
    if (!stg || !vc) return false;

    PhysicsWorld phys(stg->gravity, NULL, NULL);
    Terrain terrain(phys.GetWorld(), STAGE_COUNTRYSIDE);
    phys.SetTerrain(&terrain);
    for (int u = 0; u < 24; ++u) {
        terrain.Update(0.0f, FIXED_TIMESTEP);
    }

    float rearR = (vc->rear_wheel_radius > 0.0f) ? vc->rear_wheel_radius : vc->wheel_radius;
    float frontR = (vc->front_wheel_radius > 0.0f) ? vc->front_wheel_radius : vc->wheel_radius;
    float minWheelOffY = fminf(vc->rear_wheel_offset[1], vc->front_wheel_offset[1]);
    float groundY = terrain.GetHeightAtX(0.0f);
    float startY = groundY - minWheelOffY + fmaxf(rearR, frontR) + 0.15f;

    PlayerCar car(phys.GetWorld(), b2Vec2(0.0f, startY), 0, 0, 0, 0, vc, &terrain);
    for (int f = 0; f < 90; ++f) {
        car.CapturePreviousTransforms();
        car.Accelerate();
        car.Update(FIXED_TIMESTEP);
        terrain.Update(car.GetPosition().x, FIXED_TIMESTEP);
        phys.Step(FIXED_TIMESTEP);
    }

    float camX = car.GetPosition().x + 3.0f;
    float camY = car.GetPosition().y + 1.0f;
    float zoom = 0.85f;

    StageParallax parallax;
    parallax.LoadForStage(0, stg, terrain.GetStgParallax(), terrain.GetStgParallaxCount());

    Font font;
    if (!font.Load("assets/fonts/gamefont.fnt", "assets/fonts/gamefont_0.png")) {
        font.Load("assets/fonts/gamefont_lowres.fnt", "assets/fonts/gamefont_lowres_0.png");
    }

    Texture texButtonBg, texIconStart, texIconRestart, texIconPrev;
    Texture texMusicOn, texMusicOff, texSoundOn, texSoundOff;
    Texture texSliderBg, texSliderProg, texSliderThumb;
    Texture texStar, texCoinIcon;

    texButtonBg.LoadPNG("assets/button-bg.png");
    texIconStart.LoadPNG("assets/icon-start.png");
    texIconRestart.LoadPNG("assets/icon-restart.png");
    texIconPrev.LoadPNG("assets/icon-previous.png");
    texMusicOn.LoadPNG("assets/button-music-enabled.png");
    texMusicOff.LoadPNG("assets/button-music-disabled.png");
    texSoundOn.LoadPNG("assets/button-sound-enabled.png");
    texSoundOff.LoadPNG("assets/button-sound-disabled.png");
    texSliderBg.LoadPNG("assets/slider-background.png");
    texSliderProg.LoadPNG("assets/slider-progress.png");
    texSliderThumb.LoadPNG("assets/slider-thumb.png");
    texStar.LoadPNG("assets/star.png");
    texCoinIcon.LoadPNG("assets/coin-icon.png");

    PauseTextures pauseTex = {};
    pauseTex.buttonBg = &texButtonBg;
    pauseTex.iconStart = &texIconStart;
    pauseTex.iconRestart = &texIconRestart;
    pauseTex.iconPrevious = &texIconPrev;
    pauseTex.btnMusicEnabled = &texMusicOn;
    pauseTex.btnMusicDisabled = &texMusicOff;
    pauseTex.btnSoundEnabled = &texSoundOn;
    pauseTex.btnSoundDisabled = &texSoundOff;
    pauseTex.sliderBg = &texSliderBg;
    pauseTex.sliderProgress = &texSliderProg;
    pauseTex.sliderThumb = &texSliderThumb;

    GameOverTextures goTex = {};
    goTex.buttonBg = &texButtonBg;
    goTex.iconRestart = &texIconRestart;
    goTex.iconPrevious = &texIconPrev;
    goTex.star = &texStar;
    goTex.coinIcon = &texCoinIcon;

    Renderer2D::Init();

    auto renderWorldBg = [&]() {
        Renderer2D::ClearSoftwareBuffer(0xFF000000);
        Renderer2D::SetupScreenSpace();
        Renderer2D::DrawGradientRect(0.0f, 0.0f, (float)PSP_SCREEN_WIDTH, (float)PSP_SCREEN_HEIGHT,
                                     stg->sky_color_top, stg->sky_color_bottom);
        parallax.Render(camX, camY, zoom);
        Renderer2D::SetupCamera(camX, camY, zoom);
        terrain.Render(camX, camY, 1.0f);
        car.Render(1.0f);
        terrain.RenderMudOverlay(camX, camY, zoom);
    };

    // 1. snapshots/ui/pause.png (RESUME focused, Music 75%, SFX 100%)
    {
        renderWorldBg();
        PauseState p = {};
        p.menuIndex = 0;
        p.musicVolume = 0.75f;
        p.sfxVolume = 1.0f;
        Game::RenderPauseOverlay(p, font, pauseTex);
        Renderer2D::FlushBatch();
        WritePNG_RGBA("snapshots/ui/pause.png", Renderer2D::GetSoftwareBuffer(),
                      Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
        printf("[UI_SNAP] Wrote snapshots/ui/pause.png\n");
    }

    // 2. snapshots/ui/gameover_driver.png (DRIVER DOWN, NEW RECORD! active, RETRY focused)
    {
        renderWorldBg();
        GameOverState go = {};
        go.driverDown = true;
        go.isNewRecord = true;
        go.distanceMeters = 512;
        go.bestMeters = 512;
        go.coinsCollected = 250;
        go.stuntBonus = 1000;
        go.distanceBonus = 1500;
        go.cursor = 0;
        Game::RenderGameOverOverlay(go, font, goTex);
        Renderer2D::FlushBatch();
        WritePNG_RGBA("snapshots/ui/gameover_driver.png", Renderer2D::GetSoftwareBuffer(),
                      Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
        printf("[UI_SNAP] Wrote snapshots/ui/gameover_driver.png\n");
    }

    // 3. snapshots/ui/gameover_fuel.png (OUT OF FUEL, GARAGE focused)
    {
        renderWorldBg();
        GameOverState go = {};
        go.driverDown = false;
        go.isNewRecord = false;
        go.distanceMeters = 148;
        go.bestMeters = 420;
        go.coinsCollected = 175;
        go.stuntBonus = 500;
        go.distanceBonus = 1000;
        go.cursor = 1;
        Game::RenderGameOverOverlay(go, font, goTex);
        Renderer2D::FlushBatch();
        WritePNG_RGBA("snapshots/ui/gameover_fuel.png", Renderer2D::GetSoftwareBuffer(),
                      Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
        printf("[UI_SNAP] Wrote snapshots/ui/gameover_fuel.png\n");
    }

    return true;
}

static bool RenderUiSplashSnapshot() {
    Font font;
    if (!font.Load("assets/fonts/gamefont.fnt", "assets/fonts/gamefont_0.png")) {
        font.Load("assets/fonts/gamefont_lowres.fnt", "assets/fonts/gamefont_lowres_0.png");
    }
    Texture texLogo;
    texLogo.LoadPNG("assets/game-logo-HD.png");

    Renderer2D::Init();
    Renderer2D::ClearSoftwareBuffer(0xFF000000);
    Renderer2D::SetupScreenSpace();
    Game::RenderSplashScreen(1.0f, font, &texLogo);
    Renderer2D::FlushBatch();
    WritePNG_RGBA("snapshots/ui/splash.png", Renderer2D::GetSoftwareBuffer(),
                  Renderer2D::SNAPSHOT_WIDTH, Renderer2D::SNAPSHOT_HEIGHT);
    printf("[UI_SNAP] Wrote snapshots/ui/splash.png\n");
    return true;
}

int main(int argc, char** argv) {
    if (!Config::LoadAll("")) {
        fprintf(stderr, "ERROR: Failed to load config files from working directory.\n");
        return 1;
    }
    EnsureDirectories();

    bool modeVehicles = false;
    bool modeStages = false;
    const char* uiMode = NULL;
    const char* singleVehicle = NULL;
    const char* singleStage = NULL;
    const char* stageSuffix = NULL;
    int frames = 90;
    float zoom = -1.0f;
    bool throttle = false;
    bool deadMode = false;
    bool detachMode = false;
    bool hideDoors = false;
    bool cutawayMode = false;
    bool hudMode = false;
    int hudCoins = 12450;
    float hudFuel = 0.78f;
    int lvl = 0;
    float stageX = 15.0f;
    bool hasExplicitX = false;

    if (argc <= 1) {
        modeVehicles = true;
    } else {
        for (int i = 1; i < argc; ++i) {
            if (strcmp(argv[i], "--vehicles") == 0) {
                modeVehicles = true;
            } else if (strcmp(argv[i], "--stages") == 0) {
                modeStages = true;
            } else if (strcmp(argv[i], "--ui") == 0 && i + 1 < argc) {
                uiMode = argv[++i];
            } else if (strcmp(argv[i], "--vehicle") == 0 && i + 1 < argc) {
                singleVehicle = argv[++i];
            } else if (strcmp(argv[i], "--stage") == 0 && i + 1 < argc) {
                singleStage = argv[++i];
            } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
                frames = atoi(argv[++i]);
            } else if (strcmp(argv[i], "--zoom") == 0 && i + 1 < argc) {
                zoom = (float)atof(argv[++i]);
            } else if (strcmp(argv[i], "--throttle") == 0) {
                throttle = true;
            } else if (strcmp(argv[i], "--dead") == 0) {
                deadMode = true;
            } else if (strcmp(argv[i], "--detach") == 0) {
                detachMode = true;
            } else if (strcmp(argv[i], "--hide-doors") == 0) {
                hideDoors = true;
            } else if (strcmp(argv[i], "--cutaway") == 0) {
                cutawayMode = true;
            } else if (strcmp(argv[i], "--hud") == 0) {
                hudMode = true;
            } else if (strcmp(argv[i], "--coins") == 0 && i + 1 < argc) {
                hudCoins = atoi(argv[++i]);
            } else if (strcmp(argv[i], "--fuel") == 0 && i + 1 < argc) {
                hudFuel = (float)atof(argv[++i]);
            } else if (strcmp(argv[i], "--lvl") == 0 && i + 1 < argc) {
                lvl = atoi(argv[++i]);
            } else if (strcmp(argv[i], "--x") == 0 && i + 1 < argc) {
                stageX = (float)atof(argv[++i]);
                hasExplicitX = true;
            } else if (strcmp(argv[i], "--suffix") == 0 && i + 1 < argc) {
                stageSuffix = argv[++i];
            }
        }
    }

    if (uiMode && strcmp(uiMode, "hud") == 0) {
        RenderUiHudSnapshots();
    } else if (uiMode && strcmp(uiMode, "garage") == 0) {
        RenderUiGarageSnapshots();
    } else if (uiMode && strcmp(uiMode, "overlays") == 0) {
        RenderUiOverlaysSnapshots();
    } else if (uiMode && strcmp(uiMode, "splash") == 0) {
        RenderUiSplashSnapshot();
    }

    if (modeVehicles) {
        float vz = (zoom > 0.0f) ? zoom : 1.6f;
        const int sheetW = 960;
        const int vehCount = Config::VehicleCount;
        const int sheetH = ((vehCount + 1) / 2) * 272;
        uint8_t* sheetClean = (uint8_t*)calloc(1, (size_t)sheetW * sheetH * 4);
        uint8_t* sheetDebug = (uint8_t*)calloc(1, (size_t)sheetW * sheetH * 4);

        printf("Vehicle        | Chassis (x, y)   | Angle       | Wheels                          | Driver Head       | Bodies | Output\n");
        printf("----------------------------------------------------------------------------------------------------------------------------------------\n");
        for (int i = 0; i < vehCount; ++i) {
            RenderVehicleSnapshot(Config::Vehicles[i], frames, vz, throttle, lvl, sheetClean, sheetDebug, i);
        }
        WritePNG_RGBA("snapshots/all_10_vehicles.png", sheetClean, sheetW, sheetH);
        WritePNG_RGBA("snapshots/all_10_vehicles_debug.png", sheetDebug, sheetW, sheetH);
        printf("Saved contact sheets: snapshots/all_10_vehicles.png and snapshots/all_10_vehicles_debug.png (%dx%d)\n", sheetW, sheetH);
        free(sheetClean);
        free(sheetDebug);
    }

    if (singleVehicle && !(singleStage && hudMode)) {
        const VehicleConfig* vc = Config::FindVehicleById(singleVehicle);
        if (!vc) {
            fprintf(stderr, "ERROR: Unknown vehicle '%s'\n", singleVehicle);
            return 1;
        }
        float vz = (zoom > 0.0f) ? zoom : 1.6f;
        RenderVehicleSnapshot(*vc, frames, vz, throttle, lvl, NULL, NULL, -1, deadMode, detachMode, hideDoors, cutawayMode);
    }

    if (modeStages) {
        float sz = (zoom > 0.0f) ? zoom : 0.65f;
        for (int s = 0; s < Config::StageCount; ++s) {
            RenderStageSnapshot(s, stageX, sz, hasExplicitX, stageSuffix);
        }
    }

    if (singleStage) {
        int found = -1;
        for (int s = 0; s < Config::StageCount; ++s) {
            if (strcmp(Config::Stages[s].id, singleStage) == 0) {
                found = s;
                break;
            }
        }
        if (found < 0) {
            fprintf(stderr, "ERROR: Unknown stage '%s'\n", singleStage);
            return 1;
        }
        const VehicleConfig* customVc = singleVehicle ? Config::FindVehicleById(singleVehicle) : NULL;
        if (singleVehicle && !customVc) {
            fprintf(stderr, "ERROR: Unknown vehicle '%s'\n", singleVehicle);
            return 1;
        }
        float sz = (zoom > 0.0f) ? zoom : (hudMode ? 0.82f : 0.65f);
        RenderStageSnapshot(found, stageX, sz, hasExplicitX, stageSuffix, throttle, frames, customVc, hudMode, hudCoins, hudFuel);
    }

    return 0;
}
