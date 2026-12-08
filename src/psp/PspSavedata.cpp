#include "PspSavedata.h"

#ifdef __PSP__

#include <stdio.h>
#include <string.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspiofilemgr.h>
#include <psputils.h>
#include <psputility.h>
#include <psputility_savedata.h>
#include <psputility_sysparam.h>

#include "SavedataIcon.h"

#ifndef PSP_SYSTEMPARAM_ID_INT_BUTTON_ACCEPT
#define PSP_SYSTEMPARAM_ID_INT_BUTTON_ACCEPT PSP_SYSTEMPARAM_ID_INT_UNKNOWN
#endif

static SceUtilitySavedataParam sParams __attribute__((aligned(64)));
static uint8_t sTransferBuf[2048] __attribute__((aligned(64)));
static uint8_t sIcon0Buf[65536] __attribute__((aligned(64)));
static uint32_t sIcon0Size = 0;
static bool sIcon0Loaded = false;

static const uint32_t kErrSavedataLoadNoData = 0x80110307u;

static inline uint32_t ReadLE32(const uint8_t* p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void SetFallbackIcon0() {
    if (kSavedataIcon0PngSize <= sizeof(sIcon0Buf)) {
        memcpy(sIcon0Buf, kSavedataIcon0Png, kSavedataIcon0PngSize);
        sIcon0Size = kSavedataIcon0PngSize;
    } else {
        sIcon0Size = 0;
    }
}

static void LoadIconFromEboot() {
    sIcon0Loaded = true;
    SetFallbackIcon0();

    SceUID fd = sceIoOpen("EBOOT.PBP", PSP_O_RDONLY, 0);
    if (fd < 0) {
        return;
    }

    uint8_t hdr[40];
    int hdrRead = sceIoRead(fd, hdr, sizeof(hdr));
    if (hdrRead == (int)sizeof(hdr) &&
        hdr[0] == 0x00 && hdr[1] == 'P' && hdr[2] == 'B' && hdr[3] == 'P') {
        uint32_t iconOff = ReadLE32(hdr + 12); // offsets[1]: ICON0.PNG
        uint32_t nextOff = ReadLE32(hdr + 16); // offsets[2]: ICON1.PMF
        uint32_t size = (nextOff > iconOff) ? (nextOff - iconOff) : 0;

        if (size >= 8 && size <= sizeof(sIcon0Buf)) {
            if (sceIoLseek(fd, (SceOff)iconOff, PSP_SEEK_SET) == (SceOff)iconOff) {
                uint32_t totalRead = 0;
                bool readOk = true;
                while (totalRead < size) {
                    int n = sceIoRead(fd, sIcon0Buf + totalRead, size - totalRead);
                    if (n <= 0) {
                        readOk = false;
                        break;
                    }
                    totalRead += (uint32_t)n;
                }

                static const uint8_t kPngSig[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
                if (readOk && totalRead == size && memcmp(sIcon0Buf, kPngSig, 8) == 0) {
                    sIcon0Size = size;
                } else {
                    SetFallbackIcon0();
                }
            }
        }
    }

    sceIoClose(fd);
}

static void InitCommonParams() {
    memset(&sParams, 0, sizeof(sParams));
    sParams.base.size = sizeof(SceUtilitySavedataParam);

    int lang = PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &lang) != PSP_SYSTEMPARAM_RETVAL_OK) {
        lang = PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;
    }
    sParams.base.language = lang;

    int buttonSwap = PSP_UTILITY_ACCEPT_CROSS;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_ACCEPT, &buttonSwap) != PSP_SYSTEMPARAM_RETVAL_OK) {
        buttonSwap = PSP_UTILITY_ACCEPT_CROSS;
    }
    sParams.base.buttonSwap = (buttonSwap == PSP_UTILITY_ACCEPT_CIRCLE)
                                  ? PSP_UTILITY_ACCEPT_CIRCLE
                                  : PSP_UTILITY_ACCEPT_CROSS;

    sParams.base.graphicsThread = 0x11;
    sParams.base.accessThread   = 0x13;
    sParams.base.fontThread     = 0x12;
    sParams.base.soundThread    = 0x10;

    sParams.bind = 0;
#if defined(_PSP_FW_VERSION) && _PSP_FW_VERSION >= 200
    sParams.secureVersion = 1; // Unencrypted savedata without key (required for structSize == 1536)
#endif
    strncpy(sParams.gameName, "HCRPSP000", sizeof(sParams.gameName) - 1);
    strncpy(sParams.saveName, "DATA00", sizeof(sParams.saveName) - 1);
    strncpy(sParams.fileName, "SAVE.BIN", sizeof(sParams.fileName) - 1);
}

static bool RunSavedataUtility() {
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceGuSync(0, 0);
    sceKernelDcacheWritebackAll();

    int initRes = sceUtilitySavedataInitStart(&sParams);
    if (initRes < 0) {
        return false;
    }

    const int kMaxVblanks = 600;
    int iter = 0;
    bool done = false;

    while (!done && iter < kMaxVblanks) {
        int status = sceUtilitySavedataGetStatus();
        switch (status) {
            case PSP_UTILITY_DIALOG_VISIBLE:
                sceUtilitySavedataUpdate(1);
                break;
            case PSP_UTILITY_DIALOG_QUIT:
                sceUtilitySavedataShutdownStart();
                break;
            case PSP_UTILITY_DIALOG_NONE:
                done = true;
                break;
            case PSP_UTILITY_DIALOG_INIT:
            case PSP_UTILITY_DIALOG_FINISHED:
            default:
                break;
        }
        if (!done) {
            sceDisplayWaitVblankStart();
            iter++;
        }
    }

    if (!done) {
        sceUtilitySavedataShutdownStart();
        return false;
    }

    sceKernelDcacheWritebackInvalidateAll();
    return true;
}

namespace PspSavedata {

PspSaveResult Load(uint8_t* outBuf, size_t capacity, size_t* outSize) {
    if (outSize) *outSize = 0;
    if (!outBuf || capacity == 0) return PSP_SAVE_ERROR;

    InitCommonParams();
    sParams.mode        = PSP_UTILITY_SAVEDATA_AUTOLOAD;
    sParams.focus       = PSP_UTILITY_SAVEDATA_FOCUS_LATEST;
    sParams.dataBuf     = sTransferBuf;
    sParams.dataBufSize = sizeof(sTransferBuf);

    if (!RunSavedataUtility()) {
        return PSP_SAVE_ERROR;
    }

    if ((uint32_t)sParams.base.result == kErrSavedataLoadNoData) {
        return PSP_SAVE_NO_DATA;
    }
    if (sParams.base.result != 0) {
        return PSP_SAVE_ERROR;
    }
    if (sParams.dataSize == 0 || sParams.dataSize > sizeof(sTransferBuf) || (size_t)sParams.dataSize > capacity) {
        return PSP_SAVE_ERROR;
    }

    memcpy(outBuf, sTransferBuf, (size_t)sParams.dataSize);
    if (outSize) *outSize = (size_t)sParams.dataSize;
    return PSP_SAVE_OK;
}

PspSaveResult Save(const uint8_t* data, size_t size, const char* detailText) {
    if (!data || size == 0 || size > sizeof(sTransferBuf)) {
        return PSP_SAVE_ERROR;
    }

    if (!sIcon0Loaded) {
        LoadIconFromEboot();
    }

    memcpy(sTransferBuf, data, size);

    InitCommonParams();
    sParams.mode        = PSP_UTILITY_SAVEDATA_AUTOSAVE;
    sParams.focus       = PSP_UTILITY_SAVEDATA_FOCUS_FIRSTLIST;
    sParams.overwrite   = 1;
    sParams.dataBuf     = sTransferBuf;
    sParams.dataBufSize = sizeof(sTransferBuf);
    sParams.dataSize    = (SceSize)size;

    snprintf(sParams.sfoParam.title, sizeof(sParams.sfoParam.title), "%s", "Hill Climb Racing");
    snprintf(sParams.sfoParam.savedataTitle, sizeof(sParams.sfoParam.savedataTitle), "%s", "Player Progress");
    if (detailText && detailText[0] != '\0') {
        snprintf(sParams.sfoParam.detail, sizeof(sParams.sfoParam.detail), "%s", detailText);
    } else {
        sParams.sfoParam.detail[0] = '\0';
    }
    sParams.sfoParam.parentalLevel = 0;

    if (sIcon0Size > 0) {
        sParams.icon0FileData.buf     = sIcon0Buf;
        sParams.icon0FileData.bufSize = sIcon0Size;
        sParams.icon0FileData.size    = sIcon0Size;
    }

    if (!RunSavedataUtility()) {
        return PSP_SAVE_ERROR;
    }
    if (sParams.base.result != 0) {
        return PSP_SAVE_ERROR;
    }
    return PSP_SAVE_OK;
}

} // namespace PspSavedata

#endif // __PSP__
