// Stands before a function of savagewind.exe that the program calls itself (no import to replace): a jump at its start
// and, near the program, its first instructions with the way back. The start is given as the bytes this build of
// Savage Wind has there; anything else is left alone. `relative` is where among them a 4-byte address relative to the
// next instruction is (-1: none), which ends at `relative` + 4.
#pragma once
static uint8_t* nearProgram(size_t size) {
    static uint8_t *block = nullptr, *next = nullptr; auto base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
    if (!block) for (uint64_t a = 0x4000000; a < 0x70000000 && !block; a += 0x100000) block = next = static_cast<uint8_t*>(VirtualAlloc(base + a, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!block || next + size > block + 4096) return nullptr;
    auto p = next; next += (size + 15) & ~size_t(15); return p;
}
static void* standBefore(void* function, void* ours, std::initializer_list<int> start, int relative = -1) {
    auto f = static_cast<uint8_t*>(function); const size_t n = start.size(); size_t i = 0;
    if (!f || n < 5) return nullptr;
    for (int b : start) {if (b >= 0 && f[i] != b) return nullptr; i++;}   // -1: any byte
    auto p = nearProgram(n + 5 + 14); if (!p) return nullptr;
    memcpy(p, f, n);
    if (relative >= 0) {int32_t d; memcpy(&d, p + relative, 4); d += int32_t(f - p); memcpy(p + relative, &d, 4);}
    p[n] = 0xE9; int32_t back = int32_t(f - p) - 5; memcpy(p + n + 1, &back, 4);
    auto out = p + n + 5; out[0] = 0xFF; out[1] = 0x25; memset(out + 2, 0, 4); memcpy(out + 6, &ours, 8);   // jmp [next]
    DWORD old; if (!VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    int32_t to = int32_t(out - f) - 5; uint8_t jump[5]{0xE9}; memcpy(jump + 1, &to, 4); memcpy(f, jump, 5);
    VirtualProtect(f, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), f, 5); return p;
}
