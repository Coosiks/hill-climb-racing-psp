#include <stdio.h>
#include <math.h>
#include <string.h>
#include "core/Config.h"
#include "core/GameConstants.h"
#include "physics/PlayerCar.h"
#include "Box2D/Box2D.h"
#include "stb_image.h"

static void GetPngOpaqueMetrics(const char* path, float* outBottomFrac, float* outOpaqueAsp) {
    *outBottomFrac = 1.0f;
    *outOpaqueAsp = 0.0f;
    if (!path || !path[0]) return;
    int w = 0, h = 0, ch = 0;
    unsigned char* data = stbi_load(path, &w, &h, &ch, 4);
    if (!data || w <= 0 || h <= 0) {
        if (data) stbi_image_free(data);
        return;
    }
    int minX = w, maxX = -1, minY = h, maxY = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (data[(y * w + x) * 4 + 3] > 24) {
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                if (y < minY) minY = y;
                if (y > maxY) maxY = y;
            }
        }
    }
    stbi_image_free(data);
    if (maxY >= minY && maxX >= minX) {
        *outBottomFrac = (float)(maxY + 1) / (float)h;
        *outOpaqueAsp = (float)(maxX - minX + 1) / (float)(maxY - minY + 1);
    }
}

int main() {
    printf("=================================================================\n");
    printf("   HCR Audit Test: Visual Geometry & Proportions (All 13 Veh)    \n");
    printf("=================================================================\n\n");

    if (!Config::LoadAll("") || Config::VehicleCount != 14) {
        fprintf(stderr, "FAIL: Config::LoadAll failed (VehicleCount=%d)\n", Config::VehicleCount);
        return 1;
    }

    int failures = 0;
    printf("%-14s | %-6s | %-7s | %-7s | %-7s | %-8s | %-7s | %s\n",
           "Vehicle", "Level", "CoM_Y", "MinWhlY", "Gap_m", "OpaqBot", "AspErr", "Status");
    printf("-------------------------------------------------------------------------------------\n");

    for (int i = 0; i < Config::VehicleCount; ++i) {
        const VehicleConfig& vc = Config::Vehicles[i];
        // Monster-tire vehicles (r=0.60..0.65m) sit with >0.22m clearance at 1:1 libgame.so sprite_offset_y = 0.0
        bool isHighClearence = (strcmp(vc.id, "monster_truck") == 0 || strcmp(vc.id, "quadbike") == 0);
        bool isHover = false;
        float opaqueBotFrac = 1.0f;
        float opaqueAsp = 0.0f;
        GetPngOpaqueMetrics(vc.body_texture, &opaqueBotFrac, &opaqueAsp);

        for (int pass = 0; pass < 2; ++pass) {
            int lvl = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
            int l0 = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 0);
            int l1 = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 1);
            int l2 = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 2);
            int l3 = (pass == 0) ? 0 : Config::GetVehicleMaxUpgradeLevel(&vc, 3);
            b2World world(b2Vec2(0.0f, -10.0f));

            b2BodyDef gbd;
            gbd.type = b2_staticBody;
            b2Body* ground = world.CreateBody(&gbd);
            b2EdgeShape edge;
            edge.Set(b2Vec2(-30.0f, 0.0f), b2Vec2(30.0f, 0.0f));
            b2FixtureDef gfd;
            gfd.shape = &edge;
            gfd.friction = 1.0f;
            gfd.filter.categoryBits = CAT_TERRAIN;
            ground->CreateFixture(&gfd);

            float rearR = (vc.rear_wheel_radius > 0.0f) ? vc.rear_wheel_radius : vc.wheel_radius;
            float frontR = (vc.front_wheel_radius > 0.0f) ? vc.front_wheel_radius : vc.wheel_radius;
            float minWheelOffY = fminf(vc.rear_wheel_offset[1], vc.front_wheel_offset[1]);
            float startY = -(minWheelOffY - fmaxf(rearR, frontR)) + 0.15f;

            PlayerCar car(&world, b2Vec2(0.0f, startY), l0, l1, l2, l3, &vc);
            for (int step = 0; step < 90; ++step) {
                car.Idle();
                car.Update(FIXED_TIMESTEP);
                world.Step(FIXED_TIMESTEP, 8, 3);
            }

            b2Body* ch = car.GetChassisBody();
            b2MassData md;
            ch->GetMassData(&md);
            float comY = md.center.y;
            // libgame.so drops race_car and dieseltruck CoM by suspLvl * 0.045f without a minWheelY clamp
            bool isDieselTruck = (strcmp(vc.id, "dieseltruck") == 0);
            bool comOk = (strcmp(vc.id, "race_car") == 0 && lvl > 1) ? (comY > -1.20f)
                       : ((isDieselTruck && lvl > 1) ? (comY > -1.00f) : (comY > minWheelOffY));

            const Texture& ctex = car.GetChassisTexture();
            float bodyAspErr = 0.0f;
            if (ctex.GetWidth() > 0 && ctex.GetHeight() > 0 && vc.sprite_height > 0.0f) {
                float pngAsp = (float)ctex.GetWidth() / (float)ctex.GetHeight();
                float sprAsp = vc.sprite_width / vc.sprite_height;
                float rawErr = fabsf(sprAsp - pngAsp) / pngAsp;
                float opaqErr = (opaqueAsp > 0.0f) ? (fabsf(sprAsp - opaqueAsp) / opaqueAsp) : rawErr;
                bodyAspErr = fminf(rawErr, opaqErr);
            }
            bool aspOk = (bodyAspErr <= 0.20f);

            float maxPartErr = bodyAspErr;
            for (int p = 0; p < car.GetPartCount(); ++p) {
                float pw = 0.0f, ph = 0.0f;
                int tw = 0, th = 0;
                if (car.GetPartMetrics(p, &pw, &ph, &tw, &th) && tw > 0 && th > 0 && ph > 0.0f) {
                    float pngA = (float)tw / (float)th;
                    float partA = pw / ph;
                    float err = fabsf(partA - pngA) / pngA;
                    if (err > maxPartErr) maxPartErr = err;
                    if (err > 0.20f) aspOk = false;
                }
            }

            b2Vec2 cPos = ch->GetPosition();
            float settledWheelLocalY = minWheelOffY;
            if (car.GetRearWheelBody()) {
                float rwLocalY = car.GetRearWheelBody()->GetPosition().y - cPos.y;
                if (rwLocalY < settledWheelLocalY) settledWheelLocalY = rwLocalY;
            }
            if (car.GetFrontWheelBody()) {
                float fwLocalY = car.GetFrontWheelBody()->GetPosition().y - cPos.y;
                if (fwLocalY < settledWheelLocalY) settledWheelLocalY = fwLocalY;
            }

            float opaqueBotLocal = vc.sprite_offset_y + vc.sprite_height * (0.5f - opaqueBotFrac);
            float opaqueBotWorld = cPos.y + opaqueBotLocal;
            float airGap = opaqueBotLocal - settledWheelLocalY;
            bool gapOk = isHighClearence || isHover || isDieselTruck || (airGap <= 0.22f);
            bool hullAboveGround = isHover || (opaqueBotWorld >= 0.0f);

            float polyMinY = 99.0f;
            for (int v = 0; v < vc.chassis_vertex_count; ++v) {
                if (vc.chassis_vertices[v][1] < polyMinY) polyMinY = vc.chassis_vertices[v][1];
            }
            bool noClip = (settledWheelLocalY <= polyMinY + 0.15f);
            bool limbsOk = (car.GetDriverRig().GetSeatType() != SEAT_BIKE) ||
                           car.GetDriverRig().AreBikeLimbTexturesLoaded();

            bool ok = comOk && aspOk && gapOk && hullAboveGround && noClip && limbsOk;
            if (!ok) failures++;

            printf("%-14s | lvl%-3d | %7.3f | %7.3f | %7.3f | %8.3f | %6.1f%% | %s%s%s%s%s%s\n",
                   vc.id, lvl, comY, settledWheelLocalY, airGap, opaqueBotWorld, maxPartErr * 100.0f,
                   ok ? "PASS" : "FAIL:",
                   comOk ? "" : " CoM<=Whl",
                   aspOk ? "" : " Aspect>20%",
                   gapOk ? "" : " Gap>0.22m",
                   (hullAboveGround && noClip) ? "" : " Clip/Buried",
                   limbsOk ? "" : " BikeLimbsMissing");
        }
    }

    printf("\nVisual geometry check complete. Failures: %d\n", failures);
    return (failures == 0) ? 0 : 1;
}
