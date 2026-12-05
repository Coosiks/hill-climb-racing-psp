#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/Config.h"
#include "core/Game.h"
#include "core/PlayerInfo.h"

static float WheelBottom(b2Body* wheel) {
    return wheel->GetPosition().y - wheel->GetFixtureList()->GetShape()->m_radius;
}

static bool FiniteBody(const b2Body* body) {
    if (!body) return true;
    return body->GetPosition().IsValid() && body->GetLinearVelocity().IsValid() &&
           isfinite(body->GetAngle()) && isfinite(body->GetAngularVelocity());
}

int main() {
    Config::LoadAll();
    if (Config::StageCount != 10) return 1;
    if (Config::VehicleCount != 10) return 1;
    PlayerInfo::Reset();
    int failures = 0;
    Game game;
    printf("stage,h0_m\n");
    for (int s = 0; s < Config::StageCount; ++s) {
        game.SetCurrentStage(s);
        PlayerInfo::UnlockStage(PlayerInfo::HashId(Config::Stages[s].id));
        for (int v = 0; v < Config::VehicleCount; ++v) {
            const VehicleConfig* config = Config::GetVehicle(v);
            if (!config) return 1;
            const char* id = config->id;
            game.SetCurrentVehicle(v);
            PlayerInfo::UnlockVehicle(PlayerInfo::HashId(id));
            game.StartRace();
            PlayerCar* car = game.GetCar();
            if (!car || game.GetState() != STATE_PLAYING) return 1;
            const float h0 = game.GetTerrain()->GetHeightAtX(0.0f);
            if (v == 0) printf("%s,%.9g\n", Config::Stages[s].id, h0);
            b2Body* rear = car->GetRearWheelBody();
            b2Body* front = car->GetFrontWheelBody();
            const float rear0 = rear ? WheelBottom(rear) : h0;
            const float front0 = front ? WheelBottom(front) : rear0;
            bool clear = rear0 >= h0 - 0.02f && front0 >= h0 - 0.02f;
            bool alive = !car->IsDead();
            bool finite = true;
            for (int step = 0; step < 60; ++step) {
                game.UpdatePhysicsStep(1.0f / 60.0f);
                finite = FiniteBody(car->GetChassisBody()) && FiniteBody(rear) &&
                         FiniteBody(front) && FiniteBody(car->GetDriverHeadBody());
                alive = alive && !car->IsDead();
                if (!finite) break;
                if (step == 0) {
                    const float rw1 = rear ? WheelBottom(rear) : h0;
                    const float fw1 = front ? WheelBottom(front) : rw1;
                    clear = clear && rw1 >= h0 - 0.02f && fw1 >= h0 - 0.02f;
                }
            }
            if (!clear || !alive || !finite) {
                fprintf(stderr, "%s/%s: rear0=%.4f front0=%.4f h0=%.4f clear=%d alive=%d finite=%d\n",
                        Config::Stages[s].id, id, rear0, front0, h0, clear, alive, finite);
                ++failures;
            }
            game.EndRace();
        }
    }
    printf("Spawn clearance: %d failures / %d scenarios\n", failures, Config::StageCount * Config::VehicleCount);
    return failures != 0;
}