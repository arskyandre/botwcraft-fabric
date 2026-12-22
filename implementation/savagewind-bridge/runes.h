// The game's runes, worked from Minecraft's rune items: the rune in Steve's main hand is the one that is on.
//
//  - Which runes (and the paraglider) Link owns: the game's own saved flags. The mod gives the items for them.
//  - Magnesis, Stasis, Cryonis: L brings the rune out for as long as its item is held, B puts it away. The right button
//    is A; the left is B while Magnesis holds something.
//  - What Magnesis holds is where Steve looks, as far off as it was when taken; the wheel moves it nearer and farther. The
//    game's own action (PlayerMagnetSubject) turns the camera stick into the thing's angle, height and distance: the bridge
//    writes those three themselves when the action asks for the stick, so nothing lags or swings past.
//  - The bombs: the right button is L (a bomb, and its blast), the left is R (the throw).
#pragma once
namespace runes {
namespace p = botwcraft::proto;
constexpr uint64_t kManager = 0x1e0cd40, kChoose = 0xb33d6c, kFlags = 0x90, kChosen = 0x248;   // RuneMgr
constexpr uint32_t kOut = 0x10;                  // of its flags: a rune is out
constexpr uint64_t kPadA = 1, kPadB = 2, kPadL = 0x40, kPadR = 0x80, kPadZL = 0x100;
constexpr uint64_t kGame = 0x7000000000, kAsks[]{0x5e7688, 0x5e7c4c, 0x5e7d18};   // where the action asks for the stick: whether it is used, up and down, left and right
constexpr uint64_t kThings = 0x1e15f18;           // the manager of the things Magnesis moves: the held one's place at +0x100
constexpr uint64_t kPlace = 0xD0, kFar = 0x108, kHigh = 0x10C, kTurn = 0x110;   // the action's: where the thing is wanted, and the three that place it
static std::atomic<uint32_t> inHand{0}, flags{0}; static std::atomic<int> chosen{-1}, wheel{0}; static std::atomic<uint64_t> mouse{0}, heldAt{0}; static std::atomic<bool> holding{false}, known{false};

// From the mouse and the keys, before Minecraft has them; true: the rune's.
static bool button(uint8_t code, bool down) {
    const uint64_t bit = code == 3 ? kPadA : code == 1 ? kPadB : 0; if (!bit) return false;
    if (!down) return mouse.fetch_and(~bit) & bit;
    if (!inHand) return false;
    mouse |= bit; return true;
}
static bool scroll(int delta) {if (!holding) return false; wheel += delta; return true;}
static bool key(uint32_t code) {return holding && ((code >= 30 && code <= 38) || code == 20 || code == 9);}   // 1 to 9, Q, F: what is in the hand stays there

static uint64_t* (*cpuNow)() = nullptr; static int (*stickBefore)(float*, uint64_t) = nullptr;
// Magnesis holds a thing, once a frame, before the action places it.
static void place(uint64_t action, const control::Applied& a) {
    static float base = 0, middle = 0, reach = 0, gave = 0, from[3]{}; static int frames = 0; static double before = 0;
    LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f); const double time = double(q.QuadPart) / f.QuadPart, passed = time - before; before = time;
    const uint64_t link = control::link; float m[12], want[3]; if (!get(link + control::kActorMatrix, m) || !get(action + kPlace, want)) return;
    const float eye[3]{float(a.feet[0]), float(a.feet[1]) + a.eyeHeight, float(a.feet[2])}, own[3]{m[3], m[7], m[11]};
    auto& far_ = *reinterpret_cast<float*>(action + kFar); auto& high = *reinterpret_cast<float*>(action + kHigh); auto& turn = *reinterpret_cast<float*>(action + kTurn);
    if (passed > .2) {frames = 0; wheel = 0;}
    if (frames++ < 2) {   // the first two frames are the game's: they show which way its angle 0 is, and from where on Link it counts the height
        float thing[3]{}; const uint64_t things = calls::data<uint64_t>(kThings); if (get(things + 0x100, thing)) reach = std::hypot(thing[0] - eye[0], thing[1] - eye[1], thing[2] - eye[2]);
        if (frames == 2) {base = std::atan2(want[0] - from[0], want[2] - from[2]) - turn; middle = want[1] - high - from[1]; note("{\"event\":\"magnesis\",\"base\":%.3f,\"middle\":%.2f,\"reach\":%.2f,\"far\":%.2f,\"high\":%.2f,\"turn\":%.3f}", base, middle, reach, far_, high, turn);}
        std::copy_n(own, 3, from); gave = far_; return;
    }
    const float y = control::yaw / 57.29578f, x = control::pitch / 57.29578f, flat = std::max(.2f, std::cos(x)), step = float(std::clamp(passed, .004, .05));
    if (std::abs(far_ - gave) > .02f) reach = far_ / flat;   // the game's own nearest and farthest
    reach = std::clamp(reach + wheel.exchange(0) / 120.f * (.3f + reach * .05f), 1.f, 60.f);
    auto toward = [](float now, float to, float most) {return now + std::clamp(to - now, -most, most);};
    turn = toward(turn, turn + std::remainder(-y - base - turn, 6.2831853f), 7 * step); high = toward(high, eye[1] - own[1] - middle - reach * std::sin(x), 25 * step); gave = far_ = toward(far_, reach * flat, 25 * step);
}
static int stick(float* out, uint64_t from) {
    const auto at = std::find(std::begin(kAsks), std::end(kAsks), from - kGame); if (at == std::end(kAsks)) return stickBefore(out, from);
    const auto a = control::now(); const uint64_t action = cpuNow()[19];
    if (control::mode != control::kLead || !a.valid || !action || (action & 7)) return stickBefore(out, from);
    heldAt = GetTickCount64(); out[0] = out[1] = 0; if (at == kAsks) {place(action, a); out[0] = 1e-6f;}   // not 0: with the stick at rest the game would look for a tilted controller
    return 1;
}

// Once a frame, on the game's thread: what is owned, and the chosen rune.
static void tick() {
    static uint64_t askedAt = 0, sentAt = 0; static int sent = -1; const uint64_t now = GetTickCount64(); const auto a = control::now(); const uint64_t m = calls::data<uint64_t>(kManager);
    uint32_t f = 0; int c = -1; known = control::link && get(m + kFlags, f) && get(m + kChosen, c); flags = f; chosen = c; holding = known && now - heldAt < 150;
    inHand = known && a.valid && a.state.heldRune <= 5 ? a.state.heldRune : 0; if (!known) return;
    if (inHand && c != int(inHand) - 1) calls::call(kChoose, {m, inHand - 1});
    if (now - askedAt < 500 || !control::minecraftThere || !game::latest().there) return;
    askedAt = now; int mask = 0; bool has = false;
    constexpr struct {const char* name; int bits;} owned[]{{"IsGet_Obj_RemoteBomb", 3}, {"IsGet_Obj_Magnetglove", 4}, {"IsGet_Obj_StopTimer", 8}, {"IsGet_Obj_IceMaker", 16}, {"IsGet_PlayerStole2", 32}};
    for (const auto& o : owned) {if (!calls::flag(o.name, has)) return; if (has) mask |= o.bits;}
    if (mask != sent || now - sentAt >= 2000) {control::give({p::kInRunes, 0, mask, 0, 0}); sentAt = now; if (mask != sent) note("{\"event\":\"runes_owned\",\"mask\":%d}", mask); sent = mask;}
}
// One answer to the game's question for the pad, while Steve leads.
static void pad(uint64_t* buttons) {
    static uint64_t pressing = 0, pressUntil = 0, nextTry = 0; static bool ours = false; static uint32_t told = ~0u;
    const uint64_t now = GetTickCount64(); const uint32_t hand = inHand, f = flags; const bool aim = hand >= 3, bomb = hand == 1 || hand == 2, has = holding, on = (f & kOut) || has; if (!known) return;
    if (aim && !on && chosen == int(hand) - 1 && !pressing && now >= nextTry) {pressing = kPadL; pressUntil = now + 100; nextTry = now + 700; ours = true;}
    else if (!aim && on && ours && !pressing && now >= nextTry) {pressing = kPadB; pressUntil = now + 100; nextTry = now + 700;}
    if (!on && !aim) ours = false;
    if (pressing) {if (now < pressUntil) *buttons |= pressing; else pressing = 0;}
    const uint64_t m = mouse; if (aim) {if (m & kPadA) *buttons |= kPadA; if ((m & kPadB) && has) *buttons |= kPadB;}
    if (bomb) {if (m & kPadA) *buttons |= kPadL; if (m & kPadB) *buttons |= kPadR;}
    if (const uint32_t state = hand | f << 8 | uint32_t(has) << 30; state != told) {told = state; note("{\"event\":\"rune\",\"hand\":%u,\"flags\":%u,\"chosen\":%d,\"holds\":%d}", hand, f, chosen.load(), has);}
}
static int hook(HMODULE gameLibrary) {
    cpuNow = control::runtime<uint64_t* (*)()>("kernel_current_cpu"); stickBefore = control::runtime<int (*)(float*, uint64_t)>("rt_cam_stick");
    if (!cpuNow || !stickBefore || !replaceImport(gameLibrary, "rt_cam_stick", (void*)stick)) {note("{\"event\":\"missing\",\"name\":\"rt_cam_stick\"}"); return 0;}
    calls::each.push_back(tick); control::buttonFirst = button; control::wheelFirst = scroll; control::keyFirst = key; control::padAlso = pad; return 1;
}
}
