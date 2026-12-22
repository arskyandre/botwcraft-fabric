// Steve's click on what is the game's and no creature (trees, pots, crates, rocks, switches): the weapon Link holds, which
// is the one Steve holds, strikes there. Its own hit area is made live for a moment, and in the world of sensors its body
// goes along Steve's look through the place under the crosshair. What it does there is the game's own: a tree is felled
// by what fells trees, and the weapon wears. Creatures are struck by their own way (actors.h).
//
// The hit area is set up by the weapon's update (7b1670) from what is at +0xC20 of it: the mode (2 live, 1 dead), flags, the
// parts of its power and size, a kind (2 can fell trees), and at +0xC4C "take this now". A new taking is a new blow.
#pragma once
namespace swing {
namespace p = botwcraft::proto;
constexpr uint64_t kSetup = 0xC20, kTake = 0xC4C, kLive = 0xD08, kArea = 0xD68, kAreaBody = 0x78;
constexpr double kSeconds = .15;      // of the blow
struct Sweep {uint64_t id = 0; float from[3]{}, to[3]{}; double begun = 0; uint64_t weapon = 0, asked = 0; bool over = true;};
static std::mutex lock; static Sweep sweep; static std::atomic<uint64_t> placed{0};
static double seconds() {LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); return double(q.QuadPart) / f.QuadPart;}
static uint64_t weapon() {uint64_t holder = 0, actor = 0; const uint64_t link = control::link; return link && get(link + 0xb98, holder) && holder && get(holder + 72, actor) ? actor : 0;}
static void setUp(uint64_t w, bool live) {
    const struct {int32_t mode; uint32_t flags; float power, size; int32_t kind;} s{live ? 2 : 1, 0, 1, 1, live ? 2 : -1};
    memcpy(reinterpret_cast<void*>(w + kSetup), &s, sizeof(s)); *reinterpret_cast<uint8_t*>(w + 0xC48) = 0; *reinterpret_cast<uint8_t*>(w + kTake) = 1;
}
// From the click, on the bridge's own thread.
static void asked(const p::McEvent& e, bool along = false) {   // along: all the way of the look, where the place is only that of a large stand-in
    const auto a = control::now(); if (!a.valid) return;
    const float eye[3]{float(a.feet[0]), float(a.feet[1]) + a.eyeHeight, float(a.feet[2])}; float at[3]{float(control::toGame(e.a, 0)), float(control::toGame(e.b, 1)), float(control::toGame(e.c, 2))};
    if (along) {const float y = control::yaw / 57.29578f, x = control::pitch / 57.29578f, look[3]{-std::sin(y) * std::cos(x), -std::sin(x), std::cos(y) * std::cos(x)}; for (int k = 0; k < 3; k++) at[k] = eye[k] + look[k] * 3.9f;}
    float d[3]{at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}; const float far_ = std::hypot(d[0], d[1], d[2]); if (!(far_ > .05f && far_ < 12)) return;
    std::lock_guard g(lock); sweep.id++; sweep.begun = 0; sweep.asked = GetTickCount64(); sweep.over = false;
    // A thing's stand-in is a box about it, and the thing in it can be slimmer (a crate): on to its middle, or the blow ends before it.
    const uint32_t on = e.flags & 0xFF; const float before = along ? 3.4f : std::min(1.2f, far_ * .9f), past = along ? 0 : on == p::kSwingAir ? -.4f : on == p::kSwingActor ? .8f : 0; for (int k = 0; k < 3; k++) {d[k] /= far_; sweep.from[k] = at[k] - d[k] * before; sweep.to[k] = at[k] + d[k] * past;}
}
// Once a frame, on the game's thread.
static void tick() {
    std::lock_guard g(lock); auto& s = sweep; if (s.over) return;
    const uint64_t w = weapon(); if (!s.weapon) {
        if (!w || GetTickCount64() - s.asked > 300) {s.over = true; note("{\"event\":\"swing\",\"id\":%llu,\"weapon\":0}", (unsigned long long)s.id); return;}
        s.weapon = w; setUp(w, true); placed = 0; return;
    }
    if (w != s.weapon) {s.weapon = 0; s.over = true; return;}
    uint8_t live = 0; get(w + kLive, live); if (!s.begun && live) s.begun = seconds();
    if (s.begun ? seconds() - s.begun < kSeconds : GetTickCount64() - s.asked < 500) return;
    setUp(w, false); s.weapon = 0; s.over = true;
    note("{\"event\":\"swing\",\"id\":%llu,\"live\":%d,\"steps\":%llu,\"to\":[%.2f,%.2f,%.2f]}", (unsigned long long)s.id, s.begun > 0, (unsigned long long)placed.load(), s.to[0], s.to[1], s.to[2]);
}
// Before the step of the world of sensors: the body's middle on its way.
static void step() {
    float from[3], to[3]; double t; uint64_t w; {std::lock_guard g(lock); if (sweep.over || !sweep.weapon || !sweep.begun) return; w = sweep.weapon; t = (seconds() - sweep.begun) / kSeconds; std::copy_n(sweep.from, 3, from); std::copy_n(sweep.to, 3, to);}
    uint64_t area = 0, body = 0, world = 0; if (t > 1 || !get(w + kArea, area) || !area || !get(area + kAreaBody, body) || !body || !get(body + physics::kWorldOf, world) || world != physics::worlds[1]) return;
    auto place = reinterpret_cast<float*>(body + control::kPlace); auto swept = reinterpret_cast<float*>(body + control::kSwept); auto velocity = reinterpret_cast<float*>(body + control::kLinear);
    // The blade is turned to point along the look (it goes from the grip, the body's place, through its middle), so that it meets what the crosshair is on.
    float line[3], blade[3], length = 0, reach = 0; for (int k = 0; k < 3; k++) {line[k] = to[k] - from[k]; blade[k] = swept[4 + k] - place[k]; length += line[k] * line[k]; reach += blade[k] * blade[k];}
    length = std::sqrt(length); reach = std::sqrt(reach); if (!(length > .01f)) return;
    if (reach > .05f) {
        for (int k = 0; k < 3; k++) {line[k] /= length; blade[k] /= reach;}
        float q[4]{blade[1] * line[2] - blade[2] * line[1], blade[2] * line[0] - blade[0] * line[2], blade[0] * line[1] - blade[1] * line[0], 1 + blade[0] * line[0] + blade[1] * line[1] + blade[2] * line[2]};
        if (q[3] < .001f) {q[0] = -blade[2]; q[1] = 0; q[2] = blade[0]; q[3] = 0; if (std::hypot(q[0], q[2]) < .001f) q[0] = 1;}   // straight against it: half a turn
        const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (float& v : q) v /= n;
        auto columns = place - 12;
        for (int c = 0; c < 3; c++) {
            float* v = columns + 4 * c; const float x = q[1] * v[2] - q[2] * v[1] + q[3] * v[0], y = q[2] * v[0] - q[0] * v[2] + q[3] * v[1], z = q[0] * v[1] - q[1] * v[0] + q[3] * v[2];
            const float turned[3]{v[0] + 2 * (q[1] * z - q[2] * y), v[1] + 2 * (q[2] * x - q[0] * z), v[2] + 2 * (q[0] * y - q[1] * x)}; std::copy_n(turned, 3, v);
        }
        for (float* v : {swept + 8, swept + 12}) {
            const float turned[4]{q[3] * v[0] + q[0] * v[3] + q[1] * v[2] - q[2] * v[1], q[3] * v[1] - q[0] * v[2] + q[1] * v[3] + q[2] * v[0], q[3] * v[2] + q[0] * v[1] - q[1] * v[0] + q[2] * v[3], q[3] * v[3] - q[0] * v[0] - q[1] * v[1] - q[2] * v[2]};
            std::copy_n(turned, 4, v);
        }
        for (int k = 0; k < 3; k++) place[k] = swept[4 + k] - line[k] * reach;
    }
    for (int k = 0; k < 3; k++) {const float d = from[k] + (to[k] - from[k]) * float(t) - swept[4 + k]; place[k] += d; swept[k] += d; swept[4 + k] += d; velocity[k] = (to[k] - from[k]) / float(kSeconds);}
    placed++;
}
static int hook() {calls::each.push_back(tick); return 1;}
}
