// What Savage Wind Recomp hands over when it loads the recompiled game: the layout of its runtime/gamelib.h and
// runtime/cpu.h (MIT, https://github.com/Revivedx/SavageWindRecomp), only the parts the bridge reads.
#pragma once
#include <cstddef>
#include <cstdint>
namespace sw {
struct alignas(16) Cpu {            // the state of one of the game's threads while its code runs
    uint64_t x[32], sp, pc, nzcv, tpidr, tpidrro, exclAddr, exclVal;
    void* thread;
    uint64_t fpcr, fpsr;
    uint8_t pad[512 - 336];
    unsigned __int128 v[32];
};
static_assert(offsetof(Cpu, sp) == 256 && offsetof(Cpu, thread) == 312 && offsetof(Cpu, v) == 512);
using GuestFn = void (*)(Cpu*);
struct Module {const char* name; uint64_t base, size; const char* buildId; const uint64_t* addrs; const GuestFn* fns; const uint64_t* count;};
struct Site {const char* name; uint64_t addr;};
struct Tables {
    uint32_t abi; const char* id; const Module* modules; const uint32_t* moduleCount; const char* version;
    const Site* sites; const uint32_t* siteCount; int* fmaUnfused;
};
using Entry = const Tables* (*)();
constexpr uint32_t kAbi = 4;
constexpr const char* kVersion = "1.9.0";
constexpr const char* kMainBuild = "cd57b23fa4bbad65803d9788c01821ee";   // the game's main program, version 1.9.0
}
