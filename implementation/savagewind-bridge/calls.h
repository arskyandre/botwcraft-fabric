// The game's own functions, called by the bridge.
// Savage Wind's runtime calls functions of the game with guest_call, on a copy of the state of the game's thread that
// is running. The game gives such a moment once a frame, in the update of its main screen (quick_drop_action_tick,
// Savage Wind's own place for this). Work for the game waits in a queue and is done there, one frame's worth at a time.
#pragma once
#include <variant>
namespace calls {
constexpr uint64_t kMain = 0x7000000000;
static const sw::Cpu* running = nullptr;   // the thread's state while the queue is worked on
static void (*guest)(sw::Cpu*, uint64_t) = nullptr;
// One call of the function at `offset` in the main program: whole numbers and pointers, then floats.
struct Floats {float v[4]{}; int n = 0;};
static uint64_t call(uint64_t offset, std::initializer_list<uint64_t> values, Floats floats = {}) {
    alignas(16) static thread_local uint8_t room[4][sizeof(sw::Cpu)]; static thread_local int depth = 0;
    if (!running || depth >= 4) return 0;
    auto cpu = reinterpret_cast<sw::Cpu*>(room[depth]); memcpy(cpu, running, sizeof(sw::Cpu)); cpu->sp -= 0x200 * (depth + 1);
    int i = 0; for (auto v : values) if (i < 8) cpu->x[i++] = v;
    for (int k = 0; k < floats.n; k++) {cpu->v[k] = 0; memcpy(&cpu->v[k], &floats.v[k], 4);}
    depth++; guest(cpu, kMain + offset); depth--; return cpu->x[0];
}
// The game's own string object (sead::SafeString): its class and where its text is.
struct String {uint64_t table = 0; const char* text = nullptr; explicit String(const char* t) : text(t) {get(kMain + 0x1d66260, table); uint64_t at = table; table = at + 0x10;} operator uint64_t() const {return reinterpret_cast<uint64_t>(this);}};
template <class T> static T data(uint64_t offset) {T v{}; get(kMain + offset, v); return v;}   // a value in the main program's data

static std::mutex lock; static std::vector<std::function<void()>> queue; static std::atomic<uint64_t> ticks{0};
static void later(std::function<void()> work) {std::lock_guard g(lock); if (queue.size() < 256) queue.push_back(std::move(work));}
static std::vector<void (*)()> each;   // done every time
static void (*tickBefore)(sw::Cpu*) = nullptr;
static void tick(sw::Cpu* cpu) {
    ticks++; running = cpu; std::vector<std::function<void()>> now; {std::lock_guard g(lock); now.swap(queue);}
    for (auto& w : now) w();
    for (auto f : each) f();
    running = nullptr; tickBefore(cpu);
}
// lab/input.txt "call <offset, hex> <values>": 12, 0x7000001000, s:Text (a string object), f:1.5, *<offset> (what is kept there in the main program)
static void asked(std::istream& in) {
    std::string word; in >> word; const uint64_t offset = strtoull(word.c_str(), nullptr, 16); auto words = std::make_shared<std::vector<std::string>>(); while (in >> word) words->push_back(word);
    later([=] {
        std::deque<String> texts; uint64_t v[8]{}; int n = 0; Floats f;
        for (auto& w : *words) {
            if (w.starts_with("f:")) {if (f.n < 4) f.v[f.n++] = strtof(w.c_str() + 2, nullptr);}
            else if (n < 8) {if (w.starts_with("s:")) {texts.emplace_back(w.c_str() + 2); v[n++] = texts.back();} else if (w[0] == '*') v[n++] = data<uint64_t>(strtoull(w.c_str() + 1, nullptr, 16)); else v[n++] = strtoull(w.c_str(), nullptr, 0);}
        }
        const uint64_t out = call(offset, {v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]}, f); note("{\"event\":\"called\",\"at\":\"%llx\",\"gave\":%llu}", (unsigned long long)offset, (unsigned long long)out);
    });
}
static int hook(HMODULE gameLibrary) {
    guest = control::runtime<decltype(guest)>("guest_call"); tickBefore = control::runtime<decltype(tickBefore)>("quick_drop_action_tick");
    if (guest && tickBefore && replaceImport(gameLibrary, "quick_drop_action_tick", (void*)tick)) return 1;
    note("{\"event\":\"missing\",\"name\":\"quick_drop_action_tick\"}"); return 0;
}

// ---- the game's saved flags, by name ---------------------------------------------------------------------------------------
// ksys::gdt::Manager: *(+0x1d66478) is where its pointer is; +0xBE0 the flags as they are now, +0xBE8 whether checks are left out.
template <class T> static bool flag(const char* name, T& out) {
    uint64_t at = 0, manager = 0, handle = 0, param = 0; uint8_t loose = 0; if (!get(kMain + 0x1d66478, at) || !get(at, manager) || !get(manager + 0xBE0, handle) || !get(handle, param) || !get(manager + 0xBE8, loose)) return false;
    String s(name); alignas(8) uint8_t room[8]{}; const uint64_t f = std::is_same_v<T, bool> ? 0x11375ec : 0x1137684;
    if (!(call(f, {param, reinterpret_cast<uint64_t>(room), s, loose, 1}) & 1)) return false;
    memcpy(&out, room, sizeof(T)); return true;
}
}
