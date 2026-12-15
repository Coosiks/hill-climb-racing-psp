#include <atomic>
#include <cstdlib>
#include <math.h>
#include <new>
#include <stdio.h>
#include <string.h>

#include "Box2D/Box2D.h"
#include "core/Config.h"
#include "core/Game.h"
#include "core/GameConstants.h"
#include "core/PlayerInfo.h"
#include "core/System.h"
#include "graphics/ParticleSystem.h"
#include "physics/PhysicsWorld.h"
#include "physics/PlayerCar.h"
#include "physics/Terrain.h"

// Global heap allocation monitor for gameplay-loop zero-alloc verification (Sub-test C)
static bool gTrackAllocs = false;
static std::atomic<size_t> gRaceAllocCount(0);
static std::atomic<size_t> gRaceAllocBytes(0);

void* operator new(std::size_t sz) {
    if (sz == 0) sz = 1;
    if (gTrackAllocs) {
        gRaceAllocCount.fetch_add(1, std::memory_order_relaxed);
        gRaceAllocBytes.fetch_add(sz, std::memory_order_relaxed);
    }
    void* p = std::malloc(sz);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t sz) {
    return ::operator new(sz);
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
    std::free(ptr);
}

#define TEST_CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            gTrackAllocs = false; \
            fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
            return 1; \
        } \
    } while (0)

static bool AllBodiesFinite(b2World* world) {
    if (!world) return false;
    for (b2Body* b = world->GetBodyList(); b; b = b->GetNext()) {
        if (!b->GetPosition().IsValid() || !b->GetLinearVelocity().IsValid()) return false;
        if (!isfinite(b->GetAngle()) || !isfinite(b->GetAngularVelocity())) return false;
    }
    return true;
}

int main() {
    printf("=================================================================\n");
    printf("   HCR PSP-1000 Budget & 10x10 Roster Harness (test_psp_budgets) \n");
    printf("=================================================================\n\n");

    TEST_CHECK(Config::LoadAll(""), "Config::LoadAll must succeed");
    TEST_CHECK(Config::VehicleCount == 14, "VehicleCount must be 14");
    TEST_CHECK(Config::StageCount == STAGE_COUNT, "StageCount must be 10");

    int failures = 0;

    // -----------------------------------------------------------------
    // Sub-test A: All 14 Vehicles Drive & Stability (lvl 0 & max lvl)
    // -----------------------------------------------------------------
    printf("[Sub-test A] All 14 vehicles on countryside (240 steps @ 60Hz, lvl 0 & max lvl)...\n");
    printf("  %-14s | %-5s | %-9s | %-8s | %-6s\n", "Vehicle", "Level", "Dist(m)", "PeakBdy", "Status");
    printf("  ----------------------------------------------------------\n");

    for (int v = 0; v < Config::VehicleCount; ++v) {
        const VehicleConfig& vc = Config::Vehicles[v];
        for (int pass = 0; pass < 2; ++pass) {
            int lvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
            PlayerInfo::Reset();
            PlayerInfo::UnlockStage(PlayerInfo::HashId("countryside"));
            uint32_t vh = PlayerInfo::HashId(vc.id);
            PlayerInfo::UnlockVehicle(vh);
            for (int s = 0; s < 4; ++s) {
                int slotLvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, s);
                PlayerInfo::SetVehicleUpgrade(vh, s, slotLvl);
            }

            Game game;
            game.SetCurrentStage(STAGE_COUNTRYSIDE);
            game.SetCurrentVehicle(v);
            game.StartRace();

            PlayerCar* car = game.GetCar();
            b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
            TEST_CHECK(car != NULL && world != NULL, "Game must spawn car and world");

            int peakBodies = world->GetBodyCount();
            bool finite = true;
            bool died = false;
            bool earlyDied = false;

            System::ButtonsHeld = PSP_CTRL_RTRIGGER;
            for (int step = 0; step < 240; ++step) {
                game.UpdatePhysicsStep(FIXED_TIMESTEP);
                int bc = world->GetBodyCount();
                if (bc > peakBodies) peakBodies = bc;
                if (!AllBodiesFinite(world)) {
                    finite = false;
                    break;
                }
                if (car->IsDead()) {
                    died = true;
                    if (step < 30) {
                        earlyDied = true;
                    }
                    break;
                }
            }
            System::ButtonsHeld = 0;

            float distX = car->GetPosition().x;
            game.EndRace();

            bool ok = false;
            const char* note = "";
            if (lvl == 0) {
                ok = finite && (peakBodies <= 55) && !died && (distX > 5.0f);
                if (died) note = " (DEAD)";
            } else {
                ok = finite && (peakBodies <= 55) && !earlyDied;
                if (earlyDied) note = " (EARLY DEAD)";
                else if (died) note = " (FLIPPED)";
            }
            printf("  %-14s | lvl%-2d | %9.2f | %8d | %s%s\n",
                   vc.id, lvl, distX, peakBodies, ok ? "PASS" : "FAIL", note);

            if (!ok) {
                failures++;
            }
        }
    }
    printf("  -> Sub-test A %s\n\n", (failures == 0) ? "PASS" : "FAIL");

    // -----------------------------------------------------------------
    // Sub-test B: All 10 Stages Peak Body Budget (600 steps @ 60Hz)
    // -----------------------------------------------------------------
    printf("[Sub-test B] All 10 stages with jeep (600 steps @ 60Hz, body cap <= 55)...\n");
    printf("  %-14s | %-9s | %-8s | %-6s\n", "Stage", "Dist(m)", "PeakBdy", "Status");
    printf("  ------------------------------------------------\n");

    for (int s = 0; s < Config::StageCount; ++s) {
        const StageConfig& sc = Config::Stages[s];
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId(sc.id));
        PlayerInfo::UnlockVehicle(PlayerInfo::HashId("jeep"));

        Game game;
        game.SetCurrentStage(s);
        game.SetCurrentVehicle(0);
        game.StartRace();

        PlayerCar* car = game.GetCar();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        TEST_CHECK(car != NULL && world != NULL, "Game must spawn car and world");

        int peakBodies = world->GetBodyCount();
        bool finite = true;

        System::ButtonsHeld = PSP_CTRL_RTRIGGER;
        for (int step = 0; step < 600; ++step) {
            if (car->GetFuel() < 20.0f) car->AddFuel(100.0f);
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            int bc = world->GetBodyCount();
            if (bc > peakBodies) peakBodies = bc;
            if (!AllBodiesFinite(world)) {
                finite = false;
                break;
            }
            if (car->IsDead()) break;
        }
        System::ButtonsHeld = 0;

        float distX = car->GetPosition().x;
        game.EndRace();

        bool ok = finite && (peakBodies <= 55);
        printf("  %-14s | %9.2f | %8d | %s\n", sc.id, distX, peakBodies, ok ? "PASS" : "FAIL");
        if (!ok) failures++;
    }

    // Explicit Police Car + Forest peak body check (lvl 0 & max lvl, body cap <= 55)
    int policeIdx = -1;
    for (int v = 0; v < Config::VehicleCount; ++v) {
        if (strcmp(Config::Vehicles[v].id, "policecar") == 0) { policeIdx = v; break; }
    }
    TEST_CHECK(policeIdx >= 0, "policecar must exist in Config::Vehicles");
    for (int pass = 0; pass < 2; ++pass) {
        const VehicleConfig& vc = Config::Vehicles[policeIdx];
        int lvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId("forest"));
        uint32_t vh = PlayerInfo::HashId(vc.id);
        PlayerInfo::UnlockVehicle(vh);
        for (int s = 0; s < 4; ++s) {
            int slotLvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, s);
            PlayerInfo::SetVehicleUpgrade(vh, s, slotLvl);
        }

        Game game;
        game.SetCurrentStage(STAGE_FOREST);
        game.SetCurrentVehicle(policeIdx);
        game.StartRace();

        PlayerCar* car = game.GetCar();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        TEST_CHECK(car != NULL && world != NULL, "Game must spawn policecar on forest");

        int peakBodies = world->GetBodyCount();
        bool finite = true;
        System::ButtonsHeld = PSP_CTRL_RTRIGGER;
        for (int step = 0; step < 600; ++step) {
            if (car->GetFuel() < 20.0f) car->AddFuel(100.0f);
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            int bc = world->GetBodyCount();
            if (bc > peakBodies) peakBodies = bc;
            if (!AllBodiesFinite(world)) { finite = false; break; }
            if (car->IsDead()) break;
        }
        System::ButtonsHeld = 0;

        float distX = car->GetPosition().x;
        game.EndRace();
        bool ok = finite && (peakBodies <= 55);
        printf("  forest+pol_l%-2d | %9.2f | %8d | %s\n", lvl, distX, peakBodies, ok ? "PASS" : "FAIL");
        if (!ok) failures++;
    }

    // Explicit Ambulance + Forest peak body check (lvl 0 & max lvl, body cap <= 55)
    int ambIdx = -1;
    for (int v = 0; v < Config::VehicleCount; ++v) {
        if (strcmp(Config::Vehicles[v].id, "ambulance") == 0) { ambIdx = v; break; }
    }
    TEST_CHECK(ambIdx >= 0, "ambulance must exist in Config::Vehicles");
    for (int pass = 0; pass < 2; ++pass) {
        const VehicleConfig& vc = Config::Vehicles[ambIdx];
        int lvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId("forest"));
        uint32_t vh = PlayerInfo::HashId(vc.id);
        PlayerInfo::UnlockVehicle(vh);
        for (int s = 0; s < 4; ++s) {
            int slotLvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, s);
            PlayerInfo::SetVehicleUpgrade(vh, s, slotLvl);
        }

        Game game;
        game.SetCurrentStage(STAGE_FOREST);
        game.SetCurrentVehicle(ambIdx);
        game.StartRace();

        PlayerCar* car = game.GetCar();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        TEST_CHECK(car != NULL && world != NULL, "Game must spawn ambulance on forest");

        int peakBodies = world->GetBodyCount();
        bool finite = true;
        System::ButtonsHeld = PSP_CTRL_RTRIGGER;
        for (int step = 0; step < 600; ++step) {
            if (car->GetFuel() < 20.0f) car->AddFuel(100.0f);
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            int bc = world->GetBodyCount();
            if (bc > peakBodies) peakBodies = bc;
            if (!AllBodiesFinite(world)) { finite = false; break; }
            if (car->IsDead()) break;
        }
        System::ButtonsHeld = 0;

        float distX = car->GetPosition().x;
        game.EndRace();
        bool ok = finite && (peakBodies <= 55);
        printf("  forest+amb_l%-2d | %9.2f | %8d | %s\n", lvl, distX, peakBodies, ok ? "PASS" : "FAIL");
        if (!ok) failures++;
    }
    int elecIdx = -1;
    for (int v = 0; v < Config::VehicleCount; ++v) {
        if (strcmp(Config::Vehicles[v].id, "electric") == 0) { elecIdx = v; break; }
    }
    TEST_CHECK(elecIdx >= 0, "electric must exist in Config::Vehicles");
    for (int pass = 0; pass < 2; ++pass) {
        const VehicleConfig& vc = Config::Vehicles[elecIdx];
        int lvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId("forest"));
        uint32_t vh = PlayerInfo::HashId(vc.id);
        PlayerInfo::UnlockVehicle(vh);
        for (int s = 0; s < 4; ++s) {
            int slotLvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, s);
            PlayerInfo::SetVehicleUpgrade(vh, s, slotLvl);
        }

        Game game;
        game.SetCurrentStage(STAGE_FOREST);
        game.SetCurrentVehicle(elecIdx);
        game.StartRace();

        PlayerCar* car = game.GetCar();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        TEST_CHECK(car != NULL && world != NULL, "Game must spawn electric on forest");

        int peakBodies = world->GetBodyCount();
        bool finite = true;
        System::ButtonsHeld = PSP_CTRL_RTRIGGER;
        for (int step = 0; step < 600; ++step) {
            if (car->GetFuel() < 20.0f) car->AddFuel(100.0f);
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            int bc = world->GetBodyCount();
            if (bc > peakBodies) peakBodies = bc;
            if (!AllBodiesFinite(world)) { finite = false; break; }
            if (car->IsDead()) break;
        }
        System::ButtonsHeld = 0;

        float distX = car->GetPosition().x;
        game.EndRace();
        bool ok = finite && (peakBodies <= 55);
        printf("  forest+elec_l%-2d| %9.2f | %8d | %s\n", lvl, distX, peakBodies, ok ? "PASS" : "FAIL");
        if (!ok) failures++;
    }
    int dieselIdx = -1;
    for (int v = 0; v < Config::VehicleCount; ++v) {
        if (strcmp(Config::Vehicles[v].id, "dieseltruck") == 0) { dieselIdx = v; break; }
    }
    TEST_CHECK(dieselIdx >= 0, "dieseltruck must exist in Config::Vehicles");
    for (int pass = 0; pass < 2; ++pass) {
        const VehicleConfig& vc = Config::Vehicles[dieselIdx];
        int lvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId("forest"));
        uint32_t vh = PlayerInfo::HashId(vc.id);
        PlayerInfo::UnlockVehicle(vh);
        for (int s = 0; s < 4; ++s) {
            int slotLvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, s);
            PlayerInfo::SetVehicleUpgrade(vh, s, slotLvl);
        }

        Game game;
        game.SetCurrentStage(STAGE_FOREST);
        game.SetCurrentVehicle(dieselIdx);
        game.StartRace();

        PlayerCar* car = game.GetCar();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        TEST_CHECK(car != NULL && world != NULL, "Game must spawn dieseltruck on forest");

        int peakBodies = world->GetBodyCount();
        bool finite = true;
        System::ButtonsHeld = PSP_CTRL_RTRIGGER;
        for (int step = 0; step < 600; ++step) {
            if (car->GetFuel() < 20.0f) car->AddFuel(100.0f);
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            int bc = world->GetBodyCount();
            if (bc > peakBodies) peakBodies = bc;
            if (!AllBodiesFinite(world)) { finite = false; break; }
            if (car->IsDead()) break;
        }
        System::ButtonsHeld = 0;

        float distX = car->GetPosition().x;
        game.EndRace();
        bool ok = finite && (peakBodies <= 55);
        printf("  forest+dsl_l%-2d | %9.2f | %8d | %s\n", lvl, distX, peakBodies, ok ? "PASS" : "FAIL");
        if (!ok) failures++;
    }
    printf("  -> Sub-test B complete\n\n");

    // -----------------------------------------------------------------
    // Sub-test C: Gameplay-Loop Heap Allocation Monitor (300 ticks)
    // -----------------------------------------------------------------
    printf("[Sub-test C] Gameplay-loop heap allocation monitor (300 ticks on countryside + jeep)...\n");
    {
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId("countryside"));
        PlayerInfo::UnlockVehicle(PlayerInfo::HashId("jeep"));

        Game game;
        game.SetCurrentStage(STAGE_COUNTRYSIDE);
        game.SetCurrentVehicle(0);
        game.StartRace();
        ParticleSystem::Init();
        ParticleSystem::Reset();

        // Warmup 10 ticks so initial contact/chunk state is settled
        System::ButtonsHeld = PSP_CTRL_RTRIGGER;
        for (int w = 0; w < 10; ++w) {
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            ParticleSystem::Update(FIXED_TIMESTEP);
        }

        gRaceAllocCount.store(0, std::memory_order_relaxed);
        gRaceAllocBytes.store(0, std::memory_order_relaxed);
        gTrackAllocs = true;

        for (int step = 0; step < 300; ++step) {
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            ParticleSystem::Update(FIXED_TIMESTEP);
        }

        gTrackAllocs = false;
        System::ButtonsHeld = 0;
        game.EndRace();

        size_t allocCount = gRaceAllocCount.load(std::memory_order_relaxed);
        size_t allocBytes = gRaceAllocBytes.load(std::memory_order_relaxed);
        printf("  gRaceAllocCount = %zu | gRaceAllocBytes = %zu bytes\n", allocCount, allocBytes);
        if (allocCount != 0) {
            fprintf(stderr, "FAIL: Gameplay loop performed %zu heap allocations (%zu bytes)\n", allocCount, allocBytes);
            failures++;
        }
    }
    printf("  -> Sub-test C complete\n\n");

    if (failures != 0) {
        fprintf(stderr, "=================================================================\n");
        fprintf(stderr, "   PSP-1000 BUDGET CHECKS FAILED (%d failure(s))                  \n", failures);
        fprintf(stderr, "=================================================================\n");
        return 1;
    }

    printf("=================================================================\n");
    printf("   ALL PSP-1000 BUDGET CHECKS PASSED (11x10 ROSTER)              \n");
    printf("=================================================================\n");
    return 0;
}
