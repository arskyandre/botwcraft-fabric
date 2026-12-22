// Steve's arrow that ends on something of the game's: one of the game's own arrows of the same kind flies the last bit of
// the same way, so that all it does there (fire in the grass, ice, a shock, a blast, a switch, a rope) is the game's.
//
// The game makes the arrow (ActorCreator::requestCreateActor, 1535b10) and it waits where it was made. In its waiting it looks
// at a "card" (+0xC30): from where, to where, how fast, how strong, and at +0xC7A "go"; with that it launches itself
// (92ce7c). The game's own shooters without a bow use the same card.
#pragma once
namespace arrows {
namespace p = botwcraft::proto;
struct Card {float from[3], to[3], speed, accel, aim, gravity, fallAccel, fallAim, charge, ofPower, power, range, rate; uint32_t attributes;};
static_assert(offsetof(Card, speed) == 0x18 && offsetof(Card, charge) == 0x30 && offsetof(Card, attributes) == 0x44);
constexpr uint64_t kCard = 0xC30, kGo = 0xC7A, kDelay = 0xCA0;
constexpr const char* kNames[]{"NormalArrow", "FireArrow", "IceArrow", "ElectricArrow", "BombArrow_A", "AncientArrow"};
constexpr float kRun = 1.5f;   // of its flight that is flown, the game's units
struct Shot {int kind = 0; float at[3]{}, line[3]{}; uint64_t since = 0, actor = 0, launched = 0; uint32_t id = 0; bool made = false;};
static std::mutex lock; static std::vector<Shot> shots; static std::vector<uint32_t> used;

// What the creation asks for besides the name: its place under the key "@P" (ksys::act::InstParamPack's buffer).
#pragma pack(push, 1)
struct Pack {uint64_t none[2]{}; uint16_t count = 1, size = 21; uint64_t key = 0; uint8_t type = 4; float place[3]{};};
#pragma pack(pop)
static_assert(sizeof(Pack) == 41);
static bool make(const Shot& s) {
    
    static calls::String key("@P"); static Pack packs[8]; static int turn = 0; auto& pack = packs[turn++ % 8]; pack = {}; pack.key = reinterpret_cast<uint64_t>(key.text);
    for (int k = 0; k < 3; k++) pack.place[k] = s.at[k] - s.line[k] * kRun;
    uint64_t a = 0, creator = 0, b = 0, heap = 0; get(calls::kMain + 0x1d66550, a); get(a, creator); get(calls::kMain + 0x1d66558, b); get(b, b); get(b + 0x28, heap);
    return creator && heap && calls::call(0x1535b10, {creator, reinterpret_cast<uint64_t>(kNames[s.kind]), heap, 0, reinterpret_cast<uint64_t>(&pack), 0, 1}) & 1;
}
static void launch(Shot& s) {
    Card c{}; for (int k = 0; k < 3; k++) {c.from[k] = s.at[k] - s.line[k] * kRun; c.to[k] = s.at[k] + s.line[k];}
    c.speed = 20; c.charge = 1; c.range = 50; c.rate = 1; c.ofPower = s.kind ? 0.f : 1.f; c.power = s.kind ? 1.f : 5.f;   // the arrow's own effect is what counts: the blow itself was Minecraft's
    memcpy(reinterpret_cast<void*>(s.actor + kCard), &c, sizeof(c)); *reinterpret_cast<uint8_t*>(s.actor + 0xC79) = 0; *reinterpret_cast<float*>(s.actor + kDelay) = 0; *reinterpret_cast<uint8_t*>(s.actor + kGo) = 1;
    s.launched = GetTickCount64();
}
static void tick() {
    std::lock_guard g(lock); if (shots.empty()) return; const uint64_t now = GetTickCount64(); bool waiting = false;
    for (auto& s : shots) {if (!s.made && now - s.since >= (s.kind ? 0u : 70u)) {s.made = true; if (!make(s)) s.since = 0;} waiting |= s.made && !s.actor;}
    if (waiting) actors::visit([&](uint64_t actor, const actors::Head& h, const char* name) {
        for (auto& s : shots) {
            if (!s.made || s.actor || strcmp(name, kNames[s.kind]) || std::find(used.begin(), used.end(), h.id) != used.end()) continue;
            float m[12]; if (!get(actor + control::kActorMatrix, m)) continue; float off = 0; for (int k = 0; k < 3; k++) off += std::abs(m[3 + 4 * k] - (s.at[k] - s.line[k] * kRun)); if (off > .6f) continue;
            s.actor = actor; s.id = h.id; used.push_back(h.id); if (used.size() > 64) used.erase(used.begin()); launch(s);
            note("{\"event\":\"arrow\",\"kind\":\"%s\",\"state\":\"launched\",\"id\":%u,\"after\":%llu,\"at\":[%.2f,%.2f,%.2f]}", name, h.id, (unsigned long long)(now - s.since), s.at[0], s.at[1], s.at[2]); return;
        }
    });
    std::erase_if(shots, [&](Shot& s) {
        if (!s.actor) {if (now - s.since < 1500) return false; note("{\"event\":\"arrow\",\"kind\":\"%s\",\"state\":\"not made\"}", kNames[s.kind]); return true;}
        if (now - s.launched < (s.kind ? 4000u : 250u)) return false;
        // Steve's own arrow is the one that stays: the game's plain one goes when it has struck, another when it went astray.
        actors::Head h; if (get(s.actor, h) && h.id == s.id && h.state != 3) calls::call(0x1514bac, {s.actor, 0}); return true;
    });
}
// From Minecraft, on the bridge's own thread: an arrow ended on the game's world (its flight's direction with it), and an
// arrow of a special kind ended on the game's world or on a creature.
static void landed(const p::McEvent& e) {
    const bool special = (e.flags & 0xFF) == p::kSwingArrowEffect; const int fire = int(e.flags >> 8 & 0xFF);
    if (special && (fire == 1 || fire == p::kArrowLight)) pouch::lightPot(float(control::toGame(e.a, 0)), float(control::toGame(e.b, 1)), float(control::toGame(e.c, 2)));
    Shot s; s.kind = special ? int(e.flags >> 8 & 0xFF) : 0; s.since = GetTickCount64(); if (s.kind >= int(std::size(kNames))) return;
    s.at[0] = float(control::toGame(e.a, 0)); s.at[1] = float(control::toGame(e.b, 1)); s.at[2] = float(control::toGame(e.c, 2));
    std::lock_guard g(lock); if (shots.size() >= 12) return;
    // Both are told of one arrow: the special kind takes the direction of the plain one, in its stead.
    auto same = std::find_if(shots.begin(), shots.end(), [&](auto& o) {return !o.made && s.since - o.since < 400 && std::abs(o.at[0] - s.at[0]) + std::abs(o.at[1] - s.at[1]) + std::abs(o.at[2] - s.at[2]) < .4f;});
    if (special && same != shots.end()) {same->kind = s.kind; return;}
    if (special) {
        const auto a = control::now(); if (!a.valid) return; float length = 0; const float eye[3]{float(a.feet[0]), float(a.feet[1]) + a.eyeHeight, float(a.feet[2])};
        for (int k = 0; k < 3; k++) {s.line[k] = s.at[k] - eye[k]; length += s.line[k] * s.line[k];} length = std::sqrt(length); if (!(length > .1f)) return; for (float& v : s.line) v /= length;
    } else {
        float pitch; memcpy(&pitch, &e.formId, 4); const float x = pitch / 57.29578f, y = e.d / 57.29578f; s.line[0] = std::sin(y) * std::cos(x); s.line[1] = std::sin(x); s.line[2] = std::cos(y) * std::cos(x);
    }
    for (float v : s.line) if (!std::isfinite(v)) return; for (float v : s.at) if (!std::isfinite(v)) return; shots.push_back(s);
}
static int hook() {calls::each.push_back(tick); return 1;}
}
