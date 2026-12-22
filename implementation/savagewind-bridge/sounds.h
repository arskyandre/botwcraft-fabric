// The game's sounds that do not fit Steve.
// "WindDirect", the wind in Link's ears, plays while the wind that meets him is over 8: the weather's and his own speed in
// one. Steve walks into any breeze as fast as that, and it sounded like a fall while he only walked or stood. The game's
// table of sounds (SLink2DB) has a rule for this one alone, with a limit of its own; it is as the game made it while Steve
// falls or flies, and out of reach else.
#pragma once
namespace sounds {
namespace p = botwcraft::proto;
constexpr uint64_t kSystem = 0x1d6f250;      // in the main program: a pointer to the pointer to xlink2's system of sounds
constexpr uint32_t kMagic = 0x4b4e4c58, kSize = 0x5cbfac; constexpr uint64_t kLimit = 0x564014 + 0xd530;   // the table; the limit's place in it: kind, comparison, -1, value
constexpr float kOwn = 8, kNever = 1e6f, kFalls = 8, kFlies = 12;   // metres a second
static void tick() {
    static bool gone = false; static uint64_t told = 0; if (gone) return;
    uint64_t at = 0, system = 0, holder = 0, table = 0; uint32_t magic = 0, size = 0;
    if (!get(calls::kMain + kSystem, at) || !at || !get(at, system) || !system || !get(system + 8, holder) || !holder || !get(holder + 0x88, table) || !table || !get(table, magic) || magic != kMagic) return;
    struct {uint32_t kind, how, of; float value;} limit{}; const bool right = get(table + 4, size) && size == kSize && get(table + kLimit, limit) && limit.kind == 0 && limit.how == 0x202 && limit.of == ~0u && (limit.value == kOwn || limit.value == kNever);
    if (told != table) {told = table; note("{\"event\":\"wind_sound\",\"found\":%d,\"size\":%u,\"limit\":%.1f}", right, size, limit.value);}
    if (!right) {gone = true; return;}
    float want = kOwn; p::McState mc{};
    if (control::mode == control::kLead && control::minecraft(mc) && mc.tickMs > 1) {
        const double each = kScale * 1000 / mc.tickMs, v[3]{(mc.curX - mc.prevX) * each, (mc.curY - mc.prevY) * each, (mc.curZ - mc.prevZ) * each};
        if (v[1] > -kFalls && std::hypot(v[0], v[1], v[2]) < kFlies) want = kNever;
    }
    if (limit.value != want) *reinterpret_cast<float*>(table + kLimit + 12) = want;
}
static int hook() {calls::each.push_back(tick); return 1;}
}
