#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <Box2D/Box2D.h>
#include "core/Config.h"
#include "core/GameConstants.h"
#include "physics/PlayerCar.h"
#include "physics/Terrain.h"
#include "graphics/Texture.h"
#include "audio/AudioEngine.h"
#include "stb_image.h"
#include "tools/parity/parity_common.h"

using namespace ParityTest;

static bool AssetFileOrTexExists(const char* path) {
    if (!path || !path[0]) return false;
    FILE* f = fopen(path, "rb");
    if (f) { fclose(f); return true; }
    char texPath[256];
    strncpy(texPath, path, sizeof(texPath) - 1);
    texPath[sizeof(texPath) - 1] = '\0';
    char* ext = strrchr(texPath, '.');
    if (ext && (strcmp(ext, ".png") == 0 || strcmp(ext, ".PNG") == 0)) {
        strcpy(ext, ".tex");
        f = fopen(texPath, "rb");
        if (f) { fclose(f); return true; }
    }
    return false;
}

static void GetPngOpaqueAspect(const char* path, float* outRawAsp, float* outOpaqAsp) {
    *outRawAsp = 0.0f;
    *outOpaqAsp = 0.0f;
    if (!path || !path[0]) return;
    int w = 0, h = 0, ch = 0;
    unsigned char* data = stbi_load(path, &w, &h, &ch, 4);
    if (!data || w <= 0 || h <= 0) {
        if (data) stbi_image_free(data);
        return;
    }
    *outRawAsp = (float)w / (float)h;
    int minX = w, maxX = -1, minY = h, maxY = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (data[(y * w + x) * 4 + 3] > 24) {
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                if (y < minY) minY = y;
                if (y > maxY) maxY = y;
            }
        }
    }
    stbi_image_free(data);
    if (maxX >= minX && maxY >= minY) {
        *outOpaqAsp = (float)(maxX - minX + 1) / (float)(maxY - minY + 1);
    }
}

int main() {
    printf("=================================================================\n");
    printf("  1:1 Assets Test: Sprite Aspect Ratios, Textures & Music Ring   \n");
    printf("=================================================================\n\n");

    if (!Config::LoadAll("")) {
        fprintf(stderr, "FATAL: Config::LoadAll failed\n");
        return 1;
    }

    int failures = 0;
    char buf[256];

    printf("[1/3] Checking vehicle/wheel/part asset files & PNG aspect ratios...\n");
    for (int i = 0; i < Config::VehicleCount; ++i) {
        const VehicleConfig& vc = Config::Vehicles[i];
        if (!AssetFileOrTexExists(vc.body_texture)) {
            ReportDiff(failures, "asset", vc.id, vc.body_texture);
        }
        if (!AssetFileOrTexExists(vc.wheel_texture)) {
            ReportDiff(failures, "asset", vc.id, vc.wheel_texture);
        }
        float rawAsp = 0.0f, opaqAsp = 0.0f;
        GetPngOpaqueAspect(vc.body_texture, &rawAsp, &opaqAsp);
        if (rawAsp > 0.0f && vc.sprite_height > 0.0f) {
            float sprAsp = vc.sprite_width / vc.sprite_height;
            float err = fminf(fabsf(sprAsp - rawAsp) / rawAsp,
                              (opaqAsp > 0.0f) ? (fabsf(sprAsp - opaqAsp) / opaqAsp) : 1.0f);
            if (err > 0.20f) {
                snprintf(buf, sizeof(buf), "chassis sprite aspect err %.1f%% (spr=%.2f png=%.2f opaq=%.2f)",
                         err * 100.0f, sprAsp, rawAsp, opaqAsp);
                ReportDiff(failures, "aspect", vc.id, buf);
            }
        }
        b2World world(b2Vec2(0.0f, -10.0f));
        PlayerCar car(&world, b2Vec2(0.0f, 5.0f), 0, 0, 0, 0, &vc);
        if (car.GetDriverRig().GetSeatType() == SEAT_BIKE && !car.GetDriverRig().AreBikeLimbTexturesLoaded()) {
            ReportDiff(failures, "asset", vc.id, "bike driver limb textures failed to load");
        }
        for (int p = 0; p < car.GetPartCount(); ++p) {
            float pw = 0.0f, ph = 0.0f; int tw = 0, th = 0;
            if (car.GetPartMetrics(p, &pw, &ph, &tw, &th) && tw > 0 && th > 0 && ph > 0.0f) {
                float pngA = (float)tw / (float)th;
                float partA = pw / ph;
                float err = fabsf(partA - pngA) / pngA;
                if (err > 0.20f) {
                    snprintf(buf, sizeof(buf), "part[%d] aspect err %.1f%%", p, err * 100.0f);
                    ReportDiff(failures, "aspect", vc.id, buf);
                }
            }
        }
    }

    printf("[2/3] Checking stage ground/surface/sky textures...\n");
    for (int s = 0; s < Config::StageCount; ++s) {
        const StageConfig& sc = Config::Stages[s];
        if (!AssetFileOrTexExists(sc.ground_texture)) ReportDiff(failures, "stage-tex", sc.id, sc.ground_texture);
        if (!AssetFileOrTexExists(sc.surface_texture)) ReportDiff(failures, "stage-tex", sc.id, sc.surface_texture);
    }

    printf("[3/3] Checking music ring buffer streaming...\n");
    {
        AudioEngine::Init();
        const char* musPath = "assets/music.wav";
        if (AssetFileOrTexExists(musPath)) {
            if (!AudioEngine::PlayMusic(musPath)) {
                ReportDiff(failures, "music", "PlayMusic", "failed to start assets/music.wav");
            } else {
                AudioEngine::UpdateMusicStream(true);
                int cnt = AudioEngine::GetMusicRingSampleCount();
                if (cnt <= 0) ReportDiff(failures, "music", "ring", "music ring buffer remained empty after prefill");
                AudioEngine::StopMusic();
            }
        }
        AudioEngine::Shutdown();
    }

    printf("\nAssets verification complete. Failures: %d\n", failures);
    return (failures == 0) ? 0 : 1;
}
