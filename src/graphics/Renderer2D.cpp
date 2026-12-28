#include "Renderer2D.h"
#include <math.h>
#include <string.h>

Vertex2D Renderer2D::sBatchVertices[MAX_BATCH_VERTS];
Texture* Renderer2D::sBatchTexture = NULL;
int Renderer2D::sBatchQuadCount = 0;
int Renderer2D::sDrawCallCount = 0;
int Renderer2D::sBatchedQuadCount = 0;
float Renderer2D::sCameraX = 0.0f;
float Renderer2D::sCameraY = 0.0f;
float Renderer2D::sCameraZoom = 1.0f;
bool Renderer2D::sAdditiveBlend = false;
unsigned int Renderer2D::sSpriteTint = 0xFFFFFFFFu;
bool Renderer2D::sNightLightEnabled = false;
float Renderer2D::sNightLightX = 0.0f;
float Renderer2D::sNightLightY = 0.0f;
float Renderer2D::sNightLightAngle = 0.0f;

void Renderer2D::SetSpriteTint(unsigned int tint) {
    sSpriteTint = tint;
}

unsigned int Renderer2D::GetSpriteTint() {
    return sSpriteTint;
}

void Renderer2D::SetNightLight(bool enabled, float posX, float posY, float angleRad) {
    sNightLightEnabled = enabled;
    sNightLightX = posX;
    sNightLightY = posY;
    sNightLightAngle = angleRad;
}

// 1:1 assets/shaders/terrain_night.fsh intensity (pure white modulation, DARK_INTENSITY = 0.1f)
static inline unsigned int EvalNightLightColor(bool enabled, float lx, float ly, float lAng,
                                               float vx, float vy, unsigned int baseColor, bool forceDark) {
    if (!enabled) return baseColor;
    float intensity = 0.1f;
    if (!forceDark) {
        float dx = vx - lx;
        float dy = vy - ly;
        float distSq = dx * dx + dy * dy;
        if (distSq < 370.0f) {
            float pixelAngle = atan2f(dy, dx);
            float diff = pixelAngle - lAng;
            while (diff >  3.14159265f) diff -= 6.2831853f;
            while (diff < -3.14159265f) diff += 6.2831853f;
            float angleFalloff = (0.7f - fabsf(diff)) / 0.3f;
            if (angleFalloff < 0.0f) angleFalloff = 0.0f;
            else if (angleFalloff > 1.0f) angleFalloff = 1.0f;
            float distFalloff = (370.0f - distSq) / 170.0f;
            if (distFalloff < 0.0f) distFalloff = 0.0f;
            else if (distFalloff > 1.0f) distFalloff = 1.0f;
            float dTerm = 0.004f * distSq;
            if (dTerm > 0.6f) dTerm = 0.6f;
            intensity = (1.0f - dTerm) * angleFalloff * distFalloff;
            if (intensity < 0.1f) intensity = 0.1f;
            else if (intensity > 1.0f) intensity = 1.0f;
        }
    }
    unsigned int r = (unsigned int)((float)(baseColor & 0xFFu) * intensity);
    unsigned int g = (unsigned int)((float)((baseColor >> 8) & 0xFFu) * intensity);
    unsigned int b = (unsigned int)((float)((baseColor >> 16) & 0xFFu) * intensity);
    return (baseColor & 0xFF000000u) | (b << 16) | (g << 8) | r;
}

float Renderer2D::GetCameraX() {
    return sCameraX;
}

float Renderer2D::GetCameraY() {
    return sCameraY;
}

float Renderer2D::GetCameraZoom() {
    return sCameraZoom;
}

void Renderer2D::WorldToScreen(float wx, float wy, float* outSx, float* outSy) {
    if (outSx) *outSx = PSP_SCREEN_WIDTH * 0.5f + (wx - sCameraX) * (PTM_RATIO * sCameraZoom);
    if (outSy) *outSy = PSP_SCREEN_HEIGHT * 0.5f - (wy - sCameraY) * (PTM_RATIO * sCameraZoom);
}

void Renderer2D::ResetMetrics() {
    sDrawCallCount = 0;
    sBatchedQuadCount = 0;
}

int Renderer2D::GetDrawCallCount() {
    return sDrawCallCount;
}

int Renderer2D::GetBatchedQuadCount() {
    return sBatchedQuadCount;
}

void Renderer2D::EndFrame() {
    SetAdditiveBlend(false);
    FlushBatch();
}

void Renderer2D::AddQuadToBatch(Texture* tex,
                                float x0, float y0, float u0, float v0,
                                float x1, float y1, float u1, float v1,
                                float x2, float y2, float u2, float v2,
                                float x3, float y3, float u3, float v3,
                                unsigned int color) {
    if (!tex) return;

    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }

    if (sBatchTexture != tex || sBatchQuadCount >= MAX_BATCH_SPRITES) {
        FlushBatch();
    }

    sBatchTexture = tex;
    int base = sBatchQuadCount * 6;

    // Triangle 1: (0, 1, 2)
    sBatchVertices[base + 0].u = u0; sBatchVertices[base + 0].v = v0;
    sBatchVertices[base + 0].color = color;
    sBatchVertices[base + 0].x = x0; sBatchVertices[base + 0].y = y0; sBatchVertices[base + 0].z = 0.0f;

    sBatchVertices[base + 1].u = u1; sBatchVertices[base + 1].v = v1;
    sBatchVertices[base + 1].color = color;
    sBatchVertices[base + 1].x = x1; sBatchVertices[base + 1].y = y1; sBatchVertices[base + 1].z = 0.0f;

    sBatchVertices[base + 2].u = u2; sBatchVertices[base + 2].v = v2;
    sBatchVertices[base + 2].color = color;
    sBatchVertices[base + 2].x = x2; sBatchVertices[base + 2].y = y2; sBatchVertices[base + 2].z = 0.0f;

    // Triangle 2: (2, 1, 3)
    sBatchVertices[base + 3].u = u2; sBatchVertices[base + 3].v = v2;
    sBatchVertices[base + 3].color = color;
    sBatchVertices[base + 3].x = x2; sBatchVertices[base + 3].y = y2; sBatchVertices[base + 3].z = 0.0f;

    sBatchVertices[base + 4].u = u1; sBatchVertices[base + 4].v = v1;
    sBatchVertices[base + 4].color = color;
    sBatchVertices[base + 4].x = x1; sBatchVertices[base + 4].y = y1; sBatchVertices[base + 4].z = 0.0f;

    sBatchVertices[base + 5].u = u3; sBatchVertices[base + 5].v = v3;
    sBatchVertices[base + 5].color = color;
    sBatchVertices[base + 5].x = x3; sBatchVertices[base + 5].y = y3; sBatchVertices[base + 5].z = 0.0f;

    sBatchQuadCount++;
    sBatchedQuadCount++;
}

void Renderer2D::DrawSpriteUV(Texture* tex, float worldX, float worldY, float width, float height,
                              float u0, float v0, float u1, float v1, bool rotated,
                              float angle, unsigned int color) {
    if (!tex) return;

    float hw = width * 0.5f;
    float hh = height * 0.5f;
    float cosA = 1.0f, sinA = 0.0f;
    if (angle != 0.0f) {
        cosA = cosf(angle);
        sinA = sinf(angle);
    }

    // World corners: 0=top-left, 1=top-right, 2=bottom-left, 3=bottom-right
    float x0 = worldX + (-hw * cosA -  hh * sinA);
    float y0 = worldY + (-hw * sinA +  hh * cosA);
    float x1 = worldX + ( hw * cosA -  hh * sinA);
    float y1 = worldY + ( hw * sinA +  hh * cosA);
    float x2 = worldX + (-hw * cosA - -hh * sinA);
    float y2 = worldY + (-hw * sinA + -hh * cosA);
    float x3 = worldX + ( hw * cosA - -hh * sinA);
    float y3 = worldY + ( hw * sinA + -hh * cosA);

    if (rotated) {
        // Cocos2d-x TexturePacker rotated=true: sub-rect stored 90 deg CW -> recover upright via 90 deg CCW
        AddQuadToBatch(tex,
                       x0, y0, u1, v0,
                       x1, y1, u1, v1,
                       x2, y2, u0, v0,
                       x3, y3, u0, v1,
                       color);
    } else {
        AddQuadToBatch(tex,
                       x0, y0, u0, v0,
                       x1, y1, u1, v0,
                       x2, y2, u0, v1,
                       x3, y3, u1, v1,
                       color);
    }
}

static inline void ComputeCurveNormal(const float* px, const float* py, int i, int count, float* outNx, float* outNy) {
    int i0 = (i > 0) ? (i - 1) : 0;
    int i1 = (i + 1 < count) ? (i + 1) : (count - 1);
    float dx = px[i1] - px[i0];
    float dy = py[i1] - py[i0];
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-5f) {
        *outNx = 0.0f;
        *outNy = 1.0f;
        return;
    }
    *outNx = -dy / len;
    *outNy = dx / len;
}

#if defined(__PSP__)

void Renderer2D::Init() {
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumOrtho(0.0f, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, 0.0f, -1.0f, 1.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    sBatchQuadCount = 0;
    sBatchTexture = NULL;
    sDrawCallCount = 0;
    sBatchedQuadCount = 0;
    sAdditiveBlend = false;
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}

void Renderer2D::SetAdditiveBlend(bool enable) {
    if (sAdditiveBlend == enable) return;
    FlushBatch();
    sAdditiveBlend = enable;
    if (enable) {
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0x00FFFFFF);
    } else {
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    }
}

void Renderer2D::SetupCamera(float camX, float camY, float zoom) {
    FlushBatch();
    if (zoom < 0.05f) zoom = 0.05f;

    sCameraX = camX;
    sCameraY = camY;
    sCameraZoom = zoom;

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();

    float halfW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * zoom);
    float halfH = (PSP_SCREEN_HEIGHT * 0.5f) / (PTM_RATIO * zoom);

    sceGumOrtho(-halfW, halfW, -halfH, halfH, -100.0f, 100.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { -camX, -camY, 0.0f };
    sceGumTranslate(&eye);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
}

void Renderer2D::SetupScreenSpace() {
    FlushBatch();

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumOrtho(0.0f, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, 0.0f, -1.0f, 1.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
}

void Renderer2D::FlushBatch() {
    if (sBatchQuadCount == 0 || !sBatchTexture) return;

    sDrawCallCount++;
    bool hasTex = (sBatchTexture->GetWidth() > 0 && sBatchTexture->GetData() != NULL);
    if (hasTex) {
        sBatchTexture->Bind(GU_LINEAR);
        sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    } else {
        sceGuDisable(GU_TEXTURE_2D);
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    int vertCount = sBatchQuadCount * 6;
    Vertex2D* v = (Vertex2D*)sceGuGetMemory(vertCount * sizeof(Vertex2D));
    if (v) {
        memcpy(v, sBatchVertices, vertCount * sizeof(Vertex2D));
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, vertCount, 0, v);
    }

    if (!hasTex) {
        sceGuEnable(GU_TEXTURE_2D);
    }

    sBatchQuadCount = 0;
    sBatchTexture = NULL;
}

void Renderer2D::DrawSprite(Texture* tex, float worldX, float worldY, float width, float height, float angle, unsigned int color) {
    if (!tex) return;

    float hw = width * 0.5f;
    float hh = height * 0.5f;
    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();

    float cosA = 1.0f, sinA = 0.0f;
    if (angle != 0.0f) {
        cosA = cosf(angle);
        sinA = sinf(angle);
    }

    // Top-left, top-right, bottom-left, bottom-right
    float x0 = worldX + (-hw * cosA -  hh * sinA);
    float y0 = worldY + (-hw * sinA +  hh * cosA);

    float x1 = worldX + ( hw * cosA -  hh * sinA);
    float y1 = worldY + ( hw * sinA +  hh * cosA);

    float x2 = worldX + (-hw * cosA - -hh * sinA);
    float y2 = worldY + (-hw * sinA + -hh * cosA);

    float x3 = worldX + ( hw * cosA - -hh * sinA);
    float y3 = worldY + ( hw * sinA + -hh * cosA);

    AddQuadToBatch(tex,
                   x0, y0, 0.0f, 0.0f,
                   x1, y1, maxU, 0.0f,
                   x2, y2, 0.0f, maxV,
                   x3, y3, maxU, maxV,
                   color);
}

void Renderer2D::DrawSoftWheel(Texture* tex, float cx, float cy, float radius, float angle, const float rimScale[16], unsigned int color) {
    if (!tex) return;
    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }
    if (sBatchTexture != tex || (sBatchQuadCount + 8) > MAX_BATCH_SPRITES) {
        FlushBatch();
    }
    sBatchTexture = tex;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float cu = 0.5f * maxU;
    float cv = 0.5f * maxV;

    float px[16], py[16], pu[16], pv[16];
    const float kStep = 6.283185307f / 16.0f;
    for (int k = 0; k < 16; ++k) {
        float th = (float)k * kStep;
        float ak = angle + th;
        float rk = radius * (rimScale ? rimScale[k] : 1.0f);
        px[k] = cx + cosf(ak) * rk;
        py[k] = cy + sinf(ak) * rk;
        pu[k] = (0.5f + 0.5f * cosf(th)) * maxU;
        pv[k] = (0.5f - 0.5f * sinf(th)) * maxV;
    }

    int idx = sBatchQuadCount * 6;
    for (int k = 0; k < 16; ++k) {
        int nk = (k + 1) & 15;
        sBatchVertices[idx++] = { cu,    cv,    color, cx,     cy,     0.0f };
        sBatchVertices[idx++] = { pu[k], pv[k], color, px[k],  py[k],  0.0f };
        sBatchVertices[idx++] = { pu[nk],pv[nk],color, px[nk], py[nk], 0.0f };
    }
    sBatchQuadCount += 8;
}

void Renderer2D::DrawSpriteScreen(Texture* tex, float screenX, float screenY, float width, float height, unsigned int color) {
    if (!tex) return;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();

    AddQuadToBatch(tex,
                   screenX,         screenY,          0.0f, 0.0f,
                   screenX + width, screenY,          maxU, 0.0f,
                   screenX,         screenY + height, 0.0f, maxV,
                   screenX + width, screenY + height, maxU, maxV,
                   color);
}

void Renderer2D::DrawSpriteScreenRotated(Texture* tex, float pivotX, float pivotY, float w, float h, float pivotRelX, float pivotRelY, float angleRad, uint32_t color) {
    if (!tex) return;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float c = cosf(angleRad);
    float s = sinf(angleRad);

    float lx0 = -pivotRelX * w;
    float lx1 = (1.0f - pivotRelX) * w;
    float ly0 = -pivotRelY * h;
    float ly1 = (1.0f - pivotRelY) * h;

    AddQuadToBatch(tex,
                   pivotX + lx0 * c - ly0 * s, pivotY + lx0 * s + ly0 * c, 0.0f, 0.0f,
                   pivotX + lx1 * c - ly0 * s, pivotY + lx1 * s + ly0 * c, maxU, 0.0f,
                   pivotX + lx0 * c - ly1 * s, pivotY + lx0 * s + ly1 * c, 0.0f, maxV,
                   pivotX + lx1 * c - ly1 * s, pivotY + lx1 * s + ly1 * c, maxU, maxV,
                   (unsigned int)color);
}

void Renderer2D::DrawQuad(Texture* tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, unsigned int color) {
    if (!tex) return;

    AddQuadToBatch(tex,
                   x0, y0, u0, v0,
                   x1, y0, u1, v0,
                   x0, y1, u0, v1,
                   x1, y1, u1, v1,
                   color);
}

void Renderer2D::DrawFilledRect(float x, float y, float w, float h, unsigned int color) {
    FlushBatch();

    sceGuDisable(GU_TEXTURE_2D);

    ColorVertex2D* v = (ColorVertex2D*)sceGuGetMemory(4 * sizeof(ColorVertex2D));
    if (v) {
        v[0].color = color; v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
        v[1].color = color; v[1].x = x + w; v[1].y = y;     v[1].z = 0.0f;
        v[2].color = color; v[2].x = x;     v[2].y = y + h; v[2].z = 0.0f;
        v[3].color = color; v[3].x = x + w; v[3].y = y + h; v[3].z = 0.0f;

        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
        sDrawCallCount++;
    }

    sceGuEnable(GU_TEXTURE_2D);
}

void Renderer2D::DrawGradientRect(float x, float y, float w, float h, unsigned int topColor, unsigned int bottomColor) {
    FlushBatch();

    sceGuDisable(GU_TEXTURE_2D);

    ColorVertex2D* v = (ColorVertex2D*)sceGuGetMemory(4 * sizeof(ColorVertex2D));
    if (v) {
        v[0].color = topColor;    v[0].x = x;     v[0].y = y;     v[0].z = 0.0f;
        v[1].color = topColor;    v[1].x = x + w; v[1].y = y;     v[1].z = 0.0f;
        v[2].color = bottomColor; v[2].x = x;     v[2].y = y + h; v[2].z = 0.0f;
        v[3].color = bottomColor; v[3].x = x + w; v[3].y = y + h; v[3].z = 0.0f;

        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
        sDrawCallCount++;
    }

    sceGuEnable(GU_TEXTURE_2D);
}

void Renderer2D::DrawOrientedRect(float x0, float y0, float x1, float y1, float thickness, unsigned int color) {
    FlushBatch();

    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-5f) return;
    float nx = (-dy / len) * (thickness * 0.5f);
    float ny = ( dx / len) * (thickness * 0.5f);

    sceGuDisable(GU_TEXTURE_2D);

    ColorVertex2D* v = (ColorVertex2D*)sceGuGetMemory(4 * sizeof(ColorVertex2D));
    if (v) {
        v[0].color = color; v[0].x = x0 + nx; v[0].y = y0 + ny; v[0].z = 0.0f;
        v[1].color = color; v[1].x = x0 - nx; v[1].y = y0 - ny; v[1].z = 0.0f;
        v[2].color = color; v[2].x = x1 + nx; v[2].y = y1 + ny; v[2].z = 0.0f;
        v[3].color = color; v[3].x = x1 - nx; v[3].y = y1 - ny; v[3].z = 0.0f;

        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
        sDrawCallCount++;
    }

    sceGuEnable(GU_TEXTURE_2D);
}

void Renderer2D::DrawLightCone(float originX, float originY, float angle, float length, float startWidth, float endWidth, unsigned int innerColor, unsigned int outerColor) {
    FlushBatch();

    float cosA = cosf(angle);
    float sinA = sinf(angle);
    float perpX = -sinA;
    float perpY = cosA;

    float p0x = originX + perpX * (startWidth * 0.5f);
    float p0y = originY + perpY * (startWidth * 0.5f);
    float p1x = originX - perpX * (startWidth * 0.5f);
    float p1y = originY - perpY * (startWidth * 0.5f);

    float endCenterX = originX + cosA * length;
    float endCenterY = originY + sinA * length;

    float p2x = endCenterX + perpX * (endWidth * 0.5f);
    float p2y = endCenterY + perpY * (endWidth * 0.5f);
    float p3x = endCenterX - perpX * (endWidth * 0.5f);
    float p3y = endCenterY - perpY * (endWidth * 0.5f);

    float s0x, s0y, s1x, s1y, s2x, s2y, s3x, s3y;
    WorldToScreen(p0x, p0y, &s0x, &s0y);
    WorldToScreen(p1x, p1y, &s1x, &s1y);
    WorldToScreen(p2x, p2y, &s2x, &s2y);
    WorldToScreen(p3x, p3y, &s3x, &s3y);

    SetupScreenSpace();
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0x00FFFFFF);

    ColorVertex2D* v = (ColorVertex2D*)sceGuGetMemory(4 * sizeof(ColorVertex2D));
    if (v) {
        v[0].color = innerColor; v[0].x = s0x; v[0].y = s0y; v[0].z = 0.0f;
        v[1].color = innerColor; v[1].x = s1x; v[1].y = s1y; v[1].z = 0.0f;
        v[2].color = outerColor; v[2].x = s2x; v[2].y = s2y; v[2].z = 0.0f;
        v[3].color = outerColor; v[3].x = s3x; v[3].y = s3y; v[3].z = 0.0f;

        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
        sDrawCallCount++;
    }

    if (sAdditiveBlend) {
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0x00FFFFFF);
    } else {
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    }
    sceGuEnable(GU_TEXTURE_2D);
}

void Renderer2D::DrawTerrainFill(Texture* groundTex, const float* pointsX, const float* pointsY, int count, float bottomY, unsigned int color, float uOffset, float vOffset, float texScale) {
    FlushBatch();
    if (!groundTex || groundTex->GetWidth() <= 0 || !groundTex->GetData() || count < 2) return;

    groundTex->Bind(GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);

    int vertCount = count * 2;
    Vertex2D* v = (Vertex2D*)sceGuGetMemory(vertCount * sizeof(Vertex2D));
    if (!v) return;

    float minX = pointsX[0], maxY = pointsY[0];
    for (int i = 1; i < count; ++i) {
        if (pointsX[i] < minX) minX = pointsX[i];
        if (pointsY[i] > maxY) maxY = pointsY[i];
    }
    if (bottomY > maxY) maxY = bottomY;
    float baseU = floorf(minX * texScale);
    float baseV = ceilf(maxY * texScale);

    for (int i = 0; i < count; ++i) {
        float x = pointsX[i];
        float y = pointsY[i];

        float u = x * texScale - baseU + uOffset;
        float vTop = baseV - y * texScale + vOffset;
        float vBot = baseV - bottomY * texScale + vOffset;

        v[i * 2 + 0].u = u;
        v[i * 2 + 0].v = vTop;
        v[i * 2 + 0].color = EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y, color, false);
        v[i * 2 + 0].x = x;
        v[i * 2 + 0].y = y;
        v[i * 2 + 0].z = 0.0f;

        v[i * 2 + 1].u = u;
        v[i * 2 + 1].v = vBot;
        v[i * 2 + 1].color = EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, bottomY, color, true);
        v[i * 2 + 1].x = x;
        v[i * 2 + 1].y = bottomY;
        v[i * 2 + 1].z = 0.0f;
    }

    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, vertCount, 0, v);
    sDrawCallCount++;
}

void Renderer2D::DrawTerrainSurface(Texture* surfaceTex, const float* pointsX, const float* pointsY, int count, float thickness, unsigned int color, bool invertV, float surfaceOffsetY, float uScale) {
    FlushBatch();
    if (!surfaceTex || surfaceTex->GetWidth() <= 0 || !surfaceTex->GetData() || count < 2) return;

    surfaceTex->Bind(GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_CLAMP);

    // 1:1 terrain_surface.vsh / terrain_top_surface.vsh: strictly vertical extrusion
    // top = y + surfaceOffsetY + 0.4 * s, bot = y + surfaceOffsetY - 0.7 * s (s = thickness / 1.1)
    const float texScale = thickness / 1.1f;
    const float topOff = invertV ? (0.7f * texScale) : (0.4f * texScale);
    const float botOff = invertV ? (-0.4f * texScale) : (-0.7f * texScale);
    float maxU = surfaceTex->GetMaxU();
    float maxV = surfaceTex->GetMaxV();
    float vTop = invertV ? maxV : 0.0f;
    float vBot = invertV ? 0.0f : maxV;

    float baseU = floorf(pointsX[0] * uScale) * maxU;
    int vertCount = count * 2;
    Vertex2D* v = (Vertex2D*)sceGuGetMemory(vertCount * sizeof(Vertex2D));
    if (v) {
        for (int i = 0; i < count; ++i) {
            float x = pointsX[i];
            float y = pointsY[i] + surfaceOffsetY;
            float u = x * uScale * maxU - baseU;

            v[i * 2 + 0].u = u;
            v[i * 2 + 0].v = vTop;
            v[i * 2 + 0].color = EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y + topOff, color, false);
            v[i * 2 + 0].x = x;
            v[i * 2 + 0].y = y + topOff;
            v[i * 2 + 0].z = 0.0f;

            v[i * 2 + 1].u = u;
            v[i * 2 + 1].v = vBot;
            v[i * 2 + 1].color = EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y + botOff, color, false);
            v[i * 2 + 1].x = x;
            v[i * 2 + 1].y = y + botOff;
            v[i * 2 + 1].z = 0.0f;
        }
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, vertCount, 0, v);
        sDrawCallCount++;
    }
}

void Renderer2D::DrawTexturedRibbon(Texture* tex, const float* xs, const float* topYs, const float* botYs, int count, unsigned int color, float uScale) {
    FlushBatch();
    if (!tex || tex->GetWidth() <= 0 || !tex->GetData() || count < 2) return;

    tex->Bind(GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_CLAMP);

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float baseU = floorf(xs[0] * uScale) * maxU;
    int vertCount = count * 2;
    Vertex2D* v = (Vertex2D*)sceGuGetMemory(vertCount * sizeof(Vertex2D));
    if (!v) return;

    for (int i = 0; i < count; ++i) {
        float x = xs[i];
        float u = x * uScale * maxU - baseU;

        v[i * 2 + 0].u = u;
        v[i * 2 + 0].v = 0.0f;
        v[i * 2 + 0].color = color;
        v[i * 2 + 0].x = x;
        v[i * 2 + 0].y = topYs[i];
        v[i * 2 + 0].z = 0.0f;

        v[i * 2 + 1].u = u;
        v[i * 2 + 1].v = maxV;
        v[i * 2 + 1].color = color;
        v[i * 2 + 1].x = x;
        v[i * 2 + 1].y = botYs[i];
        v[i * 2 + 1].z = 0.0f;
    }
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, vertCount, 0, v);
    sDrawCallCount++;
}

void Renderer2D::DrawTexturedStrip(Texture* tex, const float* topXs, const float* topYs, const float* botXs, const float* botYs, int count, unsigned int color) {
    FlushBatch();
    if (!tex || tex->GetWidth() <= 0 || !tex->GetData() || count < 2) return;

    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }

    tex->Bind(GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    int vertCount = count * 2;
    Vertex2D* v = (Vertex2D*)sceGuGetMemory(vertCount * sizeof(Vertex2D));
    if (!v) return;

    for (int i = 0; i < count; ++i) {
        float u = (i & 1) ? maxU : 0.0f;

        v[i * 2 + 0].u = u;
        v[i * 2 + 0].v = 0.0f;
        v[i * 2 + 0].color = color;
        v[i * 2 + 0].x = topXs[i];
        v[i * 2 + 0].y = topYs[i];
        v[i * 2 + 0].z = 0.0f;

        v[i * 2 + 1].u = u;
        v[i * 2 + 1].v = maxV;
        v[i * 2 + 1].color = color;
        v[i * 2 + 1].x = botXs[i];
        v[i * 2 + 1].y = botYs[i];
        v[i * 2 + 1].z = 0.0f;
    }
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, vertCount, 0, v);
    sDrawCallCount++;
}

#elif defined(HCR_HEADLESS_SNAPSHOT)

static uint8_t sFramebuffer[Renderer2D::SNAPSHOT_WIDTH * Renderer2D::SNAPSHOT_HEIGHT * 4];
static bool sScreenSpace = true;

static inline void UnpackColor(unsigned int c, uint8_t* r, uint8_t* g, uint8_t* b, uint8_t* a) {
    *r = (uint8_t)(c & 0xFF);
    *g = (uint8_t)((c >> 8) & 0xFF);
    *b = (uint8_t)((c >> 16) & 0xFF);
    *a = (uint8_t)((c >> 24) & 0xFF);
}

static inline void BlendPixel(int px, int py, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa, bool additive) {
    if (px < 0 || px >= Renderer2D::SNAPSHOT_WIDTH || py < 0 || py >= Renderer2D::SNAPSHOT_HEIGHT) return;
    if (sa == 0) return;
    uint8_t* dst = &sFramebuffer[(py * Renderer2D::SNAPSHOT_WIDTH + px) * 4];
    if (additive) {
        int r = dst[0] + (sr * sa) / 255;
        int g = dst[1] + (sg * sa) / 255;
        int b = dst[2] + (sb * sa) / 255;
        dst[0] = (uint8_t)(r > 255 ? 255 : r);
        dst[1] = (uint8_t)(g > 255 ? 255 : g);
        dst[2] = (uint8_t)(b > 255 ? 255 : b);
        dst[3] = 255;
    } else if (sa == 255) {
        dst[0] = sr;
        dst[1] = sg;
        dst[2] = sb;
        dst[3] = 255;
    } else {
        int invA = 255 - sa;
        dst[0] = (uint8_t)((sr * sa + dst[0] * invA) / 255);
        dst[1] = (uint8_t)((sg * sa + dst[1] * invA) / 255);
        dst[2] = (uint8_t)((sb * sa + dst[2] * invA) / 255);
        dst[3] = 255;
    }
}

static void ToPixelCoords(float x, float y, float* outPx, float* outPy) {
    if (sScreenSpace) {
        *outPx = x * 2.0f;
        *outPy = y * 2.0f;
    } else {
        float sx = 0.0f, sy = 0.0f;
        Renderer2D::WorldToScreen(x, y, &sx, &sy);
        *outPx = sx * 2.0f;
        *outPy = sy * 2.0f;
    }
}

static void SampleTextureBilinear(const Texture* tex, float u, float v, bool wrapU, bool wrapV,
                                  uint8_t* outR, uint8_t* outG, uint8_t* outB, uint8_t* outA) {
    const uint8_t* data = (const uint8_t*)tex->GetData();
    int texW = tex->GetTextureWidth();
    int texH = tex->GetTextureHeight();
    int imgW = tex->GetWidth();
    int imgH = tex->GetHeight();
    if (!data || texW <= 0 || texH <= 0 || imgW <= 0 || imgH <= 0) {
        *outR = *outG = *outB = *outA = 255;
        return;
    }

    float fx, fy;
    if (wrapU) {
        u = u - floorf(u);
        fx = u * (float)texW - 0.5f;
    } else {
        float maxU = tex->GetMaxU();
        if (u < 0.0f) u = 0.0f;
        if (u > maxU) u = maxU;
        fx = u * (float)texW - 0.5f;
    }

    if (wrapV) {
        v = v - floorf(v);
        fy = v * (float)texH - 0.5f;
    } else {
        float maxV = tex->GetMaxV();
        if (v < 0.0f) v = 0.0f;
        if (v > maxV) v = maxV;
        fy = v * (float)texH - 0.5f;
    }

    int x0 = (int)floorf(fx);
    int y0 = (int)floorf(fy);
    float wx = fx - (float)x0;
    float wy = fy - (float)y0;
    int x1 = x0 + 1;
    int y1 = y0 + 1;

    if (wrapU) {
        x0 = ((x0 % texW) + texW) % texW;
        x1 = ((x1 % texW) + texW) % texW;
    } else {
        if (x0 < 0) x0 = 0;
        if (x0 >= imgW) x0 = imgW - 1;
        if (x1 < 0) x1 = 0;
        if (x1 >= imgW) x1 = imgW - 1;
    }

    if (wrapV) {
        y0 = ((y0 % texH) + texH) % texH;
        y1 = ((y1 % texH) + texH) % texH;
    } else {
        if (y0 < 0) y0 = 0;
        if (y0 >= imgH) y0 = imgH - 1;
        if (y1 < 0) y1 = 0;
        if (y1 >= imgH) y1 = imgH - 1;
    }

    const uint8_t* p00 = data + (y0 * texW + x0) * 4;
    const uint8_t* p10 = data + (y0 * texW + x1) * 4;
    const uint8_t* p01 = data + (y1 * texW + x0) * 4;
    const uint8_t* p11 = data + (y1 * texW + x1) * 4;

    float w00 = (1.0f - wx) * (1.0f - wy);
    float w10 = wx * (1.0f - wy);
    float w01 = (1.0f - wx) * wy;
    float w11 = wx * wy;

    *outR = (uint8_t)(p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 0.5f);
    *outG = (uint8_t)(p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 0.5f);
    *outB = (uint8_t)(p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 0.5f);
    *outA = (uint8_t)(p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11 + 0.5f);
}

static void RasterizeTriangle(const Vertex2D& a, const Vertex2D& b, const Vertex2D& c,
                              const Texture* tex, bool wrapU, bool wrapV, bool additive) {
    Vertex2D v0 = a, v1 = b, v2 = c;
    float px0, py0, px1, py1, px2, py2;
    ToPixelCoords(v0.x, v0.y, &px0, &py0);
    ToPixelCoords(v1.x, v1.y, &px1, &py1);
    ToPixelCoords(v2.x, v2.y, &px2, &py2);

    float area = (px1 - px0) * (py2 - py0) - (py1 - py0) * (px2 - px0);
    if (fabsf(area) < 1e-5f) return;
    if (area < 0.0f) {
        Vertex2D tv = v1; v1 = v2; v2 = tv;
        float tx = px1; px1 = px2; px2 = tx;
        float ty = py1; py1 = py2; py2 = ty;
        area = -area;
    }
    float invArea = 1.0f / area;

    float minXf = fminf(px0, fminf(px1, px2));
    float maxXf = fmaxf(px0, fmaxf(px1, px2));
    float minYf = fminf(py0, fminf(py1, py2));
    float maxYf = fmaxf(py0, fmaxf(py1, py2));

    int minX = (int)floorf(minXf);
    int maxX = (int)ceilf(maxXf);
    int minY = (int)floorf(minYf);
    int maxY = (int)ceilf(maxYf);

    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= Renderer2D::SNAPSHOT_WIDTH) maxX = Renderer2D::SNAPSHOT_WIDTH - 1;
    if (maxY >= Renderer2D::SNAPSHOT_HEIGHT) maxY = Renderer2D::SNAPSHOT_HEIGHT - 1;
    if (minX > maxX || minY > maxY) return;

    uint8_t r0, g0, b0, a0, r1, g1, b1, a1, r2, g2, b2, a2;
    UnpackColor(v0.color, &r0, &g0, &b0, &a0);
    UnpackColor(v1.color, &r1, &g1, &b1, &a1);
    UnpackColor(v2.color, &r2, &g2, &b2, &a2);
    bool uniformColor = (v0.color == v1.color && v1.color == v2.color);

    for (int py = minY; py <= maxY; ++py) {
        float y = (float)py + 0.5f;
        for (int px = minX; px <= maxX; ++px) {
            float x = (float)px + 0.5f;
            float w0 = (px1 - x) * (py2 - y) - (py1 - y) * (px2 - x);
            float w1 = (px2 - x) * (py0 - y) - (py2 - y) * (px0 - x);
            float w2 = (px0 - x) * (py1 - y) - (py0 - y) * (px1 - x);

            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                float l0 = w0 * invArea;
                float l1 = w1 * invArea;
                float l2 = 1.0f - l0 - l1;

                uint8_t vr, vg, vb, va;
                if (uniformColor) {
                    vr = r0; vg = g0; vb = b0; va = a0;
                } else {
                    vr = (uint8_t)(r0 * l0 + r1 * l1 + r2 * l2 + 0.5f);
                    vg = (uint8_t)(g0 * l0 + g1 * l1 + g2 * l2 + 0.5f);
                    vb = (uint8_t)(b0 * l0 + b1 * l1 + b2 * l2 + 0.5f);
                    va = (uint8_t)(a0 * l0 + a1 * l1 + a2 * l2 + 0.5f);
                }

                if (tex) {
                    float u = v0.u * l0 + v1.u * l1 + v2.u * l2;
                    float v = v0.v * l0 + v1.v * l1 + v2.v * l2;
                    uint8_t tr, tg, tb, ta;
                    SampleTextureBilinear(tex, u, v, wrapU, wrapV, &tr, &tg, &tb, &ta);
                    uint8_t sr = (uint8_t)((tr * vr) / 255);
                    uint8_t sg = (uint8_t)((tg * vg) / 255);
                    uint8_t sb = (uint8_t)((tb * vb) / 255);
                    uint8_t sa = (uint8_t)((ta * va) / 255);
                    BlendPixel(px, py, sr, sg, sb, sa, additive);
                } else {
                    BlendPixel(px, py, vr, vg, vb, va, additive);
                }
            }
        }
    }
}

void Renderer2D::ClearSoftwareBuffer(uint32_t rgba) {
    uint8_t r, g, b, a;
    UnpackColor(rgba, &r, &g, &b, &a);
    int total = SNAPSHOT_WIDTH * SNAPSHOT_HEIGHT;
    for (int i = 0; i < total; ++i) {
        sFramebuffer[i * 4 + 0] = r;
        sFramebuffer[i * 4 + 1] = g;
        sFramebuffer[i * 4 + 2] = b;
        sFramebuffer[i * 4 + 3] = a;
    }
}

const uint8_t* Renderer2D::GetSoftwareBuffer() {
    return sFramebuffer;
}

static void DrawPixelLine(int x0, int y0, int x1, int y1, uint32_t rgba) {
    uint8_t r, g, b, a;
    UnpackColor(rgba, &r, &g, &b, &a);
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        BlendPixel(x0, y0, r, g, b, a, false);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void Renderer2D::DebugDrawLine(float wx1, float wy1, float wx2, float wy2, uint32_t rgba) {
    float sx1, sy1, sx2, sy2;
    WorldToScreen(wx1, wy1, &sx1, &sy1);
    WorldToScreen(wx2, wy2, &sx2, &sy2);
    DrawPixelLine((int)roundf(sx1 * 2.0f), (int)roundf(sy1 * 2.0f),
                  (int)roundf(sx2 * 2.0f), (int)roundf(sy2 * 2.0f), rgba);
}

void Renderer2D::DebugDrawCircle(float wx, float wy, float radius, float angle, uint32_t rgba) {
    const int segs = 32;
    const float step = 6.283185307f / (float)segs;
    for (int i = 0; i < segs; ++i) {
        float a0 = angle + (float)i * step;
        float a1 = angle + (float)(i + 1) * step;
        DebugDrawLine(wx + cosf(a0) * radius, wy + sinf(a0) * radius,
                      wx + cosf(a1) * radius, wy + sinf(a1) * radius, rgba);
    }
    DebugDrawLine(wx, wy, wx + cosf(angle) * radius, wy + sinf(angle) * radius, rgba);
}

void Renderer2D::DebugDrawPolygon(const float* worldXY, int count, uint32_t rgba) {
    if (!worldXY || count < 2) return;
    for (int i = 0; i < count; ++i) {
        int next = (i + 1) % count;
        DebugDrawLine(worldXY[i * 2], worldXY[i * 2 + 1],
                      worldXY[next * 2], worldXY[next * 2 + 1], rgba);
    }
}

void Renderer2D::Init() {
    sBatchQuadCount = 0;
    sBatchTexture = NULL;
    sDrawCallCount = 0;
    sBatchedQuadCount = 0;
    sScreenSpace = true;
    sAdditiveBlend = false;
}

void Renderer2D::SetAdditiveBlend(bool enable) {
    if (sAdditiveBlend == enable) return;
    FlushBatch();
    sAdditiveBlend = enable;
}

void Renderer2D::SetupCamera(float camX, float camY, float zoom) {
    FlushBatch();
    if (zoom < 0.05f) zoom = 0.05f;
    sCameraX = camX;
    sCameraY = camY;
    sCameraZoom = zoom;
    sScreenSpace = false;
}

void Renderer2D::SetupScreenSpace() {
    FlushBatch();
    sScreenSpace = true;
}

void Renderer2D::FlushBatch() {
    if (sBatchQuadCount == 0 || !sBatchTexture) return;
    sDrawCallCount++;
    bool hasTex = (sBatchTexture->GetWidth() > 0 && sBatchTexture->GetData() != NULL);
    const Texture* tex = hasTex ? sBatchTexture : NULL;

    int totalVerts = sBatchQuadCount * 6;
    for (int i = 0; i + 2 < totalVerts; i += 3) {
        RasterizeTriangle(sBatchVertices[i], sBatchVertices[i + 1], sBatchVertices[i + 2],
                          tex, false, false, sAdditiveBlend);
    }

    sBatchQuadCount = 0;
    sBatchTexture = NULL;
}

void Renderer2D::DrawSprite(Texture* tex, float worldX, float worldY, float width, float height, float angle, unsigned int color) {
    if (!tex) return;
    float hw = width * 0.5f;
    float hh = height * 0.5f;
    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();

    float cosA = 1.0f, sinA = 0.0f;
    if (angle != 0.0f) {
        cosA = cosf(angle);
        sinA = sinf(angle);
    }

    float x0 = worldX + (-hw * cosA -  hh * sinA);
    float y0 = worldY + (-hw * sinA +  hh * cosA);
    float x1 = worldX + ( hw * cosA -  hh * sinA);
    float y1 = worldY + ( hw * sinA +  hh * cosA);
    float x2 = worldX + (-hw * cosA - -hh * sinA);
    float y2 = worldY + (-hw * sinA + -hh * cosA);
    float x3 = worldX + ( hw * cosA - -hh * sinA);
    float y3 = worldY + ( hw * sinA + -hh * cosA);

    AddQuadToBatch(tex,
                   x0, y0, 0.0f, 0.0f,
                   x1, y1, maxU, 0.0f,
                   x2, y2, 0.0f, maxV,
                   x3, y3, maxU, maxV,
                   color);
}

void Renderer2D::DrawSoftWheel(Texture* tex, float cx, float cy, float radius, float angle, const float rimScale[16], unsigned int color) {
    if (!tex) return;
    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }
    if (sBatchTexture != tex || (sBatchQuadCount + 8) > MAX_BATCH_SPRITES) {
        FlushBatch();
    }
    sBatchTexture = tex;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float cu = 0.5f * maxU;
    float cv = 0.5f * maxV;

    float px[16], py[16], pu[16], pv[16];
    const float kStep = 6.283185307f / 16.0f;
    for (int k = 0; k < 16; ++k) {
        float th = (float)k * kStep;
        float ak = angle + th;
        float rk = radius * (rimScale ? rimScale[k] : 1.0f);
        px[k] = cx + cosf(ak) * rk;
        py[k] = cy + sinf(ak) * rk;
        pu[k] = (0.5f + 0.5f * cosf(th)) * maxU;
        pv[k] = (0.5f - 0.5f * sinf(th)) * maxV;
    }

    int idx = sBatchQuadCount * 6;
    for (int k = 0; k < 16; ++k) {
        int nk = (k + 1) & 15;
        sBatchVertices[idx++] = { cu,     cv,     color, cx,     cy,     0.0f };
        sBatchVertices[idx++] = { pu[k],  pv[k],  color, px[k],  py[k],  0.0f };
        sBatchVertices[idx++] = { pu[nk], pv[nk], color, px[nk], py[nk], 0.0f };
    }
    sBatchQuadCount += 8;
}

void Renderer2D::DrawSpriteScreen(Texture* tex, float screenX, float screenY, float width, float height, unsigned int color) {
    if (!tex) return;
    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    AddQuadToBatch(tex,
                   screenX,         screenY,          0.0f, 0.0f,
                   screenX + width, screenY,          maxU, 0.0f,
                   screenX,         screenY + height, 0.0f, maxV,
                   screenX + width, screenY + height, maxU, maxV,
                   color);
}

void Renderer2D::DrawSpriteScreenRotated(Texture* tex, float pivotX, float pivotY, float w, float h, float pivotRelX, float pivotRelY, float angleRad, uint32_t color) {
    if (!tex) return;
    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float c = cosf(angleRad);
    float s = sinf(angleRad);
    float lx0 = -pivotRelX * w;
    float lx1 = (1.0f - pivotRelX) * w;
    float ly0 = -pivotRelY * h;
    float ly1 = (1.0f - pivotRelY) * h;
    AddQuadToBatch(tex,
                   pivotX + lx0 * c - ly0 * s, pivotY + lx0 * s + ly0 * c, 0.0f, 0.0f,
                   pivotX + lx1 * c - ly0 * s, pivotY + lx1 * s + ly0 * c, maxU, 0.0f,
                   pivotX + lx0 * c - ly1 * s, pivotY + lx0 * s + ly1 * c, 0.0f, maxV,
                   pivotX + lx1 * c - ly1 * s, pivotY + lx1 * s + ly1 * c, maxU, maxV,
                   (unsigned int)color);
}

void Renderer2D::DrawQuad(Texture* tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, unsigned int color) {
    if (!tex) return;
    AddQuadToBatch(tex,
                   x0, y0, u0, v0,
                   x1, y0, u1, v0,
                   x0, y1, u0, v1,
                   x1, y1, u1, v1,
                   color);
}

void Renderer2D::DrawFilledRect(float x, float y, float w, float h, unsigned int color) {
    FlushBatch();
    Vertex2D v[4] = {
        { 0, 0, color, x,     y,     0 },
        { 0, 0, color, x + w, y,     0 },
        { 0, 0, color, x,     y + h, 0 },
        { 0, 0, color, x + w, y + h, 0 }
    };
    RasterizeTriangle(v[0], v[1], v[2], NULL, false, false, false);
    RasterizeTriangle(v[1], v[3], v[2], NULL, false, false, false);
    sDrawCallCount++;
}

void Renderer2D::DrawOrientedRect(float x0, float y0, float x1, float y1, float thickness, unsigned int color) {
    FlushBatch();
    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-5f) return;
    float nx = (-dy / len) * (thickness * 0.5f);
    float ny = ( dx / len) * (thickness * 0.5f);

    Vertex2D v[4] = {
        { 0, 0, color, x0 + nx, y0 + ny, 0 },
        { 0, 0, color, x0 - nx, y0 - ny, 0 },
        { 0, 0, color, x1 + nx, y1 + ny, 0 },
        { 0, 0, color, x1 - nx, y1 - ny, 0 }
    };
    RasterizeTriangle(v[0], v[1], v[2], NULL, false, false, false);
    RasterizeTriangle(v[1], v[3], v[2], NULL, false, false, false);
    sDrawCallCount++;
}

void Renderer2D::DrawGradientRect(float x, float y, float w, float h, unsigned int topColor, unsigned int bottomColor) {
    FlushBatch();
    Vertex2D v[4] = {
        { 0, 0, topColor,    x,     y,     0 },
        { 0, 0, topColor,    x + w, y,     0 },
        { 0, 0, bottomColor, x,     y + h, 0 },
        { 0, 0, bottomColor, x + w, y + h, 0 }
    };
    RasterizeTriangle(v[0], v[1], v[2], NULL, false, false, false);
    RasterizeTriangle(v[1], v[3], v[2], NULL, false, false, false);
    sDrawCallCount++;
}

void Renderer2D::DrawLightCone(float originX, float originY, float angle, float length, float startWidth, float endWidth, unsigned int innerColor, unsigned int outerColor) {
    FlushBatch();
    float cosA = cosf(angle);
    float sinA = sinf(angle);
    float perpX = -sinA;
    float perpY = cosA;

    float p0x = originX + perpX * (startWidth * 0.5f);
    float p0y = originY + perpY * (startWidth * 0.5f);
    float p1x = originX - perpX * (startWidth * 0.5f);
    float p1y = originY - perpY * (startWidth * 0.5f);

    float endCenterX = originX + cosA * length;
    float endCenterY = originY + sinA * length;

    float p2x = endCenterX + perpX * (endWidth * 0.5f);
    float p2y = endCenterY + perpY * (endWidth * 0.5f);
    float p3x = endCenterX - perpX * (endWidth * 0.5f);
    float p3y = endCenterY - perpY * (endWidth * 0.5f);

    float s0x, s0y, s1x, s1y, s2x, s2y, s3x, s3y;
    WorldToScreen(p0x, p0y, &s0x, &s0y);
    WorldToScreen(p1x, p1y, &s1x, &s1y);
    WorldToScreen(p2x, p2y, &s2x, &s2y);
    WorldToScreen(p3x, p3y, &s3x, &s3y);

    SetupScreenSpace();
    Vertex2D v[4] = {
        { 0, 0, innerColor, s0x, s0y, 0 },
        { 0, 0, innerColor, s1x, s1y, 0 },
        { 0, 0, outerColor, s2x, s2y, 0 },
        { 0, 0, outerColor, s3x, s3y, 0 }
    };
    RasterizeTriangle(v[0], v[1], v[2], NULL, false, false, true);
    RasterizeTriangle(v[1], v[3], v[2], NULL, false, false, true);
    sDrawCallCount++;
}

void Renderer2D::DrawTerrainFill(Texture* groundTex, const float* pointsX, const float* pointsY, int count, float bottomY, unsigned int color, float uOffset, float vOffset, float texScale) {
    FlushBatch();
    if (!groundTex || groundTex->GetWidth() <= 0 || !groundTex->GetData() || count < 2) return;

    float minX = pointsX[0], maxY = pointsY[0];
    for (int i = 1; i < count; ++i) {
        if (pointsX[i] < minX) minX = pointsX[i];
        if (pointsY[i] > maxY) maxY = pointsY[i];
    }
    if (bottomY > maxY) maxY = bottomY;
    float baseU = floorf(minX * texScale);
    float baseV = ceilf(maxY * texScale);

    Vertex2D prevTop = { 0 }, prevBot = { 0 };
    for (int i = 0; i < count; ++i) {
        float x = pointsX[i];
        float y = pointsY[i];
        float u = x * texScale - baseU + uOffset;
        float vTop = baseV - y * texScale + vOffset;
        float vBot = baseV - bottomY * texScale + vOffset;

        Vertex2D curTop = { u, vTop, EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y, color, false), x, y, 0.0f };
        Vertex2D curBot = { u, vBot, EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, bottomY, color, true), x, bottomY, 0.0f };
        if (i > 0) {
            RasterizeTriangle(prevTop, prevBot, curTop, groundTex, true, true, false);
            RasterizeTriangle(prevBot, curBot, curTop, groundTex, true, true, false);
        }
        prevTop = curTop;
        prevBot = curBot;
    }
    sDrawCallCount++;
}

void Renderer2D::DrawTerrainSurface(Texture* surfaceTex, const float* pointsX, const float* pointsY, int count, float thickness, unsigned int color, bool invertV, float surfaceOffsetY, float uScale) {
    FlushBatch();
    if (!surfaceTex || surfaceTex->GetWidth() <= 0 || !surfaceTex->GetData() || count < 2) return;

    // 1:1 terrain_surface.vsh / terrain_top_surface.vsh: strictly vertical extrusion
    const float texScale = thickness / 1.1f;
    const float topOff = invertV ? (0.7f * texScale) : (0.4f * texScale);
    const float botOff = invertV ? (-0.4f * texScale) : (-0.7f * texScale);
    float maxU = surfaceTex->GetMaxU();
    float maxV = surfaceTex->GetMaxV();
    float vTop = invertV ? maxV : 0.0f;
    float vBot = invertV ? 0.0f : maxV;

    float baseU = floorf(pointsX[0] * uScale) * maxU;
    Vertex2D prevTop = { 0 }, prevBot = { 0 };
    for (int i = 0; i < count; ++i) {
        float x = pointsX[i];
        float y = pointsY[i] + surfaceOffsetY;
        float u = x * uScale * maxU - baseU;

        Vertex2D curTop = { u, vTop, EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y + topOff, color, false), x, y + topOff, 0.0f };
        Vertex2D curBot = { u, vBot, EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y + botOff, color, false), x, y + botOff, 0.0f };
        if (i > 0) {
            RasterizeTriangle(prevTop, prevBot, curTop, surfaceTex, true, false, false);
            RasterizeTriangle(prevBot, curBot, curTop, surfaceTex, true, false, false);
        }
        prevTop = curTop;
        prevBot = curBot;
    }
    sDrawCallCount++;
}

void Renderer2D::DrawTexturedRibbon(Texture* tex, const float* xs, const float* topYs, const float* botYs, int count, unsigned int color, float uScale) {
    FlushBatch();
    if (!tex || tex->GetWidth() <= 0 || !tex->GetData() || count < 2) return;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float baseU = floorf(xs[0] * uScale) * maxU;

    Vertex2D prevTop = { 0 }, prevBot = { 0 };
    for (int i = 0; i < count; ++i) {
        float x = xs[i];
        float u = x * uScale * maxU - baseU;
        Vertex2D curTop = { u, 0.0f, color, x, topYs[i], 0.0f };
        Vertex2D curBot = { u, maxV, color, x, botYs[i], 0.0f };
        if (i > 0) {
            RasterizeTriangle(prevTop, prevBot, curTop, tex, true, false, false);
            RasterizeTriangle(prevBot, curBot, curTop, tex, true, false, false);
        }
        prevTop = curTop;
        prevBot = curBot;
    }
    sDrawCallCount++;
}

void Renderer2D::DrawTexturedStrip(Texture* tex, const float* topXs, const float* topYs, const float* botXs, const float* botYs, int count, unsigned int color) {
    FlushBatch();
    if (!tex || tex->GetWidth() <= 0 || !tex->GetData() || count < 2) return;

    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    Vertex2D prevTop = { 0 }, prevBot = { 0 };
    for (int i = 0; i < count; ++i) {
        float u = (i & 1) ? maxU : 0.0f;
        Vertex2D curTop = { u, 0.0f, color, topXs[i], topYs[i], 0.0f };
        Vertex2D curBot = { u, maxV, color, botXs[i], botYs[i], 0.0f };
        if (i > 0) {
            RasterizeTriangle(prevTop, prevBot, curTop, tex, false, false, false);
            RasterizeTriangle(prevBot, curBot, curTop, tex, false, false, false);
        }
        prevTop = curTop;
        prevBot = curBot;
    }
    sDrawCallCount++;
}

#else // PC OpenGL Implementation

void Renderer2D::Init() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);

    sBatchQuadCount = 0;
    sBatchTexture = NULL;
    sDrawCallCount = 0;
    sBatchedQuadCount = 0;
    sAdditiveBlend = false;
}

void Renderer2D::SetAdditiveBlend(bool enable) {
    if (sAdditiveBlend == enable) return;
    FlushBatch();
    sAdditiveBlend = enable;
    if (enable) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

void Renderer2D::SetupCamera(float camX, float camY, float zoom) {
    FlushBatch();
    if (zoom < 0.05f) zoom = 0.05f;

    sCameraX = camX;
    sCameraY = camY;
    sCameraZoom = zoom;

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    float halfW = (PSP_SCREEN_WIDTH * 0.5f) / (PTM_RATIO * zoom);
    float halfH = (PSP_SCREEN_HEIGHT * 0.5f) / (PTM_RATIO * zoom);

    glOrtho(-halfW, halfW, -halfH, halfH, -100.0f, 100.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(-camX, -camY, 0.0f);
}

void Renderer2D::SetupScreenSpace() {
    FlushBatch();

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0f, PSP_SCREEN_WIDTH, PSP_SCREEN_HEIGHT, 0.0f, -1.0f, 1.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static inline void SetGLColor(unsigned int c) {
    glColor4ub(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, (c >> 24) & 0xFF);
}

void Renderer2D::FlushBatch() {
    if (sBatchQuadCount == 0 || !sBatchTexture) return;

    sDrawCallCount++;
    bool hasTex = (sBatchTexture->GetWidth() > 0 && sBatchTexture->GetData() != NULL);
    if (hasTex) {
        sBatchTexture->Bind(GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glDisable(GL_TEXTURE_2D);
    }

    glBegin(GL_TRIANGLES);
    int totalVerts = sBatchQuadCount * 6;
    for (int i = 0; i < totalVerts; ++i) {
        const Vertex2D& v = sBatchVertices[i];
        SetGLColor(v.color);
        glTexCoord2f(v.u, v.v);
        glVertex2f(v.x, v.y);
    }
    glEnd();

    if (!hasTex) {
        glEnable(GL_TEXTURE_2D);
    }

    sBatchQuadCount = 0;
    sBatchTexture = NULL;
}

void Renderer2D::DrawSprite(Texture* tex, float worldX, float worldY, float width, float height, float angle, unsigned int color) {
    if (!tex) return;

    float hw = width * 0.5f;
    float hh = height * 0.5f;
    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();

    float cosA = 1.0f, sinA = 0.0f;
    if (angle != 0.0f) {
        cosA = cosf(angle);
        sinA = sinf(angle);
    }

    float x0 = worldX + (-hw * cosA -  hh * sinA);
    float y0 = worldY + (-hw * sinA +  hh * cosA);

    float x1 = worldX + ( hw * cosA -  hh * sinA);
    float y1 = worldY + ( hw * sinA +  hh * cosA);

    float x2 = worldX + (-hw * cosA - -hh * sinA);
    float y2 = worldY + (-hw * sinA + -hh * cosA);

    float x3 = worldX + ( hw * cosA - -hh * sinA);
    float y3 = worldY + ( hw * sinA + -hh * cosA);

    AddQuadToBatch(tex,
                   x0, y0, 0.0f, 0.0f,
                   x1, y1, maxU, 0.0f,
                   x2, y2, 0.0f, maxV,
                   x3, y3, maxU, maxV,
                   color);
}

void Renderer2D::DrawSoftWheel(Texture* tex, float cx, float cy, float radius, float angle, const float rimScale[16], unsigned int color) {
    if (!tex) return;
    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }
    if (sBatchTexture != tex || (sBatchQuadCount + 8) > MAX_BATCH_SPRITES) {
        FlushBatch();
    }
    sBatchTexture = tex;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float cu = 0.5f * maxU;
    float cv = 0.5f * maxV;

    float px[16], py[16], pu[16], pv[16];
    const float kStep = 6.283185307f / 16.0f;
    for (int k = 0; k < 16; ++k) {
        float th = (float)k * kStep;
        float ak = angle + th;
        float rk = radius * (rimScale ? rimScale[k] : 1.0f);
        px[k] = cx + cosf(ak) * rk;
        py[k] = cy + sinf(ak) * rk;
        pu[k] = (0.5f + 0.5f * cosf(th)) * maxU;
        pv[k] = (0.5f - 0.5f * sinf(th)) * maxV;
    }

    int idx = sBatchQuadCount * 6;
    for (int k = 0; k < 16; ++k) {
        int nk = (k + 1) & 15;
        sBatchVertices[idx++] = { cu,    cv,    color, cx,     cy,     0.0f };
        sBatchVertices[idx++] = { pu[k], pv[k], color, px[k],  py[k],  0.0f };
        sBatchVertices[idx++] = { pu[nk],pv[nk],color, px[nk], py[nk], 0.0f };
    }
    sBatchQuadCount += 8;
}

void Renderer2D::DrawSpriteScreen(Texture* tex, float screenX, float screenY, float width, float height, unsigned int color) {
    if (!tex) return;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();

    AddQuadToBatch(tex,
                   screenX,         screenY,          0.0f, 0.0f,
                   screenX + width, screenY,          maxU, 0.0f,
                   screenX,         screenY + height, 0.0f, maxV,
                   screenX + width, screenY + height, maxU, maxV,
                   color);
}

void Renderer2D::DrawSpriteScreenRotated(Texture* tex, float pivotX, float pivotY, float w, float h, float pivotRelX, float pivotRelY, float angleRad, uint32_t color) {
    if (!tex) return;

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float c = cosf(angleRad);
    float s = sinf(angleRad);

    float lx0 = -pivotRelX * w;
    float lx1 = (1.0f - pivotRelX) * w;
    float ly0 = -pivotRelY * h;
    float ly1 = (1.0f - pivotRelY) * h;

    AddQuadToBatch(tex,
                   pivotX + lx0 * c - ly0 * s, pivotY + lx0 * s + ly0 * c, 0.0f, 0.0f,
                   pivotX + lx1 * c - ly0 * s, pivotY + lx1 * s + ly0 * c, maxU, 0.0f,
                   pivotX + lx0 * c - ly1 * s, pivotY + lx0 * s + ly1 * c, 0.0f, maxV,
                   pivotX + lx1 * c - ly1 * s, pivotY + lx1 * s + ly1 * c, maxU, maxV,
                   (unsigned int)color);
}

void Renderer2D::DrawQuad(Texture* tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, unsigned int color) {
    if (!tex) return;

    AddQuadToBatch(tex,
                   x0, y0, u0, v0,
                   x1, y0, u1, v0,
                   x0, y1, u0, v1,
                   x1, y1, u1, v1,
                   color);
}

void Renderer2D::DrawFilledRect(float x, float y, float w, float h, unsigned int color) {
    FlushBatch();

    glDisable(GL_TEXTURE_2D);
    SetGLColor(color);

    glBegin(GL_TRIANGLE_STRIP);
    glVertex2f(x,     y);
    glVertex2f(x + w, y);
    glVertex2f(x,     y + h);
    glVertex2f(x + w, y + h);
    glEnd();

    glEnable(GL_TEXTURE_2D);
    sDrawCallCount++;
}

void Renderer2D::DrawOrientedRect(float x0, float y0, float x1, float y1, float thickness, unsigned int color) {
    FlushBatch();

    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-5f) return;
    float nx = (-dy / len) * (thickness * 0.5f);
    float ny = ( dx / len) * (thickness * 0.5f);

    glDisable(GL_TEXTURE_2D);
    SetGLColor(color);

    glBegin(GL_TRIANGLE_STRIP);
    glVertex2f(x0 + nx, y0 + ny);
    glVertex2f(x0 - nx, y0 - ny);
    glVertex2f(x1 + nx, y1 + ny);
    glVertex2f(x1 - nx, y1 - ny);
    glEnd();

    glEnable(GL_TEXTURE_2D);
    sDrawCallCount++;
}

void Renderer2D::DrawGradientRect(float x, float y, float w, float h, unsigned int topColor, unsigned int bottomColor) {
    FlushBatch();

    glDisable(GL_TEXTURE_2D);

    glBegin(GL_TRIANGLE_STRIP);
    SetGLColor(topColor);
    glVertex2f(x,     y);
    glVertex2f(x + w, y);
    SetGLColor(bottomColor);
    glVertex2f(x,     y + h);
    glVertex2f(x + w, y + h);
    glEnd();

    glEnable(GL_TEXTURE_2D);
    sDrawCallCount++;
}

void Renderer2D::DrawLightCone(float originX, float originY, float angle, float length, float startWidth, float endWidth, unsigned int innerColor, unsigned int outerColor) {
    FlushBatch();

    float cosA = cosf(angle);
    float sinA = sinf(angle);
    float perpX = -sinA;
    float perpY = cosA;

    float p0x = originX + perpX * (startWidth * 0.5f);
    float p0y = originY + perpY * (startWidth * 0.5f);
    float p1x = originX - perpX * (startWidth * 0.5f);
    float p1y = originY - perpY * (startWidth * 0.5f);

    float endCenterX = originX + cosA * length;
    float endCenterY = originY + sinA * length;

    float p2x = endCenterX + perpX * (endWidth * 0.5f);
    float p2y = endCenterY + perpY * (endWidth * 0.5f);
    float p3x = endCenterX - perpX * (endWidth * 0.5f);
    float p3y = endCenterY - perpY * (endWidth * 0.5f);

    float s0x, s0y, s1x, s1y, s2x, s2y, s3x, s3y;
    WorldToScreen(p0x, p0y, &s0x, &s0y);
    WorldToScreen(p1x, p1y, &s1x, &s1y);
    WorldToScreen(p2x, p2y, &s2x, &s2y);
    WorldToScreen(p3x, p3y, &s3x, &s3y);

    SetupScreenSpace();
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    glBegin(GL_TRIANGLE_STRIP);
    SetGLColor(innerColor);
    glVertex2f(s0x, s0y);
    glVertex2f(s1x, s1y);
    SetGLColor(outerColor);
    glVertex2f(s2x, s2y);
    glVertex2f(s3x, s3y);
    glEnd();

    if (sAdditiveBlend) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glEnable(GL_TEXTURE_2D);
    sDrawCallCount++;
}

void Renderer2D::DrawTerrainFill(Texture* groundTex, const float* pointsX, const float* pointsY, int count, float bottomY, unsigned int color, float uOffset, float vOffset, float texScale) {
    FlushBatch();
    if (!groundTex || groundTex->GetWidth() <= 0 || !groundTex->GetData() || count < 2) return;

    groundTex->Bind(GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    float minX = pointsX[0], maxY = pointsY[0];
    for (int i = 1; i < count; ++i) {
        if (pointsX[i] < minX) minX = pointsX[i];
        if (pointsY[i] > maxY) maxY = pointsY[i];
    }
    if (bottomY > maxY) maxY = bottomY;
    float baseU = floorf(minX * texScale);
    float baseV = ceilf(maxY * texScale);

    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i < count; ++i) {
        float x = pointsX[i];
        float y = pointsY[i];

        float u = x * texScale - baseU + uOffset;
        float vTop = baseV - y * texScale + vOffset;
        float vBot = baseV - bottomY * texScale + vOffset;

        SetGLColor(EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y, color, false));
        glTexCoord2f(u, vTop); glVertex2f(x, y);
        SetGLColor(EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, bottomY, color, true));
        glTexCoord2f(u, vBot); glVertex2f(x, bottomY);
    }
    glEnd();
    sDrawCallCount++;
}

void Renderer2D::DrawTerrainSurface(Texture* surfaceTex, const float* pointsX, const float* pointsY, int count, float thickness, unsigned int color, bool invertV, float surfaceOffsetY, float uScale) {
    FlushBatch();
    if (!surfaceTex || surfaceTex->GetWidth() <= 0 || !surfaceTex->GetData() || count < 2) return;

    surfaceTex->Bind(GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // 1:1 terrain_surface.vsh / terrain_top_surface.vsh: strictly vertical extrusion
    const float texScale = thickness / 1.1f;
    const float topOff = invertV ? (0.7f * texScale) : (0.4f * texScale);
    const float botOff = invertV ? (-0.4f * texScale) : (-0.7f * texScale);
    float maxU = surfaceTex->GetMaxU();
    float maxV = surfaceTex->GetMaxV();
    float vTop = invertV ? maxV : 0.0f;
    float vBot = invertV ? 0.0f : maxV;

    float baseU = floorf(pointsX[0] * uScale) * maxU;
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i < count; ++i) {
        float x = pointsX[i];
        float y = pointsY[i] + surfaceOffsetY;
        float u = x * uScale * maxU - baseU;

        SetGLColor(EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y + topOff, color, false));
        glTexCoord2f(u, vTop); glVertex2f(x, y + topOff);
        SetGLColor(EvalNightLightColor(sNightLightEnabled, sNightLightX, sNightLightY, sNightLightAngle, x, y + botOff, color, false));
        glTexCoord2f(u, vBot); glVertex2f(x, y + botOff);
    }
    glEnd();
    sDrawCallCount++;
}

void Renderer2D::DrawTexturedRibbon(Texture* tex, const float* xs, const float* topYs, const float* botYs, int count, unsigned int color, float uScale) {
    FlushBatch();
    if (!tex || tex->GetWidth() <= 0 || !tex->GetData() || count < 2) return;

    tex->Bind(GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();
    float baseU = floorf(xs[0] * uScale) * maxU;

    SetGLColor(color);
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i < count; ++i) {
        float x = xs[i];
        float u = x * uScale * maxU - baseU;
        glTexCoord2f(u, 0.0f); glVertex2f(x, topYs[i]);
        glTexCoord2f(u, maxV); glVertex2f(x, botYs[i]);
    }
    glEnd();
    sDrawCallCount++;
}

void Renderer2D::DrawTexturedStrip(Texture* tex, const float* topXs, const float* topYs, const float* botXs, const float* botYs, int count, unsigned int color) {
    FlushBatch();
    if (!tex || tex->GetWidth() <= 0 || !tex->GetData() || count < 2) return;

    if (sSpriteTint != 0xFFFFFFFFu) {
        unsigned int r = ((color & 0xFFu) * (sSpriteTint & 0xFFu)) / 255u;
        unsigned int g = (((color >> 8) & 0xFFu) * ((sSpriteTint >> 8) & 0xFFu)) / 255u;
        unsigned int b = (((color >> 16) & 0xFFu) * ((sSpriteTint >> 16) & 0xFFu)) / 255u;
        unsigned int a = (((color >> 24) & 0xFFu) * ((sSpriteTint >> 24) & 0xFFu)) / 255u;
        color = (a << 24) | (b << 16) | (g << 8) | r;
    }

    tex->Bind(GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    float maxU = tex->GetMaxU();
    float maxV = tex->GetMaxV();

    SetGLColor(color);
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i < count; ++i) {
        float u = (i & 1) ? maxU : 0.0f;
        glTexCoord2f(u, 0.0f); glVertex2f(topXs[i], topYs[i]);
        glTexCoord2f(u, maxV); glVertex2f(botXs[i], botYs[i]);
    }
    glEnd();
    sDrawCallCount++;
}

#endif
