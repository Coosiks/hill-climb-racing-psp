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
    : mUniqueCount(0), mLayerCount(0), mStageType(0), mTime(0.0f), mMoonTime(0.0f) {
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
    mMoonTime = 0.0f;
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
    // Load 512x256 full-res sky/bg/moon textures directly (avoid 1-bit alpha / 2x stretch)
    if (strncmp(texPath, "assets/", 7) == 0 && strncmp(texPath + 7, "lowres-", 7) != 0 &&
        strcmp(texPath, "assets/sky-bg-xmas.png") != 0 &&
        strcmp(texPath, "assets/sky-bg-night.png") != 0 &&
        strcmp(texPath, "assets/haunted-bg.png") != 0 &&
        strcmp(texPath, "assets/moon-halloween.png") != 0 &&
        strcmp(texPath, "assets/northpole-bg.png") != 0 &&
        strcmp(texPath, "assets/moon-northpole.png") != 0) {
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

    // Exact libgame_x86.so StageChristmas sky layering (@ 0x9622f..0x962d9, vt[0x88] 512x256):
    // 1) sky-bg-xmas.png (stars & snowflakes, NO moon, NO distant hills)
    // 2) sky-bg-xmas-fade.png ON TOP with exact alpha = 0.5f (0x80FFFFFF)
    if (mStageType == STAGE_XMAS) {
        AddLayer("assets/sky-bg-xmas.png",      0.03f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF, true, false, 0);
        AddLayer("assets/sky-bg-xmas-fade.png", 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0x80FFFFFF, true, false, 1);
        return;
    }

    // 1 & 2. Add compiled .stg parallax layers AND sky backdrop in strict zorder (-8..16)
    if (stgLayers && stgCount > 0) {
        for (int z = -8; z <= 16; ++z) {
            if (z == 0 && cfg && cfg->sky_texture[0]) {
                AddLayer(cfg->sky_texture, 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF, true, false, 0);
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
            AddLayer(cfg->sky_texture, 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, skyTint, true, false, 0);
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
        if (mStageType == STAGE_ALIENPLANET) {
            // Exact libgame_x86.so StageAlienPlanet: [33]="sky-bg-spacecraft" gradient ONLY ([32]=NULL, no moon, no clouds)
        } else if (mStageType == STAGE_NIGHT) {
            AddLayer("assets/sky-bg-night-fade.png", 0.02f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0x80FFFFFF, true, false, 1);
            AddLayer("assets/moon.png",              0.01f, 0.0f, 0.16f, 0.16f, 360.0f, 24.0f, 0.0f, 0.0f, 0xF0FFFFFF, false, false, 2);
        } else if (mStageType == STAGE_ROOFTOPS) {
            // Exact libgame_x86.so StageRoofTops: vt[0x1c0]=0 (no moon), vt[0x1e0]=0 (no bg houses)
        } else if (mStageType == STAGE_HAUNTED) {
            // moon-halloween.png is 256x256; scale 0.56f -> ~143px on 480x272 (52.7% height, 1:1 Sky::init 256/480 = 53.3%)
            AddLayer("assets/moon-halloween.png", 0.01f, 0.0f, 0.56f, 0.56f, 360.0f, 22.0f, 0.0f, 0.0f, 0xFFC8C8C8, false, false, 2);
            AddLayer("assets/haunted-bg.png",     0.12f, 0.0f, 1.0f,  1.0f,  0.0f,   20.0f, 0.0f, 0.0f, 0xFFFFFFFF, true,  false, 1);
        } else if (mStageType == STAGE_NORTHPOLE) {
            // Sky::init @ 0xb7891..0xb78e8, Sky::update @ 0xb755c..0xb766b:
            // scale 0.44f (~112px on 480x272), tint 0xFFC8C8C8, moving cosine-arc moon, crisp RGBA8888 northpole-bg
            AddLayer("assets/moon-northpole.png", 0.01f, 0.0f, 0.44f, 0.44f, 76.0f, 66.0f, 0.0f, 0.0f, 0xFFC8C8C8, false, false, 2);
            AddLayer("assets/northpole-bg.png",   0.14f, 0.0f, 1.0f,  1.0f,  0.0f,  20.0f, 0.0f, 0.0f, 0xFFFFFFFF, true,  false, 1);
        }
    }
}

void StageParallax::Update(float dt) {
    mTime += dt;
    mMoonTime += dt;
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
            if (mStageType == STAGE_NIGHT) {
                // 1:1 original scale (256/480 = 53.3% screen height) -> static 2x2 grid of 290x145 px tiles, parallax = 0
                const float tileW = 290.0f;
                const float tileH = 145.0f;
                float uEnd = tex->GetMaxU();
                float vEnd = tex->GetMaxV();
                for (int gy = 0; gy < 2; ++gy) {
                    float y0 = (float)gy * tileH;
                    for (int gx = 0; gx < 2; ++gx) {
                        float x0 = (float)gx * tileW;
                        Renderer2D::DrawQuad(tex, x0, y0, x0 + tileW + 0.5f, y0 + tileH + 0.5f, 0.0f, 0.0f, uEnd, vEnd, L.color);
                    }
                }
                Renderer2D::FlushBatch();
                continue;
            }
            if (mStageType == STAGE_XMAS) {
                // Exact StageChristmas vt[0x88] 512x256 tile ratio scaled to viewport height
                const float tileH = sh * 0.50f;
                const float tileW = tileH * 2.0f;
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
        if ((mStageType == STAGE_XMAS || mStageType == STAGE_NIGHT) && L.zorder == 1 && L.continuous) {
            // sky-bg-xmas-fade.png / sky-bg-night-fade.png ON TOP of stars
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
        if (L.zorder == 2 && !L.continuous && mStageType != STAGE_HAUNTED && mStageType != STAGE_NORTHPOLE) {
            maxH = sh * 0.30f; // Celestial bodies (~81px max; Haunted/Northpole moons keep 1:1 size)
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
            float startX = floorf(-scroll);
            float stepW = floorf(texW + 0.5f);
            if (stepW < 1.0f) stepW = texW;
            for (float x = startX; x < sw; x += stepW) {
                Renderer2D::DrawSpriteScreen(tex, x, baseY, stepW, texH, L.color);
            }
            // Solid warm-black horizon fill below haunted-bg.png so sky never peeks underneath during high jumps
            if (mStageType == STAGE_HAUNTED && L.zorder == 1 && (baseY + texH) < sh) {
                Renderer2D::FlushBatch();
                Renderer2D::DrawGradientRect(0.0f, baseY + texH, sw, sh - (baseY + texH), 0xFF05111Bu, 0xFF05111Bu);
            }
            // Solid dark blue-teal horizon fill matching northpole-bg.png bottom row RGB(38,87,121) -> ABGR 0xFF795726
            if (mStageType == STAGE_NORTHPOLE && L.zorder == 1 && (baseY + texH) < sh) {
                Renderer2D::FlushBatch();
                Renderer2D::DrawGradientRect(0.0f, baseY + texH - 1.0f, sw, sh - (baseY + texH - 1.0f), 0xFF795726u, 0xFF795726u);
            }
        } else if (L.zorder == 2 && !L.continuous && mStageType == STAGE_NORTHPOLE) {
            // Sky::update @ 0xb755c..0xb766b: moving cosine-arc moon, hidden once past right edge sw
            const float startX = 76.0f;
            const float baseY = 66.0f;
            const float radius = 45.0f;
            const float speed = 0.022f;
            float mx = startX + mMoonTime * 3.5f;
            float my = baseY - radius * (cosf(speed * mMoonTime - 0.8f) - cosf(-0.8f));
            if (mx - texW * 0.5f <= sw) {
                Renderer2D::DrawSpriteScreen(tex, mx - texW * 0.5f, my - texH * 0.5f, texW, texH, L.color);
            }
        } else if (L.zorder == 2 && !L.continuous &&
                   (mStageType == STAGE_NIGHT || mStageType == STAGE_HAUNTED)) {
            // Fixed moon position 1:1 Sky::init @ 0xb783b..0xb790d scaled proportionally to 480x272
            // Haunted: 100 - winW/2 -> LEFT side fixed at mx = 82.0f, my = 92.0f (no parallax drift)
            float mx = (mStageType == STAGE_NIGHT) ? (sw - 80.0f) : 82.0f;
            float my = (mStageType == STAGE_NIGHT) ? 56.0f : 92.0f;
            Renderer2D::DrawSpriteScreen(tex, mx - texW * 0.5f, my - texH * 0.5f, texW, texH, L.color);
        } else {
            float period = (L.zorder == 2) ? 900.0f : 560.0f;
            float x = period - WrapMod(worldTravel - L.offsetX, period) - texW * 0.5f;
            Renderer2D::DrawSpriteScreen(tex, x, baseY, texW, texH, L.color);
        }
    }
    Renderer2D::FlushBatch();
}
