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
#include "audio/AudioEngine.h"
#include "graphics/ParticleSystem.h"
#include "physics/PhysicsWorld.h"
#include "physics/PlayerCar.h"
#include "physics/Terrain.h"
#include "tools/parity/parity_common.h"

using namespace ParityTest;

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
void* operator new[](std::size_t sz) { return ::operator new(sz); }
void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete[](void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

static void CleanupSaveSandbox(const char* base) {
    char p[256];
    snprintf(p, sizeof(p), "%s.bin", base); remove(p);
    snprintf(p, sizeof(p), "%s.bak", base); remove(p);
    snprintf(p, sizeof(p), "%s.tmp", base); remove(p);
    snprintf(p, sizeof(p), "%s.dat", base); remove(p);
}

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
    printf("  Platform & Infrastructure Tests: PSP Budgets, HCRS Save, Audio \n");
    printf("=================================================================\n\n");

    if (!Config::LoadAll("")) {
        fprintf(stderr, "FATAL: Config::LoadAll failed\n");
        return 1;
    }

    int failures = 0;
    char buf[256];

    // [1/4] PSP-1000 Hardware Box2D <= 55 body budget & stability across 15 vehicles + 10 stages
    printf("[1/4] Checking PSP-1000 Box2D body budgets (<= 55) & contract delta...\n");
    int maxPeak = 0;
    for (int v = 0; v < Config::VehicleCount; ++v) {
        const VehicleConfig& vc = Config::Vehicles[v];
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId("countryside"));
        PlayerInfo::UnlockVehicle(PlayerInfo::HashId(vc.id));

        Game game;
        game.SetCurrentStage(STAGE_COUNTRYSIDE);
        game.SetCurrentVehicle(v);
        game.StartRace();

        PlayerCar* car = game.GetCar();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        int peak = 0;
        for (int s = 0; s < 180; ++s) {
            if (car) car->Accelerate();
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            if (world) {
                int bc = world->GetBodyCount();
                if (bc > peak) peak = bc;
                if (!AllBodiesFinite(world)) {
                    ReportDiff(failures, "stability", vc.id, "non-finite Box2D body state");
                    break;
                }
            }
        }
        if (peak > maxPeak) maxPeak = peak;
        if (peak > 55) {
            snprintf(buf, sizeof(buf), "PSP body budget exceeded on countryside: peak=%d > 55", peak);
            ReportDiff(failures, "psp-budget", vc.id, buf);
        }
        // Check if 1:1 libgame vehicle body count + active terrain/bridge/collectible bodies could approach 55
        if (v < kContractVehicleCount) {
            int refBodies = kContractVehicles[v].stock.totalBodies;
            if (refBodies + 18 > 55) {
                snprintf(buf, sizeof(buf), "1:1 car bodies=%d + terrain/items (~18) = %d (tight vs PSP-1000 limit 55)",
                         refBodies, refBodies + 18);
                ReportPspNote(vc.id, buf);
            }
        }
    }

    for (int st = 0; st < Config::StageCount; ++st) {
        PlayerInfo::Reset();
        PlayerInfo::UnlockStage(PlayerInfo::HashId(Config::Stages[st].id));
        Game game;
        game.SetCurrentStage(st);
        game.SetCurrentVehicle(0);
        game.StartRace();
        b2World* world = game.GetPhysics() ? game.GetPhysics()->GetWorld() : NULL;
        int peak = 0;
        for (int s = 0; s < 180; ++s) {
            if (game.GetCar()) game.GetCar()->Accelerate();
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
            if (world && world->GetBodyCount() > peak) peak = world->GetBodyCount();
        }
        if (peak > 55) {
            snprintf(buf, sizeof(buf), "stage peak bodies=%d > 55", peak);
            ReportDiff(failures, "psp-stage", Config::Stages[st].id, buf);
        }
    }

    // [2/4] Zero-heap-allocation gameplay loop verification
    printf("[2/4] Checking zero-heap-allocation invariant across 3600 fixed steps...\n");
    {
        PlayerInfo::Reset();
        Game game;
        game.SetCurrentStage(STAGE_COUNTRYSIDE);
        game.SetCurrentVehicle(0);
        game.StartRace();
        for (int i = 0; i < 60; ++i) {
            if (game.GetCar()) game.GetCar()->Accelerate();
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
        }
        gRaceAllocCount.store(0, std::memory_order_relaxed);
        gRaceAllocBytes.store(0, std::memory_order_relaxed);
        gTrackAllocs = true;
        for (int i = 0; i < 3600; ++i) {
            if (game.GetCar()) game.GetCar()->Accelerate();
            game.UpdatePhysicsStep(FIXED_TIMESTEP);
        }
        gTrackAllocs = false;
        size_t cnt = gRaceAllocCount.load();
        if (cnt != 0) {
            snprintf(buf, sizeof(buf), "gameplay loop allocated %zu times (%zu bytes)", cnt, gRaceAllocBytes.load());
            ReportDiff(failures, "zero-alloc", "race-loop", buf);
        }
    }

    // [3/4] HCRS Save Format, CRC32 & MIPS alignment roundtrip (all 15 vehicles, 10 stages)
    printf("[3/4] Checking HCRS save format, CRC32, MIPS 4-byte alignment & roundtrip...\n");
    {
        if (PlayerInfo::CalculateCRC32("123456789", 9) != 0xCBF43926u) {
            ReportDiff(failures, "save", "crc32", "CRC32 test vector mismatch");
        }
        if (sizeof(SaveHeader) != 16 || sizeof(SavedStageEntry) != 12 || sizeof(SavePayload) != 1556) {
            ReportDiff(failures, "save", "structs", "SaveHeader/SavedStageEntry/SavePayload size mismatch");
        }
        const char* testBase = "test_save_parity_sandbox";
        CleanupSaveSandbox(testBase);
        PlayerInfo::Reset();
        PlayerInfo::SetCoins(123456789LL);
        for (int v = 0; v < Config::VehicleCount; ++v) {
            uint32_t vh = PlayerInfo::HashId(Config::Vehicles[v].id);
            PlayerInfo::UnlockVehicle(vh);
            for (int s = 0; s < 4; ++s) PlayerInfo::SetVehicleUpgrade(vh, s, v % 5 + 1);
        }
        for (int s = 0; s < Config::StageCount; ++s) {
            uint32_t sh = PlayerInfo::HashId(Config::Stages[s].id);
            PlayerInfo::UnlockStage(sh);
            PlayerInfo::SetStageRecord(sh, (s + 1) * 500);
            PlayerInfo::SetStageMilestoneLevelByHash(sh, s + 1);
        }
        PlayerInfo::SetShowHudPedals(false);
        if (!PlayerInfo::Save(testBase, true)) {
            ReportDiff(failures, "save", "io", "PlayerInfo::Save failed");
        } else {
            PlayerInfo::Reset();
            if (!PlayerInfo::Load(testBase) || PlayerInfo::GetCoins() != 123456789LL) {
                ReportDiff(failures, "save", "io", "PlayerInfo::Load roundtrip failed");
            } else {
                if (PlayerInfo::GetShowHudPedals() != false) {
                    ReportDiff(failures, "save", "flags", "SAVE_FLAG_HIDE_PEDALS did not persist");
                }
                for (int v = 0; v < Config::VehicleCount; ++v) {
                    uint32_t vh = PlayerInfo::HashId(Config::Vehicles[v].id);
                    if (!PlayerInfo::IsVehicleUnlocked(vh)) {
                        ReportDiff(failures, "save", Config::Vehicles[v].id, "vehicle unlock did not persist");
                    }
                }
                for (int s = 0; s < Config::StageCount; ++s) {
                    uint32_t sh = PlayerInfo::HashId(Config::Stages[s].id);
                    if (PlayerInfo::GetStageMilestoneLevelByHash(sh) != s + 1) {
                        ReportDiff(failures, "save", Config::Stages[s].id, "milestoneLevel did not persist in v2");
                    }
                }
            }
        }
        CleanupSaveSandbox(testBase);

        // HCRS v1 -> v2 auto-migration check (countryside bestDistance = 852 -> milestoneLevel = 4, goal = 1000m, reward = 17500)
        {
            uint8_t v1Buf[sizeof(SaveHeader) + sizeof(SavePayload)];
            SavePayload p1;
            memset(&p1, 0, sizeof(p1));
            p1.coins = 5000;
            p1.selectedVehicleIdHash = PlayerInfo::HashId("jeep");
            p1.selectedStageIdHash = PlayerInfo::HashId("countryside");
            p1.vehicleCount = 1;
            p1.vehicles[0].idHash = PlayerInfo::HashId("jeep");
            p1.vehicles[0].unlocked = 1;
            p1.stageCount = 1;
            p1.stages[0].idHash = PlayerInfo::HashId("countryside");
            p1.stages[0].unlocked = 1;
            p1.stages[0].bestDistance = 852;
            p1.stages[0].milestoneLevel = 0; // v1 reserved[0] = 0

            SaveHeader h1;
            h1.magic[0] = 'H'; h1.magic[1] = 'C'; h1.magic[2] = 'R'; h1.magic[3] = 'S';
            h1.version = 1;
            h1.flags = 0;
            h1.payloadSize = sizeof(SavePayload);
            h1.crc32 = PlayerInfo::CalculateCRC32(&p1, sizeof(SavePayload));
            memcpy(v1Buf, &h1, sizeof(h1));
            memcpy(v1Buf + sizeof(h1), &p1, sizeof(p1));

            PlayerInfo::Reset();
            if (!PlayerInfo::DeserializeFromBuffer(v1Buf, sizeof(v1Buf))) {
                ReportDiff(failures, "save-v1", "migrate", "DeserializeFromBuffer rejected valid HCRS v1 save");
            } else {
                int lvl = PlayerInfo::GetStageMilestoneLevel("countryside");
                const StageConfig* cs = Config::FindStageById("countryside");
                int goalDist = Config::GetGoalDistance(cs, lvl);
                int goalRew  = Config::GetGoalReward(cs, lvl);
                if (lvl != 4 || goalDist != 1000 || goalRew != 17500) {
                    snprintf(buf, sizeof(buf), "v1->v2 countryside(852m): lvl=%d goal=%d rew=%d (exp 4/1000/17500)",
                             lvl, goalDist, goalRew);
                    ReportDiff(failures, "save-v1", "countryside", buf);
                }
                if (!PlayerInfo::GetShowHudPedals()) {
                    ReportDiff(failures, "save-v1", "pedals", "v1 flags=0 should default pedals ON");
                }
                // Verify re-serialization emits version == 2
                uint8_t v2Buf[sizeof(SaveHeader) + sizeof(SavePayload)];
                size_t sz = PlayerInfo::SerializeToBuffer(v2Buf, sizeof(v2Buf));
                SaveHeader h2;
                memcpy(&h2, v2Buf, sizeof(h2));
                if (sz != sizeof(v2Buf) || h2.version != 2) {
                    ReportDiff(failures, "save-v1", "resave", "migrated save did not serialize as version 2");
                }
            }
        }

        // Milestone payout & early RETRY/GARAGE flush check (no double count, no lost coins, no repeat at 300m)
        {
            PlayerInfo::Reset();
            PlayerInfo::SetCoins(1000);
            PlayerInfo::UnlockStage(PlayerInfo::HashId("countryside"));
            PlayerInfo::SetStageMilestoneLevel("countryside", 0);

            Game g;
            g.SetCurrentStage(STAGE_COUNTRYSIDE);
            g.SetCurrentVehicle(0);
            g.StartRace();
            if (g.GetStageGoalDist() != 200 || g.GetStageGoalReward() != 5500) {
                snprintf(buf, sizeof(buf), "L1 countryside goal=%d rew=%d (exp 200/5500)",
                         g.GetStageGoalDist(), g.GetStageGoalReward());
                ReportDiff(failures, "milestone", "init", buf);
            }
            // Cross 200m and trigger Game Over before payout finishes
            g.SetMaxDistance(215.0f);
            g.UpdatePhysicsStep(FIXED_TIMESTEP);
            if (!g.IsStageGoalCompleted() || g.GetDistanceBonusPending() != 5500 ||
                PlayerInfo::GetStageMilestoneLevel("countryside") != 1) {
                snprintf(buf, sizeof(buf), "after 215m: done=%d pending=%d savedLvl=%d",
                         (int)g.IsStageGoalCompleted(), g.GetDistanceBonusPending(),
                         PlayerInfo::GetStageMilestoneLevel("countryside"));
                ReportDiff(failures, "milestone", "trigger", buf);
            }
            // Simulate Driver Down -> Game Over, partial tick, then early Flush/Commit (RETRY/GARAGE)
            g.OnDriverDown();
            g.UpdateGameOverBonusTick(1.0f + 0.083334f * 3.0f); // pays 3 x 500 = 1500
            if (g.GetDistanceBonusPaid() != 1500 || g.GetDistanceBonusPending() != 4000) {
                snprintf(buf, sizeof(buf), "after 3 ticks: paid=%d pending=%d (exp 1500/4000)",
                         g.GetDistanceBonusPaid(), g.GetDistanceBonusPending());
                ReportDiff(failures, "milestone", "tick", buf);
            }
            g.FlushPendingDistanceBonus();
            g.CommitRaceResults(false);
            g.FlushPendingDistanceBonus(); // idempotent check
            if (g.GetDistanceBonusPending() != 0 || g.GetDistanceBonusPaid() != 5500 ||
                g.GetRaceDistanceBonusCoins() != 5500 || PlayerInfo::GetCoins() != 6500LL) {
                snprintf(buf, sizeof(buf), "after flush: pending=%d paid=%d raceDist=%d wallet=%lld (exp 0/5500/5500/6500)",
                         g.GetDistanceBonusPending(), g.GetDistanceBonusPaid(),
                         g.GetRaceDistanceBonusCoins(), (long long)PlayerInfo::GetCoins());
                ReportDiff(failures, "milestone", "flush", buf);
            }

            // Second run reaching 300m must NOT complete L2 (goal is 400m!)
            Game g2;
            g2.SetCurrentStage(STAGE_COUNTRYSIDE);
            g2.SetCurrentVehicle(0);
            g2.StartRace();
            g2.SetMaxDistance(300.0f);
            g2.UpdatePhysicsStep(FIXED_TIMESTEP);
            if (g2.GetStageGoalDist() != 400 || g2.IsStageGoalCompleted() || g2.GetDistanceBonusPending() != 0) {
                snprintf(buf, sizeof(buf), "2nd run 300m: goal=%d done=%d pending=%d (exp 400/0/0)",
                         g2.GetStageGoalDist(), (int)g2.IsStageGoalCompleted(), g2.GetDistanceBonusPending());
                ReportDiff(failures, "milestone", "norepeat", buf);
            }
        }
    }

    // [4/4] Audio pause/volume isolation & particle pool emission
    printf("[4/4] Checking AudioEngine pause/volume & ParticleSystem pool...\n");
    {
        AudioEngine::Init();
        AudioEngine::SetMusicVolume(0.35f);
        AudioEngine::SetSFXVolume(0.85f);
        if (!Near(AudioEngine::GetMusicVolume(), 0.35f, 1e-4f) ||
            !Near(AudioEngine::GetSFXVolume(), 0.85f, 1e-4f)) {
            ReportDiff(failures, "audio", "volume", "music/sfx volume separation failed");
        }
        AudioEngine::PauseAll();
        if (!AudioEngine::IsPaused()) ReportDiff(failures, "audio", "pause", "PauseAll did not set paused");
        AudioEngine::ResumeAll();
        if (AudioEngine::IsPaused()) ReportDiff(failures, "audio", "pause", "ResumeAll did not clear paused");
        AudioEngine::Shutdown();

        ParticleSystem::Init();
        ParticleSystem::Reset();
        ParticleSystem::EmitContinuousDieselSmoke(0.0f, 0.0f, 5.0f, 0.0f, true, FIXED_TIMESTEP);
        ParticleSystem::EmitScrewFingerExhaust(0.0f, 0.0f, 5.0f, 0.0f, 0.5f, 5, true, FIXED_TIMESTEP);
        ParticleSystem::Update(FIXED_TIMESTEP, -10.0f);
        ParticleSystem::Shutdown();
    }

    printf("\nPlatform & infrastructure parity complete (maxPeakBodies=%d). Failures: %d\n", maxPeak, failures);
    return (failures == 0) ? 0 : 1;
}
