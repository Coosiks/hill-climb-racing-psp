#ifndef HCR_PARITY_COMMON_H
#define HCR_PARITY_COMMON_H

#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <Box2D/Box2D.h>
#include "core/Config.h"
#include "core/GameConstants.h"
#include "tools/parity/hcr_1300_contract.h"

namespace ParityTest {

inline const VehicleConfig* FindVehicleById(const char* id) {
    for (int i = 0; i < Config::VehicleCount; ++i) {
        if (strcmp(Config::Vehicles[i].id, id) == 0) return &Config::Vehicles[i];
    }
    return NULL;
}

inline const StageConfig* FindStageById(const char* id) {
    for (int i = 0; i < Config::StageCount; ++i) {
        if (strcmp(Config::Stages[i].id, id) == 0) return &Config::Stages[i];
    }
    return NULL;
}

inline StageType StageIdToType(const char* id) {
    if (strcmp(id, "countryside") == 0) return STAGE_COUNTRYSIDE;
    if (strcmp(id, "desert") == 0)      return STAGE_DESERT;
    if (strcmp(id, "arctic") == 0)      return STAGE_ARCTIC;
    if (strcmp(id, "moon") == 0)        return STAGE_MOON;
    if (strcmp(id, "highway") == 0)     return STAGE_HIGHWAY;
    if (strcmp(id, "cave") == 0)        return STAGE_CAVE;
    if (strcmp(id, "mars") == 0)        return STAGE_MARS;
    if (strcmp(id, "forest") == 0)      return STAGE_FOREST;
    if (strcmp(id, "mountain") == 0)      return STAGE_MOUNTAIN;
    if (strcmp(id, "mudpool") == 0)       return STAGE_MUDPOOL;
    if (strcmp(id, "xmas") == 0)          return STAGE_XMAS;
    if (strcmp(id, "alienplanet") == 0)   return STAGE_ALIENPLANET;
    if (strcmp(id, "arcticcave") == 0)    return STAGE_ARCTICCAVE;
    if (strcmp(id, "volcano") == 0)       return STAGE_VOLCANO;
    if (strcmp(id, "beach") == 0)         return STAGE_BEACH;
    if (strcmp(id, "rollercoaster") == 0) return STAGE_ROLLERCOASTER;
    if (strcmp(id, "night") == 0)         return STAGE_NIGHT;
    if (strcmp(id, "rooftops") == 0)      return STAGE_ROOFTOPS;
    if (strcmp(id, "haunted") == 0)       return STAGE_HAUNTED;
    if (strcmp(id, "northpole") == 0)     return STAGE_NORTHPOLE;
    return STAGE_COUNTRYSIDE;
}

inline uint64_t Fnv1a64Floats(const float* vals, int count) {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (int i = 0; i < count; ++i) {
        uint8_t bytes[4];
        memcpy(bytes, &vals[i], 4);
        for (int b = 0; b < 4; ++b) {
            h ^= bytes[b];
            h *= 0x100000001b3ULL;
        }
    }
    return h;
}

inline b2Body* MakeFlatGround(b2World* world, float y = 0.0f, float friction = 1.0f) {
    b2BodyDef bd;
    bd.type = b2_staticBody;
    b2Body* ground = world->CreateBody(&bd);
    b2EdgeShape edge;
    edge.Set(b2Vec2(-80.0f, y), b2Vec2(80.0f, y));
    b2FixtureDef fd;
    fd.shape = &edge;
    fd.friction = friction;
    fd.filter.categoryBits = CAT_TERRAIN;
    ground->CreateFixture(&fd);
    return ground;
}

inline bool Near(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

inline void ReportDiff(int& failures, const char* domain, const char* id, const char* msg) {
    ++failures;
    fprintf(stderr, "  [DIFF] %-14s | %-18s | %s\n", id, domain, msg);
}

inline void ReportPspNote(const char* id, const char* msg) {
    printf("  [PSP-LIMIT] %-14s | %s\n", id, msg);
}

} // namespace ParityTest

#endif // HCR_PARITY_COMMON_H
