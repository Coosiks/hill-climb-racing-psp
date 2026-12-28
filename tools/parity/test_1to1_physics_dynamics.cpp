#include <stdio.h>
#include <math.h>
#include <string.h>
#include <vector>
#include <Box2D/Box2D.h>
#include "core/Config.h"
#include "core/GameConstants.h"
#include "physics/PhysicsWorld.h"
#include "physics/Terrain.h"
#include "physics/PlayerCar.h"
#include "audio/AudioEngine.h"
#include "tools/parity/parity_common.h"

using namespace ParityTest;

static b2WheelJoint* MatchWheelJointByPos(const char* vid, b2WheelJoint* const* got, int count, b2Vec2 chPos, const ContractWheelSpec& rw) {
    (void)vid;
    b2WheelJoint* best = NULL;
    float bestD = 1e9f;
    for (int i = 0; i < count; ++i) {
        b2Vec2 rel = got[i]->GetBodyB()->GetPosition() - chPos;
        float d = fabsf(rel.x - rw.relX) + fabsf(rel.y - rw.relY);
        if (d < bestD) { bestD = d; best = got[i]; }
    }
    return (bestD <= 0.10f) ? best : NULL;
}

static void CheckStageHeightfieldsAndMechanics(int& failures) {
    char buf[256];
    std::vector<float> vals(4001);

    for (int i = 0; i < kContractStageCount; ++i) {
        const ContractStage& rs = kContractStages[i];
        b2World world(b2Vec2(0.0f, rs.gravity));
        StageType st = StageIdToType(rs.id);
        Terrain terrain(&world, st);

        for (int k = 0; k <= 4000; ++k) {
            vals[k] = terrain.GetRawHeightAtX(k * 0.5f);
        }
        float maxErr = 0.0f;
        float worstX = 0.0f, worstGot = 0.0f, worstRef = 0.0f;
        for (int cp = 0; cp < 41; ++cp) {
            float x = cp * 50.0f;
            float g = vals[cp * 100];
            float r = rs.heightCheckpoints41[cp];
            float e = fabsf(g - r);
            if (e > maxErr) { maxErr = e; worstX = x; worstGot = g; worstRef = r; }
        }
        if (maxErr > 0.002f) {
            snprintf(buf, sizeof(buf),
                     "heightCheckpoints maxErr=%.4fm at x=%.0fm (port=%.4f vs libgame=%.4f)",
                     maxErr, worstX, worstGot, worstRef);
            ReportDiff(failures, "terrainGeo", rs.id, buf);
        }

        if ((terrain.HasCeiling() ? 1 : 0) != rs.hasCeiling) {
            snprintf(buf, sizeof(buf), "HasCeiling port=%d vs libgame=%d", terrain.HasCeiling() ? 1 : 0, rs.hasCeiling);
            ReportDiff(failures, "ceiling", rs.id, buf);
        }
        if (rs.hasCeiling) {
            float maxCeilErr = 0.0f;
            float cwX = 0.0f, cwGot = 0.0f, cwRef = 0.0f;
            for (int cp = 0; cp < 41; ++cp) {
                float x = cp * 50.0f;
                // libgame Stage::slot[68] returns ceiling clearance above floor
                float clearance = terrain.GetCeilingHeightAtX(x) - terrain.GetRawHeightAtX(x);
                float r = rs.ceilCheckpoints41[cp];
                float e = fabsf(clearance - r);
                if (e > maxCeilErr) { maxCeilErr = e; cwX = x; cwGot = clearance; cwRef = r; }
            }
            if (maxCeilErr > 0.005f) {
                snprintf(buf, sizeof(buf),
                         "ceilClearance maxErr=%.4fm at x=%.0fm (port=%.4f vs libgame=%.4f)",
                         maxCeilErr, cwX, cwGot, cwRef);
                ReportDiff(failures, "ceilingGeo", rs.id, buf);
            }
        }

        // MudPool test: mud zones present past x=15m
        if (rs.hasMudPools) {
            terrain.Update(25.0f);
            bool anyMud = false;
            // Exact libgame_x86.so @ 0x6daa0 (0x42dc0000): first Pit starts at 110.0f (width 15..25m)
            for (float x = 105.0f; x < 140.0f; x += 0.5f) {
                if (terrain.IsInMudZone(x)) { anyMud = true; break; }
            }
            if (!anyMud) ReportDiff(failures, "mudpool", rs.id, "IsInMudZone returned false across 105..140m");
        }

        // Bridge test on bridge-enabled stages
        if (rs.hasBridges) {
            for (float px = 30.0f; px <= 600.0f; px += 30.0f) {
                terrain.Update(px);
                if (terrain.GetActiveBridgeCount() > 0) break;
            }
            if (terrain.GetActiveBridgeCount() == 0) {
                ReportDiff(failures, "bridges", rs.id, "no suspension bridge spawned in 0..600m");
            }
        }
    }
}

static void CheckMotorAirPitchAndSuspension(int& failures, const ContractVehicle& rv,
                                            const VehicleConfig& vc, const ContractVehicleState& ref,
                                            const char* tierName, int l0, int l1, int l2, int l3) {
    char buf[256];

    // 1. Motor speeds & torques (Gas & Brake)
    {
        b2World world(b2Vec2(0.0f, -10.0f));
        PlayerCar car(&world, b2Vec2(0.0f, 5.0f), l0, l1, l2, l3, &vc);
        b2WheelJoint* wjoints[16];
        int wCount = 0;
        for (b2Joint* j = world.GetJointList(); j; j = j->GetNext()) {
            if (j->GetType() == e_wheelJoint && wCount < 16) wjoints[wCount++] = (b2WheelJoint*)j;
        }
        b2Vec2 chPos = car.GetChassisBody()->GetPosition();

        // Match wheel joints at spawn before falling under gravity
        b2Vec2 chPosSpawn = car.GetChassisBody()->GetPosition();
        b2WheelJoint* gasMatch[8] = { NULL };
        for (int m = 0; m < ref.gasMotorCount; ++m) {
            const ContractWheelSpec* rws = NULL;
            for (int wi = 0; wi < ref.wheelCount; ++wi) {
                if (ref.wheels[wi].jointIdx == ref.gasMotors[m].jointIdx) { rws = &ref.wheels[wi]; break; }
            }
            if (rws) gasMatch[m] = MatchWheelJointByPos(rv.id, wjoints, wCount, chPosSpawn, *rws);
        }
        b2WheelJoint* brkMatch[8] = { NULL };
        for (int m = 0; m < ref.brakeMotorCount; ++m) {
            const ContractWheelSpec* rws = NULL;
            for (int wi = 0; wi < ref.wheelCount; ++wi) {
                if (ref.wheels[wi].jointIdx == ref.brakeMotors[m].jointIdx) { rws = &ref.wheels[wi]; break; }
            }
            if (rws) brkMatch[m] = MatchWheelJointByPos(rv.id, wjoints, wCount, chPosSpawn, *rws);
        }

        // Advance >= 25 airborne frames so air-control activates (OneWheeler >20f, others >5f)
        for (int f = 0; f < 30; ++f) {
            car.Idle();
            car.Update(FIXED_TIMESTEP);
            world.Step(FIXED_TIMESTEP, 8, 3);
        }

        // Test Accelerate() + Update()
        car.GetChassisBody()->SetAngularVelocity(0.0f);
        car.GetChassisBody()->SetLinearVelocity(b2Vec2(0.0f, 0.0f));
        car.Accelerate();
        car.Update(FIXED_TIMESTEP);
        float airTorque = car.GetAirPitchTorque();
        float expGasAir = ref.airPitchGas;
        if (fabsf(expGasAir) > 0.05f && !Near(airTorque, expGasAir, fmaxf(0.25f, fabsf(expGasAir) * 0.10f))) {
            snprintf(buf, sizeof(buf), "%s.airPitchGas port=%.3f vs libgame=%.3f", tierName, airTorque, expGasAir);
            ReportDiff(failures, "airPitch", rv.id, buf);
        }
        for (int m = 0; m < ref.gasMotorCount; ++m) {
            const ContractMotorCmd& rm = ref.gasMotors[m];
            b2WheelJoint* gj = gasMatch[m];
            if (!gj) continue;
            if (!Near(gj->GetMotorSpeed(), rm.motorSpeed, 0.20f)) {
                snprintf(buf, sizeof(buf), "%s.gasMotor[%d].speed port=%.3f vs libgame=%.3f", tierName, m, gj->GetMotorSpeed(), rm.motorSpeed);
                ReportDiff(failures, "motorSpeed", rv.id, buf);
            }
            if (!Near(gj->GetMaxMotorTorque(), rm.maxMotorTorque, fmaxf(0.05f, rm.maxMotorTorque * 0.05f))) {
                snprintf(buf, sizeof(buf), "%s.gasMotor[%d].torque port=%.3f vs libgame=%.3f", tierName, m, gj->GetMaxMotorTorque(), rm.maxMotorTorque);
                ReportDiff(failures, "motorTorque", rv.id, buf);
            }
        }
        world.Step(FIXED_TIMESTEP, 8, 3);

        // Test Decelerate() + Update() on a clean airborne instance so RallyBoost from Accelerate() does not bleed over
        {
            b2World brkWorld(b2Vec2(0.0f, 0.0f));
            PlayerCar brkCar(&brkWorld, b2Vec2(0.0f, 5.0f), l0, l1, l2, l3, &vc);
            b2WheelJoint* brkWjoints[16] = {};
            int brkWcount = 0;
            for (b2Joint* j = brkWorld.GetJointList(); j; j = j->GetNext()) {
                if (j->GetType() == e_wheelJoint && brkWcount < 16) {
                    brkWjoints[brkWcount++] = (b2WheelJoint*)j;
                }
            }
            b2Vec2 brkChPosSpawn = brkCar.GetChassisBody()->GetPosition();
            b2WheelJoint* brkMatch2[16] = {};
            for (int m = 0; m < ref.brakeMotorCount; ++m) {
                const ContractWheelSpec* rws = NULL;
                for (int wi = 0; wi < ref.wheelCount; ++wi) {
                    if (ref.wheels[wi].jointIdx == ref.brakeMotors[m].jointIdx) { rws = &ref.wheels[wi]; break; }
                }
                if (rws) brkMatch2[m] = MatchWheelJointByPos(rv.id, brkWjoints, brkWcount, brkChPosSpawn, *rws);
            }
            for (int f = 0; f < 30; ++f) {
                brkCar.Idle();
                brkCar.Update(FIXED_TIMESTEP);
                brkWorld.Step(FIXED_TIMESTEP, 8, 3);
            }
            brkCar.GetChassisBody()->SetAngularVelocity(0.0f);
            brkCar.GetChassisBody()->SetLinearVelocity(b2Vec2(0.0f, 0.0f));
            brkCar.Decelerate();
            brkCar.Update(FIXED_TIMESTEP);
            float airBrk = brkCar.GetAirPitchTorque();
            float expBrkAir = ref.airPitchBrake;
            if (fabsf(expBrkAir) > 0.05f && !Near(airBrk, expBrkAir, fmaxf(0.25f, fabsf(expBrkAir) * 0.10f))) {
                snprintf(buf, sizeof(buf), "%s.airPitchBrake port=%.3f vs libgame=%.3f", tierName, airBrk, expBrkAir);
                ReportDiff(failures, "airPitch", rv.id, buf);
            }
            for (int m = 0; m < ref.brakeMotorCount; ++m) {
                const ContractMotorCmd& rm = ref.brakeMotors[m];
                b2WheelJoint* gj = brkMatch2[m];
                if (!gj) continue;
                if (!Near(gj->GetMotorSpeed(), rm.motorSpeed, 0.20f)) {
                    snprintf(buf, sizeof(buf), "%s.brkMotor[%d].speed port=%.3f vs libgame=%.3f", tierName, m, gj->GetMotorSpeed(), rm.motorSpeed);
                    ReportDiff(failures, "motorSpeed", rv.id, buf);
                }
                if (!Near(gj->GetMaxMotorTorque(), rm.maxMotorTorque, fmaxf(0.05f, rm.maxMotorTorque * 0.05f))) {
                    snprintf(buf, sizeof(buf), "%s.brkMotor[%d].torque port=%.3f vs libgame=%.3f", tierName, m, gj->GetMaxMotorTorque(), rm.maxMotorTorque);
                    ReportDiff(failures, "motorTorque", rv.id, buf);
                }
            }
            (void)brkMatch;
        }
    }

    // 2. Coasting & acceleration on flat ground + spawn clearance (no sky-launch, moves forward)
    if (strcmp(tierName, "stock") == 0) {
        b2World world(b2Vec2(0.0f, -10.0f));
        MakeFlatGround(&world, 0.0f, 1.0f);
        float rearR = (vc.rear_wheel_radius > 0.0f) ? vc.rear_wheel_radius : vc.wheel_radius;
        float frontR = (vc.front_wheel_radius > 0.0f) ? vc.front_wheel_radius : vc.wheel_radius;
        float minWheelY = fminf(vc.rear_wheel_offset[1] - rearR, vc.front_wheel_offset[1] - frontR);
        float startY = -minWheelY + 0.10f;
        PlayerCar car(&world, b2Vec2(0.0f, startY), l0, l1, l2, l3, &vc);

        // Settle cleanly without extreme vertical launch
        float maxY = startY;
        for (int s = 0; s < 60; ++s) {
            car.Idle();
            car.Update(FIXED_TIMESTEP);
            world.Step(FIXED_TIMESTEP, 8, 3);
            if (car.GetPosition().y > maxY) maxY = car.GetPosition().y;
        }
        if (maxY > startY + 0.8f) {
            snprintf(buf, sizeof(buf), "spawn sky-launch detected: startY=%.2f maxY=%.2f", startY, maxY);
            ReportDiff(failures, "spawn", rv.id, buf);
        }

        // Accelerate 120 frames across ALL vehicles (match Game.cpp order: Step -> Update!)
        float maxAbsAng = 0.0f;
        float maxAbsAngVel = 0.0f;
        for (int s = 0; s < 120; ++s) {
            car.Accelerate();
            world.Step(FIXED_TIMESTEP, 8, 3);
            car.Update(FIXED_TIMESTEP);
            float aa = fabsf(car.GetChassisBody()->GetAngle());
            float aw = fabsf(car.GetChassisBody()->GetAngularVelocity());
            if (aa > maxAbsAng) maxAbsAng = aa;
            if (aw > maxAbsAngVel) maxAbsAngVel = aw;
        }
        if (strcmp(rv.id, "minibike") == 0) {
            if (maxAbsAngVel > 1.501f) {
                snprintf(buf, sizeof(buf), "minibike angVel clamp failed: maxAbsAngVel=%.3f", maxAbsAngVel);
                ReportDiff(failures, "stability", rv.id, buf);
            }
            if (maxAbsAng > 1.95f) {
                snprintf(buf, sizeof(buf), "minibike flipped upside-down under blind 2s gas: maxAbsAng=%.3f rad", maxAbsAng);
                ReportDiff(failures, "stability", rv.id, buf);
            }
        }
        float vGas = car.GetChassisBody()->GetLinearVelocity().x;
        if (vGas <= 1.0f) {
            snprintf(buf, sizeof(buf), "forward acceleration weak: vx=%.3f", vGas);
            ReportDiff(failures, "drive", rv.id, buf);
        }

        // Coast 120 frames (Idle must glide smoothly; pitch-down suspension recovery can add <=0.35 m/s linear transfer)
        for (int s = 0; s < 120; ++s) {
            car.Idle();
            world.Step(FIXED_TIMESTEP, 8, 3);
            car.Update(FIXED_TIMESTEP);
        }
        float vCoast = car.GetChassisBody()->GetLinearVelocity().x;
        // OneWheeler is a Segway-style self-balancing unicycle: on Idle its gyro pulls tilt->0° and actively brakes the wheel.
        if (strcmp(rv.id, "minibike") != 0 && strcmp(rv.id, "onewheeler") != 0 &&
            (vCoast < 0.25f * vGas || vCoast > vGas + 0.35f)) {
            snprintf(buf, sizeof(buf), "coasting anomaly: vGas=%.3f -> vCoast=%.3f", vGas, vCoast);
            ReportDiff(failures, "coast", rv.id, buf);
        }
    }
}

static void CheckGaugesAndBoost(int& failures, const ContractVehicle& rv,
                                const VehicleConfig& vc, const char* tierName,
                                int l0, int l1, int l2, int l3) {
    char buf[256];
    b2World world(b2Vec2(0.0f, -10.0f));
    b2BodyDef gbd;
    b2Body* ground = world.CreateBody(&gbd);
    b2EdgeShape edge;
    edge.Set(b2Vec2(-200.0f, 0.0f), b2Vec2(2000.0f, 0.0f));
    b2FixtureDef gfd;
    gfd.shape = &edge;
    gfd.friction = 0.8f;
    ground->CreateFixture(&gfd);

    PlayerCar car(&world, b2Vec2(0.0f, 2.5f), l0, l1, l2, l3, &vc);
    for (int f = 0; f < 30; ++f) {
        car.Idle();
        car.Update(FIXED_TIMESTEP);
        world.Step(FIXED_TIMESTEP, 8, 3);
    }
    float rpmIdle = car.GetHUDRPM();
    float boostIdle = car.GetBoostGauge();
    if (rpmIdle < 0.0f || rpmIdle > 0.35f) {
        snprintf(buf, sizeof(buf), "%s.idleRPM=%.3f out of [0, 0.35]", tierName, rpmIdle);
        ReportDiff(failures, "gauge", rv.id, buf);
    }
    if (boostIdle < 0.0f || boostIdle > 0.05f) {
        snprintf(buf, sizeof(buf), "%s.idleBoost=%.3f out of [0, 0.05]", tierName, boostIdle);
        ReportDiff(failures, "gauge", rv.id, buf);
    }

    for (int f = 0; f < 180; ++f) {
        car.Accelerate();
        car.Update(FIXED_TIMESTEP);
        world.Step(FIXED_TIMESTEP, 8, 3);
    }
    float rpmGas = car.GetHUDRPM();
    float boostGas = car.GetBoostGauge();
    if (rpmGas <= rpmIdle + 0.02f || rpmGas > 1.001f) {
        snprintf(buf, sizeof(buf), "%s.gasRPM=%.3f did not rise cleanly above idle=%.3f", tierName, rpmGas, rpmIdle);
        ReportDiff(failures, "gauge", rv.id, buf);
    }
    if (strcmp(rv.id, "onewheeler") == 0) {
        if (boostGas > 0.001f) {
            snprintf(buf, sizeof(buf), "%s.onewheeler boostGauge=%.3f expected 0", tierName, boostGas);
            ReportDiff(failures, "gauge", rv.id, buf);
        }
    } else if (boostGas <= 0.01f || boostGas > 1.001f) {
        snprintf(buf, sizeof(buf), "%s.gasBoost=%.3f out of (0.01, 1.0]", tierName, boostGas);
        ReportDiff(failures, "gauge", rv.id, buf);
    }

    // ScrewFinger 1:1 vt[18] RPM formula: (4.125 * clamp(mHudRPM, 0, 100) - 3.0) * (23/270)
    if (strcmp(rv.id, "screwfinger") == 0) {
        if (rpmIdle < 0.05f || rpmIdle > 0.16f) {
            snprintf(buf, sizeof(buf), "%s.screwfinger idleRPM=%.3f expected ~0.096", tierName, rpmIdle);
            ReportDiff(failures, "gauge", rv.id, buf);
        }
        float minGasRpm = (strcmp(tierName, "max") == 0) ? 0.90f : 0.45f;
        if (rpmGas < minGasRpm) {
            snprintf(buf, sizeof(buf), "%s.screwfinger gasRPM=%.3f expected >= %.2f", tierName, rpmGas, minGasRpm);
            ReportDiff(failures, "gauge", rv.id, buf);
        }
    }

    // HippieVan BOOST (slot 2) automatic periodic activation check: 1.04x (L1) -> 1.40x (L10)
    if (strcmp(rv.id, "hippievan") == 0) {
        bool sawBoost = false;
        float maxMult = 1.0f;
        for (int f = 0; f < 960; ++f) { // up to 16s @ 60Hz (cooldown = 10..15s)
            car.Accelerate();
            car.Update(FIXED_TIMESTEP);
            world.Step(FIXED_TIMESTEP, 8, 3);
            if (car.IsHippieBoostActive()) {
                sawBoost = true;
                if (car.GetHippieBoostMult() > maxMult) maxMult = car.GetHippieBoostMult();
            }
        }
        float expMult = (strcmp(tierName, "max") == 0) ? 1.40f : 1.04f;
        if (!sawBoost || !Near(maxMult, expMult, 0.005f)) {
            snprintf(buf, sizeof(buf), "%s.hippieBoost active=%d mult=%.3f expected=%.3f",
                     tierName, (int)sawBoost, maxMult, expMult);
            ReportDiff(failures, "hippieBoost", rv.id, buf);
        }
    }
}

int main() {
    printf("=================================================================\n");
    printf("  1:1 Parity Test: Stages, Motor Curves, AirPitch & Dynamics     \n");
    printf("=================================================================\n\n");

    if (!Config::LoadAll("")) {
        fprintf(stderr, "FATAL: Config::LoadAll failed\n");
        return 1;
    }

    int failures = 0;
    printf("[1/3] Checking all %d stages heightfield hashes, ceilings, mud & bridges...\n", kContractStageCount);
    CheckStageHeightfieldsAndMechanics(failures);

    printf("[2/3] Checking all %d vehicles gas/brake motors, air pitch & driving dynamics (stock & max)...\n", kContractVehicleCount);
    for (int i = 0; i < kContractVehicleCount; ++i) {
        const ContractVehicle& rv = kContractVehicles[i];
        const VehicleConfig* vc = FindVehicleById(rv.id);
        if (!vc) continue;
        CheckMotorAirPitchAndSuspension(failures, rv, *vc, rv.stock, "stock", 0, 0, 0, 0);
        int m0 = Config::GetVehicleMaxUpgradeLevel(vc, 0);
        int m1 = Config::GetVehicleMaxUpgradeLevel(vc, 1);
        int m2 = Config::GetVehicleMaxUpgradeLevel(vc, 2);
        int m3 = Config::GetVehicleMaxUpgradeLevel(vc, 3);
        CheckMotorAirPitchAndSuspension(failures, rv, *vc, rv.max, "max", m0, m1, m2, m3);
    }

    printf("[3/3] Checking all %d vehicles RPM/Boost gauges, exhaust, audio & HippieVan BOOST (stock & max)...\n", kContractVehicleCount);
    for (int i = 0; i < kContractVehicleCount; ++i) {
        const ContractVehicle& rv = kContractVehicles[i];
        const VehicleConfig* vc = FindVehicleById(rv.id);
        if (!vc) continue;
        CheckGaugesAndBoost(failures, rv, *vc, "stock", 1, 1, 1, 1);
        int m0 = Config::GetVehicleMaxUpgradeLevel(vc, 0);
        int m1 = Config::GetVehicleMaxUpgradeLevel(vc, 1);
        int m2 = Config::GetVehicleMaxUpgradeLevel(vc, 2);
        int m3 = Config::GetVehicleMaxUpgradeLevel(vc, 3);
        CheckGaugesAndBoost(failures, rv, *vc, "max", m0, m1, m2, m3);

        // Verify exhaust position validity on all exhaust-emitting vehicles
        if (strcmp(rv.id, "tractor") == 0 || strcmp(rv.id, "hippievan") == 0 ||
            strcmp(rv.id, "touristbus") == 0 || strcmp(rv.id, "dieseltruck") == 0 ||
            strcmp(rv.id, "truck") == 0 || strcmp(rv.id, "screwfinger") == 0 ||
            strcmp(rv.id, "minibike") == 0 || strcmp(rv.id, "dragster") == 0) {
            b2World ew(b2Vec2(0.0f, -10.0f));
            PlayerCar ecar(&ew, b2Vec2(0.0f, 3.0f), 1, 1, 1, 1, vc);
            b2Vec2 exPos;
            if (!ecar.GetExhaustWorldPos(&exPos) || isnan(exPos.x) || isnan(exPos.y)) {
                ReportDiff(failures, "exhaust", rv.id, "GetExhaustWorldPos failed");
            }
        }
        // Verify dual engine audio pitch clamps stay sane in [0.37, 2.0]
        AudioEngine::LoadVehicleEngine(rv.id);
        AudioEngine::UpdateDualEngineSound(rv.id, 0.0f, 0.0f, true, 0.1f);
        float pLow = AudioEngine::GetTargetPitch();
        AudioEngine::UpdateDualEngineSound(rv.id, 1.0f, 1.0f, true, 0.1f);
        float pHi = AudioEngine::GetTargetPitch();
        if (pLow < 0.37f || pHi > 2.01f || pHi < pLow) {
            char abuf[128];
            snprintf(abuf, sizeof(abuf), "audio pitch range anomaly: low=%.3f high=%.3f", pLow, pHi);
            ReportDiff(failures, "audio", rv.id, abuf);
        }
    }

    printf("\nPhysics & dynamics parity complete. Total diffs: %d\n", failures);
    return (failures == 0) ? 0 : 1;
}
