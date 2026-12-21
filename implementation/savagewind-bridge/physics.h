// The game's physics worlds (Havok 2012, 64 bits). Offsets are Havok's own: havok_layout.py prints them.
// The runtime's rt_phys_tick is given each world once a frame, on the thread that steps it: the game has two, one for
// solid things and one for sensors.
#pragma once
namespace physics {
constexpr uint64_t kFixedIsland = 0x30, kActiveIslands = 0x40, kInactiveIslands = 0x50;       // hkpWorld
constexpr uint64_t kWorldOf = 0x10, kShape = 0x20, kFilter = 0x4C, kTransform = 0x170;          // hkpEntity
static std::atomic<uint64_t> worlds[2]{};
struct Array {uint64_t data; int32_t size; uint32_t capacity;};

// Where an island keeps its bodies is not among Havok's descriptions: the array of things that name this world.
static uint64_t entitiesAt = 0;
static bool findEntities(uint64_t world, uint64_t island) {
    for (uint64_t o = 0x10; o < 0xB0; o += 8) {
        Array a; uint64_t first = 0, owner = 0;
        if (get(island + o, a) && a.size > 0 && a.size < 100000 && get(a.data, first) && get(first + kWorldOf, owner) && owner == world) {entitiesAt = o; return true;}
    }
    return false;
}
template <class F> static void eachBody(uint64_t world, F&& each) {
    auto island = [&](uint64_t i, int kind) {
        Array a; if (!i || (!entitiesAt && !findEntities(world, i)) || !get(i + entitiesAt, a) || a.size < 0 || a.size > 100000) return;
        for (int k = 0; k < a.size; k++) if (uint64_t e = 0; get(a.data + 8 * k, e) && e) each(e, kind);
    };
    uint64_t fixed = 0; if (get(world + kFixedIsland, fixed)) island(fixed, 0);
    for (int kind = 1; kind < 3; kind++) {
        Array a; if (!get(world + (kind == 1 ? kActiveIslands : kInactiveIslands), a) || a.size < 0 || a.size > 100000) continue;
        for (int k = 0; k < a.size; k++) if (uint64_t i = 0; get(a.data + 8 * k, i)) island(i, kind);
    }
}
static void survey(uint64_t world) {
    auto s = game::latest(); if (!s.there) return;
    LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    int count[3]{}, listed = 0; std::string text;
    eachBody(world, [&](uint64_t e, int kind) {
        count[kind]++; float at[4]; uint64_t shape = 0, type = 0; uint32_t filter = 0, info[2]{};
        if (!get(e + kTransform + 0x30, at) || !get(e + kShape, shape) || !get(shape, type) || !get(e + kFilter, filter)) return;
        get(shape + 0x8, info);
        double d = std::hypot(at[0] - s.at[0], at[1] - s.at[1], at[2] - s.at[2]);
        if (d > 15 || listed >= 24) return;
        listed++; char part[200];
        snprintf(part, sizeof(part), "%s[%d,%.1f,%.1f,%.1f,\"vt %llx\",\"f %08x\",\"i %x %x\"]", listed > 1 ? "," : "", kind, at[0], at[1], at[2], (unsigned long long)type, filter, info[0], info[1]); text += part;
    });
    QueryPerformanceCounter(&b);
    note("{\"event\":\"physics\",\"world\":\"%llx\",\"entities_at\":\"%llx\",\"fixed\":%d,\"active\":%d,\"asleep\":%d,\"ms\":%.2f,\"near\":[%s]}", (unsigned long long)world, (unsigned long long)entitiesAt, count[0], count[1], count[2], (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart, text.c_str());
}
static void tick(uint64_t world) {
    static std::atomic<uint64_t> last[2]{};
    for (int i = 0; i < 2; i++) {
        uint64_t none = 0; if (worlds[i] != world && !worlds[i].compare_exchange_strong(none, world)) continue;
        if (auto now = GetTickCount64(); now - last[i] > 5000) {last[i] = now; survey(world);}
        return;
    }
}
}
