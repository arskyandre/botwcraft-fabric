// Minecraft's solid blocks are ground and walls for the game's creatures and things.
// The mod sends with every section of blocks which of its 4096 are solid (kRenSolids). They are merged into boxes, the same
// ones wherever Steve is, and for each box near him the game's physics gets a body of its own: a fixed box of stone on the
// layer of the ground, made by the game's own functions. No object of the game's stands behind it, so nothing is saved and
// nothing is announced (with the Cemu bridge these were the invisible walls of the map's border).
// Minecraft's player meets the blocks themselves, so ground.h leaves these bodies out.
#pragma once
namespace walls {
namespace p = botwcraft::proto;
constexpr float kNear = 28, kFar = 34; constexpr size_t kMost = 1024; constexpr int kATurn = 24;   // blocks from Steve; bodies in all; new ones a frame
constexpr uint32_t kMakeShape = 0x12ea43c, kMakeBody = 0x12ddd80, kPlace = 0x12d3d24, kEnter = 0x12d1fa4, kLeave = 0x12d2220, kResize = 0x12d8e3c, kHeap = 0xe9ef38, kHeapReady = 0xe9ff94;
constexpr int kGroundLayer = 8, kHitAll = 15, kStone = 2;
// ksys::phys::BoxShapeParam and RigidBodyInstanceParam.
struct ShapeParam {float size[3]{}, at[3]{}, turn[3]{}, radius = .05f; int32_t material = kStone; uint32_t gap = 0; const char* sub = ""; int32_t floor = 0, wall = 0; bool noStick = false;};
static_assert(offsetof(ShapeParam, material) == 0x28 && offsetof(ShapeParam, sub) == 0x30 && offsetof(ShapeParam, wall) == 0x3c);
struct BodyParam {
    uint64_t table = 0; const char* name = "Minecraft block"; int32_t shape = 2, motion = 1; float mass = 1, inertia[3]{1, 1, 1}, centre[3]{}, slows = 0, slowsTurning = .05f, gravity = 1, time = 1, fastest = 200, fastestTurn = 200, impulse = -1, impulseScale = 1, friction = 1, bounce = 1, floats = 1, flows = 1, magnet = 1;
    bool sleeps = true, toi = false, character = false; uint64_t group = 0; int32_t layer = kGroundLayer, groundHit = kHitAll; uint32_t groundMask = 0, contactMask = 0, receiver = 0x80000000; bool flags[5]{};
};
static_assert(offsetof(BodyParam, sleeps) == 0x68 && offsetof(BodyParam, layer) == 0x78 && offsetof(BodyParam, receiver) == 0x88 && sizeof(BodyParam) == 0x98);

struct Box {int lo[3], hi[3]; auto operator<=>(const Box&) const = default;};
struct Section {std::array<uint64_t, 64> bits{}; std::vector<Box> boxes;};
static std::mutex lock; static std::map<std::array<int, 3>, Section> sections; static std::atomic<uint32_t> changes{0};
static void merge(Section& s, const int* origin) {
    s.boxes.clear(); std::array<bool, 4096> used{}; auto open = [&](int x, int y, int z) {const int b = x + 16 * z + 256 * y; return (s.bits[b >> 6] >> (b & 63) & 1) && !used[b];};
    for (int y = 0; y < 16; y++) for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) {
        if (!open(x, y, z)) continue;
        auto row = [&](int j, int k, int to) {for (int i = x; i < to; i++) if (!open(i, j, k)) return false; return true;};
        int x1 = x + 1, z1 = z + 1, y1 = y + 1; while (x1 < 16 && open(x1, y, z)) x1++;
        while (z1 < 16 && row(y, z1, x1)) z1++;
        for (bool all = true; y1 < 16; y1++) {for (int k = z; k < z1 && all; k++) all = row(y1, k, x1); if (!all) break;}
        for (int j = y; j < y1; j++) for (int k = z; k < z1; k++) for (int i = x; i < x1; i++) used[i + 16 * k + 256 * j] = true;
        s.boxes.push_back({{origin[0] + x, origin[1] + y, origin[2] + z}, {origin[0] + x1, origin[1] + y1, origin[2] + z1}});
    }
}
// From the drawing stream's reader: a section's solid blocks, or none.
static void section(const p::RenSolids& a, const uint8_t* bits) {
    std::lock_guard g(lock); const std::array<int, 3> key{a.sx, a.sy, a.sz}; changes++; if (!a.count) {sections.erase(key); return;}
    auto& s = sections[key]; memcpy(s.bits.data(), bits, 512); const int origin[]{a.sx * 16, a.sy * 16, a.sz * 16}; merge(s, origin);
}
static void clear() {std::lock_guard g(lock); sections.clear(); changes++;}

// The bodies, all handled on the game's thread. The game's own heap for such things is emptied at every load, so they live
// in one of the bridge's, made of its own memory, and none is ever destroyed: one that left the world waits a second (until
// then something may still remember touching it) and is used again in another size. `ours` is for the readers of the world.
struct Wall {uint64_t body = 0, havok = 0, since = 0, asked = 0;};
static std::map<Box, Wall> standing; static std::vector<Wall> leaving, spare; static std::mutex oursLock; static std::unordered_set<uint64_t> ours; static std::atomic<bool> on{true};
static bool mine(uint64_t body) {if (!body) return false; std::lock_guard g(oursLock); return ours.count(body);}
static uint64_t ownHeap() {
    static uint64_t heap = 0; static bool tried = false; if (tried) return heap; tried = true; constexpr uint64_t kSize = 6 << 20;
    const auto at = reinterpret_cast<uint64_t>(VirtualAlloc(nullptr, kSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); if (!at) return 0;
    static calls::String name("BotwCraft"); calls::call(kHeap, {at, name, 0, at, kSize, 1, 0}); calls::call(kHeapReady, {at}); uint64_t table = 0; if (get(at, table) && table >> 32 == 0x70) heap = at;
    note("{\"event\":\"wall_heap\",\"at\":\"%llx\",\"table\":\"%llx\"}", (unsigned long long)at, (unsigned long long)table); return heap;
}
static bool make(const Box& b, Wall& w) {
    alignas(16) ShapeParam s; float m[12]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (int k = 0; k < 3; k++) {s.size[k] = float((b.hi[k] - b.lo[k]) * kScale); m[3 + 4 * k] = float(control::toGame((b.lo[k] + b.hi[k]) * .5, k));}
    if (!spare.empty()) {w = spare.back(); spare.pop_back(); calls::call(kResize, {w.body, reinterpret_cast<uint64_t>(s.size)});}
    else {
        const uint64_t heap = ownHeap(); if (!heap || ours.size() >= kMost) return false; alignas(16) BodyParam d;
        const uint64_t shape = calls::call(kMakeShape, {reinterpret_cast<uint64_t>(&s), heap}); if (!shape) return false;
        w.body = calls::call(kMakeBody, {shape, 1, reinterpret_cast<uint64_t>(&d), heap}); if (!w.body) return false;
        for (uint64_t o = 8; o < 0xD8 && !w.havok; o += 8) if (uint64_t h = 0, back = 0; get(w.body + o, h) && h && !(h & 7) && get(h + physics::kUser, back) && back == w.body) w.havok = h;
        std::lock_guard g(oursLock); ours.insert(w.body);
    }
    calls::call(kPlace, {w.body, reinterpret_cast<uint64_t>(m), 1}); calls::call(kEnter, {w.body}); w.since = GetTickCount64(); return true;
}
static bool inWorld(const Wall& w) {uint64_t world = 0; return w.havok && get(w.havok + physics::kWorldOf, world) && world;}
static void tick() {
    static uint64_t looked = 0, told = 0; static uint32_t seen = ~0u; static float was[3]{1e9f, 0, 0}; static bool busy = false; const uint64_t now = GetTickCount64();
    std::erase_if(leaving, [&](Wall& w) {if (inWorld(w)) {w.since = now; if (now - w.asked > 3000) {w.asked = now; calls::call(kLeave, {w.body});} return false;} if (now - w.since < 1000) return false; spare.push_back(w); return true;});
    for (auto& [box, w] : standing) if (now - w.since > 3000 && !inWorld(w)) {w.since = now; calls::call(kEnter, {w.body});}   // the game itself took it out
    // A load empties the game's world. These bodies leave it at Link's death and when a loading screen starts, two seconds
    // before that, and come back a second after Link does.
    static uint64_t closedAt = 0; int32_t life = 0; if ((control::screen & 3) || !game::latest().there || !control::link || !get(control::link + control::kActorLife, life) || life <= 0) closedAt = now;
    float m[12]; const bool there = on && now - closedAt >= 1000 && control::minecraftThere && get(control::link + control::kActorMatrix, m); const float at[3]{there ? m[3] : 0, there ? m[7] : 0, there ? m[11] : 0};
    const bool moved = there && std::hypot(at[0] - was[0], at[1] - was[1], at[2] - was[2]) > 1;
    if (there && !moved && !busy && seen == changes && now - looked < 1000) return; if (!there && standing.empty()) return;
    looked = now; seen = changes; busy = false; std::vector<std::pair<float, Box>> want; std::set<Box> keep;
    if (there) {
        std::copy_n(at, 3, was); std::lock_guard g(lock);
        for (auto& [key, s] : sections) {
            auto away = [&](const int* lo, const int* hi) {float d = 0; for (int k = 0; k < 3; k++) {const float a = float(control::toGame(lo[k], k)), b = float(control::toGame(hi[k], k)), e = at[k] < a ? a - at[k] : at[k] > b ? at[k] - b : 0; d += e * e;} return std::sqrt(d) / float(kScale);};
            const int lo[]{key[0] * 16, key[1] * 16, key[2] * 16}, hi[]{lo[0] + 16, lo[1] + 16, lo[2] + 16}; if (away(lo, hi) > kFar) continue;
            for (auto& b : s.boxes) {const float d = away(b.lo, b.hi); if (d <= kFar) keep.insert(b); if (d <= kNear && !standing.count(b)) want.push_back({d, b});}
        }
    }
    int gone = 0; for (auto i = standing.begin(); i != standing.end();) if (keep.count(i->first)) ++i; else {auto w = i->second; calls::call(kLeave, {w.body}); w.since = w.asked = now; gone++; leaving.push_back(w); i = standing.erase(i);}
    std::sort(want.begin(), want.end(), [](auto& a, auto& b) {return a.first < b.first;}); int n = 0;
    for (auto& [d, box] : want) {
        if (n == kATurn) {busy = true; break;} Wall w; if (!make(box, w)) break;   // no more bodies: the farthest go without
        standing[box] = w; n++;
    }
    if (n || gone || now - told >= 10000) {told = now; int inside = 0; for (auto& [box, w] : standing) inside += inWorld(w); note("{\"event\":\"walls\",\"standing\":%zu,\"in_world\":%d,\"leaving\":%zu,\"spare\":%zu,\"bodies\":%zu,\"wanted\":%zu,\"near\":%zu}", standing.size(), inside, leaving.size(), spare.size(), ours.size(), want.size(), keep.size());}
}
static int hook() {calls::each.push_back(tick); return 1;}
}
