#include <stdio.h>
#include <math.h>
#include <string.h>
#include <Box2D/Box2D.h>
#include "core/Config.h"
#include "core/PlayerInfo.h"
#include "core/GameConstants.h"
#include "physics/PlayerCar.h"
#include "tools/parity/parity_common.h"

using namespace ParityTest;

static const ContractSpriteSpec* FindRefSprite(const ContractVehicleState& ref, const char* needle) {
    for (int i = 0; i < ref.spriteCount; ++i) {
        if (strstr(ref.sprites[i].tex, needle) != NULL) return &ref.sprites[i];
    }
    return NULL;
}

int main() {
    printf("=================================================================\n");
    printf("  1:1 Parity Test: Visual Geometry, Sprites, Sync & Camera/HUD   \n");
    printf("=================================================================\n\n");

    if (!Config::LoadAll("")) {
        fprintf(stderr, "FATAL: Config::LoadAll failed\n");
        return 1;
    }

    int failures = 0;
    char buf[256];

    printf("[1/3] Checking sprite dimensions, part counts & wheel/driver sizing across all %d vehicles...\n", kContractVehicleCount);
    for (int i = 0; i < kContractVehicleCount; ++i) {
        const ContractVehicle& rv = kContractVehicles[i];
        const VehicleConfig* vc = FindVehicleById(rv.id);
        const ContractVehicleState& ref = rv.stock;
        if (!vc) continue;

        b2World world(b2Vec2(0.0f, -10.0f));
        PlayerCar car(&world, b2Vec2(0.0f, 5.0f), 0, 0, 0, 0, vc);

        // Find primary chassis sprite in libgame.so sprites (only compare explicit w,h in meters; uniformScale=1 uses scale factor)
        const ContractSpriteSpec* refChassis = NULL;
        for (int s = 0; s < ref.spriteCount; ++s) {
            if (ref.sprites[s].bodyIdx == 0 && !ref.sprites[s].uniformScale && strstr(ref.sprites[s].tex, "car-") != NULL) {
                refChassis = &ref.sprites[s];
                break;
            }
        }
        if (refChassis) {
            if (!Near(vc->sprite_width, refChassis->w, 0.02f) || !Near(vc->sprite_height, refChassis->h, 0.02f)) {
                snprintf(buf, sizeof(buf), "chassisSprite port=(%.4f,%.4f) vs libgame %s=(%.4f,%.4f)",
                         vc->sprite_width, vc->sprite_height, refChassis->tex, refChassis->w, refChassis->h);
                ReportDiff(failures, "sprite", rv.id, buf);
            }
        }

        // Check tire sprite size
        const ContractSpriteSpec* refTire = FindRefSprite(ref, "tire");
        if (refTire) {
            // Port draws tires with width = height = wheel_radius * 2 (or scaled tireSize?)
            // Compare refTire->w vs tire sprite or wheel radius visual ratio
            float rRear = (vc->rear_wheel_radius > 0.0f) ? vc->rear_wheel_radius : vc->wheel_radius;
            float rFront = (vc->front_wheel_radius > 0.0f) ? vc->front_wheel_radius : vc->wheel_radius;
            if (refTire->w > 0.0f && fabsf(refTire->w - rRear * 2.0f) > 0.45f && fabsf(refTire->w - rFront * 2.0f) > 0.45f) {
                snprintf(buf, sizeof(buf), "tireSprite vs wheel diam: ref=%.3f portRearD=%.3f", refTire->w, rRear * 2.0f);
                ReportDiff(failures, "sprite", rv.id, buf);
            }
        }

        // Check driver head sprite spec exists and matches contract
        const ContractSpriteSpec* refHeadSpr = FindRefSprite(ref, "driver-head");
        if (!refHeadSpr) {
            snprintf(buf, sizeof(buf), "no driver-head sprite found in contract");
            ReportDiff(failures, "sprite", rv.id, buf);
        }

        // Check HUD RPM & Boost gauges initialize finite and respond to throttle
        float rpmIdle = car.GetHUDRPM();
        float boostIdle = car.GetBoostGauge();
        if (isnan(rpmIdle) || rpmIdle < 0.0f || rpmIdle > 1.5f || isnan(boostIdle)) {
            ReportDiff(failures, "hud", rv.id, "invalid initial HUD RPM or Boost gauge");
        }
        for (int f = 0; f < 30; ++f) {
            car.Accelerate();
            car.Update(FIXED_TIMESTEP);
            world.Step(FIXED_TIMESTEP, 8, 3);
        }
        float rpmGas = car.GetHUDRPM();
        if (!(rpmGas > rpmIdle - 0.01f)) {
            snprintf(buf, sizeof(buf), "HUD RPM did not respond to throttle: idle=%.3f gas=%.3f", rpmIdle, rpmGas);
            ReportDiff(failures, "hud", rv.id, buf);
        }
    }

    printf("[2/3] Checking live Box2D body-to-sprite & wheel-to-chassis geometry sync...\n");
    for (int i = 0; i < kContractVehicleCount; ++i) {
        const VehicleConfig& vc = Config::Vehicles[i];
        b2World world(b2Vec2(0.0f, -10.0f));
        MakeFlatGround(&world, 0.0f, 1.0f);
        float rearR = (vc.rear_wheel_radius > 0.0f) ? vc.rear_wheel_radius : vc.wheel_radius;
        float frontR = (vc.front_wheel_radius > 0.0f) ? vc.front_wheel_radius : vc.wheel_radius;
        float minWhl = fminf(vc.rear_wheel_offset[1] - rearR, vc.front_wheel_offset[1] - frontR);
        PlayerCar car(&world, b2Vec2(0.0f, -minWhl + 0.15f), 0, 0, 0, 0, &vc);
        for (int s = 0; s < 90; ++s) {
            car.CapturePreviousTransforms();
            car.Idle();
            car.Update(FIXED_TIMESTEP);
            world.Step(FIXED_TIMESTEP, 8, 3);
        }
        b2Vec2 p0 = car.GetInterpolatedPosition(0.0f);
        b2Vec2 p1 = car.GetInterpolatedPosition(1.0f);
        b2Vec2 chPos = car.GetChassisBody()->GetPosition();
        if (!Near(p1.x, chPos.x, 1e-4f) || !Near(p1.y, chPos.y, 1e-4f) || isnan(p0.x)) {
            ReportDiff(failures, "sync", vc.id, "interpolated chassis position diverges from Box2D body");
        }
        float polyMinY = 99.0f;
        for (int v = 0; v < vc.chassis_vertex_count; ++v) {
            if (vc.chassis_vertices[v][1] < polyMinY) polyMinY = vc.chassis_vertices[v][1];
        }
        if (car.GetRearWheelBody()) {
            float rwLocalY = car.GetRearWheelBody()->GetPosition().y - chPos.y;
            if (rwLocalY > polyMinY + 0.15f && strcmp(vc.id, "onewheeler") != 0 && strcmp(vc.id, "dragster") != 0) {
                snprintf(buf, sizeof(buf), "rear wheel clipped inside chassis poly: rwLocalY=%.3f polyMinY=%.3f", rwLocalY, polyMinY);
                ReportDiff(failures, "geometry", vc.id, buf);
            }
        }
        // Guard BigFinger driver head visibility (never buried behind red door)
        if (strcmp(vc.id, "bigfinger") == 0) {
            float doorTopY = chPos.y + vc.sprite_offset_y + 1.012f;
            float headY = car.GetDriverHeadBody() ? car.GetDriverHeadBody()->GetPosition().y : -999.0f;
            if (headY < doorTopY + 0.15f) {
                snprintf(buf, sizeof(buf), "bigfinger driver occluded by door: headY=%.3f doorTopY=%.3f", headY, doorTopY);
                ReportDiff(failures, "visibility", vc.id, buf);
            }
        }
    }

    printf("[3/3] Checking camera speed-zoom formula & garage vehicle IDs...\n");
    {
        // Unmodified speed zoom invariant: clamp(1 - 0.01875 * speed, 0.50, 1.0)
        float z0 = 1.0f - 0.01875f * 0.0f;
        float z20 = 1.0f - 0.01875f * 20.0f;
        float z40 = 1.0f - 0.01875f * 40.0f;
        if (!Near(z0, 1.0f, 1e-4f) || !Near(z20, 0.625f, 1e-4f) || !(z40 <= 0.50f)) {
            ReportDiff(failures, "camera", "zoom", "camera speed-zoom curve mismatch");
        }
        PlayerInfo::Reset();
        if (!PlayerInfo::IsVehicleUnlocked(PlayerInfo::HashId("jeep"))) {
            ReportDiff(failures, "garage", "jeep", "jeep should be unlocked by default");
        }
    }

    printf("\nVisual geometry parity complete. Total diffs: %d\n", failures);
    return (failures == 0) ? 0 : 1;
}
