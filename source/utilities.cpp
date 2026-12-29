#include "headers.hpp"

const gameInfo* g_game = nullptr;

uint64_t getBaseAddress()
{
    static uint64_t cached = 0;
    if (cached)
        return cached;

    // nexHEN's process-info implementation uses this same main-module segment
    // as the executable base on both Orbis and Prospero.
    OrbisKernelModuleInfo info = {};
    info.size = sizeof(info);

    if (sceKernelGetModuleInfo(0, &info) < 0)
        return 0;

    const uintptr_t base = (uintptr_t)info.segmentInfo[0].address;
    if (!quickPtr(base))
        return 0;

    cached = base;
    return cached;
}

uintptr_t readableEnd(uintptr_t addr, size_t need)
{
    if (addr < 0x10000 || addr >= 0x0000800000000000ULL)
        return 0;
    if (addr + need < addr)
        return 0;

    uintptr_t end = 0;
    uintptr_t probe = addr;

    for (int hop = 0; hop < 8; ++hop)
    {
        void* regionStart = nullptr;
        void* regionEnd = nullptr;
        int protection = 0;

        if (sceKernelQueryMemoryProtection((void*)probe, &regionStart, &regionEnd, &protection) != 0)
            break;

        if ((protection & 1) == 0)
            break;

        const uintptr_t s = (uintptr_t)regionStart;
        const uintptr_t e = (uintptr_t)regionEnd;

        if (e <= s)
            break;
        if (probe < s || probe >= e)
            break;
        if (end && s > end)
            break;

        end = e;
        probe = e;

        if (end >= addr + need)
            break;
    }

    return end;
}

bool hasValidOffset(uint64_t address)
{
    return address && address != 0xDEADBEEF && quickPtr((uintptr_t)address);
}

bool quickPtr(uintptr_t p)
{
    return p >= 0x10000 && p < 0x0000800000000000ULL;
}

bool safeStrStr(uintptr_t addr, const char* target, size_t maxScan)
{
    if (!quickPtr(addr) || !target)
        return false;

    const size_t tlen = strlen(target);
    if (tlen == 0 || tlen > maxScan)
        return false;

    uintptr_t end = readableEnd(addr, maxScan);
    if (!end || end <= addr)
        return false;

    size_t avail = (size_t)(end - addr);
    if (avail > maxScan) avail = maxScan;
    if (avail < tlen) return false;

    const char* p = (const char*)addr;

    for (size_t i = 0; i + tlen <= avail; i++)
    {
        if (p[i] == '\0')
            return false;

        size_t j = 0;
        while (j < tlen && p[i + j] == target[j])
            j++;

        if (j == tlen)
            return true;
    }

    return false;
}

char* readWholeFile(const char* path, size_t* outSize, size_t maxSize)
{
    int fd = sceKernelOpen(path, 0, 0);
    if (fd < 0)
        return nullptr;

    OrbisKernelStat st;
    if (sceKernelFstat(fd, &st) < 0 || st.st_size < 0 || (uint64_t)st.st_size > maxSize)
    {
        sceKernelClose(fd);
        return nullptr;
    }

    const size_t size = (size_t)st.st_size;

    char* data = (char*)malloc(size + 1);
    if (!data)
    {
        sceKernelClose(fd);
        return nullptr;
    }

    size_t got = 0;
    while (got < size)
    {
        ssize_t r = sceKernelRead(fd, data + got, size - got);
        if (r <= 0)
            break;
        got += (size_t)r;
    }

    sceKernelClose(fd);

    if (got != size)
    {
        free(data);
        return nullptr;
    }

    data[size] = '\0';
    *outSize = size;
    return data;
}

uint32_t adler32(const uint8_t* data, size_t len)
{
    uint32_t a = 1;
    uint32_t b = 0;

    while (len)
    {
        size_t chunk = len < 5552 ? len : 5552;
        len -= chunk;

        while (chunk--)
        {
            a += *data++;
            b += a;
        }

        a %= 65521;
        b %= 65521;
    }

    return (b << 16) | a;
}

size_t zlibStoredSize(size_t len)
{
    const size_t blocks = len ? (len + 0xFFFE) / 0xFFFF : 1;
    return 2 + blocks * 5 + len + 4;
}

size_t zlibStore(uint8_t* out, const uint8_t* data, size_t len)
{
    const uint32_t adler = adler32(data, len);
    uint8_t* o = out;

    *o++ = 0x78;
    *o++ = 0x01;

    do
    {
        const size_t chunk = len < 0xFFFF ? len : 0xFFFF;
        len -= chunk;

        *o++ = len ? 0x00 : 0x01;
        *o++ = (uint8_t)chunk;
        *o++ = (uint8_t)(chunk >> 8);
        *o++ = (uint8_t)~chunk;
        *o++ = (uint8_t)(~chunk >> 8);

        memcpy(o, data, chunk);
        o += chunk;
        data += chunk;
    } while (len);

    *o++ = (uint8_t)(adler >> 24);
    *o++ = (uint8_t)(adler >> 16);
    *o++ = (uint8_t)(adler >> 8);
    *o++ = (uint8_t)adler;

    return (size_t)(o - out);
}

void dbgPrint(const char* fmt, ...)
{
#ifdef _DEBUG
    char body[1024];
    va_list va;
    va_start(va, fmt);
    vsnprintf(body, sizeof(body), fmt, va);
    va_end(va);

    char msg[1088];
    int len = snprintf(msg, sizeof(msg), "[Loadstone] %s\n", body);
    if (len < 0)
        return;
    if (len >= (int)sizeof(msg))
        len = (int)sizeof(msg) - 1;

    int fd = sceKernelOpen("/data/Loadstone/log.txt", 0x0001 | 0x0200 | 0x0008, 0777);
    if (fd < 0)
        return;

    int written = 0;
    while (written < len)
    {
        int r = sceKernelWrite(fd, msg + written, len - written);
        if (r <= 0)
            break;
        written += r;
    }

    sceKernelClose(fd);
#endif
}

static bool matches(const gameInfo& entry)
{
    const uintptr_t address = rebaseAddress(entry.detect);
    return hasValidOffset(address) && safeStrStr(address, entry.detectText);
}

// A mode marker alone is not enough: all three BO2 mode entries currently use
// the same text token. Require the corresponding DB function offset to land in
// a readable + executable mapping before accepting that candidate.
static bool executableFunctionCandidate(const gameInfo& entry)
{
    const uintptr_t address = rebaseAddress(entry.DB_FindXAssetHeader);
    void* regionStart = nullptr;
    void* regionEnd = nullptr;
    int protection = 0;

    if (!quickPtr(address) ||
        sceKernelQueryMemoryProtection((void*)address, &regionStart, &regionEnd, &protection) != 0)
        return false;

    return regionStart && regionEnd &&
        address >= (uintptr_t)regionStart && address + 16 <= (uintptr_t)regionEnd &&
        (protection & 1) != 0 && (protection & 4) != 0;
}

// Black Ops II names its executables after the mode: codmp.elf is multiplayer, codzm.elf is zombies.
// Use the OpenOrbis libkernel declaration directly; loading libkernel.sprx and resolving its own
// export dynamically is unnecessary and can fail in a title plugin.
static game gameByProgramName()
{
    OrbisKernelModuleInfo info = {};
    info.size = sizeof(info);

    if (sceKernelGetModuleInfo(0, &info) < 0)
        return NONE;

    dbgPrint("Program: %s", info.name);

    if (strstr(info.name, "codmp"))
        return T6_MP;
    if (strstr(info.name, "codzm"))
        return T6_ZM;

    return NONE;
}

void detectAndNotifyGame()
{
    g_game = nullptr;
    const game named = gameByProgramName();

    // BO2's PS5 package reports its main module as eboot.bin, not codmp.elf
    // or codzm.elf. In that case, evaluate every mode candidate instead of
    // accepting the first shared "ui_multiplayer" marker in gameTable.
    if (named == T6_MP || named == T6_ZM) {
        for (const gameInfo& entry : gameTable) {
            if (entry.id != named)
                continue;

            const bool marker = matches(entry);
            const bool function = executableFunctionCandidate(entry);
            dbgPrint("[Detect] %s named-mode checks: marker=%d DB executable=%d",
                entry.label, marker, function);
            // codmp.elf and codzm.elf are mode-specific main-module names.
            // On PS5 the generic ui_multiplayer marker can be absent or not
            // readable at plugin startup, so it is supporting evidence only
            // when the executable name has already identified the mode.
            if (function)
                g_game = &entry;
            break;
        }
    }
    else if (named == NONE) {
        const gameInfo* t6Candidate = nullptr;
        int t6Matches = 0;

        for (const gameInfo& entry : gameTable) {
            if (entry.id != T6_SP && entry.id != T6_ZM && entry.id != T6_MP)
                continue;

            const bool marker = matches(entry);
            const bool function = executableFunctionCandidate(entry);
            dbgPrint("[Detect] %s evidence: marker=%d DB executable=%d",
                entry.label, marker, function);

            if (marker && function) {
                t6Candidate = &entry;
                ++t6Matches;
            }
        }

        if (t6Matches == 1)
            g_game = t6Candidate;
        else if (t6Matches > 1)
            dbgPrint("[Detect] BO2 mode ambiguous: %d candidates passed; refusing hooks", t6Matches);
    }

    // Keep the existing named-title detection for non-BO2 games. T6 modes are
    // excluded here so a generic marker can never silently select the first one.
    if (!g_game && named == NONE) {
        for (const gameInfo& entry : gameTable) {
            if (entry.id == T6_SP || entry.id == T6_ZM || entry.id == T6_MP)
                continue;
            if (matches(entry)) {
                g_game = &entry;
                break;
            }
        }
    }

    if (!g_game)
    {
        dbgPrint("Unsupported or ambiguous title/mode detected; hooks disabled");
        return;
    }

    dbgPrint("Detected game: %s", g_game->label);

    dbgPrint("[Offset Values]");
    dbgPrint("  DB_FindXAssetHeader                                : 0x%p",
        (void*)rebaseAddress(g_game->DB_FindXAssetHeader));

    dbgPrint("[DB_FindXAssetHeader Values]");
    dbgPrint("  Name       : %s", g_game->script ? g_game->script : "(any)");
    dbgPrint("  Folder     : %s", g_game->folder);
}
