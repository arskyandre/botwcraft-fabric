// The bridge on Savage Wind Recomp (Breath of the Wild for Switch, 1.9.0, as a Windows program).
//
// Savage Wind takes the recompiled game from the library that SAVAGEWIND_GAME_LIB names. This is that library: it
// loads the player's own swgame.dll, gives its tables on unchanged, and puts its own functions in place of a few of
// the runtime's that the game's code calls. No file of Savage Wind or of the game is changed.
// The game's memory is this program's own memory: an address of the game is a pointer, little-endian, 64 bits.
#include <windows.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <utility>
#include <tuple>
#include <functional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "gamelib.h"

static std::string directory;
static FILE* logFile = nullptr;
static void note(const char* format, ...) {
    if (!logFile) return;
    static std::mutex lock; std::lock_guard g(lock);
    if (*format == '{') {static const uint64_t start = GetTickCount64(); fprintf(logFile, "{\"ms\":%llu,", (unsigned long long)(GetTickCount64() - start)); format++;}
    va_list args; va_start(args, format); vfprintf(logFile, format, args); va_end(args);
    fputc('\n', logFile); fflush(logFile);
}
static uint64_t site(const sw::Tables* t, const char* name) {
    for (uint32_t i = 0; i < *t->siteCount; i++) if (!strcmp(t->sites[i].name, name)) return t->sites[i].addr;
    return 0;
}

// Reads that cannot stop the game: an address that is not there gives false.
template <class T> static bool get(uint64_t address, T& out) {
    SIZE_T done = 0;
    return address >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), &out, sizeof(T), &done) && done == sizeof(T);
}
static bool read(uint64_t address, void* out, size_t size) {
    SIZE_T done = 0;
    return address >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), out, size, &done) && done == size;
}

// Puts `ours` in place of one function that `library` takes from another (savagewind.exe). Gives the runtime's own function.
static void* replaceImport(HMODULE library, const char* name, void* ours, const char* from = "savagewind.exe") {
    auto base = reinterpret_cast<uint8_t*>(library);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.Size) return nullptr;
    for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp(reinterpret_cast<char*>(base + d->Name), from)) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->OriginalFirstThunk);
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, name)) continue;
            DWORD old;
            if (!VirtualProtect(&slots->u1.Function, 8, PAGE_READWRITE, &old)) return nullptr;
            auto before = reinterpret_cast<void*>(slots->u1.Function);
            slots->u1.Function = reinterpret_cast<ULONG_PTR>(ours);
            VirtualProtect(&slots->u1.Function, 8, old, &old);
            return before;
        }
    }
    return nullptr;
}

#include "game.h"
#include "patch.h"
#include "../botwcraft-fabric/protocol/botwcraft_protocol.h"
// The game's metres to Minecraft's blocks: the same place in Minecraft's world as with the Cemu bridge.
constexpr double kScale = 1.3, kAnchor[]{-1027.16809, 251.188492, 1812.87195}, kOrigin[]{0, 100, 0};
static uint8_t* ipcBase = nullptr;   // the memory shared with Minecraft
#include "../botw-live-bridge/native_geometry.h"
#include "hull.h"
#include "physics.h"
#include "shapes.h"
#include "ground.h"
#include <deque>
#include "tick_clock.h"
#include "control.h"
#include "calls.h"
#include "walls.h"
#include "water.h"
#include "hud.h"
#include "sounds.h"
#include "prompt.h"
#include "things.h"
#include "scene.h"
#include "demo.h"
#include "draw.h"
#include "frame.h"
#include "actors.h"
#include "hearts.h"
#include "pouch.h"
#include "runes.h"
#include "saves.h"
#include "swing.h"
#include "arrows.h"
#include "link.h"

// A small stub before one of the runtime's functions: counts the call (and may run ours), then goes on into that
// function with every register it was called with, so its own arguments need not be known here.
struct Watch {const char* name; void* before; std::atomic<uint64_t> calls; std::atomic<uint32_t> thread; void (*run)(uint64_t first);};   // first: that function's first argument
extern "C" void watchCalled(Watch* w, uint64_t first) {w->calls++; w->thread = GetCurrentThreadId(); if (w->run) w->run(first);}
static uint8_t* stubs = nullptr;
static void* stub(Watch* w) {
    static size_t used = 0;
    if (!stubs) stubs = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    auto start = stubs + used, p = start;
    auto put = [&](std::initializer_list<int> v) {for (int b : v) *p++ = uint8_t(b);};
    auto put64 = [&](void* v) {memcpy(p, &v, 8); p += 8;};
    put({0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});      // push rax rcx rdx r8 r9 r10 r11
    put({0x48, 0x81, 0xEC, 0x80, 0, 0, 0});                                        // sub rsp,0x80 (stack is 16-aligned here)
    for (int i = 0; i < 6; i++) put({0x0F, 0x11, 0x44 | (i << 3), 0x24, 0x20 + i * 16});   // movups [rsp+0x20+16i],xmm i
    put({0x48, 0x8B, 0x94, 0x24, 0xA8, 0, 0, 0});                                  // mov rdx,[rsp+0xA8]: rcx as it was given
    put({0x48, 0xB9}); put64(w);                                                   // mov rcx,w
    put({0x48, 0xB8}); put64(reinterpret_cast<void*>(watchCalled)); put({0xFF, 0xD0});     // call watchCalled
    for (int i = 0; i < 6; i++) put({0x0F, 0x10, 0x44 | (i << 3), 0x24, 0x20 + i * 16});
    put({0x48, 0x81, 0xC4, 0x80, 0, 0, 0});
    put({0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x58});
    put({0xFF, 0x25, 0, 0, 0, 0}); put64(w->before);                               // jmp [rip] -> the runtime's own
    used = (used + size_t(p - start) + 15) & ~size_t(15);
    return start;
}
static Watch watches[] = {
    {"rt_vfr_update", nullptr, 0, 0, [](uint64_t) {game::frame(); control::frame(game::latest()); prompt::frame(); actors::frame(); hearts::frame();}},   // once per game frame, always on the same thread of the game's
    {"rt_phys_tick", nullptr, 0, 0, [](uint64_t world) {physics::tick(world); if (world == physics::worlds[0]) control::step(world); else if (world == physics::worlds[1]) swing::step();}},   // each physics world, before its step
};

extern "C" __declspec(dllexport) const sw::Tables* swgame_tables() {
    char value[1024]{};
    if (!GetEnvironmentVariableA("BOTWCRAFT_DIR", value, sizeof(value))) return nullptr;
    directory = value;
    logFile = _fsopen((directory + "/bridge.log").c_str(), "w", 0x40 /* others may read it */);
    if (!GetEnvironmentVariableA("BOTWCRAFT_GAME_LIB", value, sizeof(value))) {note("BOTWCRAFT_GAME_LIB is not set"); return nullptr;}
    auto game = LoadLibraryA(value);
    control::exe = GetModuleHandleA(nullptr);
    auto entry = game ? reinterpret_cast<sw::Entry>((void*)GetProcAddress(game, "swgame_tables")) : nullptr;
    if (!entry) {note("the game library did not load: %s (error %lu)", value, GetLastError()); return nullptr;}
    auto tables = entry();
    // Another Savage Wind or game version runs as it is, without the bridge: nothing of it is known here.
    if (tables->abi != sw::kAbi || strcmp(tables->version, sw::kVersion) || strncmp(tables->modules[0].buildId, sw::kMainBuild, 32)) {
        note("not the version the bridge knows: abi %u, game %s", tables->abi, tables->version);
        return tables;
    }
    game::playerInfo = site(tables, "player_info"); game::worldMgr = site(tables, "world_mgr");
    game::dataAt = site(tables, "main_data"); game::dataSize = site(tables, "main_end") - game::dataAt;
    int placed = 0;
    for (auto& w : watches) {
        w.before = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA(nullptr), w.name));
        if (w.before && replaceImport(game, w.name, stub(&w))) placed++;
        else note("{\"event\":\"missing\",\"name\":\"%s\"}", w.name);
    }
    control::slateWorn = demo::wearSlate;
    placed += control::hook(game) + calls::hook(game) + pouch::hook() + runes::hook(game) + saves::hook() + swing::hook() + arrows::hook() + walls::hook() + water::hook() + frame::hook() + hearts::hook(game) + prompt::hook(game) + hud::hook(game, site(tables, "screen_mgr")) + sounds::hook();
    CloseHandle(CreateThread(nullptr, 0, link::worker, nullptr, 0, nullptr));
    note("{\"event\":\"loaded\",\"game\":\"%s\",\"library\":\"%s\",\"hooks\":%d}", tables->version, tables->id, placed);
    return tables;
}
BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {return TRUE;}
