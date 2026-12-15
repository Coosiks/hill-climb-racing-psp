#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "core/Config.h"
#include "core/PlayerInfo.h"
#include "physics/PlayerCar.h"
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

int main() {
    printf("========================================================\n");
    printf("   HCR Regression Test: Multi-Vehicle Architecture (T-032)\n");
    printf("========================================================\n\n");

    // ----------------------------------------------------
    // Sub-test A: Config Parsing & 24 Vehicles Registry
    // ----------------------------------------------------
    printf("[Sub-test A] Checking 14 vehicles configuration and hashes...\n");
    bool loaded = Config::LoadVehicles("config/vehicles.cfg");
    if (!loaded) loaded = Config::LoadVehicles("data/vehicles.cfg");
    TEST_CHECK(loaded, "Failed to load vehicles.cfg");
    TEST_CHECK(Config::VehicleCount == 14, "Config::VehicleCount must be 14");

    const char* expectedIds[14] = {
        "jeep", "motocross", "monster_truck", "race_car",
        "tractor", "hippievan", "quadbike", "touristbus",
        "onewheeler", "screwfinger", "policecar", "ambulance",
        "electric", "dieseltruck"
    };
    int expectedCosts[14] = {
        0, 75000, 100000, 250000,
        100000, 120000, 175000, 200000,
        150000, 300000, 350000, 400000,
        450000, 500000
    };
    uint32_t hashes[14];

    for (int i = 0; i < 14; ++i) {
        const VehicleConfig& v = Config::Vehicles[i];
        TEST_CHECK(strcmp(v.id, expectedIds[i]) == 0, "Vehicle ID matches expected");
        TEST_CHECK(v.unlock_cost == expectedCosts[i], "Vehicle unlock cost matches expected");
        hashes[i] = PlayerInfo::HashId(v.id);
        printf("  Vehicle [%2d]: %-14s (hash 0x%08X, cost %7d)\n", i, v.id, hashes[i], v.unlock_cost);
    }

    // Verify all 14 hashes are strictly unique
    for (int i = 0; i < 14; ++i) {
        for (int j = i + 1; j < 14; ++j) {
            TEST_CHECK(hashes[i] != hashes[j], "Vehicle hashes must be unique");
        }
    }

    // Textures verification
    TEST_CHECK(strcmp(Config::Vehicles[0].body_texture, "assets/Car.png") == 0, "Jeep body texture");
    TEST_CHECK(strcmp(Config::Vehicles[1].body_texture, "assets/bike-motocross.png") == 0, "Motocross body texture");
    TEST_CHECK(strcmp(Config::Vehicles[2].body_texture, "assets/car-monster.png") == 0, "Monster truck body texture");
    TEST_CHECK(strcmp(Config::Vehicles[3].body_texture, "assets/car-racecar.png") == 0, "Race car body texture");
    TEST_CHECK(strcmp(Config::Vehicles[4].body_texture, "assets/car-tractor.png") == 0, "Tractor body texture");
    TEST_CHECK(strcmp(Config::Vehicles[4].wheel_texture, "assets/car-tractor-tire.png") == 0, "Tractor wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[5].body_texture, "assets/car-hippievan-chassis.png") == 0, "Hippievan body texture");
    TEST_CHECK(strcmp(Config::Vehicles[5].wheel_texture, "assets/car-hippievan-tire.png") == 0, "Hippievan wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[6].body_texture, "assets/car-quadbike.png") == 0, "Quadbike body texture");
    TEST_CHECK(strcmp(Config::Vehicles[6].wheel_texture, "assets/car-monster-tire.png") == 0, "Quadbike wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[7].body_texture, "assets/car-touristbus.png") == 0, "Touristbus body texture");
    TEST_CHECK(strcmp(Config::Vehicles[7].wheel_texture, "assets/car-monster-tire.png") == 0, "Touristbus wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[10].body_texture, "assets/car-policecar-chassis.png") == 0, "Policecar body texture");
    TEST_CHECK(strcmp(Config::Vehicles[10].wheel_texture, "assets/car-policecar-tire.png") == 0, "Policecar wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[11].body_texture, "assets/car-ambulance-chassis.png") == 0, "Ambulance body texture");
    TEST_CHECK(strcmp(Config::Vehicles[11].wheel_texture, "assets/car-ambulance-tire.png") == 0, "Ambulance wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[12].body_texture, "assets/car-electric-chassis.png") == 0, "Electric Car body texture");
    TEST_CHECK(strcmp(Config::Vehicles[12].wheel_texture, "assets/car-electric-tire.png") == 0, "Electric Car wheel texture");
    TEST_CHECK(strcmp(Config::Vehicles[13].body_texture, "assets/car-pickup.png") == 0, "Super Diesel body texture");
    TEST_CHECK(strcmp(Config::Vehicles[13].wheel_texture, "assets/car-monster-tire.png") == 0, "Super Diesel wheel texture");
    printf("  [PASS] Sub-test A: %d vehicles parsed, unique hashes and textures verified!\n\n", Config::VehicleCount);

    // ----------------------------------------------------
    // Sub-test B: Box2D Physical Properties Per Car
    // ----------------------------------------------------
    printf("[Sub-test B] Verifying Box2D physical properties per vehicle...\n");
    b2Vec2 gravity(0.0f, -9.8f);
    b2World world(gravity);

    const VehicleConfig& jeep = Config::Vehicles[0];
    const VehicleConfig& motocross = Config::Vehicles[1];
    const VehicleConfig& monster = Config::Vehicles[2];
    const VehicleConfig& racecar = Config::Vehicles[3];
    const VehicleConfig& tractor = Config::Vehicles[4];
    const VehicleConfig& hippievan = Config::Vehicles[5];
    const VehicleConfig& quadbike = Config::Vehicles[6];
    const VehicleConfig& touristbus = Config::Vehicles[7];

    // 1. Jeep
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &jeep);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.40f), "Jeep rear wheel radius == 0.40");
        TEST_CHECK(feq(fwShape->m_radius, 0.40f), "Jeep front wheel radius == 0.40");
        TEST_CHECK(feq(car.GetAirPitchTorque(), 10.0f), "Jeep air pitch torque == 10.0");
    }

    // 2. Motocross
    float motoMass = 0.0f;
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &motocross);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.50f), "Motocross rear wheel radius == 0.50");
        TEST_CHECK(feq(fwShape->m_radius, 0.50f), "Motocross front wheel radius == 0.50");
        TEST_CHECK(feq(car.GetAirPitchTorque(), 16.0f), "Motocross air pitch torque == 16.0");
        motoMass = car.GetChassisBody()->GetMass();

        // RWD drive type check
        car.Accelerate();
        car.Update(1.0f / 60.0f);
        // Joint motor checks
        b2JointEdge* je = car.GetRearWheelBody()->GetJointList();
        TEST_CHECK(je != NULL, "Rear wheel must have joint");
        b2WheelJoint* rJoint = (b2WheelJoint*)je->joint;
        TEST_CHECK(rJoint->IsMotorEnabled(), "Motocross rear motor must be enabled under throttle");

        b2JointEdge* fe = car.GetFrontWheelBody()->GetJointList();
        TEST_CHECK(fe != NULL, "Front wheel must have joint");
        b2WheelJoint* fJoint = (b2WheelJoint*)fe->joint;
        TEST_CHECK(!fJoint->IsMotorEnabled(), "Motocross front motor must NOT be enabled (RWD)");
    }

    // 3. Monster Truck
    float monsterMass = 0.0f;
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &monster);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.70f), "Monster truck rear wheel radius == 0.70");
        TEST_CHECK(feq(fwShape->m_radius, 0.70f), "Monster truck front wheel radius == 0.70");
        TEST_CHECK(feq(car.GetAirPitchTorque(), 8.0f), "Monster truck air pitch torque == 8.0");
        monsterMass = car.GetChassisBody()->GetMass();
        TEST_CHECK(monsterMass > 1.0f, "Monster truck chassis mass must be positive (> 1.0 kg)");
        (void)motoMass;
    }

    // 4. Race Car
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &racecar);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.625f), "Race car rear wheel radius == 0.625");
        TEST_CHECK(feq(fwShape->m_radius, 0.50f), "Race car front wheel radius == 0.50 (asymmetrical)");

        // Aerodynamic downforce tests (1:1 libgame.so 0x1119f1..0x111bfa)
        TEST_CHECK(feq(car.GetDownforce(), 0.0f), "Downforce at rest == 0");

        car.GetChassisBody()->SetLinearVelocity(b2Vec2(3.0f, 0.0f));
        TEST_CHECK(feq(car.GetDownforce(), 0.0f), "Downforce at speed <= 3 m/s == 0");

        car.GetChassisBody()->SetLinearVelocity(b2Vec2(-20.0f, 0.0f));
        TEST_CHECK(feq(car.GetDownforce(), 0.0f), "Downforce moving backward == 0");

        car.GetChassisBody()->SetLinearVelocity(b2Vec2(0.0f, 20.0f));
        TEST_CHECK(feq(car.GetDownforce(), 0.0f), "Downforce moving perpendicular == 0");

        car.GetChassisBody()->SetLinearVelocity(b2Vec2(20.0f, 0.0f));
        float df20 = car.GetDownforce();
        // (20 - 3) * 0.75 * 0.25 = 3.1875 N
        TEST_CHECK(feq(df20, 3.1875f, 0.05f), "Downforce at 20 m/s lvl0 must be ~3.1875 N");

        car.GetChassisBody()->SetLinearVelocity(b2Vec2(50.0f, 0.0f));
        float df50 = car.GetDownforce();
        // (50 - 3) * 0.75 * 0.25 = 8.8125 N
        TEST_CHECK(feq(df50, 8.8125f, 0.05f) && df50 > df20, "Downforce at 50 m/s lvl0 must be ~8.8125 N and > df20");
    }

    // 5. Tractor
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &tractor);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        // 1:1 libgame.so 0x12c0b4 SoftWheel radius = 1.09f
        TEST_CHECK(feq(rwShape->m_radius, 1.09f), "Tractor rear wheel radius == 1.09 (1:1 libgame.so)");
        TEST_CHECK(feq(fwShape->m_radius, 0.47f), "Tractor front wheel radius == 0.47 (small front)");
        TEST_CHECK(tractor.fourth_upgrade_type == 4, "Tractor 4th upgrade type == 4 (STABILITY)");
        TEST_CHECK(tractor.drive_type == 2, "Tractor drive type == 2 (50/50 AWD)");
    }

    // 6. Hippie Van
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &hippievan);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.54f), "Hippie van wheel radius == 0.54");
        TEST_CHECK(feq(fwShape->m_radius, 0.54f), "Hippie van wheel radius == 0.54");
        TEST_CHECK(hippievan.fourth_upgrade_type == 5, "Hippie van 4th upgrade type == 5 (BOOST)");
        TEST_CHECK(hippievan.drive_type == 2, "Hippie van drive type == 2 (AWD)");
    }

    // 7. Quad Bike
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &quadbike);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.60f), "Quad bike wheel radius == 0.60");
        TEST_CHECK(feq(fwShape->m_radius, 0.60f), "Quad bike wheel radius == 0.60");
        TEST_CHECK(quadbike.fourth_upgrade_type == 0, "Quad bike 4th upgrade type == 0 (4WD)");
        TEST_CHECK(quadbike.drive_type == 0, "Quad bike drive type == 0 (RWD)");
    }

    // 8. Tourist Bus
    {
        PlayerCar car(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, &touristbus);
        b2CircleShape* rwShape = (b2CircleShape*)car.GetRearWheelBody()->GetFixtureList()->GetShape();
        b2CircleShape* fwShape = (b2CircleShape*)car.GetFrontWheelBody()->GetFixtureList()->GetShape();
        TEST_CHECK(feq(rwShape->m_radius, 0.55f), "Tourist bus wheel radius == 0.55");
        TEST_CHECK(feq(fwShape->m_radius, 0.55f), "Tourist bus wheel radius == 0.55");
        TEST_CHECK(touristbus.fourth_upgrade_type == 0, "Tourist bus 4th upgrade type == 0 (4WD)");
        TEST_CHECK(touristbus.drive_type == 2, "Tourist bus drive type == 2 (4WD)");
        TEST_CHECK(car.GetChassisBody()->GetMass() > 4.0f, "Tourist bus chassis mass must be heavy (> 4.0 kg)");
    }

    printf("\n  Authoritative Vehicle Physics Table (Box2D Simulation):\n");
    printf("  | Vehicle ID     | idHash     | R_front | R_rear | F-Wheel (kg) | R-Wheel (kg) | Chassis (kg) | Head (kg) | Total Mass (kg) | 4th Upgrade Type |\n");
    printf("  | :------------- | :--------- | :------ | :----- | :----------- | :----------- | :----------- | :-------- | :-------------- | :--------------- |\n");
    for (int i = 0; i < Config::VehicleCount; ++i) {
        VehicleConfig* vc = &Config::Vehicles[i];
        PlayerCar pc(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 0, vc);
        float cm = pc.GetChassisBody()->GetMass();
        float fm = pc.GetFrontWheelBody() ? pc.GetFrontWheelBody()->GetMass() : 0.0f;
        float rm = pc.GetRearWheelBody()->GetMass();
        float hm = pc.GetDriverHeadBody() ? pc.GetDriverHeadBody()->GetMass() : 0.0f;
        float total = cm + fm + rm + hm;
        uint32_t vh = PlayerInfo::HashId(vc->id);
        printf("  | %-14s | 0x%08X | %7.2f | %6.2f | %12.4f | %12.4f | %12.4f | %9.4f | %15.4f | %16d |\n",
               vc->id, vh, vc->front_wheel_radius, vc->rear_wheel_radius, fm, rm, cm, hm, total, vc->fourth_upgrade_type);
    }
    printf("\n");
    printf("  [PASS] Sub-test B: Box2D physical properties (radii, mass, drive type, downforce) verified!\n\n");

    // ----------------------------------------------------
    // Sub-test C: PlayerInfo Independent Upgrades
    // ----------------------------------------------------
    printf("[Sub-test C] Verifying independent upgrades per vehicle...\n");
    PlayerInfo::Reset();
    uint32_t h0 = hashes[0];
    uint32_t h1 = hashes[1];
    uint32_t h3 = hashes[3];
    uint32_t h4 = hashes[4];

    PlayerInfo::UnlockVehicle(h1); // Motocross

    PlayerInfo::SetVehicleUpgrade(h1, 0, 7); // Motocross Engine lvl 7
    PlayerInfo::SetVehicleUpgrade(h1, 3, 4); // Motocross Air Control lvl 4

    // Check that Jeep (h0) was not modified
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(h0, 0) == 0, "Jeep engine must remain at lvl 0");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(h0, 3) == 0, "Jeep AWD must remain at lvl 0");

    // Check Motocross upgrades
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(h1, 0) == 7, "Motocross engine must be at lvl 7");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(h1, 3) == 4, "Motocross Air Control must be at lvl 4");

    // Check Tractor independent upgrade
    PlayerInfo::UnlockVehicle(h4); // Tractor
    PlayerInfo::SetVehicleUpgrade(h4, 0, 10);
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(h4, 0) == 10, "Tractor engine must be at lvl 10");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(h0, 0) == 0, "Jeep engine must remain at lvl 0");

    // Check that PlayerCar applies scaled air control torque
    PlayerCar upgradedMoto(&world, b2Vec2(0.0f, 2.0f), 7, 0, 0, 4, &motocross);
    float baseAir = motocross.air_pitch_torque;
    float expectedAir = baseAir * (1.0f + 0.06f * 4.0f);
    TEST_CHECK(feq(upgradedMoto.GetAirPitchTorque(), expectedAir, 0.01f), "Air control torque must scale with slot 4 level");

    // Upgrade Race Car downforce slot
    PlayerInfo::UnlockVehicle(h3);
    PlayerInfo::SetVehicleUpgrade(h3, 3, 5); // Downforce lvl 5
    PlayerCar upgradedRaceCar(&world, b2Vec2(0.0f, 2.0f), 0, 0, 0, 5, &racecar);
    upgradedRaceCar.GetChassisBody()->SetLinearVelocity(b2Vec2(20.0f, 0.0f));
    // (20 - 3) * 0.75 * (0.25 + (5 / 10.0) * 4.0) = 17 * 0.75 * 2.25 = 28.6875 N
    float dfRaceLvl5 = upgradedRaceCar.GetDownforce();
    TEST_CHECK(feq(dfRaceLvl5, 28.6875f, 0.05f), "Downforce must scale with slot 4 level (1:1)");

    printf("  [PASS] Sub-test C: Independent upgrades and PlayerCar scaling verified!\n\n");

    printf("========================================================\n");
    printf("   ALL 3 SUB-TESTS PASSED (T-032 VERIFIED)\n");
    printf("========================================================\n");
    return 0;
}
