#include "graphics/ParticleSystem.h"
#include "core/GameConstants.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

Particle ParticleSystem::sParticles[MAX_PARTICLES];
int ParticleSystem::sNextSlot = 0;
Texture ParticleSystem::sTextures[PTEX_COUNT];
float ParticleSystem::sWeatherAccum = 0.0f;
bool ParticleSystem::sInitialized = false;

static inline float clampf_ps(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float RandFloat(float minVal, float maxVal) {
    float r = (float)rand() / (float)RAND_MAX;
    return minVal + r * (maxVal - minVal);
}

void ParticleSystem::Init() {
    Reset();
    if (!sInitialized) {
        sTextures[PTEX_SMOKE].LoadPNG("assets/smoke.png");
        if (!sTextures[PTEX_WEATHER_SNOW].LoadPNG("assets/snow.png")) {
            sTextures[PTEX_WEATHER_SNOW].LoadPNG("assets/smoke.png");
        }
        if (!sTextures[PTEX_WEATHER_LEAF].LoadPNG("assets/leaf1.png")) {
            sTextures[PTEX_WEATHER_LEAF].LoadPNG("assets/smoke.png");
        }
        if (!sTextures[PTEX_THRUSTER].LoadPNG("assets/particle_thruster.png")) {
            sTextures[PTEX_THRUSTER].LoadPNG("assets/smoke.png");
        }
        if (!sTextures[PTEX_ALIEN_SLIME].LoadPNG("assets/alien-slime.png")) {
            sTextures[PTEX_ALIEN_SLIME].LoadPNG("assets/smoke.png");
        }
        sInitialized = true;
    }
}

void ParticleSystem::Shutdown() {
    for (int i = 0; i < PTEX_COUNT; ++i) {
        sTextures[i].Free();
    }
    sInitialized = false;
}

void ParticleSystem::LoadPumpkinTexture() {
    if (sTextures[PTEX_PUMPKIN_DIRT].GetWidth() == 0) {
        if (!sTextures[PTEX_PUMPKIN_DIRT].LoadPNG("assets/dirt-pumpkin.png")) {
            sTextures[PTEX_PUMPKIN_DIRT].LoadPNG("assets/smoke.png");
        }
    }
}

void ParticleSystem::FreePumpkinTexture() {
    sTextures[PTEX_PUMPKIN_DIRT].Free();
}

void ParticleSystem::Reset() {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        sParticles[i].active = false;
        sParticles[i].life = 0.0f;
        sParticles[i].texSlot = PTEX_SMOKE;
        sParticles[i].layer = 0;
        sParticles[i].gravityScale = 1.0f;
    }
    sNextSlot = 0;
    sWeatherAccum = 0.0f;
}

void ParticleSystem::SpawnParticle(float x, float y, float vx, float vy, float life,
                                  float startSize, float endSize, uint32_t color,
                                  ParticleType type, int texSlot, float gravityScale,
                                  uint8_t layer) {
    if (life <= 0.0f) return;

    // Zero-alloc fixed capacity ring buffer / find inactive slot
    int slot = -1;
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        int idx = (sNextSlot + i) % MAX_PARTICLES;
        if (!sParticles[idx].active) {
            slot = idx;
            break;
        }
    }
    if (slot == -1) {
        // Pool is full: overwrite oldest circular slot (deterministic FIFO behavior)
        slot = sNextSlot;
    }
    sNextSlot = (slot + 1) % MAX_PARTICLES;

    if (texSlot < 0 || texSlot >= PTEX_COUNT) texSlot = PTEX_SMOKE;
    float gScale = gravityScale;
    if (gScale < -100.0f) {
        if (type == PARTICLE_DIRT) gScale = 1.0f;
        else if (type == PARTICLE_EXHAUST) gScale = -0.15f;
        else if (type == PARTICLE_WEATHER) gScale = 0.08f;
        else gScale = 0.0f;
    }

    Particle& p = sParticles[slot];
    p.active = true;
    p.type = type;
    p.texSlot = (uint8_t)texSlot;
    p.layer = layer;
    p.gravityScale = gScale;
    p.x = x;
    p.y = y;
    p.vx = vx;
    p.vy = vy;
    p.life = life;
    p.maxLife = life;
    p.startSize = startSize;
    p.endSize = endSize;
    p.color = color;
    p.isDiesel = false;
}

void ParticleSystem::Update(float dt, float worldGravityY) {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        Particle& p = sParticles[i];
        if (!p.active) continue;

        p.life -= dt;
        if (p.life <= 0.0f) {
            p.active = false;
            continue;
        }

        p.x += p.vx * dt;
        p.y += p.vy * dt;
        if (p.isDiesel) {
            p.vy += 1.8f * dt;
        } else {
            p.vy += worldGravityY * p.gravityScale * dt;
        }

        if (p.type == PARTICLE_EXHAUST) {
            p.vx *= 0.95f;
        } else if (p.type == PARTICLE_WEATHER) {
            p.vx += sinf(p.life * 6.0f + (float)i) * 0.45f * dt;
        }
    }
}

void ParticleSystem::Render() {
    RenderLayer(0);
}

void ParticleSystem::RenderBehindTerrain() {
    RenderLayer(1);
}

void ParticleSystem::RenderLayer(uint8_t layer) {
    // Render grouped by texture slot so same-texture particles batch cleanly
    for (int slot = 0; slot < PTEX_COUNT; ++slot) {
        Texture* tex = &sTextures[slot];
        if (tex->GetWidth() <= 0) tex = &sTextures[PTEX_SMOKE];
        for (int i = 0; i < MAX_PARTICLES; ++i) {
            const Particle& p = sParticles[i];
            if (!p.active || p.layer != layer || (int)p.texSlot != slot) continue;

            float t = 1.0f - (p.life / p.maxLife);
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;

            float size = p.startSize + t * (p.endSize - p.startSize);

            uint32_t color;
            if (p.isDiesel) {
                uint8_t r0 = (uint8_t)(p.color & 0xFF);
                uint8_t g0 = (uint8_t)((p.color >> 8) & 0xFF);
                uint8_t b0 = (uint8_t)((p.color >> 16) & 0xFF);
                uint8_t a0 = (uint8_t)((p.color >> 24) & 0xFF);
                float invT = 1.0f - t;
                uint8_t r = (uint8_t)((float)r0 * invT);
                uint8_t g = (uint8_t)((float)g0 * invT);
                uint8_t b = (uint8_t)((float)b0 * invT);
                uint8_t a = (uint8_t)((float)a0 * invT);
                color = ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
            } else {
                uint8_t origA = (uint8_t)((p.color >> 24) & 0xFF);
                uint8_t a = (uint8_t)((float)origA * (1.0f - t));
                color = (p.color & 0x00FFFFFF) | ((uint32_t)a << 24);
            }

            Renderer2D::DrawSprite(tex, p.x, p.y, size, size, 0.0f, color);
        }
    }
}

void ParticleSystem::EmitWheelDirt(float wheelX, float wheelY, float wheelVx, float wheelVy, int stageType) {
    // Stage-specific dirt color (AABBGGRR in little-endian / RGBA8888)
    uint32_t dirtColor;
    switch (stageType) {
        case STAGE_DESERT:
            dirtColor = 0xD050A0D0; // Golden sand
            break;
        case STAGE_ARCTIC:
            dirtColor = 0xD0FFFFFF; // White snow
            break;
        case STAGE_MOON:
            dirtColor = 0xD0A0A0A0; // Pale grey lunar regolith
            break;
        case STAGE_HIGHWAY:
            dirtColor = 0xC0404040; // Dark tire smoke / asphalt grit
            break;
        case STAGE_CAVE:
            dirtColor = 0xD0203040; // Dark rocky subterranean dirt
            break;
        case STAGE_MARS:
            dirtColor = 0xD02040C0; // Crimson martian dust
            break;
        case STAGE_FOREST:
            dirtColor = 0xD0204030; // Dark forest loam / moss
            break;
        case STAGE_MOUNTAIN:
            dirtColor = 0xD0506070; // Alpine rock / slate grey
            break;
        case STAGE_MUDPOOL:
            dirtColor = 0xD0102030; // Dark viscous swamp mud
            break;
        case STAGE_XMAS:
            dirtColor = 0xD8FFFFFF; // Crisp holiday snow
            break;
        case STAGE_ALIENPLANET:
            dirtColor = 0xD0905070; // Alien violet-slate dust
            break;
        case STAGE_ARCTICCAVE:
            dirtColor = 0xD0FFE8D0; // Pale icy blue-white frost
            break;
        case STAGE_VOLCANO:
            dirtColor = 0xD0202848; // Volcanic ash & warm ember grit
            break;
        case STAGE_BEACH:
            dirtColor = 0xD080C8E8; // Light warm beach sand
            break;
        case STAGE_ROLLERCOASTER:
            dirtColor = 0xC0506078; // Track grit
            break;
        case STAGE_NIGHT:
            dirtColor = 0xD0384840; // Cool dark earth
            break;
        case STAGE_ROOFTOPS:
            dirtColor = 0xC0606068; // Concrete / tar gravel
            break;
        case STAGE_HAUNTED:
            dirtColor = 0xD0283828; // Dark mossy grave dirt
            break;
        case STAGE_NORTHPOLE:
            dirtColor = 0xD8FFF8F0; // Crisp arctic snow
            break;
        case STAGE_COUNTRYSIDE:
        default:
            dirtColor = 0xD0306080; // Earth brown dirt
            break;
    }

    if (stageType == STAGE_ALIENPLANET) {
        // Exact libgame_x86.so alien-slime.plist (vtable[40] @ 0x13f55a): maxParticles=200, life=0.6, white tint, droplet splatter
        float vx = -wheelVx * 0.45f + RandFloat(-1.3f, 1.3f);
        float vy = RandFloat(1.2f, 3.6f);
        SpawnParticle(wheelX, wheelY, vx, vy, 0.60f, 0.16f, 0.24f, 0xFFFFFFFF, PARTICLE_DIRT, PTEX_ALIEN_SLIME, 1.0f);
        return;
    }
    if (stageType == STAGE_ARCTICCAVE || stageType == STAGE_XMAS || stageType == STAGE_ARCTIC) {
        // Exact libgame_x86.so snow.plist (vtable[40]): wheel snow spray
        float vx = -wheelVx * 0.4f + RandFloat(-1.2f, 1.2f);
        float vy = RandFloat(1.0f, 3.4f);
        SpawnParticle(wheelX, wheelY, vx, vy, 0.50f, 0.14f, 0.28f, 0xE8FFFFFF, PARTICLE_DIRT, PTEX_WEATHER_SNOW, 0.85f);
        return;
    }

    float vx = -wheelVx * 0.4f + RandFloat(-1.2f, 1.2f);
    float vy = RandFloat(1.0f, 3.5f);
    float life = RandFloat(0.30f, 0.60f);
    float startSize = RandFloat(0.12f, 0.20f);
    float endSize = RandFloat(0.25f, 0.40f);

    SpawnParticle(wheelX, wheelY, vx, vy, life, startSize, endSize, dirtColor, PARTICLE_DIRT);
}

void ParticleSystem::EmitTireSmoke(float wheelX, float wheelY, float wheelVx, float alpha) {
    float aClamp = (alpha < 0.0f) ? 0.0f : ((alpha > 1.0f) ? 1.0f : alpha);
    uint8_t a = (uint8_t)(aClamp * 255.0f);
    if (a == 0) return;

    float vx = wheelVx * 0.15f + RandFloat(-0.6f, 0.6f);
    float vy = RandFloat(0.4f, 1.3f);
    float life = RandFloat(0.60f, 0.80f);
    float startSize = RandFloat(0.22f, 0.34f);
    float endSize = RandFloat(0.55f, 0.85f);
    uint32_t smokeColor = ((uint32_t)a << 24) | 0x00FFFFFFu;

    SpawnParticle(wheelX, wheelY, vx, vy, life, startSize, endSize, smokeColor, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
}

void ParticleSystem::EmitElectricPodSmoke(float x, float y, float vx, float sizeScale, uint32_t abgrColor) {
    float pVx = vx * 0.2f + RandFloat(-0.6f, 0.6f);
    float pVy = RandFloat(0.6f, 1.5f);
    float life = RandFloat(0.60f, 0.80f);
    float startSize = sizeScale * RandFloat(0.25f, 0.40f);
    if (startSize < 0.03f) startSize = 0.03f;
    float endSize = startSize * 2.5f;
    SpawnParticle(x, y, pVx, pVy, life, startSize, endSize, abgrColor, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
}

void ParticleSystem::EmitDieselExhaust(float x, float y, float chassisVx, float chassisVy, float throttleSmooth, float turbo, bool engineOn, float dt) {
    static float sDieselSmokeAccum = 0.0f;
    if (!engineOn || dt <= 0.0f) {
        sDieselSmokeAccum = 0.0f;
        return;
    }
    float s = throttleSmooth + turbo;
    float u = s * 0.25f;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    if (u <= 0.005f) {
        sDieselSmokeAccum = 0.0f;
        return;
    }

    float rate = 30.0f + 20.0f * u;
    sDieselSmokeAccum += rate * dt;
    if (sDieselSmokeAccum > 8.0f) sDieselSmokeAccum = 8.0f;

    float c = 1.0f - 0.80f * u;
    if (c < 0.0f) c = 0.0f;
    if (c > 1.0f) c = 1.0f;
    uint8_t rgb = (uint8_t)(c * 255.0f);
    uint8_t a = (uint8_t)(u * 255.0f);
    uint32_t col = ((uint32_t)a << 24) | ((uint32_t)rgb << 16) | ((uint32_t)rgb << 8) | (uint32_t)rgb;

    float finishSize = 1.75f + 2.50f * u;
    while (sDieselSmokeAccum >= 1.0f) {
        sDieselSmokeAccum -= 1.0f;
        float vx = 0.35f * chassisVx - 0.75f * s + RandFloat(-1.0f, 1.0f);
        float vy = 0.35f * chassisVy + 0.85f * s + RandFloat(-1.0f, 1.0f);
        SpawnParticle(x, y, vx, vy, 0.70f, 0.75f, finishSize, col, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
        int lastIdx = (sNextSlot + MAX_PARTICLES - 1) % MAX_PARTICLES;
        sParticles[lastIdx].isDiesel = true;
    }
}

void ParticleSystem::EmitDieselSmoke1300(float x, float y, float chassisVx, float chassisVy, float throttle, float boost, float boostRateScale, bool engineOn, float dt, uint8_t layer) {
    // Exact 1:1 libgame_x86.so dieselsmoke.plist emitter (tractor 0x12d7ef, truck 0x135ee4, dragster 0xdafc6, hippievan 0xed72a)
    static float sDiesel1300Accum = 0.0f;
    if (!engineOn || dt <= 0.0f) {
        sDiesel1300Accum = 0.0f;
        return;
    }
    float uCol = clampf_ps((1.75f * throttle + boost) * 0.25f, 0.0f, 1.0f);
    if (uCol <= 0.005f) {
        sDiesel1300Accum = 0.0f;
        return;
    }
    float uRate = clampf_ps((throttle + boost * boostRateScale) * 0.25f, 0.0f, 1.0f);
    float uSize = clampf_ps((throttle + boost) * 0.35f, 0.0f, 1.0f);
    float rate = 30.0f + 20.0f * uRate;
    sDiesel1300Accum += rate * dt;
    if (sDiesel1300Accum > 8.0f) sDiesel1300Accum = 8.0f;

    float c = 1.0f - 0.80f * uCol;
    uint8_t rgb = (uint8_t)(c * 255.0f);
    uint8_t a = (uint8_t)(uCol * 255.0f);
    uint32_t col = ((uint32_t)a << 24) | ((uint32_t)rgb << 16) | ((uint32_t)rgb << 8) | (uint32_t)rgb;

    float finishSize = 1.75f + 3.25f * uSize;
    float s = throttle + boost;
    while (sDiesel1300Accum >= 1.0f) {
        sDiesel1300Accum -= 1.0f;
        float vx = 0.35f * chassisVx - 0.65f * s + RandFloat(-0.8f, 0.8f);
        float vy = 0.35f * chassisVy + 0.85f * s + RandFloat(-0.6f, 0.9f);
        SpawnParticle(x, y, vx, vy, 0.70f, 0.75f, finishSize, col, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f, layer);
        int lastIdx = (sNextSlot + MAX_PARTICLES - 1) % MAX_PARTICLES;
        sParticles[lastIdx].isDiesel = true;
    }
}

void ParticleSystem::EmitContinuousDieselSmoke(float x, float y, float chassisVx, float chassisVy, bool engineOn, float dt) {
    static float sContDieselAccum = 0.0f;
    if (!engineOn || dt <= 0.0f) {
        sContDieselAccum = 0.0f;
        return;
    }
    sContDieselAccum += 10.0f * dt;
    if (sContDieselAccum > 4.0f) sContDieselAccum = 4.0f;
    while (sContDieselAccum >= 1.0f) {
        sContDieselAccum -= 1.0f;
        float vx = 0.35f * chassisVx + RandFloat(-0.6f, 0.6f);
        float vy = 0.35f * chassisVy + RandFloat(0.6f, 1.4f);
        SpawnParticle(x, y, vx, vy, 0.70f, 0.75f, 1.50f, 0xC0DCDCDCu, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
        int lastIdx = (sNextSlot + MAX_PARTICLES - 1) % MAX_PARTICLES;
        sParticles[lastIdx].isDiesel = true;
    }
}

void ParticleSystem::EmitScrewFingerExhaust(float x, float y, float chassisVx, float chassisVy, float hudBoost, int engineLevel, bool engineOn, float dt) {
    // Exact 1:1 libgame_x86.so ScrewFinger dieselsmoke.plist (0x117bd1..0x117d5d)
    static float sScrewSmokeAccum = 0.0f;
    if (!engineOn || dt <= 0.0f) {
        sScrewSmokeAccum = 0.0f;
        return;
    }
    int eng0 = (engineLevel > 1) ? (engineLevel - 1) : 0;
    float rBoost = clampf_ps(hudBoost * 0.02f, 0.0f, 1.25f);
    float rate = 30.0f + (float)eng0 + 20.0f * rBoost;
    sScrewSmokeAccum += rate * dt;
    if (sScrewSmokeAccum > 8.0f) sScrewSmokeAccum = 8.0f;

    float u = clampf_ps((hudBoost + 0.5f) * 0.25f, 0.0f, 1.0f);
    float c = 1.0f - 0.80f * u;
    uint8_t rgb = (uint8_t)(c * 255.0f);
    uint8_t a = (uint8_t)(u * 255.0f);
    uint32_t col = ((uint32_t)a << 24) | ((uint32_t)rgb << 16) | ((uint32_t)rgb << 8) | (uint32_t)rgb;

    float u2 = clampf_ps(hudBoost * 0.1f, 0.0f, 1.0f);
    float finishSize = 1.75f + (float)eng0 * 0.05f + 2.25f * u2;

    while (sScrewSmokeAccum >= 1.0f) {
        sScrewSmokeAccum -= 1.0f;
        float vx = 0.25f * chassisVx - 1.35f * (0.6f + 0.5f * u) + RandFloat(-0.35f, 0.35f);
        float vy = 0.25f * chassisVy + 0.55f * (0.6f + 0.5f * u) + RandFloat(-0.25f, 0.35f);
        SpawnParticle(x, y, vx, vy, 0.70f, 0.75f, finishSize, col, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
        int lastIdx = (sNextSlot + MAX_PARTICLES - 1) % MAX_PARTICLES;
        sParticles[lastIdx].isDiesel = true;
    }
}

void ParticleSystem::EmitMinibikeExhaust(float x, float y, float chassisVx, float chassisVy, float rpm, float hudBoost, bool throttle, bool engineOn, float dt) {
    (void)rpm;
    static float sMbSmokeAccum = 0.0f;
    static float sMbFireAccum = 0.0f;
    if (!engineOn || dt <= 0.0f) {
        sMbSmokeAccum = 0.0f;
        sMbFireAccum = 0.0f;
        return;
    }
    // Exact 1:1 libgame_x86.so minibikesmoke.plist (0xffc6c..0xffd82): silent/invisible at idle (u == 0)
    float thr = throttle ? 1.0f : 0.0f;
    float s = thr + hudBoost;
    float u = clampf_ps(s * 0.25f, 0.0f, 1.0f);
    if (u > 0.005f) {
        float rate = 30.0f + 20.0f * u;
        sMbSmokeAccum += rate * dt;
        if (sMbSmokeAccum > 8.0f) sMbSmokeAccum = 8.0f;

        float r = 1.0f - 0.5f * u;
        float g = 1.0f - 0.5f * u;
        float b = 1.0f - 0.7f * u;
        uint32_t col = ((uint32_t)(uint8_t)(u * 255.0f) << 24)
                     | ((uint32_t)(uint8_t)(b * 255.0f) << 16)
                     | ((uint32_t)(uint8_t)(g * 255.0f) << 8)
                     | (uint32_t)(uint8_t)(r * 255.0f);
        while (sMbSmokeAccum >= 1.0f) {
            sMbSmokeAccum -= 1.0f;
            float vx = 0.25f * chassisVx - RandFloat(1.0f, 2.2f);
            float vy = 0.25f * chassisVy + RandFloat(0.2f, 0.9f);
            SpawnParticle(x, y, vx, vy, 0.80f, 0.40f, 2.0f, col, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
            int lastIdx = (sNextSlot + MAX_PARTICLES - 1) % MAX_PARTICLES;
            sParticles[lastIdx].isDiesel = true;
        }
    } else {
        sMbSmokeAccum = 0.0f;
    }

    // Exact 1:1 minibikefire.plist (0xfefd9): short orange/blue backfire pop under throttle
    if (throttle && u > 0.20f) {
        sMbFireAccum += (50.0f + 10.0f * u) * dt;
        if (sMbFireAccum > 6.0f) sMbFireAccum = 6.0f;
        while (sMbFireAccum >= 1.0f) {
            sMbFireAccum -= 1.0f;
            float vx = 0.3f * chassisVx - RandFloat(1.6f, 3.0f);
            float vy = 0.3f * chassisVy + RandFloat(-0.3f, 0.4f);
            uint32_t fireCol = (u > 0.65f) ? 0xCCFF8830u : 0xCC20A0FFu;
            SpawnParticle(x, y, vx, vy, 0.10f, 0.26f, 0.10f, fireCol, PARTICLE_THRUSTER, PTEX_THRUSTER, 0.0f);
        }
    } else {
        sMbFireAccum = 0.0f;
    }
}

void ParticleSystem::EmitDragsterExhaust(float x, float y, float chassisVx, float chassisVy, float rpm, float hudBoost, bool throttle, bool engineOn, float dt) {
    (void)rpm;
    // Exact 1:1 libgame_x86.so PlayerCarDragster (0xdafc6..0xdb158): dieselsmoke.plist ONLY (no fire plist, no idle smoke)
    EmitDieselSmoke1300(x, y, chassisVx, chassisVy, throttle ? 1.0f : 0.0f, hudBoost, 0.1f, engineOn, dt);
}

void ParticleSystem::EmitExhaust(float chassisX, float chassisY, float chassisVx, float chassisVy, bool isDiesel) {
    (void)chassisVy;
    if (isDiesel) {
        float ang = (140.0f + RandFloat(-65.0f, 65.0f)) * (3.14159265f / 180.0f);
        float spd = RandFloat(1.6f, 2.8f);
        float vx = chassisVx * 0.25f + cosf(ang) * spd;
        float vy = sinf(ang) * spd;
        float life = RandFloat(0.60f, 0.80f);
        float startSize = RandFloat(0.24f, 0.38f);
        float endSize = RandFloat(0.75f, 1.10f);
        SpawnParticle(chassisX, chassisY, vx, vy, life, startSize, endSize, 0xD2DCDCDC, PARTICLE_EXHAUST, PTEX_SMOKE, 0.0f);
        int lastIdx = (sNextSlot + MAX_PARTICLES - 1) % MAX_PARTICLES;
        sParticles[lastIdx].isDiesel = true;
        return;
    }
    float vx = chassisVx * 0.2f - RandFloat(0.5f, 1.5f);
    float vy = RandFloat(0.2f, 1.0f);
    float life = RandFloat(0.35f, 0.70f);
    float startSize = RandFloat(0.10f, 0.16f);
    float endSize = RandFloat(0.35f, 0.55f);
    uint32_t smokeColor = 0x80808080; // Translucent smoke grey

    SpawnParticle(chassisX, chassisY, vx, vy, life, startSize, endSize, smokeColor, PARTICLE_EXHAUST);
}

void ParticleSystem::EmitWeather(float camX, float camY, int weatherType, float dt) {
    if (weatherType <= 0 || dt <= 0.0f) return;
    sWeatherAccum += dt * 9.0f;
    while (sWeatherAccum >= 1.0f) {
        sWeatherAccum -= 1.0f;
        float sx = camX + RandFloat(-9.0f, 11.0f);
        float sy = camY + RandFloat(3.5f, 6.0f);
        int texSlot = PTEX_SMOKE;
        uint32_t col = 0xB0FFFFFF;
        float vx = RandFloat(-1.4f, -0.4f);
        float vy = RandFloat(-1.8f, -0.7f);
        float sz = RandFloat(0.20f, 0.34f);
        float gScale = 0.06f;

        if (weatherType == 1) { // SNOW (soft round flakes)
            texSlot = PTEX_WEATHER_SNOW;
            col = 0xC8FFFFFF;
            sz = RandFloat(0.20f, 0.30f);
            vx = RandFloat(-0.9f, -0.2f);
            vy = RandFloat(-1.5f, -0.7f);
            gScale = 0.04f;
        } else if (weatherType == 2) { // VOLCANIC ASH / EMBERS
            texSlot = PTEX_SMOKE;
            col = (rand() % 3 == 0) ? 0xC02860FF : 0x90505060;
            sy = camY + RandFloat(-2.5f, 1.5f);
            vy = RandFloat(0.25f, 0.95f);
            gScale = -0.02f;
        } else if (weatherType == 3) { // MIST / FACTORY STEAM
            texSlot = PTEX_SMOKE;
            col = 0x48D0D8E0;
            sy = camY + RandFloat(-1.8f, 1.5f);
            vy = RandFloat(0.1f, 0.45f);
            sz = RandFloat(0.85f, 1.45f);
            gScale = 0.0f;
        } else if (weatherType == 4) { // TOXIC SPORES
            texSlot = PTEX_SMOKE;
            col = 0xA830FF68;
            vy = RandFloat(-0.3f, 0.6f);
            gScale = 0.02f;
        } else if (weatherType == 5) { // AUTUMN/FOREST LEAVES
            texSlot = PTEX_WEATHER_LEAF;
            col = 0xD83890E8;
            vx = RandFloat(-2.2f, -0.8f);
            vy = RandFloat(-1.6f, -0.7f);
            sz = RandFloat(0.24f, 0.38f);
        }
        SpawnParticle(sx, sy, vx, vy, RandFloat(2.0f, 3.2f), sz, sz * 0.9f, col, PARTICLE_WEATHER, texSlot, gScale);
    }
}

int ParticleSystem::GetActiveCount() {
    int count = 0;
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        if (sParticles[i].active) count++;
    }
    return count;
}

