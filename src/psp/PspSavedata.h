#ifndef HCR_PSP_SAVEDATA_H
#define HCR_PSP_SAVEDATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __PSP__

enum PspSaveResult {
    PSP_SAVE_OK = 0,
    PSP_SAVE_NO_DATA,
    PSP_SAVE_ERROR
};

namespace PspSavedata {
    PspSaveResult Load(uint8_t* outBuf, size_t capacity, size_t* outSize);
    PspSaveResult Save(const uint8_t* data, size_t size, const char* detailText);
}

#endif // __PSP__

#endif // HCR_PSP_SAVEDATA_H
