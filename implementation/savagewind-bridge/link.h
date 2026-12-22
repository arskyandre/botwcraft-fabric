// The shared memory with Minecraft (../botwcraft-fabric/protocol/botwcraft_protocol.h), the same one as with the
// Cemu bridge: the Minecraft mod does not know which of the two is on the other side.
// Here: the time of day both ways, where Steve and Link stand, input, the ground (ground.h) and what Minecraft draws (scene.h).
#pragma once
namespace link {
namespace p = botwcraft::proto;
static uint8_t*& base = ipcBase;
template <class T> static T* at(uint64_t offset) {return reinterpret_cast<T*>(base + offset);}
template <class T> static std::atomic_ref<T> atom(T& x) {return std::atomic_ref<T>(x);}

static bool create() {
    auto handle = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, DWORD(p::kMappingBytes), p::kMappingName);
    if (!handle || GetLastError() == ERROR_ALREADY_EXISTS) {if (handle) CloseHandle(handle); note("{\"event\":\"ipc_refused\",\"why\":\"another bridge or Minecraft still has it\"}"); return false;}
    base = static_cast<uint8_t*>(MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0, p::kMappingBytes));
    if (!base) return false;
    auto h = at<p::Header>(0); h->version = p::kVersion; h->botwPid = GetCurrentProcessId();
    atom(h->botwHeartbeatMs).store(GetTickCount64()); atom(h->magic).store(p::kMagic, std::memory_order_release);
    return true;
}
template <class T> static bool seqlock(T* from, T& out) {
    for (int i = 0; i < 3; i++) {
        auto first = atom(from->seq).load(std::memory_order_acquire); if (first & 1) continue;
        memcpy(&out, from, sizeof(T)); std::atomic_thread_fence(std::memory_order_acquire);
        if (first == atom(from->seq).load(std::memory_order_relaxed)) return true;
    }
    return false;
}
static bool push(const p::InputEvent& input) {
    auto ring = base + p::kOffInputRing; auto& h = *reinterpret_cast<uint64_t*>(ring + p::kInputRingHeadOff); auto& t = *reinterpret_cast<uint64_t*>(ring + p::kInputRingTailOff);
    auto head = atom(h).load(std::memory_order_relaxed);
    if (head - atom(t).load(std::memory_order_acquire) >= p::kInputRingEntries) return false;
    reinterpret_cast<p::InputEvent*>(ring + p::kInputRingDataOff)[head & (p::kInputRingEntries - 1)] = input;
    atom(h).store(head + 1, std::memory_order_release); return true;
}
static void events() {
    auto ring = base + p::kOffEventRing; auto& h = *reinterpret_cast<uint64_t*>(ring + p::kEventRingHeadOff); auto& t = *reinterpret_cast<uint64_t*>(ring + p::kEventRingTailOff);
    auto head = atom(h).load(std::memory_order_acquire), tail = atom(t).load(std::memory_order_relaxed);
    if (head - tail > p::kEventRingEntries) tail = head;
    for (; tail < head; tail++) {
        p::McEvent e; memcpy(&e, ring + p::kEventRingDataOff + (tail & (p::kEventRingEntries - 1)) * sizeof(e), sizeof(e));
        if (e.type == p::kEvSetTime && std::isfinite(e.a) && e.a >= 0) game::askedHour = e.a;
        else if (e.type == p::kEvHitActor) actors::struck(e);
        else if (e.type == p::kEvPlayerDied) {hearts::cause = e.flags; hearts::diedAt = GetTickCount64();}
        else if (e.type != p::kEvSwing) note("{\"event\":\"mc_event\",\"type\":%u}", e.type);
        else if ((e.flags & 0xFF) == p::kSwingHeld) pouch::toolClass = e.weapon;
        // What a click of Minecraft's was on, for the log (the swing itself is Minecraft's): air, ground of the game's or a creature.
        else {
            if ((e.flags & 0xFF) == p::kSwingActor) actors::clicked(e);
            if ((e.flags & 0xFF) == p::kSwingArrow || (e.flags & 0xFF) == p::kSwingArrowEffect) arrows::landed(e);
            if ((e.flags & 0xFF) <= p::kSwingSurface || ((e.flags & 0xFF) == p::kSwingActor && actors::isThing(e.formId))) swing::asked(e);
            if ((e.flags & 0xFF) == p::kSwingActor && actors::onStone(e.formId)) swing::asked(e, true);
            note("{\"event\":\"click\",\"on\":%u,\"id\":%u,\"at\":[%.3f,%.3f,%.3f],\"far\":%.3f}", e.flags & 0xFF, e.formId, e.a, e.b, e.c, e.d);
        }
    }
    atom(t).store(tail, std::memory_order_release);
}
// Lines of lab/input.txt, each once: "<number> key <SDL scancode>", "down", "up", "text <words>", "look <yaw> <pitch>" or "go <x> <y> <z>" (Link's place in the game), for tests.
static void typed() {
    static uint64_t checked = 0, done = 0; if (GetTickCount64() - checked < 50) return; checked = GetTickCount64();
    std::ifstream file(directory + "/input.txt"); std::string line;
    while (std::getline(file, line)) {
        std::istringstream in(line); uint64_t n = 0; std::string kind; in >> n >> kind;
        if (n <= done) continue;
        done = n;
        if (kind == "host") {int code = 0, down = 0; in >> code >> down; alignas(8) uint8_t e[128]{}; *reinterpret_cast<uint32_t*>(e) = down ? control::kKeyDown : control::kKeyUp; *reinterpret_cast<uint32_t*>(e + 24) = uint32_t(code); control::take(e);}   // a key of the keyboard, as SDL tells it
        if (kind == "key") {int code = 0; in >> code; push({p::kInKey, uint16_t(code), 1, 0, 0}); push({p::kInKey, uint16_t(code), 0, 0, 0});}
        else if (kind == "down" || kind == "up") {int code = 0; in >> code; push({p::kInKey, uint16_t(code), kind == "down", 0, 0});}
        else if (kind == "click") {int b = 1; in >> b; push({p::kInMouseButton, uint16_t(b), 1, 0, 0}); push({p::kInMouseButton, uint16_t(b), 0, 0, 0});}
        // As the real mouse: the runes first, then Minecraft.
        else if (kind == "cursor") {int x = 0, y = 0; in >> x >> y; push({p::kInCursor, 0, x, y, 0});}
        else if (kind == "mouse") {int b = 1, on = 1; in >> b >> on; if (!control::buttonFirst || !control::buttonFirst(uint8_t(b), on != 0)) push({p::kInMouseButton, uint16_t(b), on != 0, 0, 0});}
        else if (kind == "wheel") {int n = 0; in >> n; if (!control::wheelFirst || !control::wheelFirst(n * 120)) push({p::kInScroll, 0, n * 120, 0, 0});}
        else if (kind == "look") {float y = 0, x = 0; in >> y >> x; control::yaw = y; control::pitch = x; control::lookSet = true;}
        else if (kind == "go") {float to[3]{NAN, NAN, NAN}; in >> to[0] >> to[1] >> to[2]; if (std::isfinite(to[0] + to[1] + to[2])) control::go(to);}
        else if (kind == "lead") {int on = 1; in >> on; control::wanted = on != 0;}
        else if (kind == "call") calls::asked(in);
        else if (kind == "blow") actors::asked(in);
        else if (kind == "hurt") {int quarters = 1, flags = 0; uint32_t by = 0; in >> quarters >> flags >> by; control::give({p::kInHurt, p::kHurtMelee, quarters * 250, int(by), flags});}
        else if (kind == "walls") {int yes = 1; in >> yes; walls::on = yes != 0;}
        else if (kind == "dielike") {hearts::Codes c; in >> c.kind >> c.type >> c.rank >> c.f40; hearts::tried = c;}
        else if (kind == "steady") {int on = 1; in >> on; hearts::steady = on != 0;}
        else if (kind == "flag") {std::string name; in >> name; calls::later([=] {bool b = false; int32_t v = 0; const bool isBool = calls::flag(name.c_str(), b), isNumber = calls::flag(name.c_str(), v); note("{\"event\":\"flag\",\"name\":\"%s\",\"bool\":%d,\"number\":%d,\"known\":[%d,%d]}", name.c_str(), b, v, isBool, isNumber);});}
        else if (kind == "text") {std::string words; std::getline(in >> std::ws, words); for (char c : words) push({p::kInText, 0, c, 0, 0});}
        return;   // one line a turn: Minecraft opens its chat between two
    }
}
// The place Minecraft's ground is read around, and whether both games are in their worlds.
static std::mutex placeLock; static double place[3]{}; static bool placed = false;
static DWORD WINAPI groundWorker(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;; Sleep(2)) {double at[3]; bool there; {std::lock_guard g(placeLock); std::copy_n(place, 3, at); there = placed;} ground::turn(at, there);}
}
static DWORD WINAPI worker(void*) {
    if (!create()) return 0;
    CloseHandle(CreateThread(nullptr, 0, groundWorker, nullptr, 0, nullptr));
    uint64_t said = 0; bool was = false;
    for (;; Sleep(2)) {
        auto now = GetTickCount64(); auto h = at<p::Header>(0); atom(h->botwHeartbeatMs).store(now, std::memory_order_release);
        auto s = game::latest(); double to[3];
        static bool kept = false;   // the game's data area once, for havok_layout.py
        if (s.there && !kept) {kept = true; const auto file = directory + "/main-data.bin"; if (!std::ifstream(file)) if (FILE* f = fopen(file.c_str(), "wb")) {fwrite(reinterpret_cast<void*>(game::dataAt), 1, game::dataSize, f); fclose(f);}}
        for (int i = 0; i < 3; i++) to[i] = (s.at[i] - kAnchor[i]) / kScale + kOrigin[i];
        const int mode = control::mode; const auto stage = control::staged(); const auto applied = control::now();
        p::BotwState out{}; out.flags = !s.there ? p::kBotwMenuOpen : mode == control::kOff ? p::kBotwInGame | p::kBotwMenuOpen : p::kBotwInGame;
        out.worldId = 1; out.collisionEpoch = ground::epoch; out.posX = stage.at[0]; out.posY = stage.at[1]; out.posZ = stage.at[2]; out.teleportSeq = stage.teleport;
        out.yaw = control::yaw; out.pitch = control::pitch; {static auto g = control::runtime<uint8_t*>("g_vk"); const auto w = g ? *reinterpret_cast<VkExtent2D*>(g + 0x3cc) : VkExtent2D{}; out.viewportW = w.width ? std::min(w.width, p::kMaxOverlayW) : 1920; out.viewportH = w.height ? std::min(w.height, p::kMaxOverlayH) : 1080;} out.gameHour = s.hour;
        // Once for each frame of the game: Minecraft makes one frame of its own for each (BotwClient.paceFrame). Where the game stands still, each 40 ms.
        static uint64_t toldFrame = ~0ull; static auto toldAt = std::chrono::steady_clock::time_point{}; if (const auto t = std::chrono::steady_clock::now(); s.frame != toldFrame || t - toldAt >= std::chrono::milliseconds(40)) {
            toldFrame = s.frame; toldAt = t;
            auto to_ = at<p::BotwState>(p::kOffBotwState); auto seq = atom(to_->seq); auto v = seq.load(std::memory_order_relaxed);
            seq.store(v + 1, std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release);
            memcpy(reinterpret_cast<uint8_t*>(to_) + 4, reinterpret_cast<uint8_t*>(&out) + 4, sizeof(out) - 4); seq.store(v + 2, std::memory_order_release);
        }
        static bool wasThere = false; if (s.there != wasThere) {wasThere = s.there; if (s.there) ground::restart = true;}   // another place, or the same loaded anew
        bool alive = atom(h->mcPid).load(std::memory_order_acquire) && now - atom(h->mcHeartbeatMs).load(std::memory_order_acquire) < 5000;
        {std::lock_guard g(placeLock); std::copy_n(mode == control::kLead && applied.valid ? applied.mc : to, 3, place); placed = alive && s.there;}
        control::minecraftThere = alive;
        // Another Minecraft starts anew; one that only stood still for a while (loading) goes on with what it already sent.
        static uint32_t client = 0; if (const uint32_t pid = atom(h->mcPid).load(std::memory_order_acquire); alive && pid != client) {if (client) scene::gone(); client = pid; ground::restart = true;}
        if (alive != was) {was = alive; note("{\"event\":\"minecraft\",\"connected\":%d}", alive);}
        if (alive) {
            scene::turn(); actors::turn(s.at, s.there);
            events(); typed();
            std::vector<p::InputEvent> inputs; {std::lock_guard g(control::inputLock); inputs.swap(control::inputs);}
            for (const auto& e : inputs) push(e);
        }
        frame::poll();
        static uint64_t drawnSaid = 0; if (alive && now - drawnSaid >= 1000) {
            drawnSaid = now; using draw::told; note("{\"event\":\"drawn\",\"frames\":%llu,\"huds\":%llu,\"solid\":%u,\"blended\":%u,\"cast\":%u,\"layers\":%u,\"sections\":%u,\"textures\":%u,\"vertices\":%u,\"messages\":%llu,\"mb\":%.1f,\"refused\":%llu,\"card_mb\":%.1f,\"host_mb\":%.1f,\"no_camera\":%llu,\"no_light\":%llu}",
                (unsigned long long)told.frames, (unsigned long long)told.huds, told.solid.load(), told.blended.load(), told.cast.load(), told.layers.load(), scene::told.sections.load(), scene::told.textures.load(), scene::told.vertices.load(), (unsigned long long)scene::told.messages, scene::told.bytes / 1048576., (unsigned long long)scene::told.refused, scene::card.used / 1048576., scene::host.used / 1048576., (unsigned long long)frame::missed.noCamera, (unsigned long long)frame::missed.noLight);
        }
        if (now - said >= 1000) {
            said = now; float m[12]{}; int life = 0; if (uint64_t actor = control::link) {get(actor + control::kActorMatrix, m); get(actor + control::kActorLife, life);}
            const float linkYaw = std::atan2(-m[2], m[10]) * 57.29578f; p::McState mc{}; seqlock(at<p::McState>(p::kOffMcState), mc);
            note("{\"event\":\"both\",\"frame\":%llu,\"there\":%d,\"hour\":%.3f,\"link\":[%.3f,%.3f,%.3f],\"sent\":[%.3f,%.3f,%.3f],\"mc_flags\":%u,\"mc_ack\":%u,\"teleport\":%u,\"steve\":[%.3f,%.3f,%.3f],\"mode\":%d,\"calls\":%llu,\"drives\":%llu,\"places\":%llu,\"error\":%.4f,\"worst\":%.4f,\"step_ms\":%.2f,\"lean\":%.2f,\"delay_ms\":%.1f,\"look\":[%.1f,%.1f],\"link_yaw\":%.1f,\"link_state\":%u,\"life\":%d}",
                 (unsigned long long)s.frame, s.there, s.hour, s.at[0], s.at[1], s.at[2], to[0], to[1], to[2], mc.flags, mc.teleportAck, stage.teleport, mc.x, mc.y, mc.z,
                 mode, (unsigned long long)calls::ticks, (unsigned long long)control::told.drives, (unsigned long long)control::told.places, control::told.error.load(), control::told.worst.exchange(0), control::told.step * 1000, control::told.push.load(), tickClock::delayMs, control::yaw.load(), control::pitch.load(), linkYaw, control::linkState.load(), life);
        }
    }
}
}
