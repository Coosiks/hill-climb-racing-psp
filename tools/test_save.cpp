#include <cstdio>
#define TEST_CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s (%s:%d)\n", (msg), __FILE__, __LINE__); return 1; } } while (0)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "core/PlayerInfo.h"

static void CleanupTestFiles(const char* base) {
    char path[256];
    snprintf(path, sizeof(path), "%s.bin", base); remove(path);
    snprintf(path, sizeof(path), "%s.bak", base); remove(path);
    snprintf(path, sizeof(path), "%s.tmp", base); remove(path);
    snprintf(path, sizeof(path), "%s.dat", base); remove(path);
}

int main() {
    printf("=== RUNNING REGRESSION TEST: test_save (T-030) ===\n\n");

    // -------------------------------------------------------------
    // Sub-test 1: CRC32 IEEE 802.3 Standard Test Vector
    // -------------------------------------------------------------
    printf("[SUBTEST 1] CRC32 standard test vector verification...\n");
    const char* testVector = "123456789";
    uint32_t expectedCrc = 0xCBF43926u;
    uint32_t computedCrc = PlayerInfo::CalculateCRC32(testVector, strlen(testVector));
    printf("  Input: \"%s\" (len=%zu)\n", testVector, strlen(testVector));
    printf("  Expected CRC32: 0x%08X | Computed CRC32: 0x%08X\n", expectedCrc, computedCrc);
    TEST_CHECK(computedCrc == expectedCrc, "computedCrc == expectedCrc");
    printf("  -> SUBTEST 1 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 2: Strict Binary Alignment & Struct Size Assertion
    // -------------------------------------------------------------
    printf("[SUBTEST 2] MIPS Allegrex 4-byte natural alignment & struct sizes...\n");
    printf("  sizeof(SaveHeader):        %zu bytes (expected 16, mod 4 = %zu)\n",
           sizeof(SaveHeader), sizeof(SaveHeader) % 4);
    printf("  sizeof(SavedVehicleEntry): %zu bytes (expected 12, mod 4 = %zu)\n",
           sizeof(SavedVehicleEntry), sizeof(SavedVehicleEntry) % 4);
    printf("  sizeof(SavedStageEntry):   %zu bytes (expected 12, mod 4 = %zu)\n",
           sizeof(SavedStageEntry), sizeof(SavedStageEntry) % 4);
    printf("  sizeof(SavePayload):       %zu bytes (expected 1556, mod 4 = %zu)\n",
           sizeof(SavePayload), sizeof(SavePayload) % 4);

    TEST_CHECK(sizeof(SaveHeader) == 16, "sizeof(SaveHeader) == 16");
    TEST_CHECK(sizeof(SaveHeader) % 4 == 0, "sizeof(SaveHeader) % 4 == 0");
    TEST_CHECK(sizeof(SavedVehicleEntry) == 12, "sizeof(SavedVehicleEntry) == 12");
    TEST_CHECK(sizeof(SavedVehicleEntry) % 4 == 0, "sizeof(SavedVehicleEntry) % 4 == 0");
    TEST_CHECK(sizeof(SavedStageEntry) == 12, "sizeof(SavedStageEntry) == 12");
    TEST_CHECK(sizeof(SavedStageEntry) % 4 == 0, "sizeof(SavedStageEntry) % 4 == 0");
    TEST_CHECK(sizeof(SavePayload) == 1556, "sizeof(SavePayload) == 1556");
    TEST_CHECK(sizeof(SavePayload) % 4 == 0, "sizeof(SavePayload) % 4 == 0");

    // Verify critical field offsets
    TEST_CHECK(offsetof(SavePayload, coins) == 0, "offsetof(SavePayload, coins) == 0");
    TEST_CHECK(offsetof(SavePayload, selectedVehicleIdHash) == 8, "offsetof(SavePayload, selectedVehicleIdHash) == 8");
    TEST_CHECK(offsetof(SavePayload, selectedStageIdHash) == 12, "offsetof(SavePayload, selectedStageIdHash) == 12");
    TEST_CHECK(offsetof(SavePayload, vehicleCount) == 16, "offsetof(SavePayload, vehicleCount) == 16");
    TEST_CHECK(offsetof(SavePayload, stageCount) == 18, "offsetof(SavePayload, stageCount) == 18");
    TEST_CHECK(offsetof(SavePayload, vehicles) == 20, "offsetof(SavePayload, vehicles) == 20");
    TEST_CHECK(offsetof(SavePayload, stages) == 788, "offsetof(SavePayload, stages) == 788");

    TEST_CHECK(offsetof(SavedVehicleEntry, idHash) == 0, "offsetof(SavedVehicleEntry, idHash) == 0");
    TEST_CHECK(offsetof(SavedVehicleEntry, unlocked) == 4, "offsetof(SavedVehicleEntry, unlocked) == 4");
    TEST_CHECK(offsetof(SavedVehicleEntry, levelEngine) == 5, "offsetof(SavedVehicleEntry, levelEngine) == 5");
    TEST_CHECK(offsetof(SavedVehicleEntry, levelSuspension) == 6, "offsetof(SavedVehicleEntry, levelSuspension) == 6");
    TEST_CHECK(offsetof(SavedVehicleEntry, levelTires) == 7, "offsetof(SavedVehicleEntry, levelTires) == 7");
    TEST_CHECK(offsetof(SavedVehicleEntry, level4th) == 8, "offsetof(SavedVehicleEntry, level4th) == 8");
    TEST_CHECK(offsetof(SavedVehicleEntry, reserved) == 9, "offsetof(SavedVehicleEntry, reserved) == 9");

    TEST_CHECK(offsetof(SavedStageEntry, idHash) == 0, "offsetof(SavedStageEntry, idHash) == 0");
    TEST_CHECK(offsetof(SavedStageEntry, unlocked) == 4, "offsetof(SavedStageEntry, unlocked) == 4");
    TEST_CHECK(offsetof(SavedStageEntry, reserved) == 5, "offsetof(SavedStageEntry, reserved) == 5");
    TEST_CHECK(offsetof(SavedStageEntry, bestDistance) == 8, "offsetof(SavedStageEntry, bestDistance) == 8");
    printf("  -> SUBTEST 2 PASSED\n\n");

    const char* testBase = "test_save_sandbox";
    CleanupTestFiles(testBase);

    // -------------------------------------------------------------
    // Sub-test 3: Roundtrip Serialization / Deserialization
    // -------------------------------------------------------------
    printf("[SUBTEST 3] Roundtrip Serialization & Deserialization...\n");
    PlayerInfo::Reset();
    PlayerInfo::SetCoins(88442200);

    uint32_t jeepHash = PlayerInfo::HashId("jeep");
    uint32_t bikeHash = PlayerInfo::HashId("motobike");
    uint32_t monsterHash = PlayerInfo::HashId("monstertruck");

    PlayerInfo::UnlockVehicle(jeepHash);
    PlayerInfo::SetVehicleUpgrade(jeepHash, 0, 15); // Engine
    PlayerInfo::SetVehicleUpgrade(jeepHash, 1, 10); // Suspension
    PlayerInfo::SetVehicleUpgrade(jeepHash, 2, 8);  // Tires
    PlayerInfo::SetVehicleUpgrade(jeepHash, 3, 5);  // AWD/4th

    PlayerInfo::UnlockVehicle(bikeHash);
    PlayerInfo::SetVehicleUpgrade(bikeHash, 0, 20);
    PlayerInfo::SetVehicleUpgrade(bikeHash, 1, 12);

    PlayerInfo::UnlockVehicle(monsterHash);
    PlayerInfo::SetVehicleUpgrade(monsterHash, 2, 18);

    uint32_t desertHash = PlayerInfo::HashId("desert");
    uint32_t moonHash = PlayerInfo::HashId("moon");
    PlayerInfo::UnlockStage(desertHash);
    PlayerInfo::SetStageRecord(desertHash, 1420);
    PlayerInfo::UnlockStage(moonHash);
    PlayerInfo::SetStageRecord(moonHash, 3250);

    PlayerInfo::SetSelectedVehicleIdHash(bikeHash);
    PlayerInfo::SetSelectedStageIdHash(moonHash);

    bool saveOk = PlayerInfo::Save(testBase, true);
    TEST_CHECK(saveOk, "saveOk");
    printf("  Save written successfully to %s.bin\n", testBase);

    // Reset memory state completely
    PlayerInfo::Reset();
    TEST_CHECK(PlayerInfo::GetCoins() == 0, "PlayerInfo::GetCoins() == 0");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() != bikeHash, "PlayerInfo::GetSelectedVehicleIdHash() != bikeHash");

    // Reload from disk
    bool loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    printf("  Save loaded successfully from %s.bin\n", testBase);

    TEST_CHECK(PlayerInfo::GetCoins() == 88442200, "PlayerInfo::GetCoins() == 88442200");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == bikeHash, "PlayerInfo::GetSelectedVehicleIdHash() == bikeHash");
    TEST_CHECK(PlayerInfo::GetSelectedStageIdHash() == moonHash, "PlayerInfo::GetSelectedStageIdHash() == moonHash");

    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(jeepHash), "PlayerInfo::IsVehicleUnlocked(jeepHash)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(jeepHash, 0) == 15, "PlayerInfo::GetVehicleUpgrade(jeepHash, 0) == 15");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(jeepHash, 1) == 10, "PlayerInfo::GetVehicleUpgrade(jeepHash, 1) == 10");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(jeepHash, 2) == 8, "PlayerInfo::GetVehicleUpgrade(jeepHash, 2) == 8");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(jeepHash, 3) == 5, "PlayerInfo::GetVehicleUpgrade(jeepHash, 3) == 5");

    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(bikeHash), "PlayerInfo::IsVehicleUnlocked(bikeHash)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(bikeHash, 0) == 20, "PlayerInfo::GetVehicleUpgrade(bikeHash, 0) == 20");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(bikeHash, 1) == 12, "PlayerInfo::GetVehicleUpgrade(bikeHash, 1) == 12");

    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(monsterHash), "PlayerInfo::IsVehicleUnlocked(monsterHash)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(monsterHash, 2) == 18, "PlayerInfo::GetVehicleUpgrade(monsterHash, 2) == 18");

    TEST_CHECK(PlayerInfo::IsStageUnlocked(desertHash), "PlayerInfo::IsStageUnlocked(desertHash)");
    TEST_CHECK(PlayerInfo::GetStageRecord(desertHash) == 1420, "PlayerInfo::GetStageRecord(desertHash) == 1420");
    TEST_CHECK(PlayerInfo::IsStageUnlocked(moonHash), "PlayerInfo::IsStageUnlocked(moonHash)");
    TEST_CHECK(PlayerInfo::GetStageRecord(moonHash) == 3250, "PlayerInfo::GetStageRecord(moonHash) == 3250");
    printf("  -> SUBTEST 3 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 4: 1-Byte Corruption triggers .bak Automatic Recovery
    // -------------------------------------------------------------
    printf("[SUBTEST 4] 1-byte corruption recovery via backup file (.bak)...\n");
    // State 1: 100,000 coins
    PlayerInfo::SetCoins(100000);
    saveOk = PlayerInfo::Save(testBase, true);
    TEST_CHECK(saveOk, "saveOk");

    // State 2: 250,000 coins (this rotation moves state 1 into test_save_sandbox.bak)
    PlayerInfo::SetCoins(250000);
    saveOk = PlayerInfo::Save(testBase, true);
    TEST_CHECK(saveOk, "saveOk");
    TEST_CHECK(PlayerInfo::GetCoins() == 250000, "PlayerInfo::GetCoins() == 250000");

    // Verify .bak exists and has valid state 1
    char binPath[256], bakPath[256];
    snprintf(binPath, sizeof(binPath), "%s.bin", testBase);
    snprintf(bakPath, sizeof(bakPath), "%s.bak", testBase);

    FILE* bakF = fopen(bakPath, "rb");
    TEST_CHECK(bakF != NULL, "bakF != NULL");
    fclose(bakF);

    // Now corrupt 1 byte in primary .bin file payload
    FILE* binF = fopen(binPath, "r+b");
    TEST_CHECK(binF != NULL, "binF != NULL");
    fseek(binF, 24, SEEK_SET); // Corrupt byte at offset 24 (inside payload)
    int corruptByte = fgetc(binF) ^ 0xFF;
    fseek(binF, 24, SEEK_SET);
    fputc(corruptByte, binF);
    fclose(binF);
    printf("  Corrupted byte at offset 24 in %s\n", binPath);

    // Reset memory
    PlayerInfo::Reset();
    TEST_CHECK(PlayerInfo::GetCoins() == 0, "PlayerInfo::GetCoins() == 0");

    // Load should detect corrupted CRC, fallback to .bak, and recover State 1 (100,000 coins)
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    printf("  Recovered Coins: %lld (Expected 100000)\n", (long long)PlayerInfo::GetCoins());
    TEST_CHECK(PlayerInfo::GetCoins() == 100000, "PlayerInfo::GetCoins() == 100000");
    TEST_CHECK(PlayerInfo::IsDirty(), "PlayerInfo::IsDirty()"); // Must be marked dirty for re-saving
    printf("  -> SUBTEST 4 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 5: Content Preservation across idHash Reordering & Unknown IDs
    // -------------------------------------------------------------
    printf("[SUBTEST 5] Content preservation by FNV-1a idHash with unknown IDs...\n");
    PlayerInfo::Reset();

    // Create unknown ID entries (simulating future content or mods)
    uint32_t futureCarHash1 = PlayerInfo::HashId("future_hovercraft_2030");
    uint32_t futureCarHash2 = PlayerInfo::HashId("future_nuclear_semi");
    uint32_t futureStageHash = PlayerInfo::HashId("stage_mars_colony");

    PlayerInfo::UnlockVehicle(futureCarHash1);
    PlayerInfo::SetVehicleUpgrade(futureCarHash1, 0, 19);
    PlayerInfo::UnlockVehicle(futureCarHash2);
    PlayerInfo::SetVehicleUpgrade(futureCarHash2, 3, 14);
    PlayerInfo::UnlockStage(futureStageHash);
    PlayerInfo::SetStageRecord(futureStageHash, 5500);

    PlayerInfo::Save(testBase, true);

    // Reload
    PlayerInfo::Reset();
    PlayerInfo::Load(testBase);

    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(futureCarHash1), "PlayerInfo::IsVehicleUnlocked(futureCarHash1)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(futureCarHash1, 0) == 19, "PlayerInfo::GetVehicleUpgrade(futureCarHash1, 0) == 19");
    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(futureCarHash2), "PlayerInfo::IsVehicleUnlocked(futureCarHash2)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(futureCarHash2, 3) == 14, "PlayerInfo::GetVehicleUpgrade(futureCarHash2, 3) == 14");
    TEST_CHECK(PlayerInfo::IsStageUnlocked(futureStageHash), "PlayerInfo::IsStageUnlocked(futureStageHash)");
    TEST_CHECK(PlayerInfo::GetStageRecord(futureStageHash) == 5500, "PlayerInfo::GetStageRecord(futureStageHash) == 5500");
    printf("  Preserved unknown DLC vehicle and stage IDs across reload!\n");
    printf("  -> SUBTEST 5 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 6: Legacy Migration from 'HCR1' save.dat
    // -------------------------------------------------------------
    printf("[SUBTEST 6] Legacy save.dat ('HCR1') automatic migration...\n");
    CleanupTestFiles(testBase);

    // Create a mock legacy save.dat
    char datPath[256];
    snprintf(datPath, sizeof(datPath), "%s.dat", testBase);
    FILE* legacyFile = fopen(datPath, "wb");
    TEST_CHECK(legacyFile != NULL, "legacyFile != NULL");

    int legacyMagic = 0x48435231; // 'HCR1'
    int legacyCoins = 77123;
    int legacyEng = 12;
    int legacySusp = 8;
    int legacyTires = 14;
    int legacyAwd = 6;
    int legacyScores[4] = { 2450, 1890, 950, 4100 };

    fwrite(&legacyMagic, sizeof(int), 1, legacyFile);
    fwrite(&legacyCoins, sizeof(int), 1, legacyFile);
    fwrite(&legacyEng, sizeof(int), 1, legacyFile);
    fwrite(&legacySusp, sizeof(int), 1, legacyFile);
    fwrite(&legacyTires, sizeof(int), 1, legacyFile);
    fwrite(&legacyAwd, sizeof(int), 1, legacyFile);
    fwrite(legacyScores, sizeof(int), 4, legacyFile);
    fclose(legacyFile);
    printf("  Created mock legacy %s with 77123 coins and custom upgrades\n", datPath);

    // Ensure .bin and .bak do NOT exist
    remove(binPath);
    remove(bakPath);

    // Load should trigger migration!
    PlayerInfo::Reset();
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");

    // Verify migrated values in active memory and legacy static variables
    TEST_CHECK(PlayerInfo::GetCoins() == 77123, "PlayerInfo::GetCoins() == 77123");
    TEST_CHECK(PlayerInfo::Coins == 77123, "PlayerInfo::Coins == 77123");

    TEST_CHECK(PlayerInfo::EngineLevel == 12, "PlayerInfo::EngineLevel == 12");
    TEST_CHECK(PlayerInfo::SuspensionLevel == 8, "PlayerInfo::SuspensionLevel == 8");
    TEST_CHECK(PlayerInfo::TiresLevel == 14, "PlayerInfo::TiresLevel == 14");
    TEST_CHECK(PlayerInfo::AWDLevel == 6, "PlayerInfo::AWDLevel == 6");

    TEST_CHECK(PlayerInfo::HighScores[0] == 2450, "PlayerInfo::HighScores[0] == 2450");
    TEST_CHECK(PlayerInfo::HighScores[1] == 1890, "PlayerInfo::HighScores[1] == 1890");
    TEST_CHECK(PlayerInfo::HighScores[2] == 950, "PlayerInfo::HighScores[2] == 950");
    TEST_CHECK(PlayerInfo::HighScores[3] == 4100, "PlayerInfo::HighScores[3] == 4100");

    // Verify that the migration immediately converted and saved as 'HCRS' .bin
    FILE* newBin = fopen(binPath, "rb");
    TEST_CHECK(newBin != NULL, "newBin != NULL");
    fclose(newBin);

    // Remove legacy .dat and re-load from .bin to prove migration persistence
    remove(datPath);
    PlayerInfo::Reset();
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    TEST_CHECK(PlayerInfo::GetCoins() == 77123, "PlayerInfo::GetCoins() == 77123");
    TEST_CHECK(PlayerInfo::EngineLevel == 12, "PlayerInfo::EngineLevel == 12");
    TEST_CHECK(PlayerInfo::HighScores[3] == 4100, "PlayerInfo::HighScores[3] == 4100");

    printf("  Legacy migration verified and persisted into new 'HCRS' format!\n");
    printf("  -> SUBTEST 6 PASSED\n\n");

    // [SUBTEST 7] Unaligned Buffer Deserialization (MIPS Safety)
    printf("[SUBTEST 7] Unaligned Buffer Deserialization (MIPS Safety)...\n");
    struct SaveFile {
        SaveHeader header;
        SavePayload payload;
    };

    SaveFile sourceSave;
    memset(&sourceSave, 0, sizeof(sourceSave));
    memcpy(sourceSave.header.magic, "HCRS", 4);
    sourceSave.header.version = 1;
    sourceSave.header.payloadSize = sizeof(SavePayload);
    sourceSave.payload.coins = 987654321;
    sourceSave.payload.selectedVehicleIdHash = 0x12345678;
    sourceSave.payload.selectedStageIdHash = 0x87654321;
    sourceSave.payload.vehicleCount = 1;
    sourceSave.payload.vehicles[0].idHash = 0x12345678;
    sourceSave.payload.vehicles[0].unlocked = 1;
    sourceSave.payload.vehicles[0].levelEngine = 15;
    sourceSave.header.crc32 = PlayerInfo::CalculateCRC32(&sourceSave.payload, sizeof(SavePayload));

    alignas(4) uint8_t rawBuf[sizeof(SaveFile) + 4];
    uint8_t* unalignedPtr = rawBuf + 1; // +1 offset guarantees non-4-byte alignment
    TEST_CHECK(((uintptr_t)unalignedPtr % 4) != 0, "((uintptr_t)unalignedPtr % 4) != 0");

    // Copy valid serialized image to unaligned pointer
    memcpy(unalignedPtr, &sourceSave, sizeof(SaveFile));

    // Deserialization via memcpy into aligned stack structures (safe on MIPS Allegrex)
    SaveHeader destHeader;
    SavePayload destPayload;
    memcpy(&destHeader, unalignedPtr, sizeof(SaveHeader));
    memcpy(&destPayload, unalignedPtr + sizeof(SaveHeader), sizeof(SavePayload));

    TEST_CHECK(memcmp(destHeader.magic, "HCRS", 4) == 0, "memcmp(destHeader.magic, \"HCRS\", 4) == 0");
    TEST_CHECK(destHeader.version == 1, "destHeader.version == 1");
    TEST_CHECK(destHeader.payloadSize == sizeof(SavePayload), "destHeader.payloadSize == sizeof(SavePayload)");
    TEST_CHECK(destHeader.crc32 == sourceSave.header.crc32, "destHeader.crc32 == sourceSave.header.crc32");
    TEST_CHECK(PlayerInfo::CalculateCRC32(&destPayload, sizeof(SavePayload)) == destHeader.crc32, "PlayerInfo::CalculateCRC32(&destPayload, sizeof(SavePayload)) == destHeader.crc32");
    TEST_CHECK(destPayload.coins == 987654321, "destPayload.coins == 987654321");
    TEST_CHECK(destPayload.selectedVehicleIdHash == 0x12345678, "destPayload.selectedVehicleIdHash == 0x12345678");
    TEST_CHECK(destPayload.vehicles[0].levelEngine == 15, "destPayload.vehicles[0].levelEngine == 15");

    printf("  Unaligned buffer read (+1 byte offset) via memcpy verified bit-exact and safe!\n");
    printf("  -> SUBTEST 7 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 8: Migration of legacy 'fingerscrew' (0xDC088A10) -> 'screwfinger' (0xB61B2D9E)
    // -------------------------------------------------------------
    printf("[SUBTEST 8] Legacy vehicle ID hash migration: fingerscrew (0xDC088A10) -> screwfinger (0xB61B2D9E)...\n");
    CleanupTestFiles(testBase);

    const uint32_t OLD_HASH = 0xDC088A10u;
    const uint32_t NEW_HASH = 0xB61B2D9Eu;

    SaveFile legacyVehicleSave;
    memset(&legacyVehicleSave, 0, sizeof(legacyVehicleSave));
    memcpy(legacyVehicleSave.header.magic, "HCRS", 4);
    legacyVehicleSave.header.version = 1;
    legacyVehicleSave.header.payloadSize = sizeof(SavePayload);
    legacyVehicleSave.payload.coins = 550000;
    legacyVehicleSave.payload.selectedVehicleIdHash = OLD_HASH;
    legacyVehicleSave.payload.selectedStageIdHash = PlayerInfo::HashId("countryside");
    legacyVehicleSave.payload.vehicleCount = 1;
    legacyVehicleSave.payload.vehicles[0].idHash = OLD_HASH;
    legacyVehicleSave.payload.vehicles[0].unlocked = 1;
    legacyVehicleSave.payload.vehicles[0].levelEngine = 7;
    legacyVehicleSave.payload.vehicles[0].levelSuspension = 8;
    legacyVehicleSave.payload.vehicles[0].levelTires = 9;
    legacyVehicleSave.payload.vehicles[0].level4th = 10;
    legacyVehicleSave.header.crc32 = PlayerInfo::CalculateCRC32(&legacyVehicleSave.payload, sizeof(SavePayload));

    FILE* sf = fopen(binPath, "wb");
    TEST_CHECK(sf != NULL, "sf != NULL");
    TEST_CHECK(fwrite(&legacyVehicleSave.header, sizeof(SaveHeader), 1, sf) == 1, "fwrite(&legacyVehicleSave.header, sizeof(SaveHeader), 1, sf) == 1");
    TEST_CHECK(fwrite(&legacyVehicleSave.payload, sizeof(SavePayload), 1, sf) == 1, "fwrite(&legacyVehicleSave.payload, sizeof(SavePayload), 1, sf) == 1");
    fclose(sf);

    // Load must migrate OLD_HASH to NEW_HASH
    PlayerInfo::Reset();
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == NEW_HASH, "PlayerInfo::GetSelectedVehicleIdHash() == NEW_HASH");
    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(NEW_HASH), "PlayerInfo::IsVehicleUnlocked(NEW_HASH)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 7, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 7");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 1) == 8, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 1) == 8");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 2) == 9, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 2) == 9");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 3) == 10, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 3) == 10");
    TEST_CHECK(PlayerInfo::IsDirty(), "PlayerInfo::IsDirty()");

    // Save and reload to ensure persisted migration
    PlayerInfo::Save(testBase);
    PlayerInfo::Reset();
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == NEW_HASH, "PlayerInfo::GetSelectedVehicleIdHash() == NEW_HASH");
    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(NEW_HASH), "PlayerInfo::IsVehicleUnlocked(NEW_HASH)");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 7, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 7");

    printf("  [8A] Single old hash: fingerscrew (0xDC088A10) successfully migrated to screwfinger (0xB61B2D9E) and persisted!\n");

    // Case 8B: Save contains BOTH old (0xDC088A10) and canonical (0xB61B2D9E) hashes -> deduplicate & merge
    printf("  [8B] Deduplication: Save with BOTH hashes merges max levels and decrements vehicleCount...\n");
    CleanupTestFiles(testBase);

    SaveFile dualVehicleSave;
    memset(&dualVehicleSave, 0, sizeof(dualVehicleSave));
    memcpy(dualVehicleSave.header.magic, "HCRS", 4);
    dualVehicleSave.header.version = 1;
    dualVehicleSave.header.payloadSize = sizeof(SavePayload);
    dualVehicleSave.payload.coins = 600000;
    dualVehicleSave.payload.selectedVehicleIdHash = OLD_HASH;
    dualVehicleSave.payload.selectedStageIdHash = PlayerInfo::HashId("countryside");
    dualVehicleSave.payload.vehicleCount = 2;

    // Slot 0: Old hash with some higher levels
    dualVehicleSave.payload.vehicles[0].idHash = OLD_HASH;
    dualVehicleSave.payload.vehicles[0].unlocked = 0;
    dualVehicleSave.payload.vehicles[0].levelEngine = 5;
    dualVehicleSave.payload.vehicles[0].levelSuspension = 14; // higher
    dualVehicleSave.payload.vehicles[0].levelTires = 3;
    dualVehicleSave.payload.vehicles[0].level4th = 12; // higher

    // Slot 1: Canonical hash with other higher levels & unlocked
    dualVehicleSave.payload.vehicles[1].idHash = NEW_HASH;
    dualVehicleSave.payload.vehicles[1].unlocked = 1; // unlocked
    dualVehicleSave.payload.vehicles[1].levelEngine = 11; // higher
    dualVehicleSave.payload.vehicles[1].levelSuspension = 6;
    dualVehicleSave.payload.vehicles[1].levelTires = 9; // higher
    dualVehicleSave.payload.vehicles[1].level4th = 4;

    dualVehicleSave.header.crc32 = PlayerInfo::CalculateCRC32(&dualVehicleSave.payload, sizeof(SavePayload));

    sf = fopen(binPath, "wb");
    TEST_CHECK(sf != NULL, "sf != NULL");
    TEST_CHECK(fwrite(&dualVehicleSave.header, sizeof(SaveHeader), 1, sf) == 1, "fwrite(&dualVehicleSave.header, sizeof(SaveHeader), 1, sf) == 1");
    TEST_CHECK(fwrite(&dualVehicleSave.payload, sizeof(SavePayload), 1, sf) == 1, "fwrite(&dualVehicleSave.payload, sizeof(SavePayload), 1, sf) == 1");
    fclose(sf);

    // Load must merge slot 0 into slot 1, delete duplicate slot, and decrement vehicleCount to 1
    PlayerInfo::Reset();
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == NEW_HASH, "PlayerInfo::GetSelectedVehicleIdHash() == NEW_HASH");
    TEST_CHECK(PlayerInfo::GetPayload().vehicleCount == 1, "PlayerInfo::GetPayload().vehicleCount == 1");
    TEST_CHECK(PlayerInfo::GetVehicleEntry(OLD_HASH) == NULL, "PlayerInfo::GetVehicleEntry(OLD_HASH) == NULL");
    TEST_CHECK(PlayerInfo::GetVehicleEntry(NEW_HASH) != NULL, "PlayerInfo::GetVehicleEntry(NEW_HASH) != NULL");
    TEST_CHECK(PlayerInfo::IsVehicleUnlocked(NEW_HASH) == true, "PlayerInfo::IsVehicleUnlocked(NEW_HASH) == true");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 11, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 11"); // max(5, 11)
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 1) == 14, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 1) == 14"); // max(14, 6)
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 2) == 9, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 2) == 9");  // max(3, 9)
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 3) == 12, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 3) == 12"); // max(12, 4)
    TEST_CHECK(PlayerInfo::IsDirty(), "PlayerInfo::IsDirty()");

    // Save and reload to verify persisted deduplication
    PlayerInfo::Save(testBase);
    PlayerInfo::Reset();
    loadOk = PlayerInfo::Load(testBase);
    TEST_CHECK(loadOk, "loadOk");
    TEST_CHECK(PlayerInfo::GetPayload().vehicleCount == 1, "PlayerInfo::GetPayload().vehicleCount == 1");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 11, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 0) == 11");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 1) == 14, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 1) == 14");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 2) == 9, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 2) == 9");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(NEW_HASH, 3) == 12, "PlayerInfo::GetVehicleUpgrade(NEW_HASH, 3) == 12");

    printf("  Dual hash deduplication verified: vehicleCount decremented to 1, max levels and unlock merged!\n");
    printf("  -> SUBTEST 8 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 9: H13 Stage Tag Array & Desync Guard Verification
    // -------------------------------------------------------------
    printf("[SUBTEST 9] H13 Stage tag array & desync guard verification...\n");
    for (int i = 0; i < STAGE_COUNT; ++i) {
        const char* tag = PlayerInfo::StageTagAt(i);
        TEST_CHECK(tag != NULL, "tag != NULL");
        TEST_CHECK(strlen(tag) > 0, "strlen(tag) > 0");
        TEST_CHECK(PlayerInfo::HashId(tag) != 0, "PlayerInfo::HashId(tag) != 0");
        printf("  Stage [%2d]: tag=\"%s\", hash=0x%08X\n", i, tag, PlayerInfo::HashId(tag));
    }
    // Out-of-bounds guards
    TEST_CHECK(PlayerInfo::StageTagAt(-1) == NULL, "PlayerInfo::StageTagAt(-1) == NULL");
    TEST_CHECK(PlayerInfo::StageTagAt(STAGE_COUNT) == NULL, "PlayerInfo::StageTagAt(STAGE_COUNT) == NULL");
    TEST_CHECK(PlayerInfo::StageTagAt(STAGE_COUNT + 10) == NULL, "PlayerInfo::StageTagAt(STAGE_COUNT + 10) == NULL");
    printf("  Out-of-bounds queries verified (returned NULL)\n");
    printf("  -> SUBTEST 9 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 10: Buffer Serialization / Deserialization & Corruption Rejection
    // -------------------------------------------------------------
    printf("[SUBTEST 10] SerializeToBuffer / DeserializeFromBuffer & 1-bit flip rejection...\n");
    PlayerInfo::Reset();
    PlayerInfo::SetCoins(9876543210LL);
    uint32_t rallyStage = PlayerInfo::HashId("arctic");
    uint32_t busVeh     = PlayerInfo::HashId("touristbus");
    PlayerInfo::UnlockStage(rallyStage);
    PlayerInfo::SetStageRecord(rallyStage, 2345);
    PlayerInfo::UnlockVehicle(busVeh);
    PlayerInfo::SetVehicleUpgrade(busVeh, 0, 17);
    PlayerInfo::SetVehicleUpgrade(busVeh, 3, 19);
    PlayerInfo::SetSelectedStageIdHash(rallyStage);
    PlayerInfo::SetSelectedVehicleIdHash(busVeh);

    const size_t expectedTotalSize = sizeof(SaveHeader) + sizeof(SavePayload);
    TEST_CHECK(expectedTotalSize == 1572, "expectedTotalSize == 1572");

    uint8_t smallBuf[1571];
    TEST_CHECK(PlayerInfo::SerializeToBuffer(NULL, 2048) == 0, "SerializeToBuffer(NULL) must return 0");
    TEST_CHECK(PlayerInfo::SerializeToBuffer(smallBuf, sizeof(smallBuf)) == 0, "SerializeToBuffer(1571) must return 0");

    uint8_t serBuf[2048];
    memset(serBuf, 0xAA, sizeof(serBuf));
    size_t serLen = PlayerInfo::SerializeToBuffer(serBuf, sizeof(serBuf));
    TEST_CHECK(serLen == 1572, "SerializeToBuffer must return exactly 1572 bytes");

    // Corrupt 1 bit in payload and ensure DeserializeFromBuffer rejects it
    serBuf[sizeof(SaveHeader) + 12] ^= 0x01;
    PlayerInfo::Reset();
    TEST_CHECK(!PlayerInfo::DeserializeFromBuffer(serBuf, serLen), "DeserializeFromBuffer must reject 1-bit flip");
    TEST_CHECK(PlayerInfo::GetCoins() == 0, "State must remain unchanged after failed DeserializeFromBuffer");

    // Restore bit and verify roundtrip
    serBuf[sizeof(SaveHeader) + 12] ^= 0x01;
    TEST_CHECK(PlayerInfo::DeserializeFromBuffer(serBuf, serLen), "DeserializeFromBuffer must succeed on valid buffer");
    TEST_CHECK(PlayerInfo::GetCoins() == 9876543210LL, "Coins roundtrip via buffer");
    TEST_CHECK(PlayerInfo::GetSelectedStageIdHash() == rallyStage, "Selected stage roundtrip via buffer");
    TEST_CHECK(PlayerInfo::GetSelectedVehicleIdHash() == busVeh, "Selected vehicle roundtrip via buffer");
    TEST_CHECK(PlayerInfo::IsStageUnlocked(rallyStage), "Stage unlocked roundtrip via buffer");
    TEST_CHECK(PlayerInfo::GetStageRecord(rallyStage) == 2345, "Stage record roundtrip via buffer");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(busVeh, 0) == 17, "Vehicle engine level roundtrip via buffer");
    TEST_CHECK(PlayerInfo::GetVehicleUpgrade(busVeh, 3) == 19, "Vehicle 4th level roundtrip via buffer");
    TEST_CHECK(!PlayerInfo::DeserializeFromBuffer(serBuf, serLen - 1), "DeserializeFromBuffer must reject truncated buffer");
    printf("  -> SUBTEST 10 PASSED\n\n");

    // -------------------------------------------------------------
    // Sub-test 11: FormatSaveSummary & Truncation Safety
    // -------------------------------------------------------------
    printf("[SUBTEST 11] FormatSaveSummary output & truncation safety...\n");
    char summary[128];
    PlayerInfo::FormatSaveSummary(summary, sizeof(summary));
    printf("  Summary: \"%s\"\n", summary);
    TEST_CHECK(strstr(summary, "Coins: 9876543210") != NULL, "Summary must contain coin count");
    TEST_CHECK(strstr(summary, "Stages: 2") != NULL, "Summary must contain unlocked stage count");
    TEST_CHECK(strstr(summary, "Cars: 2") != NULL, "Summary must contain unlocked car count");
    TEST_CHECK(strlen(summary) <= 127, "Summary length must be <= 127");

    char tiny[12];
    memset(tiny, 'X', sizeof(tiny));
    PlayerInfo::FormatSaveSummary(tiny, sizeof(tiny));
    TEST_CHECK(tiny[sizeof(tiny) - 1] == '\0', "FormatSaveSummary must NUL-terminate tiny buffer");
    TEST_CHECK(strlen(tiny) == sizeof(tiny) - 1, "FormatSaveSummary must fill up to capacity - 1");
    PlayerInfo::FormatSaveSummary(tiny, 0); // Must not crash
    PlayerInfo::FormatSaveSummary(NULL, 64); // Must not crash
    printf("  -> SUBTEST 11 PASSED\n\n");

    // Cleanup
    CleanupTestFiles(testBase);

    printf("===================================================\n");
    printf("ALL 11 SUB-TESTS OF test_save PASSED SUCCESSFULLY!\n");
    printf("===================================================\n");
    return 0;
}

