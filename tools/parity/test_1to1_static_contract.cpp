#include <stdio.h>
#include <math.h>
#include <string.h>
#include <Box2D/Box2D.h>
#include "core/Config.h"
#include "core/GameConstants.h"
#include "physics/PlayerCar.h"
#include "tools/parity/parity_common.h"

using namespace ParityTest;

static void CheckVehicleState(int& failures, const char* vid, const char* tierName,
                              const VehicleConfig& vc, const ContractVehicleState& ref,
                              int l0, int l1, int l2, int l3) {
    b2World world(b2Vec2(0.0f, -10.0f));
    PlayerCar car(&world, b2Vec2(0.0f, 5.0f), l0, l1, l2, l3, &vc);
    b2Body* ch = car.GetChassisBody();
    char buf[256];

    if (!ch || !ch->GetFixtureList()) {
        ReportDiff(failures, tierName, vid, "missing chassis or fixture");
        return;
    }

    // 1. Body & joint counts vs libgame.so (only tractor & ambulance have intentional PSP-1000 structural waivers)
    int gotBodies = world.GetBodyCount();
    int gotJoints = world.GetJointCount();
    bool isStock = (strcmp(tierName, "stock") == 0);
    if (strcmp(vid, "tractor") == 0) {
        if (isStock) ReportPspNote(vid, "16-node Box2D caterpillar chain simplified to 2 wheels (PSP CPU & <=55 body cap: 6 vs 22 bodies, 7 vs 39 joints)");
        if (gotBodies != 6) { snprintf(buf, sizeof(buf), "totalBodies port=%d expected=6", gotBodies); ReportDiff(failures, tierName, vid, buf); }
        if (gotJoints != 7) { snprintf(buf, sizeof(buf), "totalJoints port=%d expected=7", gotJoints); ReportDiff(failures, tierName, vid, buf); }
    } else if (strcmp(vid, "dragster") == 0) {
        if (isStock) ReportPspNote(vid, "16-node soft-body rear tire ring simplified to solid wheel (PSP CPU & <=55 body cap: 6 vs 22 bodies, 7 vs 39 joints)");
        if (gotBodies != 6) { snprintf(buf, sizeof(buf), "totalBodies port=%d expected=6", gotBodies); ReportDiff(failures, tierName, vid, buf); }
        if (gotJoints != 7) { snprintf(buf, sizeof(buf), "totalJoints port=%d expected=7", gotJoints); ReportDiff(failures, tierName, vid, buf); }
    } else if (strcmp(vid, "ambulance") == 0) {
        if (isStock) ReportPspNote(vid, "5-body patient (+7 joints) pre-allocated inactive at spawn for 0-alloc mid-race guarantee (17 vs 12 bodies, 20 vs 13 joints)");
        if (gotBodies != ref.totalBodies + 5) { snprintf(buf, sizeof(buf), "totalBodies port=%d expected=%d", gotBodies, ref.totalBodies + 5); ReportDiff(failures, tierName, vid, buf); }
        if (gotJoints != ref.totalJoints + 7) { snprintf(buf, sizeof(buf), "totalJoints port=%d expected=%d", gotJoints, ref.totalJoints + 7); ReportDiff(failures, tierName, vid, buf); }
    } else {
        if (gotBodies != ref.totalBodies) {
            snprintf(buf, sizeof(buf), "totalBodies port=%d vs libgame=%d", gotBodies, ref.totalBodies);
            ReportDiff(failures, tierName, vid, buf);
        }
        if (gotJoints != ref.totalJoints) {
            snprintf(buf, sizeof(buf), "totalJoints port=%d vs libgame=%d", gotJoints, ref.totalJoints);
            ReportDiff(failures, tierName, vid, buf);
        }
    }

    // 2. Fuel multiplier
    float gotFuel = car.GetFuelConsumptionMultiplier();
    if (!Near(gotFuel, ref.fuelMultiplier, 0.005f)) {
        snprintf(buf, sizeof(buf), "fuelMultiplier port=%.4f vs libgame=%.4f", gotFuel, ref.fuelMultiplier);
        ReportDiff(failures, tierName, vid, buf);
    }

    // 3. Chassis damping, bullet, polygon, fixture, massData
    if (!Near(ch->GetLinearDamping(), ref.linearDamping, 0.001f)) {
        snprintf(buf, sizeof(buf), "linearDamping port=%.4f vs libgame=%.4f", ch->GetLinearDamping(), ref.linearDamping);
        ReportDiff(failures, tierName, vid, buf);
    }
    if (!Near(ch->GetAngularDamping(), ref.angularDamping, 0.001f)) {
        snprintf(buf, sizeof(buf), "angularDamping port=%.4f vs libgame=%.4f", ch->GetAngularDamping(), ref.angularDamping);
        ReportDiff(failures, tierName, vid, buf);
    }
    if ((ch->IsBullet() ? 1 : 0) != ref.bullet) {
        snprintf(buf, sizeof(buf), "bullet port=%d vs libgame=%d", ch->IsBullet() ? 1 : 0, ref.bullet);
        ReportDiff(failures, tierName, vid, buf);
    }

    const b2Fixture* cfix = ch->GetFixtureList();
    // Pick polygon fixture matching chassis (or first polygon fixture)
    for (const b2Fixture* f = ch->GetFixtureList(); f; f = f->GetNext()) {
        if (f->GetType() == b2Shape::e_polygon) { cfix = f; break; }
    }
    if (!Near(cfix->GetDensity(), ref.chassisDensity, 0.002f)) {
        snprintf(buf, sizeof(buf), "chassisDensity port=%.4f vs libgame=%.4f", cfix->GetDensity(), ref.chassisDensity);
        ReportDiff(failures, tierName, vid, buf);
    }
    if (!Near(cfix->GetFriction(), ref.chassisFriction, 0.002f)) {
        snprintf(buf, sizeof(buf), "chassisFriction port=%.4f vs libgame=%.4f", cfix->GetFriction(), ref.chassisFriction);
        ReportDiff(failures, tierName, vid, buf);
    }
    if (!Near(cfix->GetRestitution(), ref.chassisRestitution, 0.002f)) {
        snprintf(buf, sizeof(buf), "chassisRestitution port=%.4f vs libgame=%.4f", cfix->GetRestitution(), ref.chassisRestitution);
        ReportDiff(failures, tierName, vid, buf);
    }

    if (cfix->GetType() == b2Shape::e_polygon) {
        const b2PolygonShape* poly = (const b2PolygonShape*)cfix->GetShape();
        if (poly->GetVertexCount() != ref.chassisVertCount) {
            snprintf(buf, sizeof(buf), "chassisVertCount port=%d vs libgame=%d", poly->GetVertexCount(), ref.chassisVertCount);
            ReportDiff(failures, tierName, vid, buf);
        } else {
            // Compare cyclic rotation equivalence of CCW convex polygon
            int n = ref.chassisVertCount;
            bool polyMatch = false;
            for (int shift = 0; shift < n && !polyMatch; ++shift) {
                bool ok = true;
                for (int v = 0; v < n; ++v) {
                    b2Vec2 gv = poly->GetVertex((v + shift) % n);
                    if (!Near(gv.x, ref.chassisVerts[v][0], 0.003f) || !Near(gv.y, ref.chassisVerts[v][1], 0.003f)) {
                        ok = false; break;
                    }
                }
                if (ok) polyMatch = true;
            }
            if (!polyMatch) {
                b2Vec2 gv0 = poly->GetVertex(0);
                snprintf(buf, sizeof(buf), "chassisVerts mismatch (v0 port=(%.4f,%.4f) vs libgame=(%.4f,%.4f))",
                         gv0.x, gv0.y, ref.chassisVerts[0][0], ref.chassisVerts[0][1]);
                ReportDiff(failures, tierName, vid, buf);
            }
        }
    }

    b2MassData md;
    ch->GetMassData(&md);
    if (!Near(md.mass, ref.chassisMass, 0.01f)) {
        snprintf(buf, sizeof(buf), "chassisMass port=%.4f vs libgame=%.4f", md.mass, ref.chassisMass);
        ReportDiff(failures, tierName, vid, buf);
    }
    if (!Near(md.center.x, ref.chassisComX, 0.005f) || !Near(md.center.y, ref.chassisComY, 0.005f)) {
        snprintf(buf, sizeof(buf), "chassisCoM port=(%.4f,%.4f) vs libgame=(%.4f,%.4f)",
                 md.center.x, md.center.y, ref.chassisComX, ref.chassisComY);
        ReportDiff(failures, tierName, vid, buf);
    }
    float Icm = md.I - md.mass * b2Dot(md.center, md.center);
    if (!Near(Icm, ref.chassisIcm, 0.02f)) {
        snprintf(buf, sizeof(buf), "chassisIcm port=%.4f vs libgame=%.4f", Icm, ref.chassisIcm);
        ReportDiff(failures, tierName, vid, buf);
    }

    // 4. Wheel bodies & wheel joints
    b2WheelJoint* wjoints[16];
    int gotWheels = 0;
    for (b2Joint* j = world.GetJointList(); j; j = j->GetNext()) {
        if (j->GetType() == e_wheelJoint && gotWheels < 16) {
            wjoints[gotWheels++] = (b2WheelJoint*)j;
        }
    }
    int expWheelJointCount = (strcmp(vid, "tractor") == 0 || strcmp(vid, "dragster") == 0) ? 2 : ref.wheelCount;
    if (gotWheels != expWheelJointCount) {
        snprintf(buf, sizeof(buf), "wheelJointCount port=%d vs expected=%d", gotWheels, expWheelJointCount);
        ReportDiff(failures, tierName, vid, buf);
    }

    // Match each expected wheel spec by closest (relX, relY)
    b2Vec2 chPos = ch->GetPosition();
    for (int wi = 0; wi < ref.wheelCount; ++wi) {
        const ContractWheelSpec& rw = ref.wheels[wi];
        b2WheelJoint* bestJ = NULL;
        float bestDist = 1e9f;
        for (int gj = 0; gj < gotWheels; ++gj) {
            b2Body* wb = wjoints[gj]->GetBodyB();
            b2Vec2 rel = wb->GetPosition() - chPos;
            float d = fabsf(rel.x - rw.relX) + fabsf(rel.y - rw.relY);
            if (d < bestDist) { bestDist = d; bestJ = wjoints[gj]; }
        }
        if (!bestJ || bestDist > 0.05f) {
            snprintf(buf, sizeof(buf), "wheel[%d] at (%.3f,%.3f) missing (bestDist=%.3f)", wi, rw.relX, rw.relY, bestDist);
            ReportDiff(failures, tierName, vid, buf);
            continue;
        }
        b2Body* wb = bestJ->GetBodyB();
        b2Vec2 rel = wb->GetPosition() - chPos;
        const b2Fixture* wfix = wb->GetFixtureList();
        float gotR = (wfix && wfix->GetType() == b2Shape::e_circle) ? ((const b2CircleShape*)wfix->GetShape())->m_radius : 0.0f;
        if (!Near(rel.x, rw.relX, 0.005f) || !Near(rel.y, rw.relY, 0.005f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].pos port=(%.3f,%.3f) vs expected=(%.3f,%.3f)", wi, rel.x, rel.y, rw.relX, rw.relY);
            ReportDiff(failures, tierName, vid, buf);
        }
        float expR = (strcmp(vid, "dragster") == 0 && wi == 0) ? 1.2000f : rw.radius;
        if (!Near(gotR, expR, 0.003f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].radius port=%.4f vs libgame=%.4f", wi, gotR, rw.radius);
            ReportDiff(failures, tierName, vid, buf);
        }
        if (wfix) {
            if (!Near(wfix->GetDensity(), rw.density, 0.002f)) {
                snprintf(buf, sizeof(buf), "wheel[%d].density port=%.4f vs libgame=%.4f", wi, wfix->GetDensity(), rw.density);
                ReportDiff(failures, tierName, vid, buf);
            }
            if (!Near(wfix->GetFriction(), rw.friction, 0.003f)) {
                snprintf(buf, sizeof(buf), "wheel[%d].friction port=%.4f vs libgame=%.4f", wi, wfix->GetFriction(), rw.friction);
                ReportDiff(failures, tierName, vid, buf);
            }
            if (!Near(wfix->GetRestitution(), rw.restitution, 0.003f)) {
                snprintf(buf, sizeof(buf), "wheel[%d].restitution port=%.4f vs libgame=%.4f", wi, wfix->GetRestitution(), rw.restitution);
                ReportDiff(failures, tierName, vid, buf);
            }
        }
        if (!Near(bestJ->GetSpringFrequencyHz(), rw.freqHz, 0.01f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].freqHz port=%.4f vs libgame=%.4f", wi, bestJ->GetSpringFrequencyHz(), rw.freqHz);
            ReportDiff(failures, tierName, vid, buf);
        }
        if (!Near(bestJ->GetSpringDampingRatio(), rw.dampRatio, 0.005f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].dampRatio port=%.4f vs libgame=%.4f", wi, bestJ->GetSpringDampingRatio(), rw.dampRatio);
            ReportDiff(failures, tierName, vid, buf);
        }
        b2Vec2 ax = bestJ->GetLocalAxisA();
        if (!Near(ax.x, rw.axisX, 0.002f) || !Near(ax.y, rw.axisY, 0.002f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].axis port=(%.3f,%.3f) vs libgame=(%.3f,%.3f)", wi, ax.x, ax.y, rw.axisX, rw.axisY);
            ReportDiff(failures, tierName, vid, buf);
        }
        if ((bestJ->IsMotorEnabled() ? 1 : 0) != rw.enableMotor) {
            snprintf(buf, sizeof(buf), "wheel[%d].enableMotor port=%d vs libgame=%d", wi, bestJ->IsMotorEnabled() ? 1 : 0, rw.enableMotor);
            ReportDiff(failures, tierName, vid, buf);
        }
        if (!Near(bestJ->GetMaxMotorTorque(), rw.maxMotorTorque, 0.5f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].maxMotorTorque port=%.2f vs libgame=%.2f", wi, bestJ->GetMaxMotorTorque(), rw.maxMotorTorque);
            ReportDiff(failures, tierName, vid, buf);
        }
        if (bestJ->GetCollideConnected()) {
            snprintf(buf, sizeof(buf), "wheel[%d].collideConnected port=1 vs libgame=0", wi);
            ReportDiff(failures, tierName, vid, buf);
        }
        b2Vec2 ancARel = bestJ->GetBodyA()->GetWorldPoint(bestJ->GetLocalAnchorA()) - chPos;
        if (!Near(ancARel.x, rw.relX, 0.01f) || !Near(ancARel.y, rw.relY, 0.01f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].anchorA port=(%.3f,%.3f) vs libgame=(%.3f,%.3f)", wi, ancARel.x, ancARel.y, rw.relX, rw.relY);
            ReportDiff(failures, tierName, vid, buf);
        }
        b2Vec2 ancB = bestJ->GetLocalAnchorB();
        if (!Near(ancB.x, 0.0f, 0.005f) || !Near(ancB.y, 0.0f, 0.005f)) {
            snprintf(buf, sizeof(buf), "wheel[%d].anchorB port=(%.3f,%.3f) vs libgame=(0.000,0.000)", wi, ancB.x, ancB.y);
            ReportDiff(failures, tierName, vid, buf);
        }
    }
}

int main() {
    printf("=================================================================\n");
    printf("  1:1 Contract Parity Test: Static Metadata, Bodies & Physics   \n");
    printf("=================================================================\n\n");

    if (!Config::LoadAll("")) {
        fprintf(stderr, "FATAL: Config::LoadAll failed\n");
        return 1;
    }

    int failures = 0;
    char buf[256];

    if (Config::VehicleCount != kContractVehicleCount) {
        snprintf(buf, sizeof(buf), "VehicleCount port=%d vs contract=%d", Config::VehicleCount, kContractVehicleCount);
        ReportDiff(failures, "catalog", "vehicles", buf);
    }
    if (Config::StageCount != kContractStageCount) {
        snprintf(buf, sizeof(buf), "StageCount port=%d vs contract=%d", Config::StageCount, kContractStageCount);
        ReportDiff(failures, "catalog", "stages", buf);
    }

    // Stages static metadata parity
    printf("[1/3] Checking all %d stages metadata against libgame.so...\n", kContractStageCount);
    for (int i = 0; i < kContractStageCount; ++i) {
        const ContractStage& rs = kContractStages[i];
        const StageConfig* sc = FindStageById(rs.id);
        if (!sc) {
            ReportDiff(failures, "stage", rs.id, "missing in Config::Stages");
            continue;
        }
        if (sc->unlock_cost != rs.unlockCost) {
            snprintf(buf, sizeof(buf), "unlock_cost port=%d vs libgame=%d", sc->unlock_cost, rs.unlockCost);
            ReportDiff(failures, "stage", rs.id, buf);
        }
        if (!Near(sc->gravity, rs.gravity, 0.01f)) {
            snprintf(buf, sizeof(buf), "gravity port=%.3f vs libgame=%.3f", sc->gravity, rs.gravity);
            ReportDiff(failures, "stage", rs.id, buf);
        }
        if (sc->has_ceiling != rs.hasCeiling) {
            snprintf(buf, sizeof(buf), "has_ceiling port=%d vs libgame=%d", sc->has_ceiling, rs.hasCeiling);
            ReportDiff(failures, "stage", rs.id, buf);
        }
        if (sc->has_bridges != rs.hasBridges) {
            snprintf(buf, sizeof(buf), "has_bridges port=%d vs libgame=%d", sc->has_bridges, rs.hasBridges);
            ReportDiff(failures, "stage", rs.id, buf);
        }
        if (sc->has_mud_pools != rs.hasMudPools) {
            snprintf(buf, sizeof(buf), "has_mud_pools port=%d vs libgame=%d", sc->has_mud_pools, rs.hasMudPools);
            ReportDiff(failures, "stage", rs.id, buf);
        }
    }

    // Vehicles catalog & upgrades metadata parity
    printf("[2/3] Checking all %d vehicles config/upgrade tiers against libgame.so...\n", kContractVehicleCount);
    for (int i = 0; i < kContractVehicleCount; ++i) {
        const ContractVehicle& rv = kContractVehicles[i];
        const VehicleConfig* vc = FindVehicleById(rv.id);
        if (!vc) {
            ReportDiff(failures, "vehicle", rv.id, "missing in Config::Vehicles");
            continue;
        }
        if (vc->unlock_cost != rv.unlockCost) {
            snprintf(buf, sizeof(buf), "unlock_cost port=%d vs libgame=%d", vc->unlock_cost, rv.unlockCost);
            ReportDiff(failures, "meta", rv.id, buf);
        }
        const int baseCosts[4] = { vc->base_cost_engine, vc->base_cost_suspension, vc->base_cost_tires, vc->base_cost_4th };
        for (int s = 0; s < 4; ++s) {
            int maxLvl = Config::GetVehicleMaxUpgradeLevel(vc, s);
            if (maxLvl != rv.maxLevels[s]) {
                snprintf(buf, sizeof(buf), "slot[%d] maxLevel port=%d vs libgame=%d (%s)", s, maxLvl, rv.maxLevels[s], rv.attrIds[s]);
                ReportDiff(failures, "meta", rv.id, buf);
            }
            int effectiveBaseCost = (baseCosts[s] > 0) ? baseCosts[s] : 1000;
            if (effectiveBaseCost != rv.baseCosts[s]) {
                snprintf(buf, sizeof(buf), "slot[%d] baseCost port=%d (raw=%d) vs libgame=%d (%s)",
                         s, effectiveBaseCost, baseCosts[s], rv.baseCosts[s], rv.attrIds[s]);
                ReportDiff(failures, "meta", rv.id, buf);
            }
        }
    }

    // Live Box2D static build parity (stock & max)
    printf("[3/3] Checking all %d vehicles Box2D bodies/mass/CoM/wheels at stock & max...\n", kContractVehicleCount);
    for (int i = 0; i < kContractVehicleCount; ++i) {
        const ContractVehicle& rv = kContractVehicles[i];
        const VehicleConfig* vc = FindVehicleById(rv.id);
        if (!vc) continue;
        // Port uses 0-based stock (or 1-based? test exact port stock = 0 vs max = Config max)
        CheckVehicleState(failures, rv.id, "stock", *vc, rv.stock, 0, 0, 0, 0);
        int m0 = Config::GetVehicleMaxUpgradeLevel(vc, 0);
        int m1 = Config::GetVehicleMaxUpgradeLevel(vc, 1);
        int m2 = Config::GetVehicleMaxUpgradeLevel(vc, 2);
        int m3 = Config::GetVehicleMaxUpgradeLevel(vc, 3);
        CheckVehicleState(failures, rv.id, "max", *vc, rv.max, m0, m1, m2, m3);
    }

    printf("\nStatic contract parity complete. Total diffs: %d\n", failures);
    return (failures == 0) ? 0 : 1;
}
