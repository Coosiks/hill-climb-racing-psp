#ifndef HCR_STAGE_BINARY_H
#define HCR_STAGE_BINARY_H

#include <stdint.h>
#include <stddef.h>

#define STG_MAGIC 0x53524348u /* "HCRS" little-endian */
#define STG_VERSION 1u
#define STG_MAX_PARALLAX 6
#define STG_MAX_ZONES 8
#define STG_MAX_PROPS 64
#define STG_MAX_OBSTACLES 64

enum StageWeatherType {
    WEATHER_NONE = 0,
    WEATHER_SNOW = 1,
    WEATHER_ASH = 2,
    WEATHER_MIST = 3,
    WEATHER_SPORES = 4,
    WEATHER_LEAVES = 5
};

enum StageObstacleType {
    OBST_BOX_WOOD = 0,
    OBST_BOX_CARDBOARD = 1,
    OBST_BARREL = 2,
    OBST_LOG = 3,
    OBST_SANDBAG = 4,
    OBST_BEACHBALL = 5,
    OBST_ICICLE = 6,
    OBST_BELT = 7,
    OBST_GEYSER = 8
};

struct StgHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t parallaxCount;
    uint16_t zoneCount;
    uint16_t propCount;
    uint16_t obstacleCount;
    uint16_t flags;
};

struct StgParallaxDef {
    char texture[44];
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
    uint8_t continuous;
    uint8_t hasAnimation;
    int8_t  zorder;
    uint8_t pad;
};

struct StgZoneDef {
    float startX;
    float endX;
    float repeatPeriod;
    uint8_t biomeId;
    uint8_t weatherType;
    uint8_t pad0;
    uint8_t pad1;
    char groundTex[48];
    char surfaceTex[48];
};

struct StgPropDef {
    float x;
    float yOffset;
    float width;
    float height;
    float angle;
    uint8_t onSurface;
    uint8_t biomeMask;
    uint8_t pad0;
    uint8_t pad1;
    char texture[48];
};

struct StgObstacleDef {
    float x;
    float yOffset;
    float width;
    float height;
    float param0;
    uint8_t type;
    uint8_t isDynamic;
    uint8_t pad0;
    uint8_t pad1;
};

// MIPS Allegrex 4-byte alignment & binary layout assertions
static_assert(sizeof(StgHeader) == 16 && sizeof(StgHeader) % 4 == 0, "StgHeader layout");
static_assert(sizeof(StgParallaxDef) == 88 && sizeof(StgParallaxDef) % 4 == 0, "StgParallaxDef layout");
static_assert(offsetof(StgParallaxDef, speedX) % 4 == 0, "StgParallaxDef speedX alignment");
static_assert(offsetof(StgParallaxDef, color) % 4 == 0, "StgParallaxDef color alignment");
static_assert(sizeof(StgZoneDef) == 112 && sizeof(StgZoneDef) % 4 == 0, "StgZoneDef layout");
static_assert(sizeof(StgPropDef) == 72 && sizeof(StgPropDef) % 4 == 0, "StgPropDef layout");
static_assert(sizeof(StgObstacleDef) == 24 && sizeof(StgObstacleDef) % 4 == 0, "StgObstacleDef layout");

#endif // HCR_STAGE_BINARY_H
