// Steve leads: Minecraft's player walks, looks and fights, and the game follows him.
//
//  - Keyboard and mouse. Savage Wind takes them from SDL; the bridge stands before SDL_PollEvent and gives Minecraft
//    what is Minecraft's (SDL's own key codes are the protocol's). While a screen or an event of the game's is up,
//    everything stays Savage Wind's: its menus have a mouse pointer of their own.
//  - The camera. The game's camera hands its look-at to the runtime once a frame (rt_lookat), before anything reads
//    it; Steve's eyes are written there, so drawing, culling, weather and sound all have the same view.
//  - Link's body. Before each physics step it is given the speed that brings it to Steve's place in that step, so it
//    keeps its weight and pushes what it walks into. Too far behind, it is put there.
//  - Link's stick. It follows Steve's steps, so that the game runs its own walk, run and crouch: enemies hear them.
#pragma once
namespace control {
namespace p = botwcraft::proto;
static HMODULE exe = nullptr; static bool known = false;   // known: this very build of savagewind.exe
template <class F> static F runtime(const char* name) {return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(exe, name)));}

enum Mode {kOff = 0 /* no world, or a screen of the game's */, kFollow = 1 /* Steve is put where Link is */, kLead = 2};
static std::atomic<int> mode{kOff}; static std::atomic<bool> wanted{true}, minecraftScreen{false}, minecraftThere{false};
static std::atomic<int> screen{0};   // which of the game's own screens is up (bits), 0 none
static std::atomic<float> yaw{0}, pitch{0}, sensitivity{.5f}; static std::atomic<bool> lookSet{false};

// Link's own object (ksys::act::Actor; its fields in the public decompilation, checked in the running game).
constexpr uint64_t kActorMatrix = 0x398, kActorLife = 0x848, kActorState = 0xCEC;
enum State : uint32_t {kInAir = 2, kCrouching = 4, kLadder = 1 << 4, kWall = 1 << 7, kSwimming = 1 << 10, kGlider = 1 << 15, kRagdoll = 1 << 19, kRiding = 1 << 20, kHit = 1u << 31};
constexpr uint32_t kNotDriven = kWall | kGlider | kRagdoll | kRiding;   // Link moves by himself in these, up to a leash
static std::atomic<uint64_t> link{0}; static std::atomic<uint32_t> linkState{0};
constexpr uint32_t kFree = 3 << 27;   // Link stands or walks as the player wants; not while he does something of his own
static std::atomic<uint64_t> askedAt{0}; static std::atomic<bool> acts{false};   // when G was pressed, and whether Link now does what it asked for
static void readLink() {
    uint64_t info = 0, actor = 0; uint32_t bits = 0; char name[14]{}; uint64_t text = 0;
    if (!get(game::playerInfo, info) || !get(info + 0x60, actor) || !get(actor + 0x10, text) || !read(text, name, 13) || memcmp(name, "GameROMPlayer", 13) || !get(actor + kActorState, bits)) {link = 0; linkState = 0; return;}
    link = actor; linkState = bits;
}

// Where Steve is in this frame of the game: one sample for the body, the camera and what is drawn of him.
struct Applied {bool valid = false; double feet[3]{}, mc[3]{}; float eyeHeight = 0; p::McState state{}; uint64_t frame = 0;};
static std::mutex appliedLock; static Applied applied;
static Applied now() {std::lock_guard g(appliedLock); return applied;}

struct Stage {uint32_t teleport = 1; double at[3]{0, 100, 0}; bool waiting = false; uint64_t since = 0;};
static std::mutex stageLock; static Stage stage;
static Stage staged() {std::lock_guard g(stageLock); return stage;}
static void put(const double* mc) {std::lock_guard g(stageLock); std::copy_n(mc, 3, stage.at); stage.teleport++; stage.waiting = true; stage.since = GetTickCount64();}

// Steve's state as Minecraft wrote it last. Minecraft may be stopped in the middle of writing (Windows, or Java clearing its
// memory): the state before that one goes on being his, for a second at most. One such frame once took Steve out of the
// air: Link had the control again, and fell to his death.
static bool readState(p::McState& out) {
    if (!ipcBase) return false;
    auto from = reinterpret_cast<p::McState*>(ipcBase + p::kOffMcState);
    for (int i = 0; i < 400; i++) {   // some microseconds: a write is over sooner
        auto first = std::atomic_ref(from->seq).load(std::memory_order_acquire); if (first & 1) {YieldProcessor(); continue;}
        memcpy(&out, from, sizeof(out)); std::atomic_thread_fence(std::memory_order_acquire);
        if (first == std::atomic_ref(from->seq).load(std::memory_order_relaxed)) return out.seq != 0;
    }
    return false;
}

static bool minecraft(p::McState& out) {   // the game's thread only
    static p::McState last{}; static uint64_t at = 0; static bool missed = false; const uint64_t time = GetTickCount64();
    if (readState(out)) {last = out; at = time; missed = false; return true;}
    if (!at || !minecraftThere || time - at > 1000) return false;
    if (!missed) {missed = true; note("{\"event\":\"state_kept\"}");}
    out = last; return true;
}

// ---- the game's screens ---------------------------------------------------------------------------------------------
static int screensNow() {
    using Ask = bool (*)();
    static const Ask asks[]{runtime<Ask>("framepace_title_ui"), runtime<Ask>("framepace_loading_ui"), runtime<Ask>("framepace_menu_ui"), runtime<Ask>("framepace_map_ui"), runtime<Ask>("framepace_dialogue_ui"),
                            runtime<Ask>("framepace_in_event"), runtime<Ask>("framepace_paused"), runtime<Ask>("framepace_quick_ui"), runtime<Ask>("framepace_dlc_ui"), runtime<Ask>("menu_is_open")};
    int bits = 0; for (int i = 0; i < int(std::size(asks)); i++) if (asks[i] && asks[i]()) bits |= 1 << i;
    return bits;
}

// Link is not there to be seen while Steve leads: the drawing units of his model, and of what he wears and carries, have
// their "visible" bit off, so the game draws them in no pass, its shadow maps included. (His opacity at 0 left his
// shadow, and his shape still stood before Minecraft's water.) Everything else of him goes on as before.
constexpr uint64_t kActorModel = 0x4E0, kUnitFlags = 0xC; constexpr uint32_t kUnitVisible = 1;
static std::vector<uint64_t> hiddenUnits;
static std::atomic<bool> inScene{false};   // the game shows a scene or a talk of its own, with Steve in Link's place (demo.h)
static void unitsOf(uint64_t actor, std::vector<uint64_t>& out) {
    uint64_t model = 0, list = 0, unit = 0; uint32_t count = 0;
    if (!get(actor + kActorModel, model) || !get(model + 0x30, list) || !get(model + 0x38, count) || count > 64) return;
    for (uint32_t i = 0; i < count; i++) if (get(list + 0x20 * i, unit) && unit && !(unit & 7)) out.push_back(unit);
}
// The game gives the slate the visibility of Link's body anew in every frame. So it is made visible again after that, when the
// frame's camera is set.
static uint64_t slateUnits[4]{};   // the game's thread only
static void (*slateWorn)(uint64_t unit) = nullptr;   // puts it where Steve's hip is (demo.h)
static void showSlate() {
    if (!inScene) return;
    for (auto unit : slateUnits) if (uint32_t flags = 0; unit && get(unit + kUnitFlags, flags) && !(flags & kUnitVisible)) *reinterpret_cast<uint32_t*>(unit + kUnitFlags) = flags | kUnitVisible;
}
static void hideLink() {
    const uint64_t actor = link; std::vector<uint64_t> units, slate; const bool hide = mode == kLead || inScene;
    if (actor && (hide || !hiddenUnits.empty())) {
        unitsOf(actor, units); auto linked = [&](uint64_t at) {uint64_t data = 0, other = 0; if (get(actor + at, data) && data && get(data + 72, other) && other) unitsOf(other, units);};
        for (uint64_t at = 0xB98; at <= 0xBC8; at += 0x18) linked(at);      // sword, shield, bow
        for (uint64_t at = 0x23F0; at <= 0x2440; at += 0x10) linked(at);    // what he wears, the Sheikah slate
        if (uint64_t data = 0, other = 0; inScene && get(actor + 0x2440, data) && data && get(data + 72, other) && other) unitsOf(other, slate);   // the slate is seen in a scene: at his hip, in his hand
    }
    std::vector<uint64_t> kept;
    for (auto unit : units) {
        uint32_t flags = 0; if (!get(unit + kUnitFlags, flags)) continue; const bool ours = std::find(hiddenUnits.begin(), hiddenUnits.end(), unit) != hiddenUnits.end();
        if (hide && std::find(slate.begin(), slate.end(), unit) == slate.end()) {if (flags & kUnitVisible) *reinterpret_cast<uint32_t*>(unit + kUnitFlags) = flags & ~kUnitVisible; else if (!ours) continue; kept.push_back(unit);}
        else if (ours) *reinterpret_cast<uint32_t*>(unit + kUnitFlags) = flags | kUnitVisible;
    }
    hiddenUnits.swap(kept); for (size_t i = 0; i < std::size(slateUnits); i++) slateUnits[i] = i < slate.size() ? slate[i] : 0;
    showSlate();
}

// ---- once a frame, on the game's thread --------------------------------------------------------------------------------
static double toMc(double v, int k) {return (v - kAnchor[k]) / kScale + kOrigin[k];}
static double toGame(double v, int k) {return (v - kOrigin[k]) * kScale + kAnchor[k];}
struct Told {std::atomic<uint64_t> drives{0}, places{0}; std::atomic<float> error{0}, worst{0}, step{1 / 60.f}, push{0};};
static Told told;
static float lastPlace[3]{}; static bool lastKnown = false;
// The event that runs (a scene, a talk): the manager's own word for it, its name at +0x68. Told when it changes.
constexpr uint64_t kRunning = 0x1d2b8;
static bool eventNow() {
    static uint64_t was = 0; uint64_t manager = 0, event = 0; if (!get(game::eventManager, manager) || !manager || !get(manager + kRunning, event)) event = 0;
    if (event != was) {uint64_t text = 0; char name[48]{}; if (event && get(event + 0x68, text) && text) read(text, name, 47); for (char& c : name) if (c && !isalnum(uint8_t(c)) && c != '_' && c != '-') c = '?'; note("{\"event\":\"game_event\",\"on\":%d,\"name\":\"%s\"}", event != 0, name); was = event;}
    return event != 0;
}
// Link is brought to a place of the game's and held there until its ground has come and Steve leads again (eight seconds
// at most). Savage Wind's own "teleport" finds his place by trying numbers all over the memory, the running stack too, and
// at times the game dies of it.
struct Trip {float to[3]{}; std::atomic<uint64_t> since{0};};
static Trip trip;
static bool onTrip() {const uint64_t since = trip.since; return since && GetTickCount64() - since < 8000;}
static void go(const float* to) {std::copy_n(to, 3, trip.to); trip.since = GetTickCount64();}
// Steve is let go when Minecraft has the ground he is put on: where Link stands, something under his feet; where he hangs in
// the air or swims, the land around. Four seconds at most (nothing is there that the bridge can read). If he fell meanwhile, he is put back first.
static double ledTo[3]{}; static uint32_t ledIn = ~0u;   // where Steve led last, and in which world
static bool resumes(const double* link) {return ledIn == ground::epoch && std::hypot(link[0] - ledTo[0], link[1] - ledTo[1], link[2] - ledTo[2]) < 12;}
static bool firmGround(const Stage& st, const double* link, const p::McState& mc, uint64_t time) {
    static uint64_t since = 0, last = 0; if (time - last > 1000) since = time;
    last = time; const auto f = ground::firmAt(); const bool here = std::hypot(f.at[0] - st.at[0], f.at[1] - st.at[1], f.at[2] - st.at[2]) < 1;
    const bool stands = !(linkState & (kInAir | kSwimming | kNotDriven)); const uint64_t waited = time - since;
    // Minecraft's own blocks carry him too (a tower, a bridge): there is no ground of the game's to wait for then.
    const bool carried = waited > 150 && (mc.flags & p::kMcOnGround);
    // High in the air where he led a moment ago (a menu, the map): the land there is known, nothing has to come first.
    const bool ready = carried || (here && f.sent && (stands ? f.drop < 1 : f.drop < 6 || waited > (resumes(link) ? 0 : 1500)));
    if (!ready && waited < (onTrip() ? 7500 : 4000)) return false;
    if (waited > 200 && std::hypot(link[0] - mc.curX, link[1] - mc.curY, link[2] - mc.curZ) > .3 && waited < 5000) {put(link); return false;}
    note("{\"event\":\"firm\",\"waited_ms\":%llu,\"ready\":%d,\"stands\":%d,\"drop\":%.3f}", (unsigned long long)waited, ready, stands, f.drop > 1e8 ? -1 : f.drop); last = 0; return true;
}
static void frame(const game::Sample& s) {
    static uint64_t followAt = 0, freeSince = 0; const uint64_t time = GetTickCount64(); readLink();
    const int up = s.there ? screensNow() : 0; if (screen.exchange(up) != up) note("{\"event\":\"screens\",\"bits\":%d,\"frame\":%llu}", up, (unsigned long long)s.frame);
    p::McState mc{}; const bool fresh = minecraft(mc) && (mc.flags & p::kMcInWorld) && minecraftThere;
    if (fresh) {sensitivity = mc.sensitivity; minecraftScreen = mc.flags & p::kMcScreenOpen;}
    double link[3]; for (int k = 0; k < 3; k++) link[k] = toMc(s.at[k], k);
    int next = mode; const bool event = s.there && eventNow();
    if (!s.there || !fresh) {next = kOff; freeSince = 0;}
    else if (up || event) {next = kOff; freeSince = 0;}
    else if (!freeSince) freeSince = time;
    if (next == kOff && freeSince && time - freeSince > 100) {put(link); next = kFollow;}
    if (next == kLead && !wanted) next = kFollow;
    static uint64_t tripOf = 0; if (onTrip()) {   // Steve goes along, once Link is there; without him leading, a second is enough
        const bool there = std::hypot(s.at[0] - trip.to[0], s.at[1] - trip.to[1], s.at[2] - trip.to[2]) < .5;
        if (tripOf != trip.since && there) {tripOf = trip.since; if (next != kOff) {put(link); next = kFollow;}}
        else if (tripOf == trip.since && (wanted ? mode == kLead : time - trip.since > 1000)) {note("{\"event\":\"went\",\"to\":[%.2f,%.2f,%.2f],\"ms\":%llu}", trip.to[0], trip.to[1], trip.to[2], (unsigned long long)(time - trip.since)); trip.since = 0;}
    }
    const auto st = staged(); const bool arrived = fresh && mc.teleportAck == st.teleport;
    if (next == kFollow) {
        const double away = std::hypot(link[0] - st.at[0], link[1] - st.at[1], link[2] - st.at[2]);
        if (away > (wanted ? .5 : .05) && time - followAt >= (wanted ? 500u : 100u)) {put(link); followAt = time;}
        else if (wanted && arrived && firmGround(st, link, mc, time)) {next = kLead; lastKnown = false; tickClock::reset(); note("{\"event\":\"lead\",\"link\":[%.3f,%.3f,%.3f],\"steve\":[%.3f,%.3f,%.3f]}", link[0], link[1], link[2], mc.curX, mc.curY, mc.curZ);}
    }
    Applied a; a.frame = s.frame;
    if (next == kLead) {
        LARGE_INTEGER f; QueryPerformanceFrequency(&f); double feet[3], eye = 0, ticks = 0; p::McState used{};
        if (tickClock::sample(mc, int64_t(s.qpc), f.QuadPart, feet, eye, used, ticks)) {
            a.valid = true; a.state = used; a.state.flags = mc.flags; a.state.cameraMode = mc.cameraMode; a.state.cameraDistance = mc.cameraDistance; a.state.fovDeg = mc.fovDeg;
            for (int k = 0; k < 3; k++) {a.mc[k] = feet[k]; a.feet[k] = toGame(feet[k], k);}
            a.eyeHeight = float(eye * kScale); std::copy_n(feet, 3, ledTo); ledIn = ground::epoch;
        }
        // The game put Link elsewhere by itself (a warp, back from a fall into nothing): Steve goes there.
        if (lastKnown) {
            const double jump = std::hypot(s.at[0] - lastPlace[0], s.at[1] - lastPlace[1], s.at[2] - lastPlace[2]);
            const double apart = a.valid ? std::hypot(s.at[0] - a.feet[0], s.at[1] - a.feet[1], s.at[2] - a.feet[2]) : 0;
            if (jump > 4 && apart > 4) {note("{\"event\":\"moved_by_game\",\"jump\":%.2f,\"apart\":%.2f}", jump, apart); put(link); next = kFollow; a.valid = false;}
        }
        for (int k = 0; k < 3; k++) lastPlace[k] = float(s.at[k]);
        lastKnown = true;
    }
    if (next != mode) note("{\"event\":\"mode\",\"was\":%d,\"now\":%d,\"screens\":%d,\"frame\":%llu}", mode.load(), next, up, (unsigned long long)s.frame);
    // A scene goes on being one until Steve leads again (he is put where it left Link first), three seconds at most.
    static uint64_t sceneAt = 0; bool shown = inScene; if (event && fresh && wanted && !(up & 3)) {shown = true; sceneAt = time;} else if (!s.there || !fresh || next == kLead || time - sceneAt > 3000) shown = false;
    if (shown != inScene) note("{\"event\":\"scene\",\"on\":%d,\"frame\":%llu}", shown, (unsigned long long)s.frame);
    inScene = shown; mode = next; hideLink(); std::lock_guard g(appliedLock); applied = a;
}

// ---- Link's body, before the step of the world of solid things -----------------------------------------------------------
constexpr uint64_t kMotion = 0x150, kLinear = kMotion + 0xE0, kPlace = physics::kTransform + 0x30, kSwept = kMotion + 0x60;
static std::atomic<uint64_t> linkBody{0};
// Where the game finds no ground right under Link (steps, edges, blocks) it goes on adding gravity to his speed, up to 60
// metres a second, though his body is held where Steve stands: the wind of a great fall is heard, and the next ground he
// touches hurts him like one. So he never falls faster than Steve does. A landing keeps its speed for a moment.
constexpr uint64_t kMover = 0x578, kMoverBody = 0x80, kMoverBodyClass = 0x7001d37b00, kFallSpeed = 0x234; constexpr float kSpare = 1;   // metres a second
static void noFalseFall(const p::McState& steve) {
    static float lowest = 0; static uint64_t lowestAt = 0; const uint64_t time = GetTickCount64();
    const float real = steve.tickMs > 1 ? std::min(0.f, float((steve.curY - steve.prevY) * kScale * 1000 / steve.tickMs)) : 0;
    if (real <= lowest || time - lowestAt > 300) {lowest = real; lowestAt = time;}
    uint64_t mover = 0, body = 0, type = 0; float fall = 0;
    if ((linkState & kNotDriven) || !link || !get(link + kMover, mover) || !mover || !get(mover + kMoverBody, body) || !body || !get(body, type) || type != kMoverBodyClass || !get(body + kFallSpeed, fall)) return;
    if (fall < lowest - kSpare) *reinterpret_cast<float*>(body + kFallSpeed) = lowest;
}
// What G asks for Link at times has to do himself: he walks to the middle of a door, a step or two, and only then it opens.
// Held where Steve stands he never came there, and gave up. So he is let go until he is done: three seconds at most, and not
// when Steve walks away. Steve sees nothing of it; Link is with him again in the next frame.
static bool actsAlone(const Applied& a, float away) {
    static uint64_t since = 0; static double from[3]{}; const uint64_t time = GetTickCount64();
    const bool own = !(linkState & (kFree | kInAir | kLadder | kSwimming | kNotDriven | kHit));
    static uint64_t busy = 0; static double busyAt[3]{}; if (own && !busy) {busy = time; std::copy_n(a.feet, 3, busyAt);}   // for the log: when the game has him do something
    else if (!own && busy) {if (time - busy > 60) note("{\"event\":\"busy\",\"ms\":%llu,\"asked\":%d,\"at\":[%.2f,%.2f,%.2f],\"state\":\"%x\"}", (unsigned long long)(time - busy), since != 0, busyAt[0], busyAt[1], busyAt[2], linkState.load()); busy = 0;}
    if (!since && own && time - askedAt < 400) {since = time; std::copy_n(a.feet, 3, from);}
    if (!since) return false;
    if (own && time - since < 3000 && away < 4 && std::hypot(a.feet[0] - from[0], a.feet[1] - from[1], a.feet[2] - from[2]) < 1) return acts = true;
    note("{\"event\":\"acted\",\"ms\":%llu,\"away\":%.2f,\"state\":\"%x\"}", (unsigned long long)(time - since), away, linkState.load()); since = 0; askedAt = 0; return acts = false;
}
static void step(uint64_t) {
    static float before[3]{}, speed[3]{}; static bool drove = false; static uint64_t of = 0;
    auto list = physics::solids(); if (!list) return;
    uint64_t body = 0; for (const auto& b : list->bodies) if (b.filter >> 31 == 0 && (b.filter & 31) == 3) {body = b.entity; break;}
    linkBody = body; const auto a = now(); float at[4];
    if (!body || !get(body + kPlace, at)) {drove = false; return;}
    if (drove && of == body) {   // how long the last step really was, from how far the body went
        const float went = std::hypot(at[0] - before[0], at[2] - before[2]), v = std::hypot(speed[0], speed[2]);
        if (v > 1.5f && went > 0) {const float dt = went / v; if (dt > .004f && dt < .05f) told.step = told.step + (dt - told.step) * .05f;}
    }
    if (onTrip()) {
        auto place = reinterpret_cast<float*>(body + kPlace), swept = reinterpret_cast<float*>(body + kSwept), velocity = reinterpret_cast<float*>(body + kLinear);
        for (int k = 0; k < 3; k++) {const float d = trip.to[k] - at[k]; place[k] += d; swept[k] += d; swept[4 + k] += d; velocity[k] = 0;}
        drove = false; return;
    }
    // Link in the air while the control goes back to Steve: he hangs there, or he would fall (to his death) meanwhile. Five seconds at most.
    static uint64_t hangs = 0; if (mode == kFollow && wanted && minecraftThere && (linkState & kInAir) && !(linkState & (kNotDriven | kSwimming))) {
        const uint64_t time = GetTickCount64(); if (!hangs) {hangs = time; note("{\"event\":\"hangs\"}");}
        if (time - hangs < 5000) {
            const auto st = staged(); auto place = reinterpret_cast<float*>(body + kPlace), swept = reinterpret_cast<float*>(body + kSwept), velocity = reinterpret_cast<float*>(body + kLinear);
            float d[3]; for (int k = 0; k < 3; k++) d[k] = float(toGame(st.at[k], k)) - at[k];
            const bool near_ = std::hypot(d[0], d[1], d[2]) < 5; for (int k = 0; k < 3; k++) {if (near_) {place[k] += d[k]; swept[k] += d[k]; swept[4 + k] += d[k];} velocity[k] = 0;}
            noFalseFall({}); drove = false; return;
        }
    } else if (mode != kFollow) hangs = 0;
    drove = false; if (mode != kLead || !a.valid) {acts = false; return;}
    noFalseFall(a.state);
    float to[3], d[3]; for (int k = 0; k < 3; k++) {to[k] = float(a.feet[k]); d[k] = to[k] - at[k];}
    const float away = std::hypot(d[0], d[1], d[2]); told.error = away; told.worst = std::max(told.worst.load(), away);
    if (!std::isfinite(away) || actsAlone(a, away)) return;
    auto velocity = reinterpret_cast<float*>(body + kLinear);
    if ((linkState & kNotDriven) && !((linkState & kNotDriven) == kWall && !(linkState & kLadder)) && away < 25) return;
    // Link faces where Steve looks: the body's turn, which the game takes for Link's in this same frame.
    {
        const float turn = -yaw / 57.29578f, sn = std::sin(turn), cs = std::cos(turn), sh = std::sin(turn / 2), ch = std::cos(turn / 2);
        const float columns[12]{cs, 0, -sn, 0, 0, 1, 0, 0, sn, 0, cs, 0}, q[8]{0, sh, 0, ch, 0, sh, 0, ch};
        memcpy(reinterpret_cast<void*>(body + physics::kTransform), columns, sizeof(columns)); memcpy(reinterpret_cast<void*>(body + kSwept + 0x20), q, sizeof(q));
    }
    if (away > .8f) {   // too far for one step: put there
        auto place = reinterpret_cast<float*>(body + kPlace); auto swept = reinterpret_cast<float*>(body + kSwept);   // the centres of mass before and after the last step
        for (int k = 0; k < 3; k++) {place[k] += d[k]; swept[k] += d[k]; swept[4 + k] += d[k]; velocity[k] = 0;}
        told.places++; return;
    }
    const float dt = std::clamp(told.step.load(), .004f, .05f);
    for (int k = 0; k < 3; k++) speed[k] = d[k] / dt;
    // Steve stands and Link, a few centimetres above the game's ground, is still falling to it (no rune then, no crouch):
    // down until he touches it. Not where only Minecraft has ground: tried for a moment every two seconds, and at once when Steve lands.
    static uint64_t fallingSince = 0; const uint64_t time = GetTickCount64();
    if (!(linkState & kInAir) || !(a.state.flags & p::kMcOnGround) || (linkState & kSwimming)) fallingSince = 0;
    else {if (!fallingSince) fallingSince = time; if ((time - fallingSince) % 2000 < 500 && d[1] < .15f) speed[1] = std::min(speed[1], -1.5f);}
    // What Steve walks against (what Minecraft's collision took from his step) Link presses against, and the game's physics
    // moves it: a boulder. Steve's box stops him before Link, who is round and slimmer, would touch: so Link leans that way,
    // farther and farther up to half a metre, till he touches and presses, as fast as Steve would walk. Nobody sees him.
    // The game lets only a walking Link move things: his stick goes on as well (pad).
    static float lean = 0; const float px = a.state.pushX, pz = a.state.pushZ, size = std::hypot(px, pz); const bool pushes = (a.state.flags & p::kMcPushing) && std::isfinite(size) && size > .05f && !(linkState & kSwimming);
    lean = pushes ? std::min(.5f, lean + 2.5f * dt) : 0; told.push = lean;
    if (pushes) {
        speed[0] += px / size * lean / dt; speed[2] += pz / size * lean / dt;
        const float most = std::clamp(size * float(kScale), 3.f, 9.f); if (const float fast = std::hypot(speed[0], speed[2]); fast > most) {speed[0] *= most / fast; speed[2] *= most / fast;}
    }
    for (int k = 0; k < 3; k++) {velocity[k] = speed[k]; before[k] = at[k];}
    drove = !pushes; of = body; told.drives++;   // a step against something says nothing of how long steps are
}

// ---- the camera --------------------------------------------------------------------------------------------------------
static float* fovFactor = nullptr; static float fovOwn = 1; static bool fovTaken = false;   // the runtime's factor for the game's field of view
static float written[3]{}; static bool wrote = false;   // the eye last given to the game
// Every camera of the game's comes by here: also those of the sun and the sky (at the world's origin, for their direction
// alone) and of the maps from above (1001 units up). Moved with the rest, the sun's drew its shadow maps along Steve's
// look. The view is the game's present camera, wherever it is: after a load or a far jump it is still at the old place.
// Of the others, the upright ones near Link count, and one that still holds Steve's eyes.
constexpr uint64_t kCameras = 0x7001d67a70, kPresentCamera = 0x108, kPauses = 0x7001e1611c; constexpr uint32_t kLandPause = 0x200;   // the bit: the game waits for land that is not loaded
static bool isView(uint64_t camera) {
    const auto a = now(); auto v = reinterpret_cast<const float*>(camera + 0x38);
    uint64_t holder = 0, cameras = 0, present = 0; if (get(kCameras, holder) && get(holder, cameras) && get(cameras + kPresentCamera, present) && present == camera) return true;
    if (!(std::abs(v[0]) + std::abs(v[1]) + std::abs(v[2]) > 1)) return false;
    if (a.valid && !(std::hypot(v[0] - a.feet[0], v[1] - a.feet[1], v[2] - a.feet[2]) < 100)) return false;
    return v[7] > .5f || (wrote && std::hypot(v[0] - written[0], v[1] - written[1], v[2] - written[2]) < .01f);
}
static void lookat(uint64_t camera) {
    const auto a = now(); auto v = reinterpret_cast<float*>(camera + 0x38);   // eye, target, up
    if (!lookSet && mode == kFollow) {   // Steve looks where the game's camera did
        const float f[3]{v[3] - v[0], v[4] - v[1], v[5] - v[2]}, l = std::hypot(f[0], f[1], f[2]);
        if (l > .01f) {yaw = std::atan2(-f[0], f[2]) * 57.29578f; pitch = -std::asin(std::clamp(f[1] / l, -1.f, 1.f)) * 57.29578f; lookSet = true;}
    }
    const bool lead = mode == kLead && a.valid;
    if (fovFactor) {
        if (lead && !fovTaken) {fovOwn = *fovFactor; fovTaken = true;}
        if (lead && a.state.fovDeg > 5 && a.state.fovDeg < 160) *fovFactor = a.state.fovDeg / 50;   // a factor of the angle; the game's own is 50 degrees from top to bottom
        else if (!lead && fovTaken) {*fovFactor = fovOwn; fovTaken = false;}
    }
    // The land is loaded around the camera, and the game stands still until there is land around Link: the camera must not
    // wait at the old place, or both wait for good (seen after a Continue far away, and after far jumps).
    uint32_t pauses = 0; float link[3]{}; const bool waits = !lead && get(kPauses, pauses) && (pauses & kLandPause) && control::link && get(control::link + 0x3A4, link[0]) && get(control::link + 0x3B4, link[1]) && get(control::link + 0x3C4, link[2]);
    if (waits) {
        const float by[3]{link[0] - v[0], link[1] + 1.6f - v[1], link[2] - v[2]}; if (std::hypot(by[0], by[1], by[2]) < 30) return;
        for (int k = 0; k < 3; k++) {v[k] += by[k]; v[3 + k] += by[k]; written[k] = v[k];}
        wrote = true; static uint64_t toldAt = 0; if (GetTickCount64() - toldAt > 1000) {toldAt = GetTickCount64(); note("{\"event\":\"camera_fetched\",\"by\":%.0f}", std::hypot(by[0], by[1], by[2]));}
        return;
    }
    if (!lead) return;
    float y = yaw / 57.29578f, x = pitch / 57.29578f; float forward[3]{-std::sin(y) * std::cos(x), -std::sin(x), std::cos(y) * std::cos(x)};
    float up[3]{-std::sin(y) * std::sin(x), std::cos(x), std::cos(y) * std::sin(x)}, eye[3]{float(a.feet[0]), float(a.feet[1]) + a.eyeHeight, float(a.feet[2])};
    if (a.state.cameraMode) {const float back = a.state.cameraMode == 2 ? -1.f : 1.f; for (int k = 0; k < 3; k++) {eye[k] -= forward[k] * back * a.state.cameraDistance * float(kScale); if (back < 0) forward[k] = -forward[k];}}
    float reach = std::hypot(v[3] - v[0], v[4] - v[1], v[5] - v[2]); if (!(reach > 1 && reach < 100)) reach = 4;
    for (int k = 0; k < 3; k++) {v[k] = eye[k]; v[3 + k] = eye[k] + forward[k] * reach; v[6 + k] = up[k]; written[k] = eye[k];}
    wrote = true;
}

// ---- Link's stick and buttons ------------------------------------------------------------------------------------------
enum Pad : uint64_t {kA = 1, kB = 2, kX = 4, kY = 8, kStickL = 0x10, kZL = 0x100, kPlus = 0x400, kMinus = 0x800};
static std::atomic<uint64_t> held{0};   // buttons of the game's held on the keyboard
// The runes (runes.h) have the mouse, some keys and the pad before Minecraft and Link's walk.
static bool (*buttonFirst)(uint8_t, bool) = nullptr; static bool (*wheelFirst)(int) = nullptr; static bool (*keyFirst)(uint32_t) = nullptr; static void (*padAlso)(uint64_t*) = nullptr;
static void pad(uint64_t* buttons, int32_t* lx, int32_t* ly) {
    *buttons |= held; const auto a = now(); if (mode != kLead || !a.valid) return;
    const auto& s = a.state; if (padAlso) padAlso(buttons);
    if (s.flags & p::kMcGuard) *buttons |= kZL;     // Steve's raised shield is Link's guard, and a click while it is up his parry
    if (s.flags & p::kMcParry) *buttons |= kA;
    const bool pushes = s.flags & p::kMcPushing; const double seconds = (s.tickMs > 1 ? s.tickMs : 50) / 1000.0, dx = s.curX - s.prevX + (pushes ? s.pushX * seconds : 0), dz = s.curZ - s.prevZ + (pushes ? s.pushZ * seconds : 0) /* where he goes, or would without what he pushes */; const float speed = float(std::hypot(dx, dz) / seconds);
    const bool idle = s.flags & (p::kMcScreenOpen | p::kMcDead | p::kMcSwimming | p::kMcFlying | p::kMcClimbing);
    if (lx && ly) *lx = *ly = 0;
    if (acts) return;   // his own way: no stick, no crouch
    // The crouch: the left stick is pressed when Steve's sneak and Link's crouch differ, for a tenth of a second.
    static uint64_t toggled = 0; const uint64_t time = GetTickCount64(); const bool sneak = !idle && (s.flags & p::kMcSneaking);
    if (sneak != bool(linkState & kCrouching) && time - toggled >= 500 && !(linkState & kInAir)) toggled = time;
    if (time - toggled < 100) *buttons |= kStickL;
    if (idle || !(speed > .2f && speed < 30)) return;
    const float relative = std::atan2(float(-dx), float(dz)) - yaw / 57.29578f, push = std::min(1.f, speed / 4.317f) * 32767;
    if (lx && ly) {*lx = int32_t(push * std::sin(relative)); *ly = int32_t(push * std::cos(relative));}
    if (s.flags & p::kMcSprinting) *buttons |= kB;
}
// The runtime's answer to the game's nn::hid::GetNpadState: the place of the state is the call's first argument.
static void (*padBefore)(uint64_t*) = nullptr;
static void padOurs(uint64_t* cpu) {
    const auto state = reinterpret_cast<uint8_t*>(cpu[0]); padBefore(cpu);
    if (state) pad(reinterpret_cast<uint64_t*>(state + 8), reinterpret_cast<int32_t*>(state + 16), reinterpret_cast<int32_t*>(state + 20));
}

// ---- keyboard and mouse ------------------------------------------------------------------------------------------------
enum : uint32_t {kKeyDown = 0x300, kKeyUp = 0x301, kText = 0x303, kMotionEvent = 0x400, kButtonDown = 0x401, kButtonUp = 0x402, kWheel = 0x403, kFocusLost = 0x20F};
constexpr int kScanF8 = 65, kScanG = 10, kScanBackspace = 42;
// The game's buttons that keep a key while Steve leads: keys Minecraft leaves free. 0: no key of the game's.
static uint64_t keyOf(uint32_t code) {
    switch (code) {
    case kScanG: return kA; case kScanBackspace: return kB;
    case 64: return kPlus;                     // F7: the game's menu
    case 16: return kMinus;                    // M: its map
    case 11: return 0x8000;                    // H: the whistle
    case 82: return 0x2000; case 81: return 0x8000; case 80: return 0x1000; case 79: return 0x4000;   // the arrows: up, down, left, right
    default: return 0;
    }
}
static std::mutex inputLock; static std::vector<p::InputEvent> inputs;   // for the bridge's own thread, which writes the ring
static void give(p::InputEvent e) {std::lock_guard g(inputLock); if (inputs.size() < 4000) inputs.push_back(e);}
static bool (*pollBefore)(void*) = nullptr; static bool (*relativeBefore)(void*, bool) = nullptr; static bool (*textBefore)(void*) = nullptr; static void* window = nullptr;
static std::atomic<bool> relativeAsked{false};
static bool taken[512]{}, buttonTaken[16]{};   // went down as Minecraft's: comes up as Minecraft's
static float cursorX = 960, cursorY = 540;
template <class T> static T field(const void* e, int at) {T v; memcpy(&v, static_cast<const uint8_t*>(e) + at, sizeof(T)); return v;}
static float factor() {const float s = sensitivity * .6f + .2f; return s * s * s * 8.f * .15f;}
// True: the event was Minecraft's (or the bridge's), and Savage Wind does not see it.
static bool take(const void* e) {
    const uint32_t type = field<uint32_t>(e, 0); const bool lead = mode == kLead, gui = minecraftScreen;
    switch (type) {
    case kKeyDown: case kKeyUp: {
        const uint32_t code = field<uint32_t>(e, 24); const bool down = type == kKeyDown, again = field<uint8_t>(e, 37); if (code >= 512) return false;
        if (code == kScanF8 && minecraftThere) {if (down && !again) {wanted = !wanted; note("{\"event\":\"f8\",\"wanted\":%d}", wanted.load());} return true;}
        const uint64_t game = keyOf(code);
        if (!down) {
            const bool was = held & game; if (game) held &= ~game;
            if (!taken[code]) return was || (lead && game);
            taken[code] = false; give({p::kInKey, uint16_t(code), 0, 0, 0}); return true;
        }
        // G, Backspace and F7 stay A, B and + in the game's menus, talks, scenes and on Game Over; not in Savage Wind's own menu,
        // where keys are chosen. The player's own keys for them (E, Shift) go to the game as ever.
        if (!lead) {if (!(game & (kA | kB | kPlus)) || !minecraftThere || !wanted || (screen & 512)) return false; held |= game; return true;}
        if (game && !gui) {if ((game & kA) && !again) askedAt = GetTickCount64(); held |= game; return true;}
        if (!gui && keyFirst && keyFirst(code)) return true;
        if (again && !gui) return true;
        taken[code] = true; give({p::kInKey, uint16_t(code), 1, 0, 0}); return true;
    }
    case kText: {
        if (!lead || !gui) return lead;
        const char* text = field<const char*>(e, 24); if (!text) return true;
        for (auto t = reinterpret_cast<const uint8_t*>(text); *t;) {   // UTF-8 to code points
            uint32_t c = *t++; int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; if (more) c &= 0x3F >> more;
            while (more-- && (*t & 0xC0) == 0x80) c = c << 6 | (*t++ & 0x3F);
            give({p::kInText, 0, int32_t(c), 0, 0});
        }
        return true;
    }
    case kMotionEvent: {
        if (!lead) return false;
        const float dx = field<float>(e, 36), dy = field<float>(e, 40);
        if (gui) {
            if (relativeAsked) {cursorX += dx; cursorY += dy;} else {cursorX = field<float>(e, 28); cursorY = field<float>(e, 32);}
            give({p::kInCursor, 0, int32_t(cursorX), int32_t(cursorY), 0});
        } else if (now().state.flags & p::kMcPointer) give({p::kInCursor, 1, int32_t(dx), int32_t(dy), 0});
        else {yaw = yaw + dx * factor(); pitch = std::clamp(pitch + dy * factor(), -90.f, 90.f);}
        return true;
    }
    case kButtonDown: case kButtonUp: {
        const uint8_t b = field<uint8_t>(e, 24); if (b >= 16) return false;
        if (buttonFirst && (type == kButtonUp || (lead && !gui)) && buttonFirst(b, type == kButtonDown)) return true;
        if (type == kButtonUp) {if (!buttonTaken[b]) return false; buttonTaken[b] = false; give({p::kInMouseButton, b, 0, 0, 0}); return true;}
        if (!lead) return false;
        buttonTaken[b] = true; give({p::kInMouseButton, b, 1, 0, 0}); return true;
    }
    case kWheel: if (!lead) return false; if (!gui && wheelFirst && wheelFirst(int(field<float>(e, 28) * 120))) return true; give({p::kInScroll, 0, int32_t(field<float>(e, 28) * 120), 0, 0}); return true;
    case kFocusLost: memset(taken, 0, sizeof(taken)); memset(buttonTaken, 0, sizeof(buttonTaken)); held = 0; give({p::kInReleaseAll, 0, 0, 0, 0}); return false;
    default: return false;
    }
}
using SDL_Keyboard_Focus = void* (*)();
// BOTWCRAFT_HANDS_OFF=1 (tests while the computer is used for other things): the mouse and keyboard are never touched.
static const bool handsOff = [] {char v[4]{}; return GetEnvironmentVariableA("BOTWCRAFT_HANDS_OFF", v, sizeof(v)) == 1 && v[0] == '1';}();
static bool nothing() {return true;}
// Whose the pointer is: 2 hidden and held while Steve looks about, and in the game's scenes, talks and loading, where there is nothing to
// point at; 1 free in a screen of Minecraft's; 0 as Savage Wind has it: in the game's menus, its map, Savage Wind's own menu, as Link.
static int pointerWanted() {
    if (mode == kLead) return minecraftScreen ? 1 : 2;
    return wanted && minecraftThere && !(screen & (1 | 4 | 8 | 256 | 512)) ? 2 : 0;
}
static bool relative(void* w, bool on) {window = w; relativeAsked = on; const int want = pointerWanted(); return handsOff || relativeBefore(w, want ? want == 2 : on);}
// Savage Wind waits for its events with SDL_WaitEventTimeout and takes what else is there with SDL_PollEvent: both
// come by here, on its main thread.
static void pointerNow() {
    static int told = -1; const int want = pointerWanted(); if (want != told) {told = want; note("{\"event\":\"pointer\",\"want\":%d,\"screens\":%d}", want, screen.load());}
    if (handsOff) return;
    static SDL_Keyboard_Focus focus = reinterpret_cast<SDL_Keyboard_Focus>((void*)GetProcAddress(GetModuleHandleA("SDL3.dll"), "SDL_GetKeyboardFocus"));
    if (!window && focus) window = focus();
    static int pointer = -1; static bool led = false; const bool lead = mode == kLead;
    if (led && !lead) {memset(taken, 0, sizeof(taken)); memset(buttonTaken, 0, sizeof(buttonTaken)); held = 0; give({p::kInReleaseAll, 0, 0, 0, 0});}
    led = lead;
    if (window && want != pointer) {
        pointer = want; relativeBefore(window, want == 2 || (!want && relativeAsked)); if (want == 1 && textBefore) textBefore(window);
    }
}
static bool personal(const void* e) {const uint32_t type = field<uint32_t>(e, 0); return type >= kKeyDown && type < 0x500;}   // a key, a text, the mouse
static bool poll(void* e) {
    pointerNow(); if (!e) return pollBefore(e);   // no event asked for: only whether there is one
    while (pollBefore(e)) if (handsOff ? !personal(e) : !take(e)) return true;
    return false;
}
static bool (*waitBefore)(void*, int32_t) = nullptr;
static bool waitEvent(void* e, int32_t milliseconds) {
    pointerNow(); if (!e) return waitBefore(e, milliseconds);
    for (; waitBefore(e, milliseconds); milliseconds = 0) if (handsOff ? !personal(e) : !take(e)) return true;
    return false;
}

static void (*lookatBefore)(uint64_t) = nullptr;
static void (*looked)(const float*) = nullptr;   // the camera as the game goes on with it (frame.h)
static void lookatOurs(uint64_t camera) {lookatBefore(camera); if (!isView(camera)) return; showSlate(); if (inScene && slateUnits[0] && slateWorn) slateWorn(slateUnits[0]); lookat(camera); if (looked) looked(reinterpret_cast<float*>(camera + 0x38));}
static int hook(HMODULE gameLibrary) {
    int placed = 0; auto say = [&](const char* name, bool good) {if (good) placed++; else note("{\"event\":\"missing\",\"name\":\"%s\"}", name);};
    lookatBefore = runtime<void (*)(uint64_t)>("rt_lookat"); say("rt_lookat", lookatBefore && replaceImport(gameLibrary, "rt_lookat", (void*)lookatOurs));
    auto sdl = GetModuleHandleA("SDL3.dll");
    pollBefore = reinterpret_cast<bool (*)(void*)>((void*)GetProcAddress(sdl, "SDL_PollEvent")); relativeBefore = reinterpret_cast<bool (*)(void*, bool)>((void*)GetProcAddress(sdl, "SDL_SetWindowRelativeMouseMode"));
    textBefore = reinterpret_cast<bool (*)(void*)>((void*)GetProcAddress(sdl, "SDL_StartTextInput"));
    say("SDL_SetWindowRelativeMouseMode", relativeBefore && replaceImport(exe, "SDL_SetWindowRelativeMouseMode", (void*)relative, "SDL3.dll"));
    if (handsOff) {
        for (auto name : {"SDL_SetWindowMouseRect", "SDL_WarpMouseInWindow", "SDL_CaptureMouse", "SDL_HideCursor", "SDL_ShowCursor", "SDL_SetCursor", "SDL_StartTextInput"}) replaceImport(exe, name, (void*)nothing, "SDL3.dll");
        note("{\"event\":\"hands_off\"}");
    }
    say("SDL_PollEvent", pollBefore && replaceImport(exe, "SDL_PollEvent", (void*)poll, "SDL3.dll"));
    waitBefore = reinterpret_cast<bool (*)(void*, int32_t)>((void*)GetProcAddress(sdl, "SDL_WaitEventTimeout"));
    say("SDL_WaitEventTimeout", waitBefore && replaceImport(exe, "SDL_WaitEventTimeout", (void*)waitEvent, "SDL3.dll"));
    // Two things have no name to ask for: their places in this build of Savage Wind (its .buildid section).
    static const uint8_t build[]{'R', 'S', 'D', 'S', 0xCF, 0xCE, 0x62, 0x78, 0x1F, 0xA3, 0xD3, 0x7C}; auto base = reinterpret_cast<uint8_t*>(exe);
    known = !memcmp(base + 0x61001C, build, sizeof(build)); if (!known) note("{\"event\":\"unknown_build\"}");
    if (known) fovFactor = reinterpret_cast<float*>(base + 0x6132C8);
    say("field of view", known);
    if (known) padBefore = reinterpret_cast<void (*)(uint64_t*)>(standBefore(base + 0x5D320, (void*)padOurs, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55}));
    say("pad", padBefore); return placed;
}
}
