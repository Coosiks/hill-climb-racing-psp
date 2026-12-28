#ifndef HCR_PARTICLE_SYSTEM_H
#define HCR_PARTICLE_SYSTEM_H

#include <stdint.h>
#include "graphics/Renderer2D.h"
#include "graphics/Texture.h"

#define MAX_PARTICLES 128

enum ParticleType {
    PARTICLE_DIRT,
    PARTICLE_EXHAUST,
    PARTICLE_WEATHER,
    PARTICLE_THRUSTER
};

enum ParticleTexSlot {
    PTEX_SMOKE = 0,
    PTEX_WEATHER_SNOW = 1,
    PTEX_WEATHER_LEAF = 2,
    PTEX_THRUSTER = 3,
    PTEX_ALIEN_SLIME = 4,
    PTEX_PUMPKIN_DIRT = 5,
    PTEX_COUNT = 6
};

struct Particle {
    bool active;
    ParticleType type;
    uint8_t texSlot;
    uint8_t layer; // 0 = foreground (over world), 1 = behind terrain/chimneys
    float gravityScale;
    float x, y;
    float vx, vy;
    float life;
    float maxLife;
    float startSize;
    float endSize;
    uint32_t color; // AABBGGRR in little-endian format
    bool isDiesel;
};

class ParticleSystem {
public:
    static void Init();
    static void Shutdown();
    static void LoadPumpkinTexture();
    static void FreePumpkinTexture();
    static void Reset();
    static void Update(float dt, float worldGravityY = -9.8f);
    static void Render(); // Batches foreground particles (layer == 0) per texture slot
    static void RenderBehindTerrain(); // Batches behind-terrain particles (layer == 1)
    static void RenderLayer(uint8_t layer);

    static void SpawnParticle(float x, float y, float vx, float vy, float life,
                              float startSize, float endSize, uint32_t color,
                              ParticleType type = PARTICLE_DIRT,
                              int texSlot = PTEX_SMOKE,
                              float gravityScale = -999.0f,
                              uint8_t layer = 0);

    static void EmitWheelDirt(float wheelX, float wheelY, float wheelVx, float wheelVy, int stageType);
    static void EmitTireSmoke(float wheelX, float wheelY, float wheelVx, float alpha = 1.0f);
    static void EmitExhaust(float chassisX, float chassisY, float chassisVx, float chassisVy, bool isDiesel = false);
    static void EmitDieselExhaust(float x, float y, float chassisVx, float chassisVy, float throttleSmooth, float turbo, bool engineOn, float dt);
    static void EmitDieselSmoke1300(float x, float y, float chassisVx, float chassisVy, float throttle, float boost, float boostRateScale, bool engineOn, float dt, uint8_t layer = 0);
    static void EmitContinuousDieselSmoke(float x, float y, float chassisVx, float chassisVy, bool engineOn, float dt);
    static void EmitScrewFingerExhaust(float x, float y, float chassisVx, float chassisVy, float hudBoost, int engineLevel, bool engineOn, float dt);
    static void EmitMinibikeExhaust(float x, float y, float chassisVx, float chassisVy, float rpm, float hudBoost, bool throttle, bool engineOn, float dt);
    static void EmitDragsterExhaust(float x, float y, float chassisVx, float chassisVy, float rpm, float hudBoost, bool throttle, bool engineOn, float dt);
    static void EmitElectricPodSmoke(float x, float y, float vx, float sizeScale, uint32_t abgrColor);
    static void EmitWeather(float camX, float camY, int weatherType, float dt);

    static int GetActiveCount();
    static int GetMaxCapacity() { return MAX_PARTICLES; }
    static Texture* GetParticleTexture() { return &sTextures[PTEX_SMOKE]; }

private:
    static Particle sParticles[MAX_PARTICLES];
    static int sNextSlot;
    static Texture sTextures[PTEX_COUNT];
    static float sWeatherAccum;
    static bool sInitialized;
};

#endif // HCR_PARTICLE_SYSTEM_H

