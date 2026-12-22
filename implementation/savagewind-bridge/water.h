// The game's water around Steve, for Minecraft (WaterGrid): how high it stands over each of the 16 x 16 columns of blocks
// about him. The mod takes it as Minecraft's own water where Minecraft has air: he swims, floats, loses his air (BotwWater).
//
//  - Lakes, rivers, the sea. The game's own question is "how high is the water at x, z" (1448140: the height, a direction,
//    x and z, the reader of the map's water; it answers 0 or -1 where there is none). Its physics world holds height maps
//    of the water that ask it the same way, and the reader is taken from them (+0x90). Where no water is seen, the answer
//    lies under the ground.
//  - Placed water (ponds, basins, a shrine's pool): a box each, turned as it was placed. A box over Steve's head is left
//    out, so that he is dry under it. Waterfalls are neither.
//
// Asked in the game's thread (calls.h), all columns each frame; Minecraft gets a finished set.
#pragma once
namespace water {
namespace p = botwcraft::proto;
constexpr int kSize = int(p::kWaterGridSize), kCells = kSize * kSize; constexpr uint32_t kLayer = 6, kQuestion = 0x1448140;
constexpr uint64_t kMapClass = 0x1d64cb8, kReader = 0x90, kBoxClass = 0x1d3a038, kBoxCentre = 0x30, kBoxHalf = 0x40;
struct Box {float half[3], centre[3], turn[9];};
static void publish(int x0, int z0, const float* surface) {
    auto grid = reinterpret_cast<p::WaterGrid*>(ipcBase + p::kOffWaterGrid); auto seq = std::atomic_ref(grid->seq); const auto v = seq.load(std::memory_order_relaxed);
    seq.store(v + 1, std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release);
    grid->originX = x0; grid->originZ = z0; grid->worldId = 1; for (int i = 0; i < kCells; i++) grid->surface[i] = surface ? surface[i] : p::kNoWater;
    seq.store(v + 2, std::memory_order_release);
}
static void tick() {
    static bool empty = true; static uint64_t toldAt = 0; static double slowest = 0; if (!ipcBase) return;
    const auto world = physics::solids(); const uint64_t began = physics::clockNow();
    float m[12]; if (!world || !game::latest().there || !control::link || !get(control::link + control::kActorMatrix, m)) {if (!empty) {publish(0, 0, nullptr); empty = true;} return;}
    if (control::mode == control::kOff) return;   // a menu, a scene: Minecraft keeps what it has
    const float at[3]{m[3], m[7], m[11]};
    uint64_t reader = 0; std::vector<Box> boxes;
    for (auto& b : world->bodies) {
        if (b.filter >> 31 || physics::layerOf(b.filter) != kLayer) continue;
        uint64_t table = 0; if (!get(b.shape, table)) continue;
        if (table == calls::kMain + kMapClass) {if (!reader) get(b.shape + kReader, reader);}
        else if (table == calls::kMain + kBoxClass) {
            Box w; float local[3]; if (!read(b.shape + kBoxHalf, w.half, 12) || !read(b.shape + kBoxCentre, local, 12)) continue;
            bool good = true; for (int k = 0; k < 3; k++) good = good && w.half[k] > 0 && w.half[k] < 10000 && std::abs(local[k]) < 10000; if (!good) continue;
            for (int k = 0; k < 3; k++) {w.centre[k] = b.xf[12 + k]; for (int c = 0; c < 3; c++) {w.turn[c * 3 + k] = b.xf[c * 4 + k]; w.centre[k] += b.xf[c * 4 + k] * local[c];}}
            boxes.push_back(w);
        }
    }
    const int x0 = int(std::floor(control::toMc(at[0], 0))) - kSize / 2, z0 = int(std::floor(control::toMc(at[2], 2))) - kSize / 2; float surface[kCells]; int wet = 0, inBoxes = 0; float high = -1e30f;
    for (int i = 0; i < kCells; i++) {
        alignas(16) float xz[4]{float(control::toGame(x0 + i % kSize + .5, 0)), float(control::toGame(z0 + i / kSize + .5, 2))}, height[4]{}, flow[4]{}; float top = -1e30f;
        if (reader) {const int32_t kind = int32_t(calls::call(kQuestion, {uint64_t(height), uint64_t(flow), uint64_t(xz), reader})); if (kind != 0 && kind != -1 && std::isfinite(height[0]) && std::abs(height[0]) < 100000) top = height[0];}
        for (auto& w : boxes) {
            // The boxes stand upright: turned about the vertical only.
            const float dx = xz[0] - w.centre[0], dz = xz[1] - w.centre[2]; if (w.turn[4] < .99f) continue;
            if (std::abs(dx * w.turn[0] + dz * w.turn[2]) > w.half[0] || std::abs(dx * w.turn[6] + dz * w.turn[8]) > w.half[2] || w.centre[1] - w.half[1] > at[1] + 2.5f) continue;
            inBoxes++; top = std::max(top, w.centre[1] + w.half[1]);
        }
        surface[i] = top > -1e29f ? float(control::toMc(top, 1)) : p::kNoWater; wet += top > at[1]; high = std::max(high, top);
    }
    publish(x0, z0, surface); empty = false; slowest = std::max(slowest, physics::milliseconds(physics::clockNow() - began));
    if (const uint64_t now = GetTickCount64(); now - toldAt >= 5000) {toldAt = now; note("{\"event\":\"water\",\"map\":%d,\"boxes\":%zu,\"in_boxes\":%d,\"over_feet\":%d,\"highest\":%.2f,\"feet\":%.2f,\"slowest_ms\":%.3f}", reader != 0, boxes.size(), inBoxes, wet, high, at[1], slowest); slowest = 0;}
}
static int hook() {calls::each.push_back(tick); return 1;}
}
