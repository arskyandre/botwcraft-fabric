// The game's own scenes and talks, with Steve in Link's place: the camera is the game's, Link is hidden (control.h), and
// Steve's body follows Link's bones, its limbs stiff as Minecraft's are, made as tall as Link. (The maths is the Cemu
// bridge's, live_scene.h bonesPose; there the reasons are told with what was seen.)
//
// Link's skeleton: a drawing unit of his model has it at +0x118 (nn::g3d): +0x00 its resource ("FSKL": the bones at +0x18,
// 0x50 bytes each with the name at +0 as a length of two bytes and letters; their count at +0x3C), +0x20 the bones in the
// world, 0x40 bytes each: the three axes, then the place, four numbers a row. 121 bones.
#pragma once
namespace demo {
namespace p = botwcraft::proto;
enum {bRoot, bSpine, bHead, bArmL, bWristL, bArmR, bWristR, bLegL, bAnkleL, bLegR, bAnkleR, bCount};
static const char* const kBones[bCount]{"Skl_Root", "Spine_2", "Head", "Arm_1_L", "Wrist_L", "Arm_1_R", "Wrist_R", "Leg_1_L", "Ankle_L", "Leg_1_R", "Ankle_R"};
struct Bone {float axis[3][4], at[4];};
struct Pose {Bone b[bCount]; float actor[12];};   // actor: rows, the place in the fourth column
static int why = 0;                                // what was wrong with the last pose, for the log

static bool bones(Pose& out) {
    static thread_local uint64_t known = 0; static thread_local uint32_t index[bCount]; std::vector<uint64_t> units; const uint64_t link = control::link;
    why = 1; if (!link || !get(link + control::kActorMatrix, out.actor)) return false; for (float f : out.actor) if (!std::isfinite(f)) return false;
    control::unitsOf(link, units); why = 2;
    for (auto unit : units) {
        uint64_t skeleton = 0, res = 0, list = 0, world = 0; char magic[4]{}; uint16_t count = 0;
        if (!get(unit + 0x118, skeleton) || !skeleton || !get(skeleton, res) || !get(res, magic) || memcmp(magic, "FSKL", 4) || !get(res + 0x18, list) || !get(res + 0x3C, count) || !get(skeleton + 0x20, world) || count < bCount || count > 512) continue;
        if (res != known) {
            int have = 0; bool found[bCount]{}; known = 0;
            for (uint32_t i = 0; i < count; i++) {
                uint64_t text = 0; uint16_t n = 0; char name[16]{}; if (!get(list + 0x50 * i, text) || !get(text, n) || !n || n > 15 || !read(text + 2, name, n)) continue;
                for (int k = 0; k < bCount; k++) if (!found[k] && !strcmp(name, kBones[k])) {found[k] = true; index[k] = i; have++;}
            }
            if (have != bCount) {why = 10 + have; continue;} known = res;
        }
        for (int k = 0; k < bCount; k++) {
            auto& b = out.b[k]; if (!get(world + 0x40ull * index[k], b)) {why = 30 + k; return false;}
            for (auto& a : b.axis) if (const float l = a[0] * a[0] + a[1] * a[1] + a[2] * a[2]; !(l > .25f && l < 4)) {why = 50 + k; return false;}
            for (int i = 0; i < 3; i++) if (!(std::abs(b.at[i] - out.actor[3 + 4 * i]) < 100)) {why = 70 + k; return false;}   // a scene may move the model away from the actor's own place
        }
        why = 0; return true;
    }
    return false;
}

// ---- turning -----------------------------------------------------------------------------------------------------------
struct Vec {float v[3]; float& operator[](int i) {return v[i];} float operator[](int i) const {return v[i];}};
struct Turn {Vec x, y, z;};   // where the three axes go
static Vec operator+(Vec a, Vec b) {return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};}
static Vec operator-(Vec a, Vec b) {return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};}
static Vec operator*(Vec a, float f) {return {a[0] * f, a[1] * f, a[2] * f};}
static float dot(Vec a, Vec b) {return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];}
static Vec cross(Vec a, Vec b) {return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};}
static bool unit(Vec& a) {const float l = dot(a, a); if (!(l > 1e-6f)) return false; a = a * (1 / std::sqrt(l)); return true;}
static Vec of(const Turn& t, Vec v) {return t.x * v[0] + t.y * v[1] + t.z * v[2];}
static Vec at(const Bone& b) {return {b.at[0], b.at[1], b.at[2]};}
static Vec axis(const Bone& b, int k) {Vec a{b.axis[k][0], b.axis[k][1], b.axis[k][2]}; unit(a); return a;}
// A stiff limb hanging from `base` that points along d: Minecraft's own two turns, forward or back all the way round, then
// out to the side, and none about its own length, which a box would show as a twist.
static Turn limb(const Turn& base, Vec d) {
    const float lx = dot(base.x, d), ly = dot(base.y, d), lz = dot(base.z, d), side = std::asin(std::clamp(lx, -1.f, 1.f)), swing = std::cos(side) > .05f ? std::atan2(-lz, -ly) : 0;
    const float ca = std::cos(swing), sa = std::sin(swing), cg = std::cos(side), sg = std::sin(side);
    return {of(base, {cg, ca * sg, sa * sg}), of(base, {-sg, ca * cg, sa * cg}), of(base, {0, -sa, ca})};
}

// ---- Steve's six parts -------------------------------------------------------------------------------------------------
// Minecraft's part: 1 head, 2 body, 3 right arm, 4 left arm, 5 right leg, 6 left leg. The model's pixels are 0.9375/16 of
// a block; the neck is 24 of them up, the hips 12, an arm turns about a point 5 out and 22 up, a leg about one 1.9 out and
// 12 up. A vertex v of the standing body goes to at + kShrink * turn * (v - pivot), in blocks from the actor's place.
struct Part {Turn turn{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; Vec pivot{}, at{};};
constexpr float kTall = 1.7f, kPixel = .05859375f, kShrink = kTall / (1.8f * float(kScale)), kReal = kTall / 1.8f, kSole = .117f;   // kSole: Link's ankle bone is that far above his sole
static bool parts(const Pose& link, Part out[7]) {
    const auto& b = link.b; const Vec actor{link.actor[3], link.actor[7], link.actor[11]};
    // The hips: left is from Link's right hip joint to his left one (Skl_Root's own turn is not the pelvis's in every
    // animation), up is towards the chest as far as that is square to it.
    Turn hips; hips.x = at(b[bLegL]) - at(b[bLegR]); if (!unit(hips.x)) {why = 90; return false;}
    const Vec spine = at(b[bSpine]) - (at(b[bLegL]) + at(b[bLegR])) * .5f; hips.y = spine - hips.x * dot(spine, hips.x); if (!unit(hips.y)) {why = 91; return false;} hips.z = cross(hips.x, hips.y);
    const Turn chest{axis(b[bSpine], 2), axis(b[bSpine], 0), axis(b[bSpine], 1)}, head{axis(b[bHead], 2), axis(b[bHead], 0), axis(b[bHead], 1)};
    const int leg[2]{bLegL, bLegR}, ankle[2]{bAnkleL, bAnkleR}, arm[2]{bArmL, bArmR}, wrist[2]{bWristL, bWristR}; const float u = kPixel, length = 12 * u;
    Vec way[2], hip[2]; Vec pelvis = at(b[bRoot]); pelvis[1] = 1e9f;   // as high as the leg needs whose foot would be lowest against Link's own
    for (int s = 0; s < 2; s++) {
        way[s] = at(b[ankle[s]]) - at(b[leg[s]]); if (!unit(way[s])) {why = 92; return false;}
        hip[s] = of(hips, {s ? -1.9f * u : 1.9f * u, 0, 0}); pelvis[1] = std::min(pelvis[1], b[ankle[s]].at[1] + kSole * way[s][1] - kReal * (hip[s][1] + length * way[s][1]));
    }
    auto put = [&](int part, const Turn& t, Vec pivot, Vec world) {out[part] = {t, pivot, (world - actor) * float(1 / kScale)};};
    put(0, chest, {0, 12 * u, 0}, pelvis); put(2, chest, {0, 12 * u, 0}, pelvis); put(1, head, {0, 24 * u, 0}, pelvis + of(chest, {0, 12 * u, 0}) * kReal);
    for (int s = 0; s < 2; s++) {
        const float x = s ? -1 : 1; put(s ? 5 : 6, limb(hips, way[s]), {x * 1.9f * u, 12 * u, 0}, pelvis + hip[s] * kReal);
        Vec to = at(b[wrist[s]]) - at(b[arm[s]]); if (!unit(to)) {why = 93; return false;}
        put(s ? 3 : 4, limb(chest, to), {x * 5 * u, 22 * u, 0}, pelvis + of(chest, {x * 5 * u, 10 * u, 0}) * kReal);
    }
    return true;
}

// The slate hangs at Link's hip, and Steve is wider: most of it would be inside him. While it is worn it goes out to his side;
// taken in the hand, it is where Link's hand is. Once a frame, on the game's thread, after the game has placed the bones.
constexpr float kWorn[3]{.213f, -.037f, .063f}, kOutward = .07f;   // in the hips' frame, measured (its middle: between the hip joints)
static void wearSlate(uint64_t unitAt) {
    static float left[4]{}; static uint64_t told = 0; uint64_t skeleton = 0, world = 0, res = 0; uint16_t count = 0; Bone first; Pose link;
    if (!get(unitAt + 0x118, skeleton) || !skeleton || !get(skeleton, res) || !get(res + 0x3C, count) || !count || count > 64 || !get(skeleton + 0x20, world) || !world || !get(world, first) || !bones(link)) return;
    const auto& b = link.b; Turn hips; hips.x = at(b[bLegL]) - at(b[bLegR]); if (!unit(hips.x)) return;
    const Vec middle = (at(b[bLegL]) + at(b[bLegR])) * .5f, spine = at(b[bSpine]) - middle; hips.y = spine - hips.x * dot(spine, hips.x); if (!unit(hips.y)) return; hips.z = cross(hips.x, hips.y);
    const bool ours = !memcmp(left, first.at, sizeof(left)); const Vec from = at(first) - middle, d = Vec{dot(from, hips.x), dot(from, hips.y), dot(from, hips.z)} - Vec{kWorn[0], kWorn[1], kWorn[2]};
    const float off = std::sqrt(dot(d, d)), out = kOutward * std::clamp((.2f - off) / .1f, 0.f, 1.f);
    if (const uint64_t time = GetTickCount64(); time - told >= 1000) {told = time; note("{\"event\":\"slate\",\"bones\":%u,\"at\":[%.3f,%.3f,%.3f],\"out\":%.3f,\"ours\":%d}", count, d[0] + kWorn[0], d[1] + kWorn[1], d[2] + kWorn[2], out, ours);}
    if (ours || !(out > 0)) return;   // not placed anew since: once is enough
    for (uint32_t i = 0; i < count; i++) {Bone one; if (!get(world + 0x40ull * i, one)) return; for (int k = 0; k < 3; k++) one.at[k] += hips.x[k] * out; memcpy(reinterpret_cast<void*>(world + 0x40ull * i + 0x30), one.at, sizeof(one.at)); if (!i) memcpy(left, one.at, sizeof(left));}
}

// Steve for this frame, on the drawing thread: the standing body, posed. feet: where the game has Link.
static std::shared_ptr<const scene::Batches> pose(const scene::World& world, float feet[3]) {
    static uint64_t told = 0; const uint64_t time = GetTickCount64(); const bool tell = time - told >= 1000; if (tell) told = time;
    const auto& still = world.standing; if (!still) {if (tell) note("{\"event\":\"scene_body\",\"refused\":\"no standing body\"}"); return nullptr;}
    Pose link; Part part[7]; if (!bones(link) || !parts(link, part)) {if (tell) note("{\"event\":\"scene_body\",\"refused\":\"bones\",\"why\":%d}", why); return nullptr;}
    auto out = std::make_shared<scene::Batches>(); out->list = still->list; out->count = uint32_t(still->rows.size()); if (!(out->mem = scene::take(scene::host, still->rows.size() * sizeof(p::RenVertex)))) return nullptr;
    auto to = reinterpret_cast<p::RenVertex*>(out->mem->data()); memcpy(to, still->rows.data(), still->rows.size() * sizeof(p::RenVertex));
    for (auto& one : still->list) {
        const Part& q = part[std::min<uint32_t>(one.flags >> 8 & 15, 6)];
        for (uint32_t i = one.first; i < one.first + one.count; i++) {const auto& v = still->rows[i]; const Vec w = q.at + of(q.turn, Vec{v.x, v.y, v.z} - q.pivot) * kShrink; to[i].x = w[0]; to[i].y = w[1]; to[i].z = w[2];}
    }
    for (int k = 0; k < 3; k++) feet[k] = link.actor[3 + 4 * k];
    if (tell) note("{\"event\":\"scene_body\",\"vertices\":%u,\"root_up\":%.3f,\"ankles_up\":[%.3f,%.3f]}", out->count, link.b[bRoot].at[1] - feet[1], link.b[bAnkleL].at[1] - feet[1], link.b[bAnkleR].at[1] - feet[1]);
    return out;
}
}
