// The game's own screens while Steve plays: the runtime is asked before each one is drawn (rt_ui_layout_draw), so the
// ones that say what Link's buttons do, over Minecraft's own, are left out. Nothing of the game's is changed.
#pragma once
namespace hud {
static uint64_t screens = 0;   // where the game keeps its manager of screens (a site of the library's)
// SousaGuide: the hints of the controls of a new game; DoCommand: what A does here; MainShortCut: the cross's quick choices.
static const char* const kHidden[]{"SousaGuide_00", "DoCommand_00", "MainShortCut_00"};
static std::string nameOf(uint64_t screen) {uint64_t at = 0; char text[40]{}; if (!get(screen + 0xD0, at) || !read(at, text, 39)) return ""; for (char& c : text) if (c && (c < 32 || c > 126)) return ""; return text;}
static std::atomic<uint64_t> drawnBits[4]{}; static std::atomic<uint64_t> hiddenBits[4]{};
static bool bit(const std::atomic<uint64_t>* set, int i) {return i >= 0 && i < 256 && set[i / 64] >> (i % 64) & 1;}
static int numberOf(uint64_t screen) {
    uint64_t manager = 0, list = 0; int32_t count = 0; if (!screens || !get(screens, manager) || !get(manager + 0x28, count) || !get(manager + 0x30, list) || count <= 0 || count > 1024) return -1;
    static std::unordered_map<uint64_t, int> known; static uint64_t of = 0; if (of != list) {of = list; known.clear();}   // the game's drawing thread only
    if (auto k = known.find(screen); k != known.end()) return k->second;
    for (int i = 0; i < count; i++) {uint64_t s = 0; if (get(list + i * 8, s) && s == screen) return known[screen] = i;}
    return -1;
}
static void (*drawBefore)(uint64_t*, void (*)(uint64_t*)) = nullptr;
static void draw(uint64_t* cpu, void (*native)(uint64_t*)) {
    const int n = numberOf(cpu[0]);
    if (n >= 0 && n < 256 && !bit(drawnBits, n)) {drawnBits[n / 64] |= 1ull << (n % 64); const auto name = nameOf(cpu[0]);
        for (auto hide : kHidden) if (name == hide) hiddenBits[n / 64] |= 1ull << (n % 64);
        note("{\"event\":\"screen_drawn\",\"number\":%d,\"name\":\"%s\",\"at\":%llu}", n, name.c_str(), (unsigned long long)cpu[0]);
    }
    if (control::mode == control::kLead && bit(hiddenBits, n)) return;
    drawBefore(cpu, native);
}
static int hook(HMODULE game, uint64_t manager) {
    screens = manager; drawBefore = control::runtime<decltype(drawBefore)>("rt_ui_layout_draw");
    if (drawBefore && replaceImport(game, "rt_ui_layout_draw", (void*)draw)) return 1;
    note("{\"event\":\"missing\",\"name\":\"rt_ui_layout_draw\"}"); return 0;
}
}
