#include "PlayerInfo.h"
#ifdef __PSP__
#include "psp/PspSavedata.h"
#endif
#include <stdio.h>
#include <string.h>
#include <math.h>

SavePayload PlayerInfo::sPayload;
uint16_t PlayerInfo::sFlags = 0;
bool PlayerInfo::sDirty = false;

int PlayerInfo::Coins = 0;
int PlayerInfo::EngineLevel = 0;
int PlayerInfo::SuspensionLevel = 0;
int PlayerInfo::TiresLevel = 0;
int PlayerInfo::AWDLevel = 0;
int PlayerInfo::HighScores[STAGE_COUNT] = { 0 };

static const char* const kStageTags[] = {
    "countryside", "desert", "arctic", "moon",
    "highway", "cave", "mars", "forest",
    "mountain", "mudpool",
    "xmas", "alienplanet", "arcticcave", "volcano",
    "beach", "rollercoaster", "night", "rooftops",
    "haunted", "northpole"
};
static_assert(sizeof(kStageTags)/sizeof(kStageTags[0]) == STAGE_COUNT, "kStageTags count must match STAGE_COUNT");

const char* PlayerInfo::StageTagAt(int i) {
    if (i < 0 || i >= STAGE_COUNT) {
        return NULL;
    }
    return kStageTags[i];
}

uint32_t PlayerInfo::CalculateCRC32(const void* data, size_t length) {
    static uint32_t table[256];
    static bool haveTable = false;
    if (!haveTable) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int j = 0; j < 8; ++j) {
                if (c & 1) c = 0xEDB88320u ^ (c >> 1);
                else       c = c >> 1;
            }
            table[i] = c;
        }
        haveTable = true;
    }

    const uint8_t* p = (const uint8_t*)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < length; ++i) {
        crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

uint32_t PlayerInfo::HashId(const char* str) {
    return HashFNV1a_32(str);
}

void PlayerInfo::BuildFilePaths(const char* basePath, char* binPath, char* bakPath, char* tmpPath, char* datPath, size_t maxLen) {
    if (!basePath || basePath[0] == '\0') {
        snprintf(binPath, maxLen, "save.bin");
        snprintf(bakPath, maxLen, "save.bak");
        snprintf(tmpPath, maxLen, "save.tmp");
        snprintf(datPath, maxLen, "save.dat");
    } else {
        snprintf(binPath, maxLen, "%s.bin", basePath);
        snprintf(bakPath, maxLen, "%s.bak", basePath);
        snprintf(tmpPath, maxLen, "%s.tmp", basePath);
        snprintf(datPath, maxLen, "%s.dat", basePath);
    }
}

static inline int ClampCoinsToLegacy(int64_t v) {
    if (v > 2147483647LL) return 2147483647;
    if (v < -2147483648LL) return -2147483648;
    return (int)v;
}

int64_t PlayerInfo::GetCoins() {
    return sPayload.coins;
}

void PlayerInfo::SetCoins(int64_t coins) {
    if (sPayload.coins != coins) {
        sPayload.coins = coins;
        Coins = ClampCoinsToLegacy(coins);
        sDirty = true;
    }
}

void PlayerInfo::AddCoins(int64_t delta) {
    if (delta != 0) {
        sPayload.coins += delta;
        Coins = ClampCoinsToLegacy(sPayload.coins);
        sDirty = true;
    }
}

uint32_t PlayerInfo::GetSelectedVehicleIdHash() {
    return sPayload.selectedVehicleIdHash;
}

void PlayerInfo::SetSelectedVehicleIdHash(uint32_t idHash) {
    if (sPayload.selectedVehicleIdHash != idHash) {
        sPayload.selectedVehicleIdHash = idHash;
        sDirty = true;
        SyncToLegacy();
    }
}

uint32_t PlayerInfo::GetSelectedStageIdHash() {
    return sPayload.selectedStageIdHash;
}

void PlayerInfo::SetSelectedStageIdHash(uint32_t idHash) {
    if (sPayload.selectedStageIdHash != idHash) {
        sPayload.selectedStageIdHash = idHash;
        sDirty = true;
    }
}

SavedVehicleEntry* PlayerInfo::GetVehicleEntry(uint32_t idHash) {
    for (uint16_t i = 0; i < sPayload.vehicleCount; ++i) {
        if (sPayload.vehicles[i].idHash == idHash) {
            return &sPayload.vehicles[i];
        }
    }
    return NULL;
}

SavedVehicleEntry* PlayerInfo::GetOrCreateVehicleEntry(uint32_t idHash) {
    SavedVehicleEntry* entry = GetVehicleEntry(idHash);
    if (entry) return entry;

    if (sPayload.vehicleCount < SAVE_MAX_VEHICLES) {
        uint16_t idx = sPayload.vehicleCount++;
        memset(&sPayload.vehicles[idx], 0, sizeof(SavedVehicleEntry));
        sPayload.vehicles[idx].idHash = idHash;
        sDirty = true;
        return &sPayload.vehicles[idx];
    }
    return NULL;
}

bool PlayerInfo::IsVehicleUnlocked(uint32_t idHash) {
    SavedVehicleEntry* v = GetVehicleEntry(idHash);
    return v ? (v->unlocked != 0) : false;
}

void PlayerInfo::UnlockVehicle(uint32_t idHash) {
    SavedVehicleEntry* v = GetOrCreateVehicleEntry(idHash);
    if (v && !v->unlocked) {
        v->unlocked = 1;
        sDirty = true;
    }
}

void PlayerInfo::SetVehicleUpgrade(uint32_t idHash, int slot, int level) {
    SavedVehicleEntry* v = GetOrCreateVehicleEntry(idHash);
    if (!v) return;

    uint8_t uLevel = (uint8_t)(level < 0 ? 0 : (level > 255 ? 255 : level));
    bool changed = false;
    switch (slot) {
        case 0: if (v->levelEngine != uLevel) { v->levelEngine = uLevel; changed = true; } break;
        case 1: if (v->levelSuspension != uLevel) { v->levelSuspension = uLevel; changed = true; } break;
        case 2: if (v->levelTires != uLevel) { v->levelTires = uLevel; changed = true; } break;
        case 3: if (v->level4th != uLevel) { v->level4th = uLevel; changed = true; } break;
        default: break;
    }

    if (changed) {
        sDirty = true;
        if (idHash == sPayload.selectedVehicleIdHash) {
            SyncToLegacy();
        }
    }
}

int PlayerInfo::GetVehicleUpgrade(uint32_t idHash, int slot) {
    SavedVehicleEntry* v = GetVehicleEntry(idHash);
    if (!v) return 0;
    switch (slot) {
        case 0: return v->levelEngine;
        case 1: return v->levelSuspension;
        case 2: return v->levelTires;
        case 3: return v->level4th;
        default: return 0;
    }
}

SavedStageEntry* PlayerInfo::GetStageEntry(uint32_t idHash) {
    for (uint16_t i = 0; i < sPayload.stageCount; ++i) {
        if (sPayload.stages[i].idHash == idHash) {
            return &sPayload.stages[i];
        }
    }
    return NULL;
}

SavedStageEntry* PlayerInfo::GetOrCreateStageEntry(uint32_t idHash) {
    SavedStageEntry* entry = GetStageEntry(idHash);
    if (entry) return entry;

    if (sPayload.stageCount < SAVE_MAX_STAGES) {
        uint16_t idx = sPayload.stageCount++;
        memset(&sPayload.stages[idx], 0, sizeof(SavedStageEntry));
        sPayload.stages[idx].idHash = idHash;
        sDirty = true;
        return &sPayload.stages[idx];
    }
    return NULL;
}

bool PlayerInfo::IsStageUnlocked(uint32_t idHash) {
    SavedStageEntry* s = GetStageEntry(idHash);
    return s ? (s->unlocked != 0) : false;
}

void PlayerInfo::UnlockStage(uint32_t idHash) {
    SavedStageEntry* s = GetOrCreateStageEntry(idHash);
    if (s && !s->unlocked) {
        s->unlocked = 1;
        sDirty = true;
    }
}

int32_t PlayerInfo::GetStageRecord(uint32_t idHash) {
    SavedStageEntry* s = GetStageEntry(idHash);
    return s ? s->bestDistance : 0;
}

static void LookupStageGoalBaseStep(uint32_t idHash, int* outBase, int* outStep) {
    struct Entry { const char* id; int base; int step; };
    static const Entry kTable[] = {
        { "countryside",   200, 200 },
        { "desert",        200, 200 },
        { "arctic",        200, 200 },
        { "moon",          200, 300 },
        { "highway",       600, 300 },
        { "cave",          300, 300 },
        { "mars",          200, 300 },
        { "forest",        200, 250 },
        { "mountain",      200, 250 },
        { "mudpool",       200, 250 },
        { "xmas",          200, 250 },
        { "alienplanet",   200, 300 },
        { "arcticcave",    200, 300 },
        { "volcano",       200, 250 },
        { "beach",         200, 250 },
        { "rollercoaster", 200, 200 },
        { "night",         200, 250 },
        { "rooftops",      200, 250 },
        { "haunted",       200, 250 },
        { "northpole",     300, 400 },
    };
    for (size_t i = 0; i < sizeof(kTable) / sizeof(kTable[0]); ++i) {
        if (HashFNV1a_32(kTable[i].id) == idHash) {
            *outBase = kTable[i].base;
            *outStep = kTable[i].step;
            return;
        }
    }
    *outBase = 200;
    *outStep = 200;
}

static void MigrateV1Milestones(SavePayload* payload, bool* dirtyFlag) {
    if (!payload) return;
    for (uint16_t i = 0; i < payload->stageCount && i < SAVE_MAX_STAGES; ++i) {
        SavedStageEntry& s = payload->stages[i];
        int base = 200, step = 200;
        LookupStageGoalBaseStep(s.idHash, &base, &step);
        int passed = 0;
        if (s.bestDistance >= base && step > 0) {
            passed = (s.bestDistance - base) / step + 1;
            if (passed > 255) passed = 255;
        }
        s.milestoneLevel = (uint8_t)passed;
        s.reserved[0] = 0;
        s.reserved[1] = 0;
    }
    if (dirtyFlag) *dirtyFlag = true;
}

void PlayerInfo::SetStageRecord(uint32_t idHash, int32_t distance) {
    SavedStageEntry* s = GetOrCreateStageEntry(idHash);
    if (s && s->bestDistance < distance) {
        s->bestDistance = distance;
        sDirty = true;
        SyncToLegacy();
    }
}

int PlayerInfo::GetStageMilestoneLevelByHash(uint32_t idHash) {
    SavedStageEntry* s = GetStageEntry(idHash);
    return s ? (int)s->milestoneLevel : 0;
}

void PlayerInfo::SetStageMilestoneLevelByHash(uint32_t idHash, int level) {
    SavedStageEntry* s = GetOrCreateStageEntry(idHash);
    if (!s) return;
    uint8_t uLvl = (uint8_t)(level < 0 ? 0 : (level > 255 ? 255 : level));
    if (s->milestoneLevel != uLvl) {
        s->milestoneLevel = uLvl;
        sDirty = true;
    }
}

int PlayerInfo::GetStageMilestoneLevel(const char* stageId) {
    if (!stageId || stageId[0] == '\0') return 0;
    return GetStageMilestoneLevelByHash(HashId(stageId));
}

void PlayerInfo::SetStageMilestoneLevel(const char* stageId, int level) {
    if (!stageId || stageId[0] == '\0') return;
    SetStageMilestoneLevelByHash(HashId(stageId), level);
}

bool PlayerInfo::GetShowHudPedals() {
    return (sFlags & SAVE_FLAG_HIDE_PEDALS) == 0;
}

void PlayerInfo::SetShowHudPedals(bool show) {
    uint16_t newFlags = show ? (uint16_t)(sFlags & ~SAVE_FLAG_HIDE_PEDALS)
                             : (uint16_t)(sFlags | SAVE_FLAG_HIDE_PEDALS);
    if (newFlags != sFlags) {
        sFlags = newFlags;
        sDirty = true;
    }
}

uint16_t PlayerInfo::GetHeaderFlags() {
    return sFlags;
}

void PlayerInfo::SetHeaderFlags(uint16_t flags) {
    if (sFlags != flags) {
        sFlags = flags;
        sDirty = true;
    }
}

bool PlayerInfo::IsDirty() {
    return sDirty;
}

void PlayerInfo::SetDirty(bool dirty) {
    sDirty = dirty;
}

const SavePayload& PlayerInfo::GetPayload() {
    return sPayload;
}

void PlayerInfo::SetPayload(const SavePayload& payload) {
    sPayload = payload;
    sDirty = true;
    SyncToLegacy();
}

void PlayerInfo::Reset() {
    memset(&sPayload, 0, sizeof(SavePayload));
    sFlags = 0;

    sPayload.coins = 0;
    uint32_t defaultVehicleHash = HashId("jeep");
    uint32_t defaultStageHash = HashId("countryside");

    sPayload.selectedVehicleIdHash = defaultVehicleHash;
    sPayload.selectedStageIdHash = defaultStageHash;

    sPayload.vehicleCount = 1;
    sPayload.vehicles[0].idHash = defaultVehicleHash;
    sPayload.vehicles[0].unlocked = 1;
    sPayload.vehicles[0].levelEngine = 0;
    sPayload.vehicles[0].levelSuspension = 0;
    sPayload.vehicles[0].levelTires = 0;
    sPayload.vehicles[0].level4th = 0;

    sPayload.stageCount = 1;
    sPayload.stages[0].idHash = defaultStageHash;
    sPayload.stages[0].unlocked = 1;
    sPayload.stages[0].bestDistance = 0;

    sDirty = true;
    SyncToLegacy();
}

void PlayerInfo::SyncToLegacy() {
    Coins = ClampCoinsToLegacy(sPayload.coins);

    SavedVehicleEntry* v = GetVehicleEntry(sPayload.selectedVehicleIdHash);
    if (!v) v = GetVehicleEntry(HashId("jeep"));

    if (v) {
        EngineLevel = v->levelEngine;
        SuspensionLevel = v->levelSuspension;
        TiresLevel = v->levelTires;
        AWDLevel = v->level4th;
    } else {
        EngineLevel = SuspensionLevel = TiresLevel = AWDLevel = 0;
    }

    for (int i = 0; i < STAGE_COUNT; ++i) {
        if (!kStageTags[i]) continue;
        SavedStageEntry* s = GetStageEntry(HashId(kStageTags[i]));
        HighScores[i] = s ? s->bestDistance : 0;
    }
}

void PlayerInfo::SyncFromLegacy() {
    if (Coins != ClampCoinsToLegacy(sPayload.coins)) {
        sPayload.coins = (int64_t)Coins;
        sDirty = true;
    }

    SavedVehicleEntry* v = GetOrCreateVehicleEntry(sPayload.selectedVehicleIdHash);
    if (v) {
        if (v->levelEngine != EngineLevel || v->levelSuspension != SuspensionLevel ||
            v->levelTires != TiresLevel || v->level4th != AWDLevel) {
            v->levelEngine = (uint8_t)EngineLevel;
            v->levelSuspension = (uint8_t)SuspensionLevel;
            v->levelTires = (uint8_t)TiresLevel;
            v->level4th = (uint8_t)AWDLevel;
            sDirty = true;
        }
    }

    for (int i = 0; i < STAGE_COUNT; ++i) {
        if (!kStageTags[i]) continue;
        uint32_t sh = HashId(kStageTags[i]);
        SavedStageEntry* existing = GetStageEntry(sh);
        if (!existing && HighScores[i] == 0) continue;
        SavedStageEntry* s = existing ? existing : GetOrCreateStageEntry(sh);
        if (s && s->bestDistance != HighScores[i]) {
            s->bestDistance = HighScores[i];
            sDirty = true;
        }
    }
}

static bool ValidateSaveBuffer(const uint8_t* buf, size_t len, SavePayload* outPayload, uint16_t* outVersion, uint16_t* outFlags) {
    const size_t totalSize = sizeof(SaveHeader) + sizeof(SavePayload);
    if (!buf || len < totalSize || !outPayload) return false;

    SaveHeader header;
    SavePayload payload;
    memcpy(&header, buf, sizeof(SaveHeader));
    memcpy(&payload, buf + sizeof(SaveHeader), sizeof(SavePayload));

    if (memcmp(header.magic, "HCRS", 4) != 0 ||
        (header.version != 1 && header.version != 2) ||
        header.payloadSize != sizeof(SavePayload)) {
        return false;
    }

    uint32_t calcCrc = PlayerInfo::CalculateCRC32(&payload, sizeof(SavePayload));
    if (calcCrc != header.crc32) {
        return false;
    }
    if (payload.vehicleCount > SAVE_MAX_VEHICLES || payload.stageCount > SAVE_MAX_STAGES) {
        return false;
    }

    *outPayload = payload;
    if (outVersion) *outVersion = header.version;
    if (outFlags) *outFlags = header.flags;
    return true;
}

static void MigrateLegacyVehicleHashes(SavePayload* payload, bool* dirtyFlag) {
    if (!payload) return;
    // H10.4 & H11 migration: fingerscrew (0xDC088A10) -> screwfinger (0xB61B2D9E)
    const uint32_t OLD_FINGERSCREW_HASH = 0xDC088A10u;
    const uint32_t NEW_SCREWFINGER_HASH = 0xB61B2D9Eu;
    if (payload->selectedVehicleIdHash == OLD_FINGERSCREW_HASH) {
        payload->selectedVehicleIdHash = NEW_SCREWFINGER_HASH;
        if (dirtyFlag) *dirtyFlag = true;
    }

    for (uint16_t i = 0; i < payload->vehicleCount; ++i) {
        if (payload->vehicles[i].idHash == OLD_FINGERSCREW_HASH) {
            int canonicalIdx = -1;
            for (uint16_t k = 0; k < payload->vehicleCount; ++k) {
                if (payload->vehicles[k].idHash == NEW_SCREWFINGER_HASH && k != i) {
                    canonicalIdx = (int)k;
                    break;
                }
            }

            if (canonicalIdx != -1) {
                SavedVehicleEntry& dst = payload->vehicles[canonicalIdx];
                const SavedVehicleEntry& src = payload->vehicles[i];
                if (src.unlocked) dst.unlocked = 1;
                if (src.levelEngine > dst.levelEngine) dst.levelEngine = src.levelEngine;
                if (src.levelSuspension > dst.levelSuspension) dst.levelSuspension = src.levelSuspension;
                if (src.levelTires > dst.levelTires) dst.levelTires = src.levelTires;
                if (src.level4th > dst.level4th) dst.level4th = src.level4th;

                for (uint16_t j = i; j + 1 < payload->vehicleCount; ++j) {
                    payload->vehicles[j] = payload->vehicles[j + 1];
                }
                payload->vehicleCount--;
                if (dirtyFlag) *dirtyFlag = true;
                --i;
            } else {
                payload->vehicles[i].idHash = NEW_SCREWFINGER_HASH;
                if (dirtyFlag) *dirtyFlag = true;
            }
        }
    }
}

size_t PlayerInfo::SerializeToBuffer(uint8_t* outBuf, size_t capacity) {
    const size_t totalSize = sizeof(SaveHeader) + sizeof(SavePayload);
    if (!outBuf || capacity < totalSize) return 0;

    SyncFromLegacy();

    SaveHeader header;
    header.magic[0] = 'H';
    header.magic[1] = 'C';
    header.magic[2] = 'R';
    header.magic[3] = 'S';
    header.version = 2;
    header.flags = sFlags;
    header.payloadSize = sizeof(SavePayload);
    header.crc32 = CalculateCRC32(&sPayload, sizeof(SavePayload));

    memcpy(outBuf, &header, sizeof(SaveHeader));
    memcpy(outBuf + sizeof(SaveHeader), &sPayload, sizeof(SavePayload));
    return totalSize;
}

bool PlayerInfo::DeserializeFromBuffer(const uint8_t* buf, size_t len) {
    SavePayload loadedPayload;
    uint16_t loadedVer = 0;
    uint16_t loadedFlags = 0;
    if (!ValidateSaveBuffer(buf, len, &loadedPayload, &loadedVer, &loadedFlags)) {
        return false;
    }

    sPayload = loadedPayload;
    sFlags = loadedFlags;
    sDirty = false;
    if (loadedVer == 1) {
        MigrateV1Milestones(&sPayload, &sDirty);
    }
    MigrateLegacyVehicleHashes(&sPayload, &sDirty);
    SyncToLegacy();
    return true;
}

void PlayerInfo::FormatSaveSummary(char* outBuf, size_t capacity) {
    if (!outBuf || capacity == 0) return;

    int unlockedStages = 0;
    for (uint16_t i = 0; i < sPayload.stageCount && i < SAVE_MAX_STAGES; ++i) {
        if (sPayload.stages[i].unlocked) unlockedStages++;
    }
    int unlockedCars = 0;
    for (uint16_t i = 0; i < sPayload.vehicleCount && i < SAVE_MAX_VEHICLES; ++i) {
        if (sPayload.vehicles[i].unlocked) unlockedCars++;
    }

    char tmp[128];
    int n = snprintf(tmp, sizeof(tmp), "Coins: %lld | Stages: %d | Cars: %d",
                     (long long)sPayload.coins, unlockedStages, unlockedCars);
    if (n < 0) {
        outBuf[0] = '\0';
        return;
    }

    size_t copyLen = (size_t)n;
    if (copyLen >= sizeof(tmp)) copyLen = sizeof(tmp) - 1;
    if (copyLen >= capacity) copyLen = capacity - 1;
    memcpy(outBuf, tmp, copyLen);
    outBuf[copyLen] = '\0';
}

static bool ReadSaveFile(const char* filepath, SavePayload* outPayload, uint16_t* outVersion, uint16_t* outFlags) {
    FILE* f = fopen(filepath, "rb");
    if (!f) return false;

    uint8_t buf[sizeof(SaveHeader) + sizeof(SavePayload)];
    if (fread(buf, sizeof(buf), 1, f) != 1) {
        fclose(f);
        return false;
    }
    fclose(f);

    return ValidateSaveBuffer(buf, sizeof(buf), outPayload, outVersion, outFlags);
}

bool PlayerInfo::Load(const char* basePath) {
#ifdef __PSP__
    if (!basePath || basePath[0] == '\0') {
        uint8_t pspBuf[2048];
        size_t pspSize = 0;
        PspSaveResult res = PspSavedata::Load(pspBuf, sizeof(pspBuf), &pspSize);
        if (res == PSP_SAVE_OK && DeserializeFromBuffer(pspBuf, pspSize)) {
            if (sDirty) {
                Save(NULL, true);
            }
            return true;
        }
    }
#endif

    char binPath[256], bakPath[256], tmpPath[256], datPath[256];
    BuildFilePaths(basePath, binPath, bakPath, tmpPath, datPath, sizeof(binPath));

    // 1. Try primary binary save
    SavePayload loadedPayload;
    uint16_t loadedVer = 0;
    uint16_t loadedFlags = 0;
    bool loaded = false;
    if (ReadSaveFile(binPath, &loadedPayload, &loadedVer, &loadedFlags)) {
        sPayload = loadedPayload;
        sFlags = loadedFlags;
        sDirty = false;
        loaded = true;
    } else if (ReadSaveFile(bakPath, &loadedPayload, &loadedVer, &loadedFlags)) {
        sPayload = loadedPayload;
        sFlags = loadedFlags;
        sDirty = true; // Mark dirty so primary save will be re-created on next save point
        loaded = true;
        printf("[SAVE] Primary save missing or corrupted. Recovered from %s\n", bakPath);
    }

    if (loaded) {
        if (loadedVer == 1) {
            MigrateV1Milestones(&sPayload, &sDirty);
        }
        MigrateLegacyVehicleHashes(&sPayload, &sDirty);
        SyncToLegacy();
#ifdef __PSP__
        if (!basePath || basePath[0] == '\0') {
            uint8_t migrateBuf[2048];
            size_t migrateLen = SerializeToBuffer(migrateBuf, sizeof(migrateBuf));
            if (migrateLen > 0) {
                char detailBuf[128];
                FormatSaveSummary(detailBuf, sizeof(detailBuf));
                if (PspSavedata::Save(migrateBuf, migrateLen, detailBuf) == PSP_SAVE_OK) {
                    sDirty = false;
                    printf("[SAVE] Migrated legacy CWD save to native PSP Savedata\n");
                }
            }
        }
#endif
        return true;
    }

    // 3. Try migrating legacy 'HCR1' save.dat
    FILE* df = fopen(datPath, "rb");
    if (df) {
        int magic = 0;
        int legacyCoins = 0;
        int eng = 0, susp = 0, tires = 0, awd = 0;
        const int LEGACY_STAGE_COUNT = 4;
        int scores[LEGACY_STAGE_COUNT] = { 0 };

        bool readOk = true;
        if (fread(&magic, sizeof(int), 1, df) != 1 || magic != 0x48435231) readOk = false;
        if (readOk && fread(&legacyCoins, sizeof(int), 1, df) != 1) readOk = false;
        if (readOk && fread(&eng, sizeof(int), 1, df) != 1) readOk = false;
        if (readOk && fread(&susp, sizeof(int), 1, df) != 1) readOk = false;
        if (readOk && fread(&tires, sizeof(int), 1, df) != 1) readOk = false;
        if (readOk && fread(&awd, sizeof(int), 1, df) != 1) readOk = false;
        if (readOk && fread(scores, sizeof(int), LEGACY_STAGE_COUNT, df) != LEGACY_STAGE_COUNT) readOk = false;
        fclose(df);

        if (readOk) {
            printf("[SAVE] Successfully migrating legacy %s ('HCR1') to HCRS format\n", datPath);
            Reset();
            sPayload.coins = legacyCoins;

            SavedVehicleEntry* v = GetOrCreateVehicleEntry(HashId("jeep"));
            if (v) {
                v->unlocked = 1;
                v->levelEngine = (uint8_t)eng;
                v->levelSuspension = (uint8_t)susp;
                v->levelTires = (uint8_t)tires;
                v->level4th = (uint8_t)awd;
            }

            const char* stageTags[4] = { "countryside", "desert", "arctic", "moon" };
            for (int i = 0; i < LEGACY_STAGE_COUNT; ++i) {
                SavedStageEntry* s = GetOrCreateStageEntry(HashId(stageTags[i]));
                if (s) { s->unlocked = 1; s->bestDistance = scores[i]; }
            }

            sDirty = true;
            SyncToLegacy();
            Save(basePath, true);
            return true;
        }
    }

    // 4. Fresh default state if no valid saves exist
    Reset();
    sDirty = true;
    SyncToLegacy();
    return false;
}

bool PlayerInfo::Save(const char* basePath, bool force) {
    SyncFromLegacy();
    if (!force && !sDirty) {
        return true; // No disk I/O needed when clean
    }

#ifdef __PSP__
    if (!basePath || basePath[0] == '\0') {
        uint8_t pspBuf[2048];
        size_t pspLen = SerializeToBuffer(pspBuf, sizeof(pspBuf));
        if (pspLen > 0) {
            char detailBuf[128];
            FormatSaveSummary(detailBuf, sizeof(detailBuf));
            if (PspSavedata::Save(pspBuf, pspLen, detailBuf) == PSP_SAVE_OK) {
                sDirty = false;
                return true;
            }
        }
        // Fall through to CWD atomic save as a safety net on error
    }
#endif

    char binPath[256], bakPath[256], tmpPath[256], datPath[256];
    BuildFilePaths(basePath, binPath, bakPath, tmpPath, datPath, sizeof(binPath));

    // 1. Write to temporary file
    uint8_t saveBuf[sizeof(SaveHeader) + sizeof(SavePayload)];
    size_t saveLen = SerializeToBuffer(saveBuf, sizeof(saveBuf));
    if (saveLen != sizeof(saveBuf)) return false;

    FILE* f = fopen(tmpPath, "wb");
    if (!f) return false;

    size_t w = fwrite(saveBuf, saveLen, 1, f);
    fflush(f);
    int err = fclose(f);
    if (w != 1 || err != 0) {
        remove(tmpPath);
        return false;
    }

    // 2. Validate written tmp file before modifying permanent saves
    SavePayload verifyPayload;
    if (!ReadSaveFile(tmpPath, &verifyPayload, NULL, NULL)) {
        remove(tmpPath);
        return false;
    }

    // 3. Rotate existing save.bin to save.bak (handle FAT32 overwrite limitation)
    bool rotatedToBak = false;
    FILE* checkBin = fopen(binPath, "rb");
    if (checkBin) {
        fclose(checkBin);
        remove(bakPath);
        if (rename(binPath, bakPath) == 0) {
            rotatedToBak = true;
        } else {
            remove(binPath);
        }
    }

    // 4. Commit tmp file to save.bin
    if (rename(tmpPath, binPath) != 0) {
        if (rotatedToBak) {
            rename(bakPath, binPath);
        }
        return false;
    }

    sDirty = false;
    return true;
}
