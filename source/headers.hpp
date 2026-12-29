#pragma once

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#include <orbis/libkernel.h>

// A nexHEN PRX runs inside the title and may not own a direct-memory pool.
// Fall back to the running application's pool when the ordinary allocator
// rejects the request. Keep the import weak for SDKs that do not export it.
extern "C" int sceKernelAllocateDirectMemoryForApp(
    int64_t searchStart, int64_t searchEnd, size_t length,
    size_t alignment, int memoryType, int64_t* physicalStart)
    __attribute__((weak));

static inline int loadstoneAllocateDirectMemory(
    int64_t searchStart, int64_t searchEnd, size_t length,
    size_t alignment, int memoryType, int64_t* physicalStart,
    bool* usedAppPool = nullptr)
{
    if (usedAppPool)
        *usedAppPool = false;

    int result = sceKernelAllocateDirectMemory(
        searchStart, searchEnd, length, alignment, memoryType, physicalStart);
    if (result == 0 || !sceKernelAllocateDirectMemoryForApp)
        return result;

    const int appResult = sceKernelAllocateDirectMemoryForApp(
        searchStart, searchEnd, length, alignment, memoryType, physicalStart);
    if (appResult == 0 && usedAppPool)
        *usedAppPool = true;
    return appResult;
}

#include "HDE64.h"
#include "detour.hpp"
#include "definitions.hpp"
#include "utilities.hpp"
#include "compiler/gsc_compile.hpp"
