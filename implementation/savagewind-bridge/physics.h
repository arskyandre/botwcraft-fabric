// The game's physics worlds (Havok 2012, 64 bits). Offsets are Havok's own: havok_layout.py prints them.
// The runtime's rt_phys_tick is given each world once a frame, on the thread that steps it: the game has two, first
// the one of solid things, then the one of sensors.
#pragma once
namespace physics {
constexpr uint64_t kFixedIsland = 0x30, kActiveIslands = 0x40, kInactiveIslands = 0x50;               // hkpWorld
constexpr uint64_t kWorldOf = 0x10, kUser = 0x18, kShape = 0x20, kFilter = 0x4C, kTransform = 0x170;   // hkpEntity
struct Array {uint64_t data; int32_t size; uint32_t capacity;};
// A body of the world as it was at the start of the last step. xf: three columns of rotation, then its place.
struct Body {uint64_t entity = 0, shape = 0, user = 0; uint32_t filter = 0; int island = 0 /* 0 fixed, 1 awake, 2 asleep */; float xf[16]{};};
struct List {std::vector<Body> bodies; uint64_t world = 0, number = 0, qpc = 0; double ms = 0;};
static std::mutex listLock;
static std::shared_ptr<const List> list;
static std::shared_ptr<const List> solids() {std::lock_guard g(listLock); return list;}
static std::atomic<uint64_t> worlds[2]{};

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
    std::vector<uint64_t> found;
    auto island = [&](uint64_t i, int kind) {
        Array a; if (!i || (!entitiesAt && !findEntities(world, i)) || !get(i + entitiesAt, a) || a.size <= 0 || a.size > 100000) return;
        found.resize(size_t(a.size)); if (!read(a.data, found.data(), found.size() * 8)) return;
        for (auto e : found) if (e) each(e, kind);
    };
    uint64_t fixed = 0; if (get(world + kFixedIsland, fixed)) island(fixed, 0);
    for (int kind = 1; kind < 3; kind++) {
        Array a; if (!get(world + (kind == 1 ? kActiveIslands : kInactiveIslands), a) || a.size < 0 || a.size > 100000) continue;
        for (int k = 0; k < a.size; k++) if (uint64_t i = 0; get(a.data + 8 * k, i)) island(i, kind);
    }
}
static uint64_t clockNow() {LARGE_INTEGER q; QueryPerformanceCounter(&q); return uint64_t(q.QuadPart);}
static double milliseconds(uint64_t ticks) {static const double f = [] {LARGE_INTEGER x; QueryPerformanceFrequency(&x); return double(x.QuadPart);}(); return double(ticks) * 1000 / f;}
static void inventory(uint64_t world) {
    static uint64_t number = 0;
    auto next = std::make_shared<List>(); next->world = world; next->number = ++number; next->qpc = clockNow();
    eachBody(world, [&](uint64_t e, int kind) {
        uint8_t raw[kTransform + 64]; if (!read(e, raw, sizeof(raw))) return;
        uint64_t owner; memcpy(&owner, raw + kWorldOf, 8); if (owner != world) return;
        Body b; b.entity = e; b.island = kind;
        memcpy(&b.user, raw + kUser, 8); memcpy(&b.shape, raw + kShape, 8); memcpy(&b.filter, raw + kFilter, 4); memcpy(b.xf, raw + kTransform, 64);
        if (b.shape) next->bodies.push_back(b);
    });
    next->ms = milliseconds(clockNow() - next->qpc);
    std::lock_guard g(listLock); list = next;
}
static void tick(uint64_t world) {
    for (int i = 0; i < 2; i++) {
        uint64_t none = 0; if (worlds[i] != world && !worlds[i].compare_exchange_strong(none, world)) continue;
        if (!i) inventory(world);
        return;
    }
}
// BOTW's contact layer (the decompilation's physDefines.h EntityCollisionMask): bits 0-4, or bits 25-29 in the
// ground-hit form (bit 31), whose bits 8-23 name what passes through (0 the player). Bit 30: a ragdoll's.
static uint32_t layerOf(uint32_t filter) {return filter >> 31 ? (filter >> 25) & 31 : filter & 31;}
static uint32_t groupOf(uint32_t filter) {return filter >> 31 ? 0 : (filter >> 16) & 0x3FF;}
// The layers Minecraft's player stands on and runs into: as with the Cemu bridge (native_shapes.h includedLayer).
static bool solidFor(uint32_t filter) {
    if (filter >> 31 && (filter >> 8 & 1)) return false;
    if (filter >> 30 & 1) return false;
    switch (layerOf(filter)) {case 0: case 2: case 7: case 8: case 9: case 10: case 12: case 15: return true; default: return false;}
}
}
