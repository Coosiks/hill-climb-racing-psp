#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "core/Config.h"
#include "physics/PlayerCar.h"
#include "physics/Terrain.h"
#include "physics/PhysicsWorld.h"

#define TEST_CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
            return 1; \
        } \
    } while(0)

static bool feq(float a, float b, float eps = 0.0001f) {
    return fabsf(a - b) <= eps;
}

int main() {
    printf("==================================================\n");
    printf("   HCR Regression Test: Config Coverage (T-110)   \n");
    printf("==================================================\n\n");

    int totalKeysCovered = 0;
    int uncoveredKeys = 0;

    // ----------------------------------------------------
    // Sub-test 1: Verify Initial Defaults Match Baseline
    // ----------------------------------------------------
    printf("[Sub-test 1] Verifying hardcoded defaults against baseline...\n");
    TEST_CHECK(feq(Config::Physics.ptm_ratio, 32.0f), "ptm_ratio default");
    TEST_CHECK(feq(Config::Physics.fixed_timestep, 1.0f / 60.0f), "fixed_timestep default");
    TEST_CHECK(Config::Physics.velocity_iterations == 8, "velocity_iterations default");
    TEST_CHECK(Config::Physics.position_iterations == 3, "position_iterations default");
    TEST_CHECK(Config::Physics.max_sub_steps == 3, "max_sub_steps default");
    TEST_CHECK(feq(Config::Physics.max_fuel, 100.0f), "max_fuel default");
    TEST_CHECK(feq(Config::Physics.fuel_drain_idle, 0.60f), "fuel_drain_idle default");
    TEST_CHECK(feq(Config::Physics.fuel_drain_drive, 2.20f), "fuel_drain_drive default");
    TEST_CHECK(Config::Physics.flip_bonus_coins == 1000, "flip_bonus_coins default");
    TEST_CHECK(feq(Config::Physics.air_time_threshold, 1.0f), "air_time_threshold default");
    TEST_CHECK(feq(Config::Physics.air_time_bonus_rate, 250.0f), "air_time_bonus_rate default");
    TEST_CHECK(feq(Config::Physics.wheelie_threshold, 1.50f), "wheelie_threshold default");
    TEST_CHECK(Config::Physics.wheelie_bonus_coins == 500, "wheelie_bonus_coins default");
    TEST_CHECK(feq(Config::Physics.air_drag_coeff, 0.0f), "air_drag_coeff default");
    TEST_CHECK(feq(Config::Physics.distance_bonus_step, 100.0f), "distance_bonus_step default");
    TEST_CHECK(Config::Physics.distance_bonus_coins == 500, "distance_bonus_coins default");
    TEST_CHECK(feq(Config::Physics.camera_lead_x, 3.5f), "camera_lead_x default");
    TEST_CHECK(feq(Config::Physics.camera_lead_y, 1.2f), "camera_lead_y default");
    TEST_CHECK(feq(Config::Physics.camera_smoothing, 0.12f), "camera_smoothing default");
    TEST_CHECK(feq(Config::Physics.zoom_base, 1.0f), "zoom_base default");
    TEST_CHECK(feq(Config::Physics.zoom_speed_factor, 0.005f), "zoom_speed_factor default");
    TEST_CHECK(feq(Config::Physics.min_zoom, 0.8f), "min_zoom default");
    TEST_CHECK(feq(Config::Physics.max_zoom, 1.2f), "max_zoom default");

    TEST_CHECK(strcmp(Config::VehicleJeep.name, "Hill Climber") == 0, "name default");
    TEST_CHECK(feq(Config::VehicleJeep.chassis_density, 1.00f), "chassis_density default");
    TEST_CHECK(feq(Config::VehicleJeep.chassis_friction, 0.20f), "chassis_friction default");
    TEST_CHECK(feq(Config::VehicleJeep.chassis_restitution, 0.0f), "chassis_restitution default");
    TEST_CHECK(Config::VehicleJeep.chassis_vertex_count == 6, "chassis_vertex_count default");
    TEST_CHECK(feq(Config::VehicleJeep.chassis_vertices[0][0], -1.00f) && feq(Config::VehicleJeep.chassis_vertices[0][1], -0.50f), "v0 default");
    TEST_CHECK(feq(Config::VehicleJeep.wheel_radius, 0.40f), "wheel_radius default");
    TEST_CHECK(feq(Config::VehicleJeep.wheel_density, 0.50f), "wheel_density default");
    TEST_CHECK(feq(Config::VehicleJeep.wheel_base_friction, 0.50f), "wheel_base_friction default");
    TEST_CHECK(feq(Config::VehicleJeep.wheel_restitution, 0.0f), "wheel_restitution default");
    TEST_CHECK(feq(Config::VehicleJeep.rear_wheel_offset[0], -1.15f) && feq(Config::VehicleJeep.rear_wheel_offset[1], -1.00f), "rear_wheel_offset default");
    TEST_CHECK(feq(Config::VehicleJeep.front_wheel_offset[0], 1.15f) && feq(Config::VehicleJeep.front_wheel_offset[1], -1.00f), "front_wheel_offset default");
    TEST_CHECK(feq(Config::VehicleJeep.driver_head_radius, 0.33f), "driver_head_radius default");
    TEST_CHECK(feq(Config::VehicleJeep.driver_head_offset[0], -0.10f) && feq(Config::VehicleJeep.driver_head_offset[1], 0.70f), "driver_head_offset default");
    TEST_CHECK(feq(Config::VehicleJeep.base_motor_speed, 28.0f), "base_motor_speed default");
    TEST_CHECK(feq(Config::VehicleJeep.base_motor_torque, 10.0f), "base_motor_torque default");
    TEST_CHECK(feq(Config::VehicleJeep.base_spring_freq, 3.0f), "base_spring_freq default");
    TEST_CHECK(feq(Config::VehicleJeep.base_spring_damp, 0.20f), "base_spring_damp default");
    TEST_CHECK(feq(Config::VehicleJeep.air_pitch_torque, 10.0f), "air_pitch_torque default");
    TEST_CHECK(feq(Config::VehicleJeep.upg_mult_engine, 1.10f), "upg_mult_engine default");
    TEST_CHECK(feq(Config::VehicleJeep.upg_mult_suspension, 1.05f), "upg_mult_suspension default");
    TEST_CHECK(feq(Config::VehicleJeep.upg_mult_tires, 1.10f), "upg_mult_tires default");
    TEST_CHECK(feq(Config::VehicleJeep.upg_mult_awd, 1.08f), "upg_mult_awd default");
    TEST_CHECK(strcmp(Config::VehicleJeep.body_texture, "assets/Car.png") == 0, "body_texture default");
    TEST_CHECK(strcmp(Config::VehicleJeep.wheel_texture, "assets/Tire.png") == 0, "wheel_texture default");
    TEST_CHECK(strcmp(Config::VehicleJeep.preview_texture, "assets/car-icon-jeep.png") == 0, "preview_texture default");
    TEST_CHECK(feq(Config::VehicleJeep.front_wheel_radius, 0.40f), "front_wheel_radius default");
    TEST_CHECK(feq(Config::VehicleJeep.rear_wheel_radius, 0.40f), "rear_wheel_radius default");
    TEST_CHECK(feq(Config::VehicleJeep.sprite_width, 3.66f), "sprite_width default");
    TEST_CHECK(feq(Config::VehicleJeep.sprite_height, 1.83f), "sprite_height default");
    TEST_CHECK(Config::VehicleJeep.drive_type == 2, "drive_type default");
    TEST_CHECK(Config::VehicleJeep.fourth_upgrade_type == 0, "fourth_upgrade_type default");
    TEST_CHECK(feq(Config::VehicleJeep.downforce_coeff, 0.0f), "downforce_coeff default");
    TEST_CHECK(feq(Config::VehicleJeep.downforce_max, 150.0f), "downforce_max default");
    TEST_CHECK(Config::VehicleJeep.special_physics_mode == 0, "special_physics_mode default");
    TEST_CHECK(Config::VehicleJeep.hide_wheels == 0, "hide_wheels default");
    TEST_CHECK(feq(Config::VehicleJeep.ski_friction_mult, 1.0f), "ski_friction_mult default");
    TEST_CHECK(feq(Config::VehicleJeep.ski_mud_mult, 1.0f), "ski_mud_mult default");
    TEST_CHECK(feq(Config::VehicleJeep.hover_height, 0.0f), "hover_height default");
    TEST_CHECK(feq(Config::VehicleJeep.hover_k, 0.0f), "hover_k default");
    TEST_CHECK(feq(Config::VehicleJeep.hover_c, 0.0f), "hover_c default");
    TEST_CHECK(feq(Config::VehicleJeep.hover_thrust, 0.0f), "hover_thrust default");
    TEST_CHECK(feq(Config::VehicleJeep.thruster_g_mult, 0.0f), "thruster_g_mult default");
    TEST_CHECK(feq(Config::VehicleJeep.thruster_boost_per_level, 0.0f), "thruster_boost_per_level default");
    TEST_CHECK(feq(Config::VehicleJeep.thruster_fuel_drain, 0.0f), "thruster_fuel_drain default");

    TEST_CHECK(feq(Config::Stages[0].gravity, -10.0f) && feq(Config::Stages[0].friction, 0.60f) && feq(Config::Stages[0].coin_multiplier, 1.25f), "stage 0 default");
    TEST_CHECK(feq(Config::Stages[1].gravity, -10.0f) && feq(Config::Stages[1].friction, 0.50f) && feq(Config::Stages[1].coin_multiplier, 1.75f), "stage 1 default");
    TEST_CHECK(feq(Config::Stages[2].gravity, -10.0f) && feq(Config::Stages[2].friction, 0.15f) && feq(Config::Stages[2].coin_multiplier, 1.95f), "stage 2 default");
    TEST_CHECK(feq(Config::Stages[3].gravity, -1.62f) && feq(Config::Stages[3].friction, 0.80f) && feq(Config::Stages[3].coin_multiplier, 1.95f), "stage 3 default");
    printf("  [PASS] All baseline defaults match exact ground truth!\n\n");

    // ----------------------------------------------------
    // Sub-test 2: Complete Config Key Coverage (70 keys)
    // ----------------------------------------------------
    printf("[Sub-test 2] Testing individual key coverage via temporary CFG reload...\n");

    // (A) physics.cfg (21 keys)
    const char* physicsKeys[] = {
        "ptm_ratio", "fixed_timestep", "velocity_iterations", "position_iterations", "max_sub_steps",
        "max_fuel", "fuel_drain_idle", "fuel_drain_drive", "flip_bonus_coins", "air_time_threshold",
        "air_time_bonus_rate", "wheelie_threshold", "wheelie_bonus_coins", "air_drag_coeff",
        "distance_bonus_step", "distance_bonus_coins",
        "lead_x", "lead_y", "smoothing", "zoom_base", "zoom_speed_factor", "min_zoom", "max_zoom"
    };
    int numPhysicsKeys = sizeof(physicsKeys) / sizeof(physicsKeys[0]);

    for (int i = 0; i < numPhysicsKeys; ++i) {
        FILE* tf = fopen("tmp_test_physics.cfg", "w");
        TEST_CHECK(tf != NULL, "Failed to create tmp_test_physics.cfg");
        if (strcmp(physicsKeys[i], "ptm_ratio") == 0) fprintf(tf, "ptm_ratio = 48.0\n");
        else if (strcmp(physicsKeys[i], "fixed_timestep") == 0) fprintf(tf, "fixed_timestep = 0.025\n");
        else if (strcmp(physicsKeys[i], "velocity_iterations") == 0) fprintf(tf, "velocity_iterations = 14\n");
        else if (strcmp(physicsKeys[i], "position_iterations") == 0) fprintf(tf, "position_iterations = 6\n");
        else if (strcmp(physicsKeys[i], "max_sub_steps") == 0) fprintf(tf, "max_sub_steps = 7\n");
        else if (strcmp(physicsKeys[i], "max_fuel") == 0) fprintf(tf, "max_fuel = 135.0\n");
        else if (strcmp(physicsKeys[i], "fuel_drain_idle") == 0) fprintf(tf, "fuel_drain_idle = 0.85\n");
        else if (strcmp(physicsKeys[i], "fuel_drain_drive") == 0) fprintf(tf, "fuel_drain_drive = 3.40\n");
        else if (strcmp(physicsKeys[i], "flip_bonus_coins") == 0) fprintf(tf, "flip_bonus_coins = 2500\n");
        else if (strcmp(physicsKeys[i], "air_time_threshold") == 0) fprintf(tf, "air_time_threshold = 1.65\n");
        else if (strcmp(physicsKeys[i], "air_time_bonus_rate") == 0) fprintf(tf, "air_time_bonus_rate = 350.0\n");
        else if (strcmp(physicsKeys[i], "wheelie_threshold") == 0) fprintf(tf, "wheelie_threshold = 2.25\n");
        else if (strcmp(physicsKeys[i], "wheelie_bonus_coins") == 0) fprintf(tf, "wheelie_bonus_coins = 750\n");
        else if (strcmp(physicsKeys[i], "air_drag_coeff") == 0) fprintf(tf, "air_drag_coeff = 0.045\n");
        else if (strcmp(physicsKeys[i], "distance_bonus_step") == 0) fprintf(tf, "distance_bonus_step = 250.0\n");
        else if (strcmp(physicsKeys[i], "distance_bonus_coins") == 0) fprintf(tf, "distance_bonus_coins = 1500\n");
        else if (strcmp(physicsKeys[i], "lead_x") == 0) fprintf(tf, "lead_x = 4.8\n");
        else if (strcmp(physicsKeys[i], "lead_y") == 0) fprintf(tf, "lead_y = 2.1\n");
        else if (strcmp(physicsKeys[i], "smoothing") == 0) fprintf(tf, "smoothing = 0.22\n");
        else if (strcmp(physicsKeys[i], "zoom_base") == 0) fprintf(tf, "zoom_base = 1.35\n");
        else if (strcmp(physicsKeys[i], "zoom_speed_factor") == 0) fprintf(tf, "zoom_speed_factor = 0.009\n");
        else if (strcmp(physicsKeys[i], "min_zoom") == 0) fprintf(tf, "min_zoom = 0.65\n");
        else if (strcmp(physicsKeys[i], "max_zoom") == 0) fprintf(tf, "max_zoom = 1.55\n");
        fclose(tf);

        bool loaded = Config::LoadPhysics("tmp_test_physics.cfg");
        TEST_CHECK(loaded, "LoadPhysics failed for temp file");

        bool ok = false;
        if (strcmp(physicsKeys[i], "ptm_ratio") == 0) ok = feq(Config::Physics.ptm_ratio, 48.0f);
        else if (strcmp(physicsKeys[i], "fixed_timestep") == 0) ok = feq(Config::Physics.fixed_timestep, 0.025f);
        else if (strcmp(physicsKeys[i], "velocity_iterations") == 0) ok = (Config::Physics.velocity_iterations == 14);
        else if (strcmp(physicsKeys[i], "position_iterations") == 0) ok = (Config::Physics.position_iterations == 6);
        else if (strcmp(physicsKeys[i], "max_sub_steps") == 0) ok = (Config::Physics.max_sub_steps == 7);
        else if (strcmp(physicsKeys[i], "max_fuel") == 0) ok = feq(Config::Physics.max_fuel, 135.0f);
        else if (strcmp(physicsKeys[i], "fuel_drain_idle") == 0) ok = feq(Config::Physics.fuel_drain_idle, 0.85f);
        else if (strcmp(physicsKeys[i], "fuel_drain_drive") == 0) ok = feq(Config::Physics.fuel_drain_drive, 3.40f);
        else if (strcmp(physicsKeys[i], "flip_bonus_coins") == 0) ok = (Config::Physics.flip_bonus_coins == 2500);
        else if (strcmp(physicsKeys[i], "air_time_threshold") == 0) ok = feq(Config::Physics.air_time_threshold, 1.65f);
        else if (strcmp(physicsKeys[i], "air_time_bonus_rate") == 0) ok = feq(Config::Physics.air_time_bonus_rate, 350.0f);
        else if (strcmp(physicsKeys[i], "wheelie_threshold") == 0) ok = feq(Config::Physics.wheelie_threshold, 2.25f);
        else if (strcmp(physicsKeys[i], "wheelie_bonus_coins") == 0) ok = (Config::Physics.wheelie_bonus_coins == 750);
        else if (strcmp(physicsKeys[i], "air_drag_coeff") == 0) ok = feq(Config::Physics.air_drag_coeff, 0.045f);
        else if (strcmp(physicsKeys[i], "distance_bonus_step") == 0) ok = feq(Config::Physics.distance_bonus_step, 250.0f);
        else if (strcmp(physicsKeys[i], "distance_bonus_coins") == 0) ok = (Config::Physics.distance_bonus_coins == 1500);
        else if (strcmp(physicsKeys[i], "lead_x") == 0) ok = feq(Config::Physics.camera_lead_x, 4.8f);
        else if (strcmp(physicsKeys[i], "lead_y") == 0) ok = feq(Config::Physics.camera_lead_y, 2.1f);
        else if (strcmp(physicsKeys[i], "smoothing") == 0) ok = feq(Config::Physics.camera_smoothing, 0.22f);
        else if (strcmp(physicsKeys[i], "zoom_base") == 0) ok = feq(Config::Physics.zoom_base, 1.35f);
        else if (strcmp(physicsKeys[i], "zoom_speed_factor") == 0) ok = feq(Config::Physics.zoom_speed_factor, 0.009f);
        else if (strcmp(physicsKeys[i], "min_zoom") == 0) ok = feq(Config::Physics.min_zoom, 0.65f);
        else if (strcmp(physicsKeys[i], "max_zoom") == 0) ok = feq(Config::Physics.max_zoom, 1.55f);

        if (!ok) {
            fprintf(stderr, "FAIL: Key '%s' in physics.cfg did not update struct field!\n", physicsKeys[i]);
            uncoveredKeys++;
        } else {
            totalKeysCovered++;
        }
    }
    remove("tmp_test_physics.cfg");
    printf("  [PASS] physics.cfg: %d / %d keys fully covered!\n", numPhysicsKeys - uncoveredKeys, numPhysicsKeys);

    // (B) vehicles.cfg (45 keys)
    int prevUncovered = uncoveredKeys;
    const char* vehicleKeys[] = {
        "name", "unlock_cost", "base_upgrade_cost", "max_upgrade_level", "upgrade_mult_fuel",
        "max_level_engine", "max_level_suspension", "max_level_tires", "max_level_4th",
        "base_cost_engine", "base_cost_suspension", "base_cost_tires", "base_cost_4th",
        "chassis_density", "chassis_friction", "chassis_restitution", "chassis_vertex_count",
        "v0", "v1", "v2", "v3", "v4", "v5",
        "wheel_radius", "wheel_density", "wheel_base_friction", "wheel_restitution",
        "rear_wheel_offset", "front_wheel_offset",
        "driver_head_radius", "driver_head_offset",
        "base_motor_speed", "base_motor_torque", "base_spring_freq", "base_spring_damp", "air_pitch_torque",
        "upgrade_mult_engine", "upgrade_mult_suspension", "upgrade_mult_tires", "upgrade_mult_awd",
        "body_texture", "wheel_texture", "front_wheel_texture", "rear_wheel_texture", "preview_texture",
        "front_wheel_radius", "rear_wheel_radius", "sprite_width", "sprite_height",
        "sprite_offset_x", "sprite_offset_y",
        "drive_type", "fourth_upgrade_type", "downforce_coeff", "downforce_max",
        "special_physics_mode", "hide_wheels",
        "ski_friction_mult", "ski_mud_mult",
        "hover_height", "hover_k", "hover_c", "hover_thrust",
        "thruster_g_mult", "thruster_boost_per_level", "thruster_fuel_drain"
    };
    int numVehicleKeys = sizeof(vehicleKeys) / sizeof(vehicleKeys[0]);

    for (int i = 0; i < numVehicleKeys; ++i) {
        FILE* tf = fopen("tmp_test_vehicles.cfg", "w");
        TEST_CHECK(tf != NULL, "Failed to create tmp_test_vehicles.cfg");
        if (strcmp(vehicleKeys[i], "name") == 0) fprintf(tf, "name = TestCarX\n");
        else if (strcmp(vehicleKeys[i], "unlock_cost") == 0) fprintf(tf, "unlock_cost = 5000\n");
        else if (strcmp(vehicleKeys[i], "base_upgrade_cost") == 0) fprintf(tf, "base_upgrade_cost = 2500\n");
        else if (strcmp(vehicleKeys[i], "max_upgrade_level") == 0) fprintf(tf, "max_upgrade_level = 25\n");
        else if (strcmp(vehicleKeys[i], "max_level_engine") == 0) fprintf(tf, "max_level_engine = 15\n");
        else if (strcmp(vehicleKeys[i], "max_level_suspension") == 0) fprintf(tf, "max_level_suspension = 16\n");
        else if (strcmp(vehicleKeys[i], "max_level_tires") == 0) fprintf(tf, "max_level_tires = 25\n");
        else if (strcmp(vehicleKeys[i], "max_level_4th") == 0) fprintf(tf, "max_level_4th = 18\n");
        else if (strcmp(vehicleKeys[i], "base_cost_engine") == 0) fprintf(tf, "base_cost_engine = 1400\n");
        else if (strcmp(vehicleKeys[i], "base_cost_suspension") == 0) fprintf(tf, "base_cost_suspension = 1250\n");
        else if (strcmp(vehicleKeys[i], "base_cost_tires") == 0) fprintf(tf, "base_cost_tires = 1100\n");
        else if (strcmp(vehicleKeys[i], "base_cost_4th") == 0) fprintf(tf, "base_cost_4th = 1300\n");
        else if (strcmp(vehicleKeys[i], "upgrade_mult_fuel") == 0) fprintf(tf, "upgrade_mult_fuel = 1.07\n");
        else if (strcmp(vehicleKeys[i], "chassis_density") == 0) fprintf(tf, "chassis_density = 2.45\n");
        else if (strcmp(vehicleKeys[i], "chassis_friction") == 0) fprintf(tf, "chassis_friction = 0.38\n");
        else if (strcmp(vehicleKeys[i], "chassis_restitution") == 0) fprintf(tf, "chassis_restitution = 0.15\n");
        else if (strcmp(vehicleKeys[i], "chassis_vertex_count") == 0) fprintf(tf, "chassis_vertex_count = 5\n");
        else if (strcmp(vehicleKeys[i], "v0") == 0) fprintf(tf, "v0 = -0.75, -0.45\n");
        else if (strcmp(vehicleKeys[i], "v1") == 0) fprintf(tf, "v1 = 0.85, -0.45\n");
        else if (strcmp(vehicleKeys[i], "v2") == 0) fprintf(tf, "v2 = 1.25, 0.05\n");
        else if (strcmp(vehicleKeys[i], "v3") == 0) fprintf(tf, "v3 = 0.05, 0.45\n");
        else if (strcmp(vehicleKeys[i], "v4") == 0) fprintf(tf, "v4 = -0.95, 0.45\n");
        else if (strcmp(vehicleKeys[i], "v5") == 0) fprintf(tf, "v5 = -1.35, 0.25\n");
        else if (strcmp(vehicleKeys[i], "wheel_radius") == 0) fprintf(tf, "wheel_radius = 0.58\n");
        else if (strcmp(vehicleKeys[i], "wheel_density") == 0) fprintf(tf, "wheel_density = 1.05\n");
        else if (strcmp(vehicleKeys[i], "wheel_base_friction") == 0) fprintf(tf, "wheel_base_friction = 1.55\n");
        else if (strcmp(vehicleKeys[i], "wheel_restitution") == 0) fprintf(tf, "wheel_restitution = 0.09\n");
        else if (strcmp(vehicleKeys[i], "rear_wheel_offset") == 0) fprintf(tf, "rear_wheel_offset = -1.25, -0.55\n");
        else if (strcmp(vehicleKeys[i], "front_wheel_offset") == 0) fprintf(tf, "front_wheel_offset = 1.25, -0.55\n");
        else if (strcmp(vehicleKeys[i], "driver_head_radius") == 0) fprintf(tf, "driver_head_radius = 0.35\n");
        else if (strcmp(vehicleKeys[i], "driver_head_offset") == 0) fprintf(tf, "driver_head_offset = -0.18, 0.62\n");
        else if (strcmp(vehicleKeys[i], "base_motor_speed") == 0) fprintf(tf, "base_motor_speed = 36.0\n");
        else if (strcmp(vehicleKeys[i], "base_motor_torque") == 0) fprintf(tf, "base_motor_torque = 17.5\n");
        else if (strcmp(vehicleKeys[i], "base_spring_freq") == 0) fprintf(tf, "base_spring_freq = 4.1\n");
        else if (strcmp(vehicleKeys[i], "base_spring_damp") == 0) fprintf(tf, "base_spring_damp = 0.32\n");
        else if (strcmp(vehicleKeys[i], "air_pitch_torque") == 0) fprintf(tf, "air_pitch_torque = 15.5\n");
        else if (strcmp(vehicleKeys[i], "upgrade_mult_engine") == 0) fprintf(tf, "upgrade_mult_engine = 1.18\n");
        else if (strcmp(vehicleKeys[i], "upgrade_mult_suspension") == 0) fprintf(tf, "upgrade_mult_suspension = 1.09\n");
        else if (strcmp(vehicleKeys[i], "upgrade_mult_tires") == 0) fprintf(tf, "upgrade_mult_tires = 1.16\n");
        else if (strcmp(vehicleKeys[i], "upgrade_mult_awd") == 0) fprintf(tf, "upgrade_mult_awd = 1.14\n");
        else if (strcmp(vehicleKeys[i], "body_texture") == 0) fprintf(tf, "body_texture = assets/test_body.png\n");
        else if (strcmp(vehicleKeys[i], "wheel_texture") == 0) fprintf(tf, "wheel_texture = assets/test_wheel.png\n");
        else if (strcmp(vehicleKeys[i], "front_wheel_texture") == 0) fprintf(tf, "front_wheel_texture = assets/test_fwheel.png\n");
        else if (strcmp(vehicleKeys[i], "rear_wheel_texture") == 0) fprintf(tf, "rear_wheel_texture = assets/test_rwheel.png\n");
        else if (strcmp(vehicleKeys[i], "preview_texture") == 0) fprintf(tf, "preview_texture = assets/test_preview.png\n");
        else if (strcmp(vehicleKeys[i], "front_wheel_radius") == 0) fprintf(tf, "front_wheel_radius = 0.42\n");
        else if (strcmp(vehicleKeys[i], "rear_wheel_radius") == 0) fprintf(tf, "rear_wheel_radius = 0.48\n");
        else if (strcmp(vehicleKeys[i], "sprite_width") == 0) fprintf(tf, "sprite_width = 3.65\n");
        else if (strcmp(vehicleKeys[i], "sprite_height") == 0) fprintf(tf, "sprite_height = 1.85\n");
        else if (strcmp(vehicleKeys[i], "sprite_offset_x") == 0) fprintf(tf, "sprite_offset_x = 0.22\n");
        else if (strcmp(vehicleKeys[i], "sprite_offset_y") == 0) fprintf(tf, "sprite_offset_y = -0.14\n");
        else if (strcmp(vehicleKeys[i], "drive_type") == 0) fprintf(tf, "drive_type = 1\n");
        else if (strcmp(vehicleKeys[i], "fourth_upgrade_type") == 0) fprintf(tf, "fourth_upgrade_type = 3\n");
        else if (strcmp(vehicleKeys[i], "downforce_coeff") == 0) fprintf(tf, "downforce_coeff = 0.25\n");
        else if (strcmp(vehicleKeys[i], "downforce_max") == 0) fprintf(tf, "downforce_max = 180.0\n");
        else if (strcmp(vehicleKeys[i], "special_physics_mode") == 0) fprintf(tf, "special_physics_mode = 2\n");
        else if (strcmp(vehicleKeys[i], "hide_wheels") == 0) fprintf(tf, "hide_wheels = 1\n");
        else if (strcmp(vehicleKeys[i], "ski_friction_mult") == 0) fprintf(tf, "ski_friction_mult = 0.45\n");
        else if (strcmp(vehicleKeys[i], "ski_mud_mult") == 0) fprintf(tf, "ski_mud_mult = 0.35\n");
        else if (strcmp(vehicleKeys[i], "hover_height") == 0) fprintf(tf, "hover_height = 1.45\n");
        else if (strcmp(vehicleKeys[i], "hover_k") == 0) fprintf(tf, "hover_k = 52.0\n");
        else if (strcmp(vehicleKeys[i], "hover_c") == 0) fprintf(tf, "hover_c = 9.5\n");
        else if (strcmp(vehicleKeys[i], "hover_thrust") == 0) fprintf(tf, "hover_thrust = 42.0\n");
        else if (strcmp(vehicleKeys[i], "thruster_g_mult") == 0) fprintf(tf, "thruster_g_mult = 2.10\n");
        else if (strcmp(vehicleKeys[i], "thruster_boost_per_level") == 0) fprintf(tf, "thruster_boost_per_level = 0.08\n");
        else if (strcmp(vehicleKeys[i], "thruster_fuel_drain") == 0) fprintf(tf, "thruster_fuel_drain = 0.065\n");
        fclose(tf);

        bool loaded = Config::LoadVehicles("tmp_test_vehicles.cfg");
        TEST_CHECK(loaded, "LoadVehicles failed for temp file");

        bool ok = false;
        if (strcmp(vehicleKeys[i], "name") == 0) ok = (strcmp(Config::VehicleJeep.name, "TestCarX") == 0);
        else if (strcmp(vehicleKeys[i], "unlock_cost") == 0) ok = (Config::VehicleJeep.unlock_cost == 5000);
        else if (strcmp(vehicleKeys[i], "base_upgrade_cost") == 0) ok = (Config::VehicleJeep.base_upgrade_cost == 2500);
        else if (strcmp(vehicleKeys[i], "max_upgrade_level") == 0) ok = (Config::VehicleJeep.max_upgrade_level == 25);
        else if (strcmp(vehicleKeys[i], "max_level_engine") == 0) ok = (Config::VehicleJeep.max_level_engine == 15);
        else if (strcmp(vehicleKeys[i], "max_level_suspension") == 0) ok = (Config::VehicleJeep.max_level_suspension == 16);
        else if (strcmp(vehicleKeys[i], "max_level_tires") == 0) ok = (Config::VehicleJeep.max_level_tires == 25);
        else if (strcmp(vehicleKeys[i], "max_level_4th") == 0) ok = (Config::VehicleJeep.max_level_4th == 18);
        else if (strcmp(vehicleKeys[i], "base_cost_engine") == 0) ok = (Config::VehicleJeep.base_cost_engine == 1400);
        else if (strcmp(vehicleKeys[i], "base_cost_suspension") == 0) ok = (Config::VehicleJeep.base_cost_suspension == 1250);
        else if (strcmp(vehicleKeys[i], "base_cost_tires") == 0) ok = (Config::VehicleJeep.base_cost_tires == 1100);
        else if (strcmp(vehicleKeys[i], "base_cost_4th") == 0) ok = (Config::VehicleJeep.base_cost_4th == 1300);
        else if (strcmp(vehicleKeys[i], "upgrade_mult_fuel") == 0) ok = feq(Config::VehicleJeep.upg_mult_fuel, 1.07f);
        else if (strcmp(vehicleKeys[i], "chassis_density") == 0) ok = feq(Config::VehicleJeep.chassis_density, 2.45f);
        else if (strcmp(vehicleKeys[i], "chassis_friction") == 0) ok = feq(Config::VehicleJeep.chassis_friction, 0.38f);
        else if (strcmp(vehicleKeys[i], "chassis_restitution") == 0) ok = feq(Config::VehicleJeep.chassis_restitution, 0.15f);
        else if (strcmp(vehicleKeys[i], "chassis_vertex_count") == 0) ok = (Config::VehicleJeep.chassis_vertex_count == 5);
        else if (strcmp(vehicleKeys[i], "v0") == 0) ok = (feq(Config::VehicleJeep.chassis_vertices[0][0], -0.75f) && feq(Config::VehicleJeep.chassis_vertices[0][1], -0.45f));
        else if (strcmp(vehicleKeys[i], "v1") == 0) ok = (feq(Config::VehicleJeep.chassis_vertices[1][0], 0.85f) && feq(Config::VehicleJeep.chassis_vertices[1][1], -0.45f));
        else if (strcmp(vehicleKeys[i], "v2") == 0) ok = (feq(Config::VehicleJeep.chassis_vertices[2][0], 1.25f) && feq(Config::VehicleJeep.chassis_vertices[2][1], 0.05f));
        else if (strcmp(vehicleKeys[i], "v3") == 0) ok = (feq(Config::VehicleJeep.chassis_vertices[3][0], 0.05f) && feq(Config::VehicleJeep.chassis_vertices[3][1], 0.45f));
        else if (strcmp(vehicleKeys[i], "v4") == 0) ok = (feq(Config::VehicleJeep.chassis_vertices[4][0], -0.95f) && feq(Config::VehicleJeep.chassis_vertices[4][1], 0.45f));
        else if (strcmp(vehicleKeys[i], "v5") == 0) ok = (feq(Config::VehicleJeep.chassis_vertices[5][0], -1.35f) && feq(Config::VehicleJeep.chassis_vertices[5][1], 0.25f));
        else if (strcmp(vehicleKeys[i], "wheel_radius") == 0) ok = feq(Config::VehicleJeep.wheel_radius, 0.58f);
        else if (strcmp(vehicleKeys[i], "wheel_density") == 0) ok = feq(Config::VehicleJeep.wheel_density, 1.05f);
        else if (strcmp(vehicleKeys[i], "wheel_base_friction") == 0) ok = feq(Config::VehicleJeep.wheel_base_friction, 1.55f);
        else if (strcmp(vehicleKeys[i], "wheel_restitution") == 0) ok = feq(Config::VehicleJeep.wheel_restitution, 0.09f);
        else if (strcmp(vehicleKeys[i], "rear_wheel_offset") == 0) ok = (feq(Config::VehicleJeep.rear_wheel_offset[0], -1.25f) && feq(Config::VehicleJeep.rear_wheel_offset[1], -0.55f));
        else if (strcmp(vehicleKeys[i], "front_wheel_offset") == 0) ok = (feq(Config::VehicleJeep.front_wheel_offset[0], 1.25f) && feq(Config::VehicleJeep.front_wheel_offset[1], -0.55f));
        else if (strcmp(vehicleKeys[i], "driver_head_radius") == 0) ok = feq(Config::VehicleJeep.driver_head_radius, 0.35f);
        else if (strcmp(vehicleKeys[i], "driver_head_offset") == 0) ok = (feq(Config::VehicleJeep.driver_head_offset[0], -0.18f) && feq(Config::VehicleJeep.driver_head_offset[1], 0.62f));
        else if (strcmp(vehicleKeys[i], "base_motor_speed") == 0) ok = feq(Config::VehicleJeep.base_motor_speed, 36.0f);
        else if (strcmp(vehicleKeys[i], "base_motor_torque") == 0) ok = feq(Config::VehicleJeep.base_motor_torque, 17.5f);
        else if (strcmp(vehicleKeys[i], "base_spring_freq") == 0) ok = feq(Config::VehicleJeep.base_spring_freq, 4.1f);
        else if (strcmp(vehicleKeys[i], "base_spring_damp") == 0) ok = feq(Config::VehicleJeep.base_spring_damp, 0.32f);
        else if (strcmp(vehicleKeys[i], "air_pitch_torque") == 0) ok = feq(Config::VehicleJeep.air_pitch_torque, 15.5f);
        else if (strcmp(vehicleKeys[i], "upgrade_mult_engine") == 0) ok = feq(Config::VehicleJeep.upg_mult_engine, 1.18f);
        else if (strcmp(vehicleKeys[i], "upgrade_mult_suspension") == 0) ok = feq(Config::VehicleJeep.upg_mult_suspension, 1.09f);
        else if (strcmp(vehicleKeys[i], "upgrade_mult_tires") == 0) ok = feq(Config::VehicleJeep.upg_mult_tires, 1.16f);
        else if (strcmp(vehicleKeys[i], "upgrade_mult_awd") == 0) ok = feq(Config::VehicleJeep.upg_mult_awd, 1.14f);
        else if (strcmp(vehicleKeys[i], "body_texture") == 0) ok = (strcmp(Config::VehicleJeep.body_texture, "assets/test_body.png") == 0);
        else if (strcmp(vehicleKeys[i], "wheel_texture") == 0) ok = (strcmp(Config::VehicleJeep.wheel_texture, "assets/test_wheel.png") == 0);
        else if (strcmp(vehicleKeys[i], "front_wheel_texture") == 0) ok = (strcmp(Config::VehicleJeep.front_wheel_texture, "assets/test_fwheel.png") == 0);
        else if (strcmp(vehicleKeys[i], "rear_wheel_texture") == 0) ok = (strcmp(Config::VehicleJeep.rear_wheel_texture, "assets/test_rwheel.png") == 0);
        else if (strcmp(vehicleKeys[i], "preview_texture") == 0) ok = (strcmp(Config::VehicleJeep.preview_texture, "assets/test_preview.png") == 0);
        else if (strcmp(vehicleKeys[i], "front_wheel_radius") == 0) ok = feq(Config::VehicleJeep.front_wheel_radius, 0.42f);
        else if (strcmp(vehicleKeys[i], "rear_wheel_radius") == 0) ok = feq(Config::VehicleJeep.rear_wheel_radius, 0.48f);
        else if (strcmp(vehicleKeys[i], "sprite_width") == 0) ok = feq(Config::VehicleJeep.sprite_width, 3.65f);
        else if (strcmp(vehicleKeys[i], "sprite_height") == 0) ok = feq(Config::VehicleJeep.sprite_height, 1.85f);
        else if (strcmp(vehicleKeys[i], "sprite_offset_x") == 0) ok = feq(Config::VehicleJeep.sprite_offset_x, 0.22f);
        else if (strcmp(vehicleKeys[i], "sprite_offset_y") == 0) ok = feq(Config::VehicleJeep.sprite_offset_y, -0.14f);
        else if (strcmp(vehicleKeys[i], "drive_type") == 0) ok = (Config::VehicleJeep.drive_type == 1);
        else if (strcmp(vehicleKeys[i], "fourth_upgrade_type") == 0) ok = (Config::VehicleJeep.fourth_upgrade_type == 3);
        else if (strcmp(vehicleKeys[i], "downforce_coeff") == 0) ok = feq(Config::VehicleJeep.downforce_coeff, 0.25f);
        else if (strcmp(vehicleKeys[i], "downforce_max") == 0) ok = feq(Config::VehicleJeep.downforce_max, 180.0f);
        else if (strcmp(vehicleKeys[i], "special_physics_mode") == 0) ok = (Config::VehicleJeep.special_physics_mode == 2);
        else if (strcmp(vehicleKeys[i], "hide_wheels") == 0) ok = (Config::VehicleJeep.hide_wheels == 1);
        else if (strcmp(vehicleKeys[i], "ski_friction_mult") == 0) ok = feq(Config::VehicleJeep.ski_friction_mult, 0.45f);
        else if (strcmp(vehicleKeys[i], "ski_mud_mult") == 0) ok = feq(Config::VehicleJeep.ski_mud_mult, 0.35f);
        else if (strcmp(vehicleKeys[i], "hover_height") == 0) ok = feq(Config::VehicleJeep.hover_height, 1.45f);
        else if (strcmp(vehicleKeys[i], "hover_k") == 0) ok = feq(Config::VehicleJeep.hover_k, 52.0f);
        else if (strcmp(vehicleKeys[i], "hover_c") == 0) ok = feq(Config::VehicleJeep.hover_c, 9.5f);
        else if (strcmp(vehicleKeys[i], "hover_thrust") == 0) ok = feq(Config::VehicleJeep.hover_thrust, 42.0f);
        else if (strcmp(vehicleKeys[i], "thruster_g_mult") == 0) ok = feq(Config::VehicleJeep.thruster_g_mult, 2.10f);
        else if (strcmp(vehicleKeys[i], "thruster_boost_per_level") == 0) ok = feq(Config::VehicleJeep.thruster_boost_per_level, 0.08f);
        else if (strcmp(vehicleKeys[i], "thruster_fuel_drain") == 0) ok = feq(Config::VehicleJeep.thruster_fuel_drain, 0.065f);

        if (!ok) {
            fprintf(stderr, "FAIL: Key '%s' in vehicles.cfg did not update struct field!\n", vehicleKeys[i]);
            uncoveredKeys++;
        } else {
            totalKeysCovered++;
        }
    }
    remove("tmp_test_vehicles.cfg");
    printf("  [PASS] vehicles.cfg: %d / %d keys fully covered!\n", numVehicleKeys - (uncoveredKeys - prevUncovered), numVehicleKeys);

    // (C) stages.cfg (22 keys)
    prevUncovered = uncoveredKeys;
    const char* stageKeys[] = {
        "name", "unlock_cost", "gravity", "friction", "coin_multiplier", "ground_texture", "surface_texture", "music",
        "has_ceiling", "ceiling_offset", "fuel_interval", "has_bridges", "sky_color_top", "sky_color_bottom",
        "has_mud_pools", "mud_damping", "is_night",
        "sky_texture", "bg_far_texture", "bg_mid_texture", "celestial_texture", "weather_type"
    };
    int numStageKeys = sizeof(stageKeys) / sizeof(stageKeys[0]);

    for (int i = 0; i < numStageKeys; ++i) {
        FILE* tf = fopen("tmp_test_stages.cfg", "w");
        TEST_CHECK(tf != NULL, "Failed to create tmp_test_stages.cfg");
        fprintf(tf, "[countryside]\n");
        if (strcmp(stageKeys[i], "name") == 0) fprintf(tf, "name = TestMeadow\n");
        else if (strcmp(stageKeys[i], "unlock_cost") == 0) fprintf(tf, "unlock_cost = 15000\n");
        else if (strcmp(stageKeys[i], "gravity") == 0) fprintf(tf, "gravity = -12.5\n");
        else if (strcmp(stageKeys[i], "friction") == 0) fprintf(tf, "friction = 0.74\n");
        else if (strcmp(stageKeys[i], "coin_multiplier") == 0) fprintf(tf, "coin_multiplier = 2.15\n");
        else if (strcmp(stageKeys[i], "ground_texture") == 0) fprintf(tf, "ground_texture = assets/tmp_ground.png\n");
        else if (strcmp(stageKeys[i], "surface_texture") == 0) fprintf(tf, "surface_texture = assets/tmp_surface.png\n");
        else if (strcmp(stageKeys[i], "music") == 0) fprintf(tf, "music = assets/audio/tmp_music.ogg\n");
        else if (strcmp(stageKeys[i], "has_ceiling") == 0) fprintf(tf, "has_ceiling = 1\n");
        else if (strcmp(stageKeys[i], "ceiling_offset") == 0) fprintf(tf, "ceiling_offset = 7.2\n");
        else if (strcmp(stageKeys[i], "fuel_interval") == 0) fprintf(tf, "fuel_interval = 110.0\n");
        else if (strcmp(stageKeys[i], "has_bridges") == 0) fprintf(tf, "has_bridges = 1\n");
        else if (strcmp(stageKeys[i], "sky_color_top") == 0) fprintf(tf, "sky_color_top = 0xFF123456\n");
        else if (strcmp(stageKeys[i], "sky_color_bottom") == 0) fprintf(tf, "sky_color_bottom = 0xFF654321\n");
        else if (strcmp(stageKeys[i], "has_mud_pools") == 0) fprintf(tf, "has_mud_pools = 1\n");
        else if (strcmp(stageKeys[i], "mud_damping") == 0) fprintf(tf, "mud_damping = 2.5\n");
        else if (strcmp(stageKeys[i], "is_night") == 0) fprintf(tf, "is_night = 1\n");
        else if (strcmp(stageKeys[i], "sky_texture") == 0) fprintf(tf, "sky_texture = assets/tmp_sky.png\n");
        else if (strcmp(stageKeys[i], "bg_far_texture") == 0) fprintf(tf, "bg_far_texture = assets/tmp_far.png\n");
        else if (strcmp(stageKeys[i], "bg_mid_texture") == 0) fprintf(tf, "bg_mid_texture = assets/tmp_mid.png\n");
        else if (strcmp(stageKeys[i], "celestial_texture") == 0) fprintf(tf, "celestial_texture = assets/tmp_cel.png\n");
        else if (strcmp(stageKeys[i], "weather_type") == 0) fprintf(tf, "weather_type = 2\n");
        fclose(tf);

        bool loaded = Config::LoadStages("tmp_test_stages.cfg");
        TEST_CHECK(loaded, "LoadStages failed for temp file");

        bool ok = false;
        if (strcmp(stageKeys[i], "name") == 0) ok = (strcmp(Config::Stages[0].name, "TestMeadow") == 0);
        else if (strcmp(stageKeys[i], "unlock_cost") == 0) ok = (Config::Stages[0].unlock_cost == 15000);
        else if (strcmp(stageKeys[i], "gravity") == 0) ok = feq(Config::Stages[0].gravity, -12.5f);
        else if (strcmp(stageKeys[i], "friction") == 0) ok = feq(Config::Stages[0].friction, 0.74f);
        else if (strcmp(stageKeys[i], "coin_multiplier") == 0) ok = feq(Config::Stages[0].coin_multiplier, 2.15f);
        else if (strcmp(stageKeys[i], "ground_texture") == 0) ok = (strcmp(Config::Stages[0].ground_texture, "assets/tmp_ground.png") == 0);
        else if (strcmp(stageKeys[i], "surface_texture") == 0) ok = (strcmp(Config::Stages[0].surface_texture, "assets/tmp_surface.png") == 0);
        else if (strcmp(stageKeys[i], "music") == 0) ok = (strcmp(Config::Stages[0].music, "assets/audio/tmp_music.ogg") == 0);
        else if (strcmp(stageKeys[i], "has_ceiling") == 0) ok = (Config::Stages[0].has_ceiling == 1);
        else if (strcmp(stageKeys[i], "ceiling_offset") == 0) ok = feq(Config::Stages[0].ceiling_offset, 7.2f);
        else if (strcmp(stageKeys[i], "fuel_interval") == 0) ok = feq(Config::Stages[0].fuel_interval, 110.0f);
        else if (strcmp(stageKeys[i], "has_bridges") == 0) ok = (Config::Stages[0].has_bridges == 1);
        else if (strcmp(stageKeys[i], "sky_color_top") == 0) ok = (Config::Stages[0].sky_color_top == 0xFF123456);
        else if (strcmp(stageKeys[i], "sky_color_bottom") == 0) ok = (Config::Stages[0].sky_color_bottom == 0xFF654321);
        else if (strcmp(stageKeys[i], "has_mud_pools") == 0) ok = (Config::Stages[0].has_mud_pools == 1);
        else if (strcmp(stageKeys[i], "mud_damping") == 0) ok = feq(Config::Stages[0].mud_damping, 2.5f);
        else if (strcmp(stageKeys[i], "is_night") == 0) ok = (Config::Stages[0].is_night == 1);
        else if (strcmp(stageKeys[i], "sky_texture") == 0) ok = (strcmp(Config::Stages[0].sky_texture, "assets/tmp_sky.png") == 0);
        else if (strcmp(stageKeys[i], "bg_far_texture") == 0) ok = (strcmp(Config::Stages[0].bg_far_texture, "assets/tmp_far.png") == 0);
        else if (strcmp(stageKeys[i], "bg_mid_texture") == 0) ok = (strcmp(Config::Stages[0].bg_mid_texture, "assets/tmp_mid.png") == 0);
        else if (strcmp(stageKeys[i], "celestial_texture") == 0) ok = (strcmp(Config::Stages[0].celestial_texture, "assets/tmp_cel.png") == 0);
        else if (strcmp(stageKeys[i], "weather_type") == 0) ok = (Config::Stages[0].weather_type == 2);

        if (!ok) {
            fprintf(stderr, "FAIL: Key '%s' in stages.cfg did not update struct field!\n", stageKeys[i]);
            uncoveredKeys++;
        } else {
            totalKeysCovered++;
        }
    }
    remove("tmp_test_stages.cfg");
    printf("  [PASS] stages.cfg: %d / %d keys fully covered!\n", numStageKeys - (uncoveredKeys - prevUncovered), numStageKeys);

    printf("\nTotal config keys tested: %d | Uncovered keys: %d\n", totalKeysCovered, uncoveredKeys);
    TEST_CHECK(uncoveredKeys == 0, "All keys must be covered");
    TEST_CHECK(totalKeysCovered == 111, "All 111 config keys must be covered (23 physics + 66 vehicles + 22 stages)");

    // ----------------------------------------------------
    // Sub-test 3: Dynamic Behavior Change Without Recompile
    // ----------------------------------------------------
    printf("\n[Sub-test 3] Testing runtime behavioral changes without recompilation...\n");

    // 1. Reload default production configs
    bool loadedAll = Config::LoadAll("");
    TEST_CHECK(loadedAll, "LoadAll production config failed");

    PhysicsWorld physics(Config::Stages[STAGE_COUNTRYSIDE].gravity);
    PlayerCar carDefault(physics.GetWorld(), b2Vec2(0.0f, 2.0f), 0, 0, 0, 0);
    float defaultMass = carDefault.GetRearJoint()->GetBodyA()->GetMass();
    float defaultWheelRadius = ((b2CircleShape*)carDefault.GetRearJoint()->GetBodyB()->GetFixtureList()->GetShape())->m_radius;

    // 2. Modify vehicle config to heavy wheels & high density
    FILE* customCfg = fopen("tmp_custom_vehicle.cfg", "w");
    TEST_CHECK(customCfg != NULL, "Failed to create tmp_custom_vehicle.cfg");
    fprintf(customCfg, "[jeep]\n");
    fprintf(customCfg, "chassis_density = 4.5\n");
    fprintf(customCfg, "wheel_radius = 0.65\n");
    fclose(customCfg);

    bool loadedVeh = Config::LoadVehicles("tmp_custom_vehicle.cfg");
    TEST_CHECK(loadedVeh, "LoadVehicles custom config failed");

    PlayerCar carCustom(physics.GetWorld(), b2Vec2(10.0f, 2.0f), 0, 0, 0, 0);
    float customMass = carCustom.GetRearJoint()->GetBodyA()->GetMass();
    float customWheelRadius = ((b2CircleShape*)carCustom.GetRearJoint()->GetBodyB()->GetFixtureList()->GetShape())->m_radius;

    printf("  Default car: mass = %.2f kg, wheel_radius = %.2f m\n", defaultMass, defaultWheelRadius);
    printf("  Custom  car: mass = %.2f kg, wheel_radius = %.2f m\n", customMass, customWheelRadius);

    TEST_CHECK(customMass > defaultMass * 2.0f, "Custom chassis mass should increase with density");
    TEST_CHECK(feq(customWheelRadius, 0.65f), "Custom wheel radius should equal 0.65m");
    TEST_CHECK(feq(defaultWheelRadius, 0.40f), "Default wheel radius should equal 0.40m");
    remove("tmp_custom_vehicle.cfg");

    // Restore clean configs
    Config::LoadAll("");
    printf("  [PASS] Modifying external config dynamically changes vehicle physics without recompilation!\n");

    printf("\nAll Config unification tests PASSED successfully!\n");
    return 0;
}
