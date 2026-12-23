#include "StageParallax.h"
#include "core/GameConstants.h"
#include <math.h>
#include <string.h>

static float WrapMod(float v, float period) {
    if (period <= 0.0f) return v;
    float r = fmodf(v, period);
    if (r < 0.0f) r += period;
    return r;
}

StageParallax::StageParallax()
    : mUniqueCount(0), mLayerCount(0), mStageType(0), mTime(0.0f) {
    for (int i = 0; i < MAX_LAYERS; ++i) {
        mUniquePaths[i][0] = '\0';
        mUniqueLowres[i] = false;
        mLayers[i].texPtr = NULL;
        mLayers[i].isLowres = false;
    }
}

StageParallax::~StageParallax() {
    Reset();
}

void StageParallax::Reset() {
    for (int i = 0; i < MAX_LAYERS; ++i) {
        mLayers[i].texPtr = NULL;
        mLayers[i].isLowres = false;
        mUniqueTex[i].Free();
        mUniquePaths[i][0] = '\0';
        mUniqueLowres[i] = false;
    }
    mUniqueCount = 0;
    mLayerCount = 0;
    mTime = 0.0f;
}

Texture* StageParallax::AcquireTexture(const char* texPath, bool* outIsLowres) {
    if (outIsLowres) *outIsLowres = false;
    if (!texPath || !texPath[0]) return NULL;
    for (int i = 0; i < mUniqueCount; ++i) {
        if (strcmp(mUniquePaths[i], texPath) == 0) {
            if (outIsLowres) *outIsLowres = mUniqueLowres[i];
            return (mUniqueTex[i].GetWidth() > 0) ? &mUniqueTex[i] : NULL;
        }
    }
    if (mUniqueCount >= MAX_LAYERS) return NULL;
    int idx = mUniqueCount++;
    snprintf(mUniquePaths[idx], sizeof(mUniquePaths[0]), "%s", texPath);
    bool loadedLowres = false;
#if defined(__PSP__)
    // Load 512x256 full-res RGBA8888 sky-bg-xmas.png directly (lowres-sky-bg-xmas.tex is 256x128 RGBA5551 -> blocky artifacts)
    if (strncmp(texPath, "assets/", 7) == 0 && strncmp(texPath + 7, "lowres-", 7) != 0 &&
        strcmp(texPath, "assets/sky-bg-xmas.png") != 0) {
        char lowPath[96];
        snprintf(lowPath, sizeof(lowPath), "assets/lowres-%s", texPath + 7);
        if (mUniqueTex[idx].LoadPNG(lowPath)) {
            loadedLowres = true;
        }
    }
#endif
    if (!loadedLowres && !mUniqueTex[idx].LoadPNG(texPath)) {
        mUniquePaths[idx][0] = '\0';
        mUniqueCount--;
        return NULL;
    }
    mUniqueLowres[idx] = loadedLowres;
    if (outIsLowres) *outIsLowres = loadedLowres;
    return &mUniqueTex[idx];
}

void StageParallax::AddLayer(const char* texPath, float speedX, float baseSpeedX, float scaleX, float scaleY,
                             float offX, float offY, float animSpeed, float animAmp, uint32_t color,
                             bool continuous, bool hasAnim, int zorder) {
    if (mLayerCount >= MAX_LAYERS || !texPath || !texPath[0]) return;
    LayerSlot& L = mLayers[mLayerCount];
    bool lowres = false;
    Texture* tp = AcquireTexture(texPath, &lowres);
    if (!tp) return;
    L.texPtr = tp;
    L.isLowres = lowres;
    L.speedX = speedX;
    L.baseSpeedX = baseSpeedX;
    L.baseSpeedY = 0.0f;
    L.scaleX = (scaleX > 0.05f) ? scaleX : 1.0f;
    L.scaleY = (scaleY > 0.05f) ? scaleY : 1.0f;
    L.offsetX = offX;
    L.offsetY = offY;
    L.animSpeed = animSpeed;
    L.animAmp = animAmp;
    L.color = (color != 0) ? color : 0xFFFFFFFF;
    L.continuous = continuous;
    L.hasAnimation = hasAnim;
    L.zorder = zorder;
    mLayerCount++;
}

void StageParallax::LoadForStage(int stageType, const StageConfig* cfg, const StgParallaxDef* stgLayers, int stgCount) {
    Reset();
    mStageType = stageType;

    // Exact original HCR Xmas sky layering (verified against real gameplay video):
    // 1) Full-height tiled sky-bg-xmas.png (bright crisp stars & snowflakes, NO gap to ground)
    // 2) sky-bg-xmas-fade.png ON TOP (alpha=0 at top, teal fog at bottom -> naturally fades lower stars into horizon mist!)
    if (mStageType == STAGE_XMAS) {
        AddLayer("assets/sky-bg-xmas.png",      0.03f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xF0FFFFFF, true, false, 0);
        AddLayer("assets/sky-bg-xmas-fade.png", 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xE0FFFFFF, true, false, 1);
        return;
    }

    // 1 & 2. Add compiled .stg parallax layers AND sky backdrop in strict zorder (-8..16)
    if (stgLayers && stgCount > 0) {
        for (int z = -8; z <= 16; ++z) {
            if (z == 0 && cfg && cfg->sky_texture[0]) {
                // Exact libgame_x86.so @ 0x96254: StageChristmas sky-bg-xmas-fade alpha = 0.5f over dark night sky gradient
                uint32_t skyCol = (mStageType == STAGE_XMAS) ? 0x80FFFFFF : 0xFFFFFFFF;
                AddLayer(cfg->sky_texture, 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, skyCol, true, false, 0);
            }
            for (int i = 0; i < stgCount; ++i) {
                if ((int)stgLayers[i].zorder != z) continue;
                AddLayer(stgLayers[i].texture, stgLayers[i].speedX, stgLayers[i].baseSpeedX,
                         stgLayers[i].scaleX, stgLayers[i].scaleY,
                         stgLayers[i].offsetX, stgLayers[i].offsetY,
                         stgLayers[i].animSpeed, stgLayers[i].animAmp,
                         stgLayers[i].color, stgLayers[i].continuous != 0,
                         stgLayers[i].hasAnimation != 0, z);
            }
        }
    } else if (cfg) {
        unsigned int skyTint = 0xFFFFFFFF;
        if (cfg->sky_texture[0]) {
            uint32_t xmasSkyTint = (mStageType == STAGE_XMAS) ? 0x80FFFFFF : skyTint;
            AddLayer(cfg->sky_texture, 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, xmasSkyTint, true, false, 0);
        }
        if (cfg->celestial_texture[0]) {
            AddLayer(cfg->celestial_texture, 0.01f, 0.0f, 0.8f, 0.8f, 360.0f, 32.0f, 0.0f, 0.0f, 0xEEFFFFFF, false, false, 2);
        }
        if (cfg->bg_far_texture[0]) {
            AddLayer(cfg->bg_far_texture, 0.14f, 0.0f, 1.0f, 1.0f, 0.0f, 40.0f, 0.0f, 0.0f, 0xD8FFFFFF, true, false, 1);
        }
        if (cfg->bg_mid_texture[0]) {
            AddLayer(cfg->bg_mid_texture, 0.30f, 0.0f, 1.0f, 1.0f, 120.0f, 75.0f, 0.0f, 0.0f, 0xE8FFFFFF, false, false, 4);
        }
    }

    // Curated atmospheric parallax backdrops for stages 10..19 where source assets exist
    // (always added when no .stg parallax layers are present)
    if (stgCount <= 0) {
        if (mStageType == STAGE_XMAS) {
            // Exact libgame_x86.so StageChristmas: [33]="sky-bg-xmas-fade" (alpha 0.5 over dark night gradient),
            // [32]="sky-bg-xmas" soft muted stars overlay, NO moon
            AddLayer("assets/sky-bg-xmas.png",      0.03f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0x44FFFFFF, true, false, 1);
        } else if (mStageType == STAGE_ALIENPLANET) {
            // Exact libgame_x86.so StageAlienPlanet: [33]="sky-bg-spacecraft" gradient ONLY ([32]=NULL, no moon, no clouds)
        } else if (mStageType == STAGE_NIGHT) {
            AddLayer("assets/sky-bg-night-fade.png", 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0x80FFFFFF, true, false, 1);
            AddLayer("assets/moon.png",              0.01f, 0.0f, 0.70f, 0.70f, 360.0f, 24.0f, 0.0f, 0.0f, 0xF0FFFFFF, false, false, 2);
        } else if (mStageType == STAGE_ROOFTOPS) {
            AddLayer("assets/building-02-body.png", 0.14f, 0.0f, 0.95f, 1.15f, 0.0f, 0.0f, 0.0f, 0.0f, 0xA0505870, true, false, 1);
            AddLayer("assets/moon.png",             0.01f, 0.0f, 0.55f, 0.55f, 355.0f, 24.0f, 0.0f, 0.0f, 0xD8E8F0FF, false, false, 2);
        } else if (mStageType == STAGE_HAUNTED) {
            AddLayer("assets/moon-halloween.png", 0.01f, 0.0f, 0.70f, 0.70f, 360.0f, 22.0f, 0.0f, 0.0f, 0xF0FFFFFF, false, false, 2);
            AddLayer("assets/haunted-bg.png",     0.12f, 0.0f, 1.0f,  1.0f,  0.0f,   20.0f, 0.0f, 0.0f, 0xE0FFFFFF, true,  false, 1);
        } else if (mStageType == STAGE_NORTHPOLE) {
            AddLayer("assets/moon-northpole.png", 0.01f, 0.0f, 0.70f, 0.70f, 360.0f, 22.0f, 0.0f, 0.0f, 0xF0FFFFFF, false, false, 2);
            AddLayer("assets/northpole-bg.png",   0.14f, 0.0f, 1.0f,  1.0f,  0.0f,   20.0f, 0.0f, 0.0f, 0xE8FFFFFF, true,  false, 1);
        }
    }
}

void StageParallax::Update(float dt) {
    mTime += dt;
}

void StageParallax::Render(float cameraX, float cameraY, float cameraZoom) {
    (void)cameraY;
    (void)cameraZoom;
    float camX = (cameraX < 0.0f) ? 0.0f : cameraX;

    if (mLayerCount <= 0) return;

    Renderer2D::SetupScreenSpace();
    const float sw = (float)PSP_SCREEN_WIDTH;
    const float sh = (float)PSP_SCREEN_HEIGHT;

    for (int i = 0; i < mLayerCount; ++i) {
        LayerSlot& L = mLayers[i];
        Texture* tex = L.texPtr;
        bool isLowresTex = L.isLowres;
        if (!tex || tex->GetWidth() <= 0 || tex->GetHeight() <= 0) continue;

        if (L.zorder == 0 && L.continuous) {
            if (mStageType == STAGE_MOON) {
                // Stretch 32x64 moon-bg.png to full screen height (272px -> 136px wide) and tile horizontally without vertical seam
                const float tileW = 136.0f;
                float uEnd = tex->GetMaxU();
                float vEnd = tex->GetMaxV();
                float scrollX = WrapMod(camX * 0.35f, tileW);
                for (float x = -scrollX; x < sw + tileW; x += tileW) {
                    Renderer2D::DrawQuad(tex, x, 0.0f, x + tileW + 0.5f, sh, 0.0f, 0.0f, uEnd, vEnd, L.color);
                }
                Renderer2D::FlushBatch();
                continue;
            }
            if (mStageType == STAGE_XMAS) {
                // Full-height 2-row tiled crisp star/snowflake field (zero gap down to snow horizon!)
                const float tileW = sw * 0.56f;
                const float tileH = sh * 0.50f;
                float uEnd = tex->GetMaxU();
                float vEnd = tex->GetMaxV();
                float scrollX = WrapMod(camX * 0.8f, tileW);
                for (float y = 0.0f; y < sh; y += tileH) {
                    for (float x = -scrollX; x < sw + tileW; x += tileW) {
                        Renderer2D::DrawQuad(tex, x, y, x + tileW + 0.5f, y + tileH + 0.5f, 0.0f, 0.0f, uEnd, vEnd, L.color);
                    }
                }
                Renderer2D::FlushBatch();
                continue;
            }
            // Sky backdrop stretched smoothly across viewport with seamless ping-pong horizontal drift
            float ping = 1.0f - fabsf(WrapMod(camX * 0.001f, 2.0f) - 1.0f);
            float uEnd = tex->GetMaxU();
            float vEnd = tex->GetMaxV();
            float uOff = ping * (uEnd * 0.20f);
            Renderer2D::DrawQuad(tex, 0.0f, 0.0f, sw, sh, uOff, 0.0f, uEnd - (uEnd * 0.20f - uOff), vEnd, L.color);
            Renderer2D::FlushBatch();
            continue;
        }
        if (mStageType == STAGE_XMAS && L.zorder == 1 && L.continuous) {
            // sky-bg-xmas-fade.png ON TOP of stars: transparent at top, soft teal fog toward the snow horizon
            Renderer2D::DrawQuad(tex, 0.0f, 0.0f, sw, sh, 0.0f, 0.0f, tex->GetMaxU(), tex->GetMaxV(), L.color);
            Renderer2D::FlushBatch();
            continue;
        }

        // Virtual PSP scale normalization: keep lowres- (PSP 0.5x) and >512px PC textures at identical screen sizes
        float resNorm = 1.0f;
        if (isLowresTex) {
            resNorm = 2.0f;
        } else if (tex->GetWidth() > 512 || tex->GetHeight() > 512) {
            resNorm = 0.5f;
        }
        float texW = (float)tex->GetWidth() * resNorm * L.scaleX;
        float texH = (float)tex->GetHeight() * resNorm * L.scaleY;
        if (texW < 32.0f) texW = 64.0f;
        if (texH < 32.0f) texH = 64.0f;
        // Fit tall source textures cleanly inside PSP 480x272 screen space
        float maxH = sh * 0.92f;
        if (L.zorder == 2 && !L.continuous) {
            maxH = sh * 0.30f; // Celestial bodies (~81px max)
        } else if (L.zorder >= 4) {
            maxH = sh * 0.65f; // Background trees (~176px max)
        }
        if (texH > maxH) {
            float fit = maxH / texH;
            texW *= fit;
            texH *= fit;
        }

        float effSpeed = L.speedX * 4.0f;
        if (effSpeed > 0.65f * (float)PTM_RATIO) effSpeed = 0.65f * (float)PTM_RATIO;
        float worldTravel = cameraX * effSpeed + mTime * L.baseSpeedX * 26.0f;
        float bobY = L.hasAnimation ? (sinf(mTime * (L.animSpeed * 24.0f + 1.5f) + (float)i) * (4.0f + L.animAmp * 45.0f)) : 0.0f;
        float camOffsetY = cameraY * (fminf(L.speedX, 1.0f) * 2.5f);
        float clampedOffY = (L.offsetY < -120.0f) ? -120.0f : L.offsetY;
        float baseY = sh - texH - clampedOffY * 0.25f + camOffsetY + bobY;
        if (L.zorder == 2 && !L.continuous) {
            // Celestial bodies & clouds anchor high in the upper sky (8..65 px) instead of behind hills
            baseY = fabsf(L.offsetY) * 0.35f + 8.0f + bobY;
            if (baseY < 8.0f) baseY = 8.0f;
            if (baseY > 65.0f) baseY = 65.0f;
        } else {
            if (baseY > sh - texH * 0.45f) baseY = sh - texH * 0.45f;
            if (baseY < -texH * 0.45f) baseY = -texH * 0.45f;
        }

        if (L.continuous) {
            float scroll = WrapMod(worldTravel - L.offsetX * 0.25f, texW);
            for (float x = -scroll; x < sw; x += texW) {
                Renderer2D::DrawSpriteScreen(tex, x, baseY, texW + 1.0f, texH, L.color);
            }
        } else {
            float period = (L.zorder == 2) ? 900.0f : 560.0f;
            float x = period - WrapMod(worldTravel - L.offsetX, period) - texW * 0.5f;
            Renderer2D::DrawSpriteScreen(tex, x, baseY, texW, texH, L.color);
        }
    }
    Renderer2D::FlushBatch();
}
