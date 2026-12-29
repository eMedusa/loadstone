#pragma once

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#if __has_include(<dlfcn.h>)
#include <dlfcn.h>
#define LOADSTONE_HAS_DLFCN 1
#else
#define LOADSTONE_HAS_DLFCN 0
#endif

#include <orbis/libkernel.h>

// Resolve the title-pool allocator at runtime: importing it directly makes
// OpenOrbis FSELF packaging fail on SDKs that do not export the symbol.

static inline int loadstoneAllocateDirectMemory(
    int64_t searchStart, int64_t searchEnd, size_t length,
    size_t alignment, int memoryType, int64_t* physicalStart,
    bool* usedAppPool = nullptr, int* ordinaryResult = nullptr,
    void** appAllocatorSymbol = nullptr, int* appResultOut = nullptr)
{
    if (usedAppPool) *usedAppPool = false;
    if (appAllocatorSymbol) *appAllocatorSymbol = nullptr;
    if (appResultOut) *appResultOut = INT32_MIN;

    const int result = sceKernelAllocateDirectMemory(
        searchStart, searchEnd, length, alignment, memoryType, physicalStart);
    if (ordinaryResult) *ordinaryResult = result;
    if (result == 0) return result;

#if LOADSTONE_HAS_DLFCN
    using allocateForApp_t = int (*)(int64_t, int64_t, size_t, size_t, int, int64_t*);
    const allocateForApp_t allocateForApp = (allocateForApp_t)dlsym(
        RTLD_DEFAULT, "sceKernelAllocateDirectMemoryForApp");
    if (appAllocatorSymbol) *appAllocatorSymbol = (void*)allocateForApp;
    if (!allocateForApp) return result;

    const int appResult = allocateForApp(
        searchStart, searchEnd, length, alignment, memoryType, physicalStart);
    if (appResultOut) *appResultOut = appResult;
    if (appResult == 0 && usedAppPool) *usedAppPool = true;
    return appResult;
#else
    return result;
#endif
}

#include "HDE64.h"
#include "detour.hpp"
#include "definitions.hpp"
#include "utilities.hpp"
#include "compiler/gsc_compile.hpp"
