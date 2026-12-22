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
// The game asks Savage Wind first whether an action's own key is down (1, 0), and looks at the pad's buttons only without an
// answer (-1). An action with another key than Savage Wind's first choice, as Interact with G, is answered from the keys that
// Savage Wind saw itself: never while Steve leads, for the bridge has taken them (G opened no chest). He plays Link's pad: no
// answer then, for any action, whatever keys the player has chosen for Link. Without the window's focus there is none either.
static int (*queryBefore)(int, uint64_t, uint64_t, uint64_t, uint64_t) = nullptr;
static int query(int kind, uint64_t pad, uint64_t id, uint64_t from, uint64_t masks) {
    const int answer = queryBefore(kind, pad, id, from, masks); return control::mode == control::kLead ? -1 : answer;
}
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
static int hook(HMODULE gameLibrary) {
    auto name = control::runtime<const char* (*)(uint32_t)>("act_name"); setKey = control::runtime<decltype(setKey)>("act_set"); keys = control::runtime<int16_t*>("g_act_key"); buttons = control::runtime<int16_t*>("g_bind_key");
    for (uint32_t i = 0; name && i <= 0x28; i++) if (auto n = name(i); n && !strcmp(n, "Interact")) interact = int(i);
    if (interact < 0 || !keys) setKey = nullptr;
    queryBefore = control::runtime<decltype(queryBefore)>("rt_act_query"); const bool asked = queryBefore && replaceImport(gameLibrary, "rt_act_query", (void*)query);
    if (!asked) note("{\"event\":\"missing\",\"name\":\"rt_act_query\"}");
    return (setKey != nullptr) + asked;
}
}
