// What the bridge reads of the game: once per game frame, on the game's own thread.
// Addresses come from the named sites of the game library; offsets are the game's (version 1.9.0).
#pragma once
namespace game {
static uint64_t playerInfo = 0, worldMgr = 0;   // the game's pointers to its PlayerInfo and its world::Manager
constexpr uint64_t eventManager = 0x7001e3a638; // the game's pointer to its evt::Manager
static uint64_t dataAt = 0, dataSize = 0;       // the main program's data (main_data to main_end)

struct Sample {
    bool there = false;         // Link is in the world
    double at[3]{};             // where he stands (the game's metres)
    float hour = -1;            // the time of day, 0 to 24; -1 not known
    uint64_t frame = 0, qpc = 0;
};
static std::mutex lock;
static Sample shared;
static Sample latest() {std::lock_guard g(lock); return shared;}
static std::atomic<float> askedHour{-1.f};   // Minecraft's /time set, for the next frame

// ksys::world::TimeMgr, the first of the world manager's: mTime (15 a game hour), mTimeForAocFieldSkyEnv, mNewTime
// (-1, or the time that the next update takes, as the game's own setTime does), mTimeStep.
static uint64_t timeOfDay() {
    uint64_t manager = 0, list = 0, time = 0; uint32_t count = 0; float v[4];
    if (!get(worldMgr, manager) || !get(manager + 0x5C0, count) || !count || !get(manager + 0x5C8, list) || !get(list, time)) return 0;
    if (!get(time + 0xB8, v) || !(v[0] >= 0 && v[0] < 360.5f) || !(v[2] == -1.f || (v[2] >= 0 && v[2] <= 360.f))) return 0;
    return time + 0xB8;
}
static void frame() {
    Sample s; LARGE_INTEGER q; QueryPerformanceCounter(&q); s.qpc = uint64_t(q.QuadPart);
    static uint64_t n = 0; s.frame = ++n;
    uint64_t info = 0; float p[3]{};
    // PlayerInfo holds zeros on the title screen and while a world loads.
    if (get(playerInfo, info) && get(info + 0x88, p) && std::isfinite(p[0] + p[1] + p[2]) && (p[0] || p[1] || p[2])) {
        s.there = true; for (int i = 0; i < 3; i++) s.at[i] = p[i];
    }
    if (uint64_t t = s.there ? timeOfDay() : 0) {
        float now = *reinterpret_cast<float*>(t); s.hour = std::fmod(now / 15.f, 24.f);
        if (float asked = askedHour.exchange(-1.f); asked >= 0) {
            *reinterpret_cast<float*>(t + 8) = std::fmod(asked, 24.f) * 15.f;
            note("{\"event\":\"world_time\",\"state\":\"set\",\"hour\":%.4g,\"was\":%.4g}", asked, s.hour);
        }
    }
    std::lock_guard g(lock); shared = s;
}
}
