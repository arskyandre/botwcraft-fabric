// What A does here ("Enter", "Examine", "Talk"), while Steve plays.
//  - The game offers only what is in the picture (AttCheckScreen, one of the rules a thing can have). Its own camera stands
//    behind Link and sees all that is near him; Steve's eyes do not see the lift he stands on. While he leads, the rule's
//    place in its table has the plain rule that is always kept. Distance, angle and walls are asked as ever.
//  - The keys of the picture. Savage Wind draws the keys of its own settings; while Steve leads, G is Link's A and Backspace
//    his B (E and Shift are Minecraft's), so the settings say so for that time. The player's own come back after it.
#pragma once
namespace prompt {
constexpr uint64_t kRule = calls::kMain + 0x1d49130, kOnScreen = calls::kMain + 0x13d1858, kAlways = calls::kMain + 0x13d1704;
static void (*setKey)(int, int, int) = nullptr; static int16_t *keys = nullptr, *buttons = nullptr;   // the key of each action, and of each button of the pad: A, B, ...
static int interact = -1;
static void frame() {   // after control::frame: also in scenes and menus, where the player needs the own keys back
    static int was = -1; const int lead = control::mode == control::kLead; if (lead == was) return;
    uint64_t rule = 0; const uint64_t from = lead ? kOnScreen : kAlways, to = lead ? kAlways : kOnScreen;
    const bool known = get(kRule, rule) && (rule == from || rule == to); if (known && rule == from) *reinterpret_cast<uint64_t*>(kRule) = to;
    static int16_t own = 0, ownButtons[2]{}; static bool taken = false; static const int16_t ours[2]{control::kScanG, control::kScanBackspace};
    if (buttons && lead != int(taken)) for (int i = 0; i < 2; i++) {if (lead) {ownButtons[i] = buttons[i]; buttons[i] = ours[i];} else if (buttons[i] == ours[i]) buttons[i] = ownButtons[i];}
    if (setKey && lead && !taken) {own = keys[interact]; setKey(1, interact, control::kScanG);}
    else if (setKey && !lead && taken) {if (keys[interact] == control::kScanG) setKey(1, interact, own);}
    taken = lead;
    if (was < 0 || !known) note("{\"event\":\"prompt\",\"rule\":%d,\"interact\":%d,\"own_key\":%d}", known, interact, own);
    was = lead;
}
static int hook() {
    auto name = control::runtime<const char* (*)(uint32_t)>("act_name"); setKey = control::runtime<decltype(setKey)>("act_set"); keys = control::runtime<int16_t*>("g_act_key"); buttons = control::runtime<int16_t*>("g_bind_key");
    for (uint32_t i = 0; name && i <= 0x28; i++) if (auto n = name(i); n && !strcmp(n, "Interact")) interact = int(i);
    if (interact < 0 || !keys) setKey = nullptr;
    return setKey != nullptr;
}
}
