// The game's own screens while Steve plays: the runtime is asked before each one is drawn (rt_ui_layout_draw), so the
// ones that say what Link's buttons do, over Minecraft's own, are left out. Nothing of the game's is changed.
#pragma once
namespace hud {
static uint64_t screens = 0;   // where the game keeps its manager of screens (a site of the library's)
// SousaGuide: the hints of the controls of a new game; MainShortCut: the cross's quick choices. What A does here (DoCommand) is shown, with the key it has now (prompt.h).
static const char* const kHidden[]{"SousaGuide_00", "MainShortCut_00"};
static std::string nameOf(uint64_t screen) {uint64_t at = 0; char text[40]{}; if (!get(screen + 0xD0, at) || !read(at, text, 39)) return ""; for (char& c : text) if (c && (c < 32 || c > 126)) return ""; return text;}
static std::atomic<uint64_t> drawnBits[4]{}; static std::atomic<uint64_t> hiddenBits[4]{};
static bool bit(const std::atomic<uint64_t>* set, int i) {return i >= 0 && i < 256 && set[i / 64] >> (i % 64) & 1;}
static int numberOf(uint64_t screen) {
    uint64_t manager = 0, list = 0; int32_t count = 0; if (!screens || !get(screens, manager) || !get(manager + 0x28, count) || !get(manager + 0x30, list) || count <= 0 || count > 1024) return -1;
    static std::unordered_map<uint64_t, int> known; static uint64_t of = 0; if (of != list) {of = list; known.clear();}   // the game's drawing thread only
    if (auto k = known.find(screen); k != known.end()) {uint64_t s = 0; if (k->second < count && get(list + k->second * 8, s) && s == screen) return k->second; known.erase(k);}   // a new screen may lie where a closed one did
    for (int i = 0; i < count; i++) {uint64_t s = 0; if (get(list + i * 8, s) && s == screen) return known[screen] = i;}
    return -1;
}
// Link's hearts and stamina are Steve's, and Minecraft shows them: the game's own row of hearts and its wheels (the second is
// for extra stamina; they hang by Link's head, where Steve's eyes are) are left out while he plays. They are panes of two
// screens, found by the game's own search (f6f800) and only then hidden: the bit "visible" (+0x58) is down while Steve leads.
struct Pane {uint64_t name; const char* text; uint64_t at = 0, table = 0;};
struct Screen {const char* name; std::vector<Pane> panes; std::atomic<uint64_t> drawn{0}; uint64_t of = 0;};
static Screen own[2]{{"MainScreen_00", {{0x163ff62, "Pa_HeartGauge_00"}}}, {"MainScreen3D_00", {{0x162eadc, "Pa_Ganbari_00"}, {0x164b965, "Pa_GanbariEx_00"}}}};
static void gauges() {
    for (auto& s : own) {
        const uint64_t screen = s.drawn; if (!screen) continue;
        if (s.of != screen) {
            s.of = screen; uint64_t layout = 0, root = 0; const bool there = get(screen + 0x30, layout) && layout && get(layout + 0x18, root) && root; int found = 0;
            for (auto& p : s.panes) {
                char text[25]{}; p.at = there ? calls::call(0xf6f800, {screen, calls::kMain + p.name}) : 0; p.table = 0;
                if (p.at && (!read(p.at + 0xB8, text, 24) || strcmp(text, p.text) || !get(p.at, p.table))) p.at = 0;
                found += p.at != 0;
            }
            note("{\"event\":\"gauges_shown\",\"screen\":\"%s\",\"found\":%d,\"of\":%d}", s.name, found, int(s.panes.size()));
        }
        for (auto& p : s.panes) {
            uint64_t now = 0; uint8_t flags = 0; if (!p.at || !get(p.at, now) || now != p.table || !get(p.at + 0x58, flags)) continue;
            const uint8_t want = control::mode == control::kLead || control::inScene ? flags & ~1 : flags | 1; if (want != flags) *reinterpret_cast<uint8_t*>(p.at + 0x58) = want;
        }
    }
}
static void (*drawBefore)(uint64_t*, void (*)(uint64_t*)) = nullptr;
static void draw(uint64_t* cpu, void (*native)(uint64_t*)) {
    const int n = numberOf(cpu[0]);
    if (n >= 0 && n < 256 && !bit(drawnBits, n)) {drawnBits[n / 64] |= 1ull << (n % 64); const auto name = nameOf(cpu[0]); for (auto& s : own) if (name == s.name) s.drawn = cpu[0];
        for (auto hide : kHidden) if (name == hide) hiddenBits[n / 64] |= 1ull << (n % 64);
        note("{\"event\":\"screen_drawn\",\"number\":%d,\"name\":\"%s\",\"at\":%llu}", n, name.c_str(), (unsigned long long)cpu[0]);
    }
    if (control::mode == control::kLead && bit(hiddenBits, n)) return;
    drawBefore(cpu, native);
}
static int hook(HMODULE game, uint64_t manager) {
    calls::each.push_back(gauges); screens = manager; drawBefore = control::runtime<decltype(drawBefore)>("rt_ui_layout_draw");
    if (drawBefore && replaceImport(game, "rt_ui_layout_draw", (void*)draw)) return 1;
    note("{\"event\":\"missing\",\"name\":\"rt_ui_layout_draw\"}"); return 0;
}
}
