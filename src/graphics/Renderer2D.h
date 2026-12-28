#ifndef HCR_RENDERER2D_H
#define HCR_RENDERER2D_H

#include "Texture.h"
#include "core/GameConstants.h"

// Color format invariant across all platforms (PSP sceGu and PC OpenGL):
// ABGR 32-bit (GU_COLOR_8888 format):
//   bits  0..7:  Red   (c & 0xFF)
//   bits  8..15: Green ((c >> 8) & 0xFF)
//   bits 16..23: Blue  ((c >> 16) & 0xFF)
//   bits 24..31: Alpha ((c >> 24) & 0xFF)
// On PC OpenGL, SetGLColor unpacks via glColor4ub(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, (c >> 24) & 0xFF).

#if defined(__PSP__)
#include <pspgu.h>
#include <pspgum.h>
struct Vertex2D {
    float u, v;
    unsigned int color;
    float x, y, z;
};

struct ColorVertex2D {
    unsigned int color;
    float x, y, z;
};
#elif defined(HCR_HEADLESS_SNAPSHOT)
struct Vertex2D {
    float u, v;
    unsigned int color;
    float x, y, z;
};
#else
#include <SDL2/SDL_opengl.h>
#ifdef DrawText
#undef DrawText
#endif
struct Vertex2D {
    float u, v;
    unsigned int color;
    float x, y, z;
};
#endif

class Renderer2D {
public:
    static void Init();
    static void SetupCamera(float camX, float camY, float zoom = 1.0f);
    static void SetupScreenSpace();
    static float GetCameraX();
    static float GetCameraY();
    static float GetCameraZoom();
    static void WorldToScreen(float wx, float wy, float* outSx, float* outSy);

    // Sprite drawing (automatically batched)
    static void DrawSprite(Texture* tex, float worldX, float worldY, float width, float height, float angle = 0.0f, unsigned int color = 0xFFFFFFFF);
    static void DrawSpriteUV(Texture* tex, float worldX, float worldY, float width, float height, float u0, float v0, float u1, float v1, bool rotated = false, float angle = 0.0f, unsigned int color = 0xFFFFFFFF);
    static void DrawSoftWheel(Texture* tex, float cx, float cy, float radius, float angle, const float rimScale[16], unsigned int color = 0xFFFFFFFF);
    static void DrawSpriteScreen(Texture* tex, float screenX, float screenY, float width, float height, unsigned int color = 0xFFFFFFFF);
    static void DrawSpriteScreenRotated(Texture* tex, float pivotX, float pivotY, float w, float h, float pivotRelX, float pivotRelY, float angleRad, uint32_t color = 0xFFFFFFFF);
    static void DrawQuad(Texture* tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, unsigned int color = 0xFFFFFFFF);

    // Primitive drawing
    static void DrawFilledRect(float x, float y, float w, float h, unsigned int color);
    static void DrawOrientedRect(float x0, float y0, float x1, float y1, float thickness, unsigned int color);
    static void DrawGradientRect(float x, float y, float w, float h, unsigned int topColor, unsigned int bottomColor);
    static void DrawLightCone(float originX, float originY, float angle, float length, float startWidth, float endWidth, unsigned int innerColor, unsigned int outerColor);

    // Terrain rendering
    static void DrawTerrainFill(Texture* groundTex, const float* pointsX, const float* pointsY, int count, float bottomY, unsigned int color = 0xFFFFFFFF, float uOffset = 0.0f, float vOffset = 0.0f, float texScale = 0.10f);
    static void DrawTerrainSurface(Texture* surfaceTex, const float* pointsX, const float* pointsY, int count, float thickness, unsigned int color = 0xFFFFFFFF, bool invertV = false, float surfaceOffsetY = 0.0f, float uScale = 0.05f);
    static void DrawTexturedRibbon(Texture* tex, const float* xs, const float* topYs, const float* botYs, int count, unsigned int color = 0xFFFFFFFF, float uScale = 0.25f);
    static void DrawTexturedStrip(Texture* tex, const float* topXs, const float* topYs, const float* botXs, const float* botYs, int count, unsigned int color = 0xFFFFFFFF);

    // Batching & inspection
    static void SetSpriteTint(unsigned int tint);
    static unsigned int GetSpriteTint();
    static void SetNightLight(bool enabled, float posX, float posY, float angleRad);
    static void SetAdditiveBlend(bool enable);
    static void FlushBatch();
    static void EndFrame();
    static int GetDrawCallCount();
    static int GetBatchedQuadCount();
    static void ResetMetrics();

#ifdef HCR_HEADLESS_SNAPSHOT
    static const int SNAPSHOT_WIDTH = 960;
    static const int SNAPSHOT_HEIGHT = 544;
    static void ClearSoftwareBuffer(uint32_t rgba);
    static const uint8_t* GetSoftwareBuffer();
    static void DebugDrawLine(float wx1, float wy1, float wx2, float wy2, uint32_t rgba);
    static void DebugDrawCircle(float wx, float wy, float radius, float angle, uint32_t rgba);
    static void DebugDrawPolygon(const float* worldXY, int count, uint32_t rgba);
#endif

private:
    static const int MAX_BATCH_SPRITES = 256;
    static const int MAX_BATCH_VERTS = MAX_BATCH_SPRITES * 6;

    static Vertex2D sBatchVertices[MAX_BATCH_VERTS];
    static Texture* sBatchTexture;
    static int sBatchQuadCount;
    static int sDrawCallCount;
    static int sBatchedQuadCount;
    static float sCameraX;
    static float sCameraY;
    static float sCameraZoom;
    static bool sAdditiveBlend;
    static unsigned int sSpriteTint;
    static bool sNightLightEnabled;
    static float sNightLightX;
    static float sNightLightY;
    static float sNightLightAngle;

    static void AddQuadToBatch(Texture* tex,
                               float x0, float y0, float u0, float v0,
                               float x1, float y1, float u1, float v1,
                               float x2, float y2, float u2, float v2,
                               float x3, float y3, float u3, float v3,
                               unsigned int color);
};

#endif // HCR_RENDERER2D_H
