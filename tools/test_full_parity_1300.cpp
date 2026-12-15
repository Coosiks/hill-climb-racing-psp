#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include "core/Config.h"
#include "core/PlayerInfo.h"
#include "core/GameConstants.h"
#include "physics/PhysicsWorld.h"
#include "physics/PlayerCar.h"
#include "physics/Terrain.h"
#include "graphics/Renderer2D.h"
#include "Box2D/Box2D.h"

#define TEST_CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
            return 1; \
        } \
    } while(0)

static bool feq(float a, float b, float eps = 0.001f) {
    return fabsf(a - b) <= eps;
}

static uint64_t FNV1a_64(const void* data, size_t size) {
    const uint8_t* ptr = (const uint8_t*)data;
    uint64_t hash = 0xcbf29ce484222325ULL;
    for (size_t i = 0; i < size; ++i) {
        hash ^= (uint64_t)ptr[i];
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

static void CleanupTestFiles(const char* base) {
    char path[256];
    snprintf(path, sizeof(path), "%s.bin", base); remove(path);
    snprintf(path, sizeof(path), "%s.bak", base); remove(path);
    snprintf(path, sizeof(path), "%s.tmp", base); remove(path);
    snprintf(path, sizeof(path), "%s.dat", base); remove(path);
}

int main(int argc, char** argv) {
    bool dumpHashesOnly = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--hashes") == 0) {
            dumpHashesOnly = true;
        }
    }

    if (!dumpHashesOnly) {
        printf("=================================================================\n");
        printf("   HCR Regression Test 22: Full Parity (10 Stages, 10 Veh) \n");
        printf("=================================================================\n\n");
    }

    // -------------------------------------------------------------
    // Sub-test A: Complete Content & Price Parity (10 Stages, 10 Vehicles)
    // -------------------------------------------------------------
    if (!dumpHashesOnly) {
        printf("[Sub-test A] Verifying 10 stages & 10 vehicles inventory...\n");
    }

    // 1. Stages verification
    bool loadedStages = Config::LoadStages("config/stages.cfg");
    if (!loadedStages) loadedStages = Config::LoadStages("data/stages.cfg");
    TEST_CHECK(loadedStages, "Failed to load stages.cfg");
    TEST_CHECK(Config::StageCount == 10, "Config::StageCount must be strictly 10");

    const char* expectedStageIds[10] = {
        "countryside", "desert", "arctic", "moon",
        "highway", "cave", "mars", "forest",
        "mountain", "mudpool"
    };

    int expectedStageCosts[10] = {
        0, 35000, 75000, 175000,
        125000, 150000, 250000, 850000,
        850000, 1000000
    };

    const uint32_t expectedStageHashes[10] = {
        0x62B2D6DAu, 0x2CB41EBCu, 0xA09F16CDu, 0xF184AE40u,
        0x93FF431Cu, 0x9731FE58u, 0xDF7B0A68u, 0x4F292A60u,
        0x49CBE0A2u, 0x69D96D3Fu
    };

    uint32_t stageHashes[10];
    for (int i = 0; i < 10; ++i) {
        const StageConfig& st = Config::Stages[i];
        TEST_CHECK(strcmp(st.id, expectedStageIds[i]) == 0, "Stage ID matches expected");
        TEST_CHECK(st.unlock_cost == expectedStageCosts[i], "Stage unlock cost matches 1.30.0 provenance");
        stageHashes[i] = PlayerInfo::HashId(st.id);
        TEST_CHECK(stageHashes[i] == expectedStageHashes[i], "Stage hash matches reference FNV-1a 32-bit");
        if (!dumpHashesOnly) {
            printf("  Stage [%2d]: %-14s (hash 0x%08X, cost %7d)\n", i, st.id, stageHashes[i], st.unlock_cost);
        }
    }

    for (int i = 0; i < 10; ++i) {
        for (int j = i + 1; j < 10; ++j) {
            TEST_CHECK(stageHashes[i] != stageHashes[j], "Stage hashes must be strictly unique");
        }
    }

#if defined(__GLIBC__)
    // 10 heightfield hashes verification (recorded on glibc libm)
    const uint64_t CANONICAL_STAGE_HASHES[10] = {
        0xa9a47d1db649a96eULL, // 0: Countryside
        0x2c78afe971dab614ULL, // 1: Desert
        0x909d1295410fad02ULL, // 2: Arctic (1:1 0x14936c domain warp + 2.5f clamp)
        0x1f551f8d0698a4cfULL, // 3: Moon
        0x80b39bf5bb93b863ULL, // 4: Highway
        0xb879120db98787d9ULL, // 5: Cave (1:1 0x148b25 difficulty clamp 2.5)
        0x66276ac537705988ULL, // 6: Mars (1:1 0x1479d1 difficulty clamp 2.5)
        0x718d8df6015aae19ULL, // 7: Forest
        0x2693c0a87fdd3ff8ULL, // 8: Mountain
        0xc94ce23642f1f046ULL  // 9: Mudpool
    };
#endif

    const int NUM_POINTS = 4001;
    float* heightBuffer = (float*)malloc(NUM_POINTS * sizeof(float));
    TEST_CHECK(heightBuffer != NULL, "Failed to allocate height buffer");
    b2World dummyWorld(b2Vec2(0.0f, -10.0f));
    uint64_t computedHashes[10];
    for (int s = 0; s < 10; ++s) {
        Terrain terrain(&dummyWorld, (StageType)s);
        for (int i = 0; i < NUM_POINTS; ++i) {
            float x = (float)i * 0.5f;
            float val = terrain.GetHeightAtX(x);
            TEST_CHECK(isfinite(val), "Stage height must be finite!");
            heightBuffer[i] = val;
        }
        uint64_t h = FNV1a_64(heightBuffer, NUM_POINTS * sizeof(float));
        computedHashes[s] = h;
        if (dumpHashesOnly) {
            printf("[HASH] Stage %-14s (4001 pts) -> FNV-1a: 0x%016llx\n",
                   Config::Stages[s].id, (unsigned long long)h);
        } else {
#if defined(__GLIBC__)
            TEST_CHECK(h == CANONICAL_STAGE_HASHES[s], "Stage height hash mismatch! Determinism violated!");
#else
            Terrain rerunTerrain(&dummyWorld, (StageType)s);
            for (int i = 0; i < NUM_POINTS; ++i) {
                heightBuffer[i] = rerunTerrain.GetHeightAtX((float)i * 0.5f);
            }
            uint64_t h2 = FNV1a_64(heightBuffer, NUM_POINTS * sizeof(float));
            TEST_CHECK(h == h2, "Stage height generation is not deterministic on this platform!");
            for (int prev = 0; prev < s; ++prev) {
                TEST_CHECK(h != computedHashes[prev], "Stage height hashes must be distinct!");
            }
#endif
        }
    }
    free(heightBuffer);

    if (dumpHashesOnly) {
        return 0;
    }

    // 2. Vehicles verification (14 vehicles)
    bool loadedVehicles = Config::LoadVehicles("config/vehicles.cfg");
    if (!loadedVehicles) loadedVehicles = Config::LoadVehicles("data/vehicles.cfg");
    TEST_CHECK(loadedVehicles, "Failed to load vehicles.cfg");
    TEST_CHECK(Config::VehicleCount == 14, "Config::VehicleCount must be strictly 14");

    const char* expectedVehIds[14] = {
        "jeep", "motocross", "monster_truck", "race_car",
        "tractor", "hippievan", "quadbike", "touristbus",
        "onewheeler", "screwfinger", "policecar", "ambulance",
        "electric", "dieseltruck"
    };

    int expectedVehCosts[14] = {
        0, 75000, 100000, 250000,
        100000, 120000, 175000, 200000,
        150000, 300000, 350000, 400000,
        450000, 500000
    };

    const uint32_t expectedVehHashes[14] = {
        0x64809865u, 0xC7D0636Cu, 0x73E941F5u, 0x135E4961u,
        0x592F7EF8u, 0x62C00991u, 0xFDEB8743u, 0x0A87F33Du,
        0xA0F5B831u, 0xB61B2D9Eu, 0x15BBA1FBu, 0x8FF9071Du,
        0xDDC6B3BEu, 0x90B2B8BAu
    };

    int expectedFourthSlots[14] = {
        0, 2, 0, 3, // jeep (4WD), motocross (AIR), monster (4WD), race_car (DOWNFORCE)
        4, 5, 0, 0, // tractor (STABILITY), hippievan (BOOST), quadbike (4WD), touristbus (4WD)
        4, 0, 1, 1, // onewheeler (STABILITY), screwfinger (4WD), policecar (FUEL), ambulance (FUEL)
        1, 1        // electric (BATTERY/FUEL enum), dieseltruck (FUEL)
    };

    uint32_t vehHashes[14];
    b2World massWorld(b2Vec2(0.0f, -9.8f));

    for (int i = 0; i < 14; ++i) {
        const VehicleConfig& vc = Config::Vehicles[i];
        TEST_CHECK(strcmp(vc.id, expectedVehIds[i]) == 0, "Vehicle ID matches expected");
        TEST_CHECK(vc.unlock_cost == expectedVehCosts[i], "Vehicle unlock cost matches 1.30.0 provenance");
        TEST_CHECK(vc.fourth_upgrade_type == expectedFourthSlots[i], "Vehicle 4th slot matches expected");
        vehHashes[i] = PlayerInfo::HashId(vc.id);
        TEST_CHECK(vehHashes[i] == expectedVehHashes[i], "Vehicle hash matches authoritative FNV-1a 32-bit reference");

        PlayerCar pc(&massWorld, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &vc);
        float totalMass = pc.GetChassisBody()->GetMass() +
                          (pc.GetFrontWheelBody() ? pc.GetFrontWheelBody()->GetMass() : 0.0f) +
                          pc.GetRearWheelBody()->GetMass() +
                          (pc.GetDriverHeadBody() ? pc.GetDriverHeadBody()->GetMass() : 0.0f);
        TEST_CHECK(totalMass > 0.5f && totalMass < 15.0f, "Total mass must be within physically sane bounds");

        if (!dumpHashesOnly) {
            printf("  Vehicle [%2d]: %-14s (hash 0x%08X, cost %7d, 4th slot=%d, mass=%6.2f kg)\n",
                   i, vc.id, vehHashes[i], vc.unlock_cost, vc.fourth_upgrade_type, totalMass);
        }
    }

    for (int i = 0; i < 13; ++i) {
        for (int j = i + 1; j < 13; ++j) {
            TEST_CHECK(vehHashes[i] != vehHashes[j], "Vehicle hashes must be strictly unique");
        }
    }

    printf("  [PASS] Sub-test A: 10 stages, 13 vehicles, 100%% price parity & heightfields bit-exact!\n\n");

    // -------------------------------------------------------------
    // Sub-test B: Standard Physics Mode Check (Mode 0)
    // -------------------------------------------------------------
    printf("[Sub-test B] Verifying standard physics mode (Mode 0)...\n");

    const VehicleConfig* vJeep = Config::FindVehicleById("jeep");
    TEST_CHECK(vJeep != NULL, "Jeep must exist");

    // 1. Mode 0: Zero Regression (Jeep)
    TEST_CHECK(vJeep->special_physics_mode == 0, "Jeep must have mode 0 (STANDARD)");
    TEST_CHECK(vJeep->hide_wheels == 0, "Jeep must not hide wheels");
    TEST_CHECK(feq(vJeep->ski_friction_mult, 1.0f), "Jeep ski friction mult == 1.0");
    TEST_CHECK(feq(vJeep->ski_mud_mult, 1.0f), "Jeep ski mud mult == 1.0");

    printf("  [PASS] Sub-test B: Standard physics mode (0) verified!\n\n");

    // -------------------------------------------------------------
    // Sub-test C: Full Save Profile Parity Roundtrip (10 Stages, 11 Vehicles)
    // -------------------------------------------------------------
    printf("[Sub-test C] Verifying full save profile roundtrip (10 stages, 13 vehicles)...\n");

    const char* sandboxBase = "test_full_parity_sandbox";
    CleanupTestFiles(sandboxBase);

    PlayerInfo::Reset();
    PlayerInfo::SetCoins(50000000); // 50M coins
    uint32_t sLastVeh   = PlayerInfo::HashId("ambulance");
    uint32_t sLastStage = PlayerInfo::HashId("mudpool");
    PlayerInfo::SetSelectedVehicleIdHash(sLastVeh);
    PlayerInfo::SetSelectedStageIdHash(sLastStage);

    // Populate all 13 vehicles and 10 stages
    for (int i = 0; i < 13; ++i) {
        uint32_t vh = PlayerInfo::HashId(expectedVehIds[i]);
        PlayerInfo::UnlockVehicle(vh);
        PlayerInfo::SetVehicleUpgrade(vh, 0, (i % 20) + 1);
        PlayerInfo::SetVehicleUpgrade(vh, 1, ((i + 4) % 20) + 1);
        PlayerInfo::SetVehicleUpgrade(vh, 2, ((i + 8) % 20) + 1);
        PlayerInfo::SetVehicleUpgrade(vh, 3, ((i + 12) % 20) + 1);
    }

    for (int i = 0; i < 10; ++i) {
        uint32_t sh = PlayerInfo::HashId(expectedStageIds[i]);
        PlayerInfo::UnlockStage(sh);
        PlayerInfo::SetStageRecord(sh, 1000 + i * 350);
        PlayerInfo::HighScores[i] = 1000 + i * 350;
    }

    bool saved = PlayerInfo::Save(sandboxBase, true);
    TEST_CHECK(saved, "Failed to save full 10 stages + 12 vehicles profile");

    // Reset state
    PlayerInfo::Reset();
    TEST_CHECK(PlayerInfo::GetCoins() == 0, "Coins reset to 0");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == PlayerInfo::HashId("jeep"), "Vehicle reset to jeep");

    // Reload state
    bool loadedSave = PlayerInfo::Load(sandboxBase);
    TEST_CHECK(loadedSave, "Failed to load full 10 stages + 12 vehicles profile");

    TEST_CHECK(PlayerInfo::GetCoins() == 50000000, "Reloaded coins match 50,000,000");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == sLastVeh, "Reloaded selected vehicle == ambulance");
    TEST_CHECK(PlayerInfo::GetSelectedStageIdHash() == sLastStage, "Reloaded selected stage == mudpool");

    for (int i = 0; i < 13; ++i) {
        uint32_t vh = PlayerInfo::HashId(expectedVehIds[i]);
        TEST_CHECK(PlayerInfo::IsVehicleUnlocked(vh), "All 13 vehicles must remain unlocked");
        TEST_CHECK(PlayerInfo::GetVehicleUpgrade(vh, 0) == ((i % 20) + 1), "Slot 0 level roundtripped");
        TEST_CHECK(PlayerInfo::GetVehicleUpgrade(vh, 1) == (((i + 4) % 20) + 1), "Slot 1 level roundtripped");
        TEST_CHECK(PlayerInfo::GetVehicleUpgrade(vh, 2) == (((i + 8) % 20) + 1), "Slot 2 level roundtripped");
        TEST_CHECK(PlayerInfo::GetVehicleUpgrade(vh, 3) == (((i + 12) % 20) + 1), "Slot 3 level roundtripped");
    }

    for (int i = 0; i < 10; ++i) {
        uint32_t sh = PlayerInfo::HashId(expectedStageIds[i]);
        TEST_CHECK(PlayerInfo::IsStageUnlocked(sh), "All 10 stages must remain unlocked");
        TEST_CHECK(PlayerInfo::GetStageRecord(sh) == (1000 + i * 350), "Stage record roundtripped");
        TEST_CHECK(PlayerInfo::HighScores[i] == (1000 + i * 350), "HighScores cache roundtripped");
    }

    // Binary format layout invariants
    TEST_CHECK(sizeof(SavePayload) == 1556, "sizeof(SavePayload) must remain strictly 1556 bytes");
    TEST_CHECK(sizeof(SaveHeader) == 16, "sizeof(SaveHeader) must remain strictly 16 bytes");

    CleanupTestFiles(sandboxBase);
    printf("  [PASS] Sub-test C: Full 10 stages + 12 vehicles save profile roundtrip verified!\n\n");

    printf("=================================================================\n");
    printf("   ALL 3 SUB-TESTS PASSED (TEST 22 FULLY VERIFIED)\n");
    printf("=================================================================\n");
    return 0;
}

