// Link's pouch: the game's own list of what he carries, to Minecraft (PouchTable), and Minecraft's requests (PouchRequest)
// done by the game's own functions, all on the game's thread (calls.h). The game's list is the truth for both games.
// The list and the names of the functions: the decompilation's uiPauseMenuDataMgr.h; the places are 1.9.0's.
#pragma once
namespace pouch {
namespace p = botwcraft::proto;
constexpr uint64_t kManager = 0x1e18570, kLock = 0x28, kList = 0x68;                                       // PauseMenuDataMgr
constexpr uint64_t kItemGet = 0xd921bc, kRemoveItem = 0xd93320, kRemoveEquipped = 0xd93658, kRemoveArrow = 0xd93814, kKeepInSave = 0xd92954;
constexpr uint64_t kEnter = 0xeaff08, kLeave = 0xeaff18;                                                   // the game's lock (sead::CriticalSection)
constexpr uint64_t kMakeEquipment = 0xe88fb0, kDefaultArmour = 0xb25444, kSwitch = 0xcbe4d0, kDefaultNames = 0x1e18110, kMaker = 0x1e0c998;
constexpr uint64_t kCookAction = 0x72edfc, kEffectsNow = 0xce0324;                                         // the last: what was given to Link begins to count
constexpr uint64_t kLinkFlags = 0xC98, kLinkFlagsLock = 0xC58, kLinkEmpty = 0x1120, kWeaponLife = 0xD4C;                        // Link: "take what was made" is flag 0x20; which hands are asked to be empty
constexpr int kMost = 420;
struct Node {Node *previous, *next;};
struct Item {   // PouchItem, 0x298 bytes
    uint64_t table; Node node; int32_t type, use, value; uint8_t equipped, carried, pad[2]; uint64_t nameTable; const char* nameAt; int32_t nameRoom; char name[64]; int32_t gap; int32_t cook[5];   // a dish: hearts (quarters), seconds, price, effect and level (both floats)
    static Item* of(Node* n) {return reinterpret_cast<Item*>(reinterpret_cast<uint8_t*>(n) - offsetof(Item, node));}
};
// The item the game shows in its next "you got" window: Minecraft's own requests must not stay there.
struct Newest {uint8_t *at, was[0x80]; explicit Newest(uint64_t m) : at(reinterpret_cast<uint8_t*>(m + 0x44540 + 0x18)) {memcpy(was, at, sizeof(was));} ~Newest() {memcpy(at, was, sizeof(was));}};
static_assert(offsetof(Item, value) == 0x20 && offsetof(Item, nameTable) == 0x28 && offsetof(Item, name) == 0x3c && offsetof(Item, cook) == 0x80);

static uint64_t manager() {return calls::data<uint64_t>(kManager);}
struct Held {uint64_t lock; explicit Held(uint64_t l) : lock(l) {calls::call(kEnter, {lock});} ~Held() {calls::call(kLeave, {lock});}};
template <class F> static void items(uint64_t m, F&& each) {   // with the lock held; each gives false to stop
    auto head = reinterpret_cast<Node*>(m + kList); int n = 0; for (auto at = head->next; at && at != head && n < kMost; n++) {auto next = at->next; if (!each(*Item::of(at))) return; at = next;}
}
static bool named(const Item& i, const char* name) {return !strncmp(i.name, name, sizeof(i.name));}
// The item of that name: the equipped one, else the one whose value is nearest.
static Item* find(uint64_t m, const char* name, int value, bool equippedFirst = true) {
    Item* best = nullptr; int64_t score = 0; items(m, [&](Item& i) {if (named(i, name)) {const int64_t s = equippedFirst && i.equipped ? -1 : std::abs(int64_t(i.value) - value); if (!best || s < score) {best = &i; score = s;}} return true;}); return best;
}
// That one equipped and no other of its type (none: no one); kept in the game's saved data as the game's own equipping does.
static void equip(uint64_t m, int type, const Item* one) {
    bool changed = false; items(m, [&](Item& i) {if (i.type == type) {const uint8_t want = &i == one; changed |= i.equipped != want; i.equipped = want;} return true;}); if (changed) calls::call(kKeepInSave, {m, m + kList});
}

// ---- what Link holds and wears -------------------------------------------------------------------------------------------------
// The maker of Link's things makes one at a time for each place (0 sword, 1 shield, 2 bow, 3 to 5 armour); Link takes it when told.
static int placeOf(int type) {constexpr int places[]{0, 2, -1, 1, 3, 4, 5}; return type >= 0 && type < 7 ? places[type] : -1;}
static uint64_t takeBy[6]{}; static bool offered[6]{};
static void make(Item& i) {calls::String who("PauseMenuDataMgr"); calls::call(kMakeEquipment, {reinterpret_cast<uint64_t>(&i), who}); if (const int k = placeOf(i.type); k >= 0) {takeBy[k] = GetTickCount64() + 8000; offered[k] = false;}}
static void take(uint64_t link) {
    const uint64_t maker = calls::data<uint64_t>(kMaker), now = GetTickCount64(); bool ready = false; if (!maker) return;
    for (int k = 0; k < 6; k++) if (takeBy[k]) {if (*reinterpret_cast<int32_t*>(maker + 0x98 + 0x68 * k + 0x50) == 2) ready = offered[k] = true; else if (offered[k] || now > takeBy[k]) takeBy[k] = 0;}
    uint8_t empty[3]{}; if (get(link + kLinkEmpty, empty)) ready |= empty[0] || empty[1] || empty[2];
    if (!ready) return;
    Held g(link + kLinkFlagsLock); *reinterpret_cast<uint32_t*>(link + kLinkFlags) |= 0x20;
}
// The weapon Link has in his hands, as an actor (0 sword, 1 shield, 2 bow).
static uint64_t inHand(uint64_t link, int place, const char* name) {
    constexpr uint64_t links[]{0xb98, 0xbb0, 0xbc8}; uint64_t holder = 0, actor = 0, nameAt = 0; char is[64]{};
    return get(link + links[place], holder) && get(holder + 72, actor) && get(actor + 0x10, nameAt) && read(nameAt, is, sizeof(is)) && !strncmp(is, name, 63) ? actor : 0;
}
struct Want {char name[64]{}; int value = 0; bool open = false; uint64_t settle = 0; const Item* item = nullptr;};
static Want wants[3];   // by place
static struct {char name[64]{}; const Item* item = nullptr; int value = 0; uint64_t at = 0;} putAway;   // the last weapon Steve held, for one that broke
constexpr int kTypeOf[]{p::kPouchSword, p::kPouchShield, p::kPouchBow};
static void hold(int place, const char* name, int value) {
    auto& w = wants[place]; if (!name[0] && w.item) {memcpy(putAway.name, w.name, 64); putAway.item = w.item; putAway.value = w.value; putAway.at = GetTickCount64();}
    strncpy(w.name, name, 63); w.value = value; w.open = true;
}
// Whatever Steve holds is Link's, once the pouch has it; its durability is one number in Minecraft, the pouch and Link's hands.
static void hands(uint64_t m, uint64_t link) {
    const uint64_t now = GetTickCount64(); for (int k = 0; k < 3; k++) {
        auto& w = wants[k]; if (takeBy[k]) w.settle = now + 1500; if (!w.open && now > w.settle) continue;
        if (!w.name[0]) {
            if (!w.open) continue;
            w.open = false; w.item = nullptr; {Held g(m + kLock); equip(m, kTypeOf[k], nullptr);}
            uint64_t none = 0; calls::call(kSwitch, {link, calls::kMain + kDefaultNames + 16 * kTypeOf[k], 30, 0xFFFFFFFF, reinterpret_cast<uint64_t>(&none)});   // as the pouch does for an empty hand
            note("{\"event\":\"hand\",\"place\":%d,\"name\":\"\"}", k); continue;
        }
        Item* i; {
            Held g(m + kLock); i = find(m, w.name, w.value, w.item != nullptr); if (!i || i->type != kTypeOf[k]) continue;   // not in the pouch yet: again next time
            const bool other = w.item != i; if (w.open) equip(m, i->type, i);
            // A weapon Link has just taken writes the last one's life into the pouch: the value asked for stays.
            if (w.value > 0 && i->value != w.value) {i->value = w.value; calls::call(kKeepInSave, {m, m + kList});}
            if (const uint64_t actor = inHand(link, k, w.name); actor && !other && !takeBy[k]) {if (w.value > 0) *reinterpret_cast<int32_t*>(actor + kWeaponLife) = w.value;}
            if (!w.open) continue;
            w.open = false; w.settle = now + 1500; if (!other) continue;
            w.item = i;
        }
        make(*i); note("{\"event\":\"hand\",\"place\":%d,\"name\":\"%s\",\"value\":%d}", k, w.name, i->value);
    }
}
// A tool of Minecraft's in Steve's hand, while no weapon of the game's is: Link holds one of the game's of that kind, made
// for him and in no pouch, so that an axe fells the game's trees and a pickaxe breaks its rocks (swing.h). It does not wear.
static std::atomic<uint32_t> toolClass{0};   // from the mod: what kind of thing is in his main hand
static const char* toolOf(uint32_t kind) {return kind == p::kWeaponBlade ? "Weapon_Sword_001" : kind == p::kWeaponAxe ? "Weapon_Lsword_032" : kind == p::kWeaponPick ? "Weapon_Lsword_031" : kind == p::kWeaponPierce ? "Weapon_Spear_001" : nullptr;}   // the traveller's sword, the woodcutter's axe, the sledgehammer, the traveller's spear
static void tool(uint64_t m, uint64_t link) {
    alignas(8) static uint8_t room[0x298]; static char has[64]{}; static uint64_t since = 0, quiet = 0, lacking = 0, changed = 0; static uint32_t kind = 0; const uint64_t now = GetTickCount64(); const auto& w = wants[0];
    // One of the game's: hands() gives Link that one. But a pouch with no room for it never has it: then he borrows its like.
    if (!w.name[0] || !w.open) lacking = 0; else if (!lacking) lacking = now;
    const bool noRoom = lacking && now - lacking > 1500; if (w.name[0] && !noRoom) {if (!w.open) has[0] = 0; quiet = now + 300; return;}
    if (kind != toolClass) {kind = toolClass; changed = now;}   // what is asked of the pouch comes a moment after this
    const char* mine = toolOf(kind); std::string want = control::mode != control::kLead ? has : noRoom ? w.name : mine ? mine : ""; if ((w.open && !noRoom) || takeBy[0] || now < quiet || now - changed < 400) return;
    if (want.rfind("Weapon_", 0) || want.size() < 10) want.clear();
    if (want == has) {
        if (!has[0]) return; const uint64_t actor = inHand(link, 0, has); if (actor) {*reinterpret_cast<int32_t*>(actor + kWeaponLife) = 5000; since = now;} else if (now - since > 3000) has[0] = 0;   // taken from him (a scene): made again
        return;
    }
    if (want.empty()) {uint64_t none = 0; calls::call(kSwitch, {link, calls::kMain + kDefaultNames + 16 * p::kPouchSword, 30, 0xFFFFFFFF, reinterpret_cast<uint64_t>(&none)}); has[0] = 0; quiet = now + 500; note("{\"event\":\"tool\",\"name\":\"\"}"); return;}
    // Made as the pouch's own are, from an item like those: a copy of one, with this name.
    bool like = false; {Held g(m + kLock); items(m, [&](Item& i) {memcpy(room, &i, sizeof(room)); like = true; return false;});} if (!like) return;
    auto& i = *reinterpret_cast<Item*>(room); i.node = {}; i.type = p::kPouchSword; i.use = want[7] == 'L' ? 1 : want[8] == 'p' ? 2 : 0; i.value = 5000; i.equipped = 1; i.nameAt = i.name; memset(i.name, 0, sizeof(i.name)); strncpy(i.name, want.c_str(), 63); memset(i.cook, 0, sizeof(i.cook));
    make(i); strncpy(has, want.c_str(), 63); since = now; note("{\"event\":\"tool\",\"name\":\"%s\",\"no_room\":%d}", has, noRoom);
}
struct Clothes {char name[64]{}; bool open = false;}; static Clothes clothes[3];   // asked for, from the head down
static void wear(uint64_t m, int type, const char* name) {
    if (type < p::kPouchHead || type > p::kPouchLower) return;
    Item* i = nullptr; bool same = true; {
        Held g(m + kLock); if (name[0] && (!(i = find(m, name, 0)) || i->type != type)) {note("{\"event\":\"wear\",\"refused\":\"%s\"}", name); return;}
        items(m, [&](Item& o) {same &= o.type != type || (o.equipped != 0) == (&o == i); return true;}); if (!same) equip(m, type, i);
    }
    if (same) return;   // he wears it: dressed again while the game dresses him itself, the first clothes stayed where they were
    if (i) make(*i); else {calls::String who("PauseMenuDataMgr"); const int k = placeOf(type); calls::call(kDefaultArmour, {calls::data<uint64_t>(kMaker), uint64_t(k), who}); takeBy[k] = GetTickCount64() + 8000; offered[k] = false;}
    note("{\"event\":\"wear\",\"type\":%d,\"name\":\"%s\"}", type, name);
}

static void dress(uint64_t m) {
    if (control::screen & 3) return;   // the title, a save being loaded: the game dresses him
    for (int k = 0; k < 3; k++) if (clothes[k].open) {clothes[k].open = false; wear(m, p::kPouchHead + k, clothes[k].name);}
}

// ---- things that come and go ---------------------------------------------------------------------------------------------------
static void remove(uint64_t m, const char* name, int count) {
    calls::String s(name); int type = -1; bool broken = false; {
        Held g(m + kLock); Item* i = find(m, name, 0); if (!i) return;
        type = i->type;
        if (type <= p::kPouchShield && type != p::kPouchArrow) {   // one each. The one that broke in Steve's hand, not another of its name:
            if (count == 1 && !strncmp(putAway.name, name, 63) && putAway.value <= 100 && GetTickCount64() - putAway.at < 3000) items(m, [&](Item& x) {if (&x == putAway.item && named(x, name)) {x.equipped = 1; broken = true;} return true;});
        } else if (count > 1 && type != p::kPouchArrow) {   // a stack at once: the game takes the last one, and keeps the rest in its save
            Item* stack = nullptr; items(m, [&](Item& x) {if (named(x, name) && !x.equipped && x.value > 1) {stack = &x; return false;} return true;});
            if (stack) {const int n = std::min(count, stack->value) - 1; stack->value -= n; count -= n;}
        }
    }
    if (type == p::kPouchArrow) {calls::call(kRemoveArrow, {m, s, uint64_t(count)}); return;}
    if (broken) {calls::call(kRemoveEquipped, {m, s}); return;}
    for (int k = 0; k < std::min(count, 60); k++) {
        bool loose = false; {Held g(m + kLock); items(m, [&](Item& x) {loose |= named(x, name) && !x.equipped; return !loose;});}
        calls::call(loose ? kRemoveItem : kRemoveEquipped, {m, s});
    }
}
// The game's own cooking of up to five things (an action of its events): the dish goes into the pouch.
//
// At a burning pot near Link it is the pot's own doing, with its scene (what CookPotRoot does with "Cook", 81af24): the dish is
// cooked into the pot, and the scene gives it to Link and shows it. Else the dish comes at once.
constexpr uint64_t kPotBrain = 0x1c4d818, kPotDish = 0x290, kCookingManager = 0x1d67b28, kCook = 0xd0247c, kCookScene = 0xd151f8, kSceneDish = 0xd028fc, kDoes = 0x1537800, kBurning = 0x15c5370, kLightPot = 0x81a998, kBloodMoon = 0x141a35c;
static uint64_t potNear(const float* place, float range, uint64_t& pot) {   // the nearest one's brain (CookPotRoot)
    uint64_t best = 0; float near2 = range * range;
    actors::visit([&](uint64_t actor, const actors::Head&, const char* name) {
        float m[12]; uint64_t a = 0, b = 0, brain = 0, of[2]{}; if (strncmp(name, "Item_CookSet", 12) || !get(actor + control::kActorMatrix, m)) return;
        const float x = m[3] - place[0], y = m[7] - place[1], z = m[11] - place[2], d = x * x + y * y + z * z;
        if (d < near2 && get(actor + 0x558, a) && get(a + 0x80, b) && get(b + 8, brain) && get(brain, of) && of[0] == calls::kMain + kPotBrain && of[1] == actor) {near2 = d; best = brain; pot = actor;}
    });
    return best;
}
static uint64_t burningPot(uint64_t& pot) {   // near Link
    float link[12]; if (!get(control::link + control::kActorMatrix, link)) return 0;
    const float place[3]{link[3], link[7], link[11]}; const uint64_t best = potNear(place, 6, pot); if (!best) return 0;
    calls::String burning(reinterpret_cast<const char*>(calls::kMain + kBurning)); return calls::call(kDoes, {best, burning}) & 1 ? best : 0;
}
// A fire arrow at a pot, or flint and steel on it: its wood burns.
static void lightPot(float x, float y, float z) {
    calls::later([=] {const float place[3]{x, y, z}; uint64_t pot = 0; if (const uint64_t brain = potNear(place, 1.6f, pot)) {calls::call(kLightPot, {brain, 1}); note("{\"event\":\"pot_lit\"}");}});
}
static bool cook(const std::vector<std::string>& things) {
    std::deque<calls::String> names; for (int k = 0; k < 5; k++) names.emplace_back(k < int(things.size()) ? things[k].c_str() : "");
    uint64_t pot = 0, cooking = 0; const uint64_t brain = burningPot(pot), at = calls::data<uint64_t>(kCookingManager);
    if (brain && at && get(at, cooking) && cooking) {
        alignas(8) uint8_t luck[8]{0, 1}; uint64_t worlds = 0, world = 0, times = 0, moon = 0;   // luck as at the game's pots: some dishes come out better, all of them under a blood moon
        if (get(calls::kMain + 0x1d66460, worlds) && get(worlds, world) && world && get(world + 0x5c8, times) && times && get(times + 0x30, moon) && moon) luck[0] = calls::call(kBloodMoon, {moon}) & 1;
        const uint64_t dish = brain + kPotDish;
        if (calls::call(kCook, {cooking, names[0], names[1], names[2], names[3], names[4], dish, reinterpret_cast<uint64_t>(luck)}) & 1) {
            calls::call(kSceneDish, {cooking, dish}); const bool scene = calls::call(kCookScene, {pot, dish, dish}) & 1; note("{\"event\":\"cook_scene\",\"scene\":%d,\"moon\":%d}", scene, luck[0]);
            if (scene) return true;
        }
    }
    alignas(8) uint8_t action[0x80]{}; int32_t dishes = 1; *reinterpret_cast<const void**>(action + 0x20) = &dishes;
    for (int k = 0; k < 5; k++) memcpy(action + 0x28 + 16 * k, &names[k], 16);
    return calls::call(kCookAction, {reinterpret_cast<uint64_t>(action)}) & 1;
}
// A dish's effect on Link: what the game does as he eats (e3ed1c): the effect on him, then its level and time for the save and the screen.
struct Effect {int id; uint32_t on[3], show[6];};
constexpr Effect kEffects[]{
    {4, {0xcbfd38}, {0xd37520, 0xd37540}}, {5, {0xcbfd88}, {0xd37450, 0xd37420}}, {6, {0xcbfe78}, {0xd374b0, 0xd374d0}}, {10, {0xcbfc98}, {0xd37350, 0xd37370}},   // heat, cold, shock, attack
    {11, {0xcbfce8}, {0xd37470, 0xd37490}}, {12, {0xcbff18}, {0xd37580, 0xd375a0}}, {16, {0xcbfdd8}, {0xd373a0, 0xd373c0}},                                     // defence, quiet, fireproof
    {13, {0xcbfb04, 0xcbfb58, 0xcbfbac}, {0xd37600, 0xd37620, 0xd375c0, 0xd375e0, 0xd373e0, 0xd37400}}};                                                       // speed
static bool effect(uint64_t link, int id, int level, int seconds) {
    for (const auto& e : kEffects) if (e.id == id && level > 0 && seconds > 0) {
        const float time = float(seconds) * 30; for (auto f : e.on) if (f) calls::call(f, {link, uint64_t(level)}, {{time}, 1});
        for (int k = 0; k < 6; k += 2) if (e.show[k]) {calls::call(e.show[k], {uint64_t(level), 0}); calls::call(e.show[k + 1], {0}, {{time}, 1});}
        calls::call(kEffectsNow, {link}); return true;
    }
    return false;
}

// ---- Minecraft's side ----------------------------------------------------------------------------------------------------------
static uint32_t done = 0; static std::vector<std::string> pot;
static void requests(uint64_t m, uint64_t link) {
    auto ring = ipcBase + p::kOffPouch + p::kOffPouchRequests; std::atomic_ref head(*reinterpret_cast<uint64_t*>(ring)), tail(*reinterpret_cast<uint64_t*>(ring + 0x40));
    const uint64_t to = head.load(std::memory_order_acquire); uint64_t at = tail.load(std::memory_order_relaxed); if (to < at || to - at > p::kPouchRequestEntries) {tail.store(to, std::memory_order_release); return;}
    for (int n = 0; at < to && n < 8; n++) {   // no more in one frame
        p::PouchRequest r; memcpy(&r, ring + 0x80 + (at & (p::kPouchRequestEntries - 1)) * sizeof(r), sizeof(r)); r.name[63] = 0; tail.store(++at, std::memory_order_release);
        bool plain = r.name[0] != 0; for (const char* c = r.name; *c; c++) plain &= *c > 0x20 && *c < 0x7F && *c != '"' && *c != '\\'; const bool none = !r.name[0]; bool good = true;
        if (r.kind == p::kPouchAdd && plain && r.value >= 0) {calls::String s(r.name); Newest keep(m); calls::call(kItemGet, {m, s, uint64_t(std::min(r.value, 100000)), 0});}
        else if (r.kind == p::kPouchRemove && plain && r.value > 0) remove(m, r.name, std::min(r.value, 999));
        else if (r.kind == p::kPouchEquip && (plain || none)) hold(0, r.name, r.value);
        else if (r.kind == p::kPouchGear && (plain || none)) {
            int type = r.value; if (plain) {Held g(m + kLock); const Item* i = find(m, r.name, r.value); type = i ? i->type : -1;}
            if (good = type == p::kPouchBow || type == p::kPouchShield; good) hold(type == p::kPouchBow ? 2 : 1, r.name, none ? 0 : r.value);
        }
        else if (r.kind == p::kPouchWear && (plain || none)) {
            if (good = r.value >= p::kPouchHead && r.value <= p::kPouchLower; good) {auto& c = clothes[r.value - p::kPouchHead]; memcpy(c.name, r.name, 64); c.open = true;}
        }
        else if (r.kind == p::kPouchCookThing && plain && r.value >= 0 && r.value < 5) {if (pot.size() <= size_t(r.value)) pot.resize(r.value + 1); pot[r.value] = r.name;}
        else if (r.kind == p::kPouchCook && r.value > 0 && size_t(r.value) <= pot.size()) {pot.resize(r.value); good = cook(pot); pot.clear();}
        else if (r.kind == p::kPouchEffect) good = effect(link, r.value & 0xFF, r.value >> 8 & 0xFF, r.value >> 16 & 0xFFFF);
        else good = false;
        done = r.serial; note("{\"event\":\"pouch_request\",\"kind\":%u,\"name\":\"%s\",\"value\":%d,\"serial\":%u,\"good\":%d}", r.kind, plain ? r.name : "", r.value, r.serial, good);
    }
}
static void publish(uint64_t m) {   // m 0: no list
    static std::vector<p::PouchRecord> last; static uint32_t toldDone = 0; static int toldLive = -1; std::vector<p::PouchRecord> now;
    if (m) {Held g(m + kLock); items(m, [&](Item& i) {
        if (i.type < 0 || i.type > p::kPouchKey) return true;
        p::PouchRecord r{}; r.type = i.type; r.value = i.value; r.flags = i.equipped ? uint32_t(p::kPouchEquipped) : 0; memcpy(r.name, i.name, 63);
        if (i.type == p::kPouchFood) {r.heal = i.cook[0]; r.effectTime = i.cook[1]; r.price = i.cook[2]; memcpy(&r.effect, &i.cook[3], 4); memcpy(&r.effectLevel, &i.cook[4], 4);} now.push_back(r); return true;});}
    const bool same = now.size() == last.size() && (now.empty() || !memcmp(now.data(), last.data(), now.size() * sizeof(now[0]))); if (same && toldDone == done && toldLive == (m != 0)) return;
    auto table = reinterpret_cast<p::PouchTable*>(ipcBase + p::kOffPouch); std::atomic_ref seq(table->seq); const uint32_t v = seq.load(std::memory_order_relaxed);
    seq.store(v + 1, std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release);
    if (!now.empty()) memcpy(table->items, now.data(), now.size() * sizeof(now[0]));
    table->count = uint32_t(now.size()); table->live = m != 0; table->done = done; std::atomic_thread_fence(std::memory_order_release); seq.store(v + 2, std::memory_order_release);
    if (!same || toldLive != (m != 0)) note("{\"event\":\"pouch\",\"live\":%d,\"items\":%zu}", m != 0, now.size());
    last.swap(now); toldDone = done; toldLive = m != 0;
}
// Once a frame, on the game's thread at its safe place.
static void tick() {
    static uint64_t of = 0, saidAt = 0; if (!ipcBase) return;
    const uint64_t link = control::link, m = manager(), now = GetTickCount64(); const bool there = m && link && game::latest().there;
    if (!there) {if (of) {of = 0; publish(0);} return;}
    if (of != link) {of = link; pot.clear(); putAway = {}; for (auto& w : wants) w = {}; for (auto& t : takeBy) t = 0;}   // a load: other items
    if (control::minecraftThere) {requests(m, link); hands(m, link); tool(m, link); dress(m); take(link);}
    if (now - saidAt >= 100) {saidAt = now; publish(m);}
}
static int hook() {calls::each.push_back(tick); return 1;}
}
