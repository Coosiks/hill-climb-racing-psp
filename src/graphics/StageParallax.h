#ifndef HCR_STAGE_PARALLAX_H
#define HCR_STAGE_PARALLAX_H

#include "graphics/Texture.h"
#include "graphics/Renderer2D.h"
#include "physics/StageBinary.h"
#include "core/Config.h"

/**
 * Multi-layer parallax backdrop & seasonal sky/foliage renderer (Stage 3).
 * Preloads fixed-slot textures during race init; zero heap allocs per frame.
 */
class StageParallax {
public:
    StageParallax();
    ~StageParallax();

    void Reset();
    void LoadForStage(int stageType, const StageConfig* cfg, const StgParallaxDef* stgLayers, int stgCount);
    void Update(float dt);
    void Render(float cameraX, float cameraY, float cameraZoom);

    int GetLayerCount() const { return mLayerCount; }
    int GetLayerTexWidth(int idx) const { return (idx >= 0 && idx < mLayerCount && mLayers[idx].texPtr) ? mLayers[idx].texPtr->GetWidth() : 0; }
    int GetLayerZOrder(int idx) const { return (idx >= 0 && idx < mLayerCount) ? mLayers[idx].zorder : 0; }
    int GetUniqueTextureCount() const { return mUniqueCount; }

private:
    struct LayerSlot {
        Texture* texPtr;
        bool isLowres;
        float speedX;
        float baseSpeedX;
        float baseSpeedY;
        float scaleX;
        float scaleY;
        float offsetX;
        float offsetY;
        float animSpeed;
        float animAmp;
        uint32_t color;
        bool continuous;
        bool hasAnimation;
        int zorder;
    };

    Texture* AcquireTexture(const char* texPath, bool* outIsLowres);
    void AddLayer(const char* texPath, float speedX, float baseSpeedX, float scaleX, float scaleY,
                  float offX, float offY, float animSpeed, float animAmp, uint32_t color,
                  bool continuous, bool hasAnim, int zorder);

    static const int MAX_LAYERS = 8;
    LayerSlot mLayers[MAX_LAYERS];
    Texture mUniqueTex[MAX_LAYERS];
    char mUniquePaths[MAX_LAYERS][64];
    bool mUniqueLowres[MAX_LAYERS];
    int mUniqueCount;
    int mLayerCount;
    int mStageType;
    float mTime;
    float mMoonTime;
};

#endif // HCR_STAGE_PARALLAX_H
