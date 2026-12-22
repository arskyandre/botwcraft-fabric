// What Steve carries goes with the game's saves: the mod is told when the game has written a save and when it has loaded
// one, and which (the mod's BotwSaves keeps and puts back Steve's things under that name).
//
// Two numbers of the game's saved data say it. LastSaveTime_Lower is when the save was written: the same after a load of
// it, another after every save, the game's own among them. PlayReport_PlayTime is the seconds played: one more every
// second, and after a load the loaded save's, so it has gone back, or forward by more than the time that has passed.
//
// A message may be lost on the way: each of the last four is sent again every two seconds for twenty seconds, and the mod
// takes each number once. Not for longer: a Minecraft opened later has Steve's things as he left them.
#pragma once
namespace saves {
namespace p = botwcraft::proto;
struct Told {int kind; int32_t save, play; int number; uint64_t since = 0;};
static void tick() {
    static std::deque<Told> told; static int numbers = 0, sent = 0, steady = 0; static int32_t save = 0, play = 0, nextSave = 0, nextPlay = 0; static bool known = false; static uint64_t askedAt = 0, seenAt = 0, sentAt = 0;
    const uint64_t now = GetTickCount64(); if (now - askedAt < 500) return;
    askedAt = now; auto tell = [&](int kind) {told.push_back({kind, nextSave, nextPlay, ++numbers}); if (told.size() > 4) told.pop_front(); note("{\"event\":\"save\",\"kind\":\"%s\",\"save\":%d,\"play\":%d,\"number\":%d}", kind ? "loaded" : "saved", nextSave, nextPlay, numbers);};
    int32_t s = 0, t = 0;
    if (!control::link || !game::latest().there || !calls::flag("LastSaveTime_Lower", s) || !calls::flag("PlayReport_PlayTime", t)) steady = 0;
    else {
        // Seen twice before it is believed: the data is filled while the game loads.
        steady = steady && s == nextSave && t >= nextPlay && t <= nextPlay + 3 ? steady + 1 : 1; nextSave = s; nextPlay = t;
        if (steady >= 2) {
            if (!known || t + 1 < play || t > play + int64_t(now - seenAt) / 1000 + 5) tell(1); else if (s != save) tell(0);
            known = true; save = s; play = t; seenAt = now;
        }
    }
    if (told.empty() || !control::minecraftThere || (told.back().number == sent && now - sentAt < 2000)) return;
    for (auto& m : told) {if (!m.since) m.since = now; if (now - m.since <= 20000) control::give({p::kInSave, uint16_t(m.kind), m.save, m.number, m.play});}
    sent = told.back().number; sentAt = now;
}
static int hook() {calls::each.push_back(tick); return 1;}
}
