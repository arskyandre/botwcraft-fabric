// The game's creatures near Link, for Minecraft: stand-ins that can be struck, bumped into and named.
// ksys::act::BaseProcMgr keeps every running actor in job lists (layouts: the public decompilation, checked in the
// running game): +0x90 the lists of 7 job types, 0x180 bytes each, of 16 lists of 0x18 bytes: previous, next, count.
// A node: previous, next, the actor. Read by the bridge's own thread, which nothing of the game waits for: every
// pointer is read safely, every walk is bounded, and an actor counts only while its id and class still match.
#pragma once
namespace actors {
namespace p = botwcraft::proto;
constexpr uint64_t kManager = 0x7001e937f8, kLists = 0x90, kLifeSlot = 0x2B8; constexpr float kRange = 96, kKeep = 112, kThingRange = 40, kThingKeep = 48;   // the game's units
enum Kind {kNothing, kEnemy, kPerson, kAnimal, kThing};
struct Tracked {uint64_t actor = 0, table = 0; uint32_t id = 0; int kind = 0, lifeAt = -1, life = 0, most = 0; char name[40]{}; float at[3]{}, yaw = 0, width = 1, height = 1.8f, distance = 0; bool boxed = false, giant = false; float body[3]{};};   // body: the middle of its box's floor
static std::mutex lock; static std::vector<Tracked> tracked;
struct Head {uint64_t table, base, name; uint8_t rest[0x48]; uint32_t id; uint8_t state;};   // BaseProc's first fields
static_assert(offsetof(Head, id) == 0x60);

static int kindOf(const char* n) {
    auto starts = [&](const char* s) {return !strncmp(n, s, strlen(s));}; const size_t length = strlen(n);
    if (starts("Enemy_")) return kEnemy; if (starts("Npc_")) return kPerson; if (starts("Animal_")) return kAnimal;
    if (length > 4 && !strcmp(n + length - 4, "_Far")) return kNothing;
    for (auto s : {"Obj_Tree", "Kibako", "Barrel", "Obj_BarrelOld", "Item_CookSet"}) if (starts(s)) return kThing;
    return !strcmp(n, "Pot") || strstr(n, "Pot_") ? kThing : kNothing;
}
// Where a class keeps its life: its own function for it is "add x0, x0, #N; ret".
static int lifeAt(uint64_t table) {
    static std::unordered_map<uint64_t, int> known; if (auto it = known.find(table); it != known.end()) return it->second;
    uint64_t f = 0; uint32_t code[2]{}; int at = -1;
    if (get(table + kLifeSlot, f) && get(f, code) && code[1] == 0xD65F03C0 && (code[0] & 0xFFC003FF) == 0x91000000) at = int(code[0] >> 10 & 0xFFF);
    return known[table] = at;
}
static bool refresh(Tracked& t) {
    Head h; if (!get(t.actor, h) || h.id != t.id || h.table != t.table || h.state == 3) return false;
    float m[12], box[6]; if (!get(t.actor + control::kActorMatrix, m) || !get(t.actor + 0x500, box)) return false;
    for (int k = 0; k < 3; k++) {t.at[k] = m[3 + 4 * k]; if (!std::isfinite(t.at[k]) || std::abs(t.at[k]) > 100000) return false;}
    if (std::isfinite(m[2]) && std::isfinite(m[10]) && (m[2] != 0 || m[10] != 0)) t.yaw = std::atan2(-m[2], m[10]) * 57.29578f;
    const float d[3]{box[3] - box[0], box[4] - box[1], box[5] - box[2]}; t.boxed = d[0] > .1f && d[1] > .1f && d[2] > .1f && d[0] < 40 && d[1] < 40 && d[2] < 40;
    t.giant = t.boxed && std::max({d[0], d[1], d[2]}) >= 4;   // one to stand on: its own shape stays solid
    for (int k = 0; k < 3; k++) t.body[k] = t.at[k];
    if (t.boxed && t.kind != kThing) {   // the box is the actor's own: it is not always about its place, nor begins at its feet
        const float x = (box[0] + box[3]) / 2, y = box[1], z = (box[2] + box[5]) / 2;
        for (int k = 0; k < 3; k++) if (const float to = m[4 * k] * x + m[4 * k + 1] * y + m[4 * k + 2] * z; std::abs(to) < 40) t.body[k] += to;
    }
    t.width = t.boxed ? std::clamp(std::min(d[0], d[2]), .3f, 8.f) : 1.f; t.height = t.boxed ? std::clamp(t.kind == kThing ? box[4] : box[4] - box[1], .3f, 16.f) : 1.8f;   // square, by the narrower side
    if (t.kind == kThing) {t.width = std::clamp(t.width, .6f, 1.3f); t.height = std::clamp(t.height, .6f, 3.9f);}   // a trunk, not a crown
    int life = 0; if (t.lifeAt >= 0 && get(t.actor + t.lifeAt, life) && life >= 0 && life < 1000000) {t.life = life; t.most = std::max(t.most, life);}
    return true;
}
// Every running actor but Link, once: each(actor, its first fields, its name).
template <class F> static void visit(F&& each) {
    uint64_t manager = 0, lists = 0; int32_t types = 0; std::unordered_map<uint64_t, bool> seen; struct List {uint64_t previous, next; int64_t count;}; thread_local static List all[7][16];
    if (!get(kManager, manager) || !get(manager + kLists, lists) || !get(manager + kLists - 8, types) || types != 7 || !read(lists, all, sizeof(all))) return;
    for (int t = 0; t < 7; t++) for (int l = 0; l < 16; l++) {
        const uint64_t head = lists + t * 0x180 + l * 0x18; uint64_t node = all[t][l].next;
        for (int n = 0; n < 4096 && node && node != head; n++) {
            uint64_t link3[3]; if (!get(node, link3)) break; node = link3[1]; const uint64_t actor = link3[2];
            if (!actor || actor == control::link || !seen.emplace(actor, true).second) continue;
            Head h; char name[40]{}; if (!get(actor, h) || h.state == 3 || !read(h.name, name, sizeof(name) - 1)) continue;
            for (char& c : name) if (c && (c < 33 || c > 126 || c == '"' || c == '\\')) c = 0;
            each(actor, h, name);
        }
    }
}
static void walk(const double* link, const std::vector<Tracked>& before, std::vector<Tracked>& out) {
    visit([&](uint64_t actor, const Head& h, const char* name) {
            Tracked a; memcpy(a.name, name, sizeof(a.name));
            a.kind = kindOf(a.name); if (!a.kind) return;
            a.actor = actor; a.table = h.table; a.id = h.id; a.lifeAt = lifeAt(h.table); auto old = std::find_if(before.begin(), before.end(), [&](auto& o) {return o.id == a.id && o.actor == actor;});
            if (old != before.end()) a.most = old->most;
            if (!refresh(a)) return;
            a.distance = float(std::hypot(a.at[0] - link[0], a.at[1] - link[1], a.at[2] - link[2])); const bool had = old != before.end();
            if (a.distance <= (a.kind == kThing ? had ? kThingKeep : kThingRange : had ? kKeep : kRange)) out.push_back(a);
    });
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) {return a.distance < b.distance;}); if (out.size() > p::kMaxActors) out.resize(p::kMaxActors);
}
static void publish(const std::vector<Tracked>& list) {
    auto table = reinterpret_cast<p::ActorTable*>(ipcBase + p::kOffActorTable); auto seq = std::atomic_ref(table->seq); const auto v = seq.load(std::memory_order_relaxed);
    seq.store(v + 1, std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release); uint32_t n = 0;
    for (const auto& t : list) {
        auto& r = table->actors[n++]; r = {}; const bool dead = t.kind == kEnemy && t.lifeAt >= 0 && !t.life; r.formId = t.id; r.flags = (t.kind == kEnemy ? uint32_t(p::kActorHostile) : 0u) | (dead ? uint32_t(p::kActorDead) : 0u);
        if (!dead && t.kind != kThing && (t.kind != kAnimal || (t.boxed && t.width >= .6f && t.height >= .7f))) r.flags |= p::kActorSolid;   // a thing is in the ground's collision already
        r.x = float(control::toMc(t.body[0], 0)); r.y = float(control::toMc(t.body[1], 1)); r.z = float(control::toMc(t.body[2], 2)); r.yaw = t.yaw; r.width = float(t.width / kScale); r.height = float(t.height / kScale);
        r.healthFrac = t.most > 0 ? float(t.life) / float(t.most) : 1; const char* cut = strchr(t.name, '_'); snprintf(r.name, sizeof(r.name), "%s", t.kind != kThing && cut ? cut + 1 : !strncmp(t.name, "Obj_", 4) ? t.name + 4 : t.name);
    }
    table->count = n; seq.store(v + 2, std::memory_order_release);
}
static bool isThing(uint32_t id) {std::lock_guard g(lock); for (const auto& t : tracked) if (t.id == id) return t.kind == kThing; return false;}
// Who may have hurt Link: the enemy nearest to him, within 3.5 units.
static bool nearest(uint32_t& id, char* name) {
    std::lock_guard g(lock); for (const auto& t : tracked) if (t.kind == kEnemy && t.life > 0 && t.distance < 3.5f) {id = t.id; snprintf(name, 40, "%s", t.name); return true;} return false;
}
// The nearest one of that name, and how far it is.
static bool named(const char* name, uint32_t& id, float& away) {
    std::lock_guard g(lock); for (const auto& t : tracked) if (t.kind != kThing && !strcmp(t.name, name)) {id = t.id; away = t.distance; return true;} return false;
}

// ---- Steve's blows -------------------------------------------------------------------------------------------------------
// An actor's damage manager (uking::dmg::DamageManagerBase) adds up what hits it in a frame, and the actor takes the sum
// from its life by its own rules. A blow is added there as a plain hit of the game's.
struct Manager {uint64_t table, a, b, actor, callbacks[2]; int32_t f30, f34; uint64_t table2; int32_t f40, damage, impact, least, type, rank, flags, kind, reaction;};
static_assert(offsetof(Manager, f40) == 0x40 && offsetof(Manager, reaction) == 0x60);
constexpr float kToGame = 3;   // the game's life for a point of Minecraft's damage
struct Blow {uint32_t id; int amount; bool fire; uint64_t since; bool placed = false; float place[3]{}, push[3]{}; bool strong = false; int type = -1, impact = -1, rank = -1; float power = -1; uint32_t bits = 0x10;};
static std::vector<Blow> blows;
// Where the last click met a creature, from its place: the blow itself comes a tick or two later, without one.
struct Click {uint32_t id = 0; float from[3]{}; uint64_t at = 0; uint32_t ore = 0;}; static Click click;
// A Talus is hurt only at its ore, an actor of its own (Enemy_Golem_WeakPoint). Its stand-in lies within the body's, which is
// larger and so is always what Minecraft meets: whether the ore was meant is asked of Steve's look. The small ones (Little)
// are hurt all over.
static bool stone(const char* n) {return !strncmp(n, "Enemy_Golem_", 12) && strncmp(n + 12, "Little", 6) && !strstr(n, "WeakPoint");}
// A click on a Talus that met no ore.
static bool onStone(uint32_t id) {std::lock_guard g(lock); for (const auto& t : tracked) if (t.id == id) return stone(t.name) && !(click.id == id && click.ore); return false;}
// The ore of this Talus that the look meets within `reach`, or 0; `slack` widens it. With the lock held.
static uint32_t oreAt(const Tracked& body, float reach, float slack) {
    const auto a = control::now(); if (!a.valid) return 0; const float y = control::yaw / 57.29578f, x = control::pitch / 57.29578f;
    const float eye[3]{float(a.feet[0]), float(a.feet[1]) + a.eyeHeight, float(a.feet[2])}, look[3]{-std::sin(y) * std::cos(x), -std::sin(x), std::cos(y) * std::cos(x)};
    float middle[3]{body.body[0] - eye[0], body.body[1] + body.height / 2 - eye[1], body.body[2] - eye[2]}, deep = 0, aside = 0; for (int k = 0; k < 3; k++) deep += middle[k] * look[k];
    for (int k = 0; k < 3; k++) {const float d = middle[k] - look[k] * deep; aside += d * d;}
    uint32_t best = 0; float nearest = reach; for (const auto& t : tracked) if (!strncmp(t.name, "Enemy_Golem_", 12) && strstr(t.name, "WeakPoint")) {
        if (std::hypot(t.at[0] - body.at[0], t.at[1] - body.at[1], t.at[2] - body.at[2]) > 12) continue;   // another one's
        float m[12], box[6]; if (!get(t.actor + control::kActorMatrix, m) || !get(t.actor + 0x500, box)) continue;
        if (!t.boxed) for (int k = 0; k < 6; k++) box[k] = k < 3 ? -.7f : .7f;
        float in = 0, out = reach; for (int k = 0; k < 3; k++) {   // in the ore's own axes
            float o = 0, d = 0; for (int r = 0; r < 3; r++) {o += m[4 * r + k] * (eye[r] - m[4 * r + 3]); d += m[4 * r + k] * look[r];}
            const float low = box[k] - slack - o, high = box[k + 3] + slack - o; if (std::abs(d) < 1e-5f) {if (low > 0 || high < 0) out = -1; continue;}
            in = std::max(in, std::min(low / d, high / d)); out = std::min(out, std::max(low / d, high / d));
        }
        if (in > out || in > nearest || (in > deep + .5f && std::sqrt(aside) < body.width * .35f)) continue;   // the last: behind the rock
        nearest = in; best = t.id;
    }
    return best;
}
static void clicked(const p::McEvent& e) {
    std::lock_guard g(lock); auto t = std::find_if(tracked.begin(), tracked.end(), [&](auto& x) {return x.id == e.formId;}); if (t == tracked.end()) return;
    if (stone(t->name)) {click.id = t->id; click.at = GetTickCount64(); click.ore = oreAt(*t, 4.5f, .15f); return;}
    const float y = control::yaw / 57.29578f, x = control::pitch / 57.29578f, look[3]{-std::sin(y) * std::cos(x), -std::sin(x), std::cos(y) * std::cos(x)};
    float at[3]{float(control::toGame(e.a, 0)), float(control::toGame(e.b, 1)), float(control::toGame(e.c, 2))};
    // The stand-in is a box and the body in it is slimmer: on along the look, to just before the body's middle.
    const float flat = look[0] * look[0] + look[2] * look[2]; float on = flat > .01f ? ((t->body[0] - at[0]) * look[0] + (t->body[2] - at[2]) * look[2]) / flat : 0; on = std::clamp(on - t->width * .25f, 0.f, t->width);
    click.id = t->id; click.at = GetTickCount64(); for (int k = 0; k < 3; k++) click.from[k] = at[k] + look[k] * on - t->at[k];
}
static void struck(const p::McEvent& e) {
    std::lock_guard g(lock); uint32_t id = e.formId; auto find = [&] {return std::find_if(tracked.begin(), tracked.end(), [&](auto& x) {return x.id == id;});}; auto t = find(); const int amount = std::max(1, int(std::lround(e.a * kToGame)));
    if (t != tracked.end() && stone(t->name)) {
        const bool shot = e.flags & p::kHitProjectile; const uint32_t ore = shot ? oreAt(*t, 80, .5f) : click.id == id && GetTickCount64() - click.at < 400 ? click.ore : 0;
        note("{\"event\":\"stone\",\"id\":%u,\"ore\":%u,\"shot\":%d}", id, ore, shot); if (!ore) return; id = ore; t = find(); if (t == tracked.end()) return;
    }
    const bool good = t != tracked.end() && t->kind != kPerson && t->kind != kThing && e.a > 0;   // people are not struck, as Link cannot either
    note("{\"event\":\"struck\",\"id\":%u,\"name\":\"%s\",\"damage\":%.2f,\"amount\":%d,\"taken\":%d,\"flags\":%u,\"push\":%.2f}", id, t != tracked.end() ? t->name : "", e.a, amount, good, e.flags, e.d); if (!good || blows.size() >= 64) return;
    Blow b{id, amount, bool(e.flags & p::kHitFire), GetTickCount64()}; b.placed = true;
    if (click.id == id && b.since - click.at < 400 && !(e.flags & p::kHitProjectile)) std::copy_n(click.from, 3, b.place);
    else for (int k = 0; k < 3; k++) b.place[k] = t->body[k] - t->at[k] + (k == 1 ? t->height * .55f : 0);   // no click of its own: the middle
    b.push[0] = e.b; b.push[2] = e.c; b.strong = (e.flags & p::kHitCritical) || e.d > .45f;   // Minecraft's strong blows: out of a fall, or out of a sprint
    blows.push_back(b);
}
// lab/input.txt "blow <id> <life> <type> <impact> <rank> <power> <bits, hex>": a blow with these numbers, for tests; -1: as usual.
static void asked(std::istream& in) {
    Blow b{}; std::string bits; in >> b.id >> b.amount >> b.type >> b.impact >> b.rank >> b.power >> bits; if (!bits.empty()) b.bits = uint32_t(strtoul(bits.c_str(), nullptr, 16)); b.since = GetTickCount64();
    std::lock_guard g(lock); if (!b.id) {blows.push_back(b); return;}   // 0: on Link
    for (const auto& t : tracked) if (t.id == b.id) {
        b.placed = true; b.place[1] = t.height * .6f; float d[3]{}, l = 0; float link[3]; if (float m[12]; get(control::link + control::kActorMatrix, m)) {for (int k = 0; k < 3; k++) link[k] = m[3 + 4 * k]; for (int k = 0; k < 3; k += 2) {d[k] = t.at[k] - link[k]; l += d[k] * d[k];}}
        if (l > 0) for (int k = 0; k < 3; k += 2) b.push[k] = d[k] / std::sqrt(l);
        blows.push_back(b); return;
    }
}
// Link's own, which also names who struck him and with what.
constexpr uint64_t kLinkManager = 0x840, kStriker = 0x244, kStrikerWeapon = 0x29c;
static uint64_t linkManagerAt() {uint64_t m = 0; return control::link && get(control::link + kLinkManager, m) ? m : 0;}
static bool linkManager(Manager& m) {const uint64_t at = linkManagerAt(); return at && get(at, m) && m.actor == control::link;}
static uint64_t managerOf(const Tracked& t) {
    static std::unordered_map<uint64_t, uint32_t> known; uint64_t m = 0; Manager x; auto fits = [&](uint32_t at) {return get(t.actor + at, m) && m && !(m & 7) && get(m, x) && x.actor == t.actor && x.table >> 32 == 0x70 && x.table2 >> 32 == 0x70 && x.reaction < 4096;};
    if (auto it = known.find(t.table); it != known.end() && fits(it->second)) return m;
    for (uint32_t at = 0x188; at < 0x1000; at += 8) if (fits(at)) {known[t.table] = at; note("{\"event\":\"damage_manager\",\"name\":\"%s\",\"at\":\"%x\",\"table\":%llu,\"reaction\":%d}", t.name, at, (unsigned long long)x.table, x.reaction); return m;}
    return 0;
}

// The bridge's own thread.
static void turn(const double* link, bool there) {
    static uint64_t walked = 0, told = 0; const uint64_t now = GetTickCount64(); if (now - told < 33) return; told = now; std::vector<Tracked> next;
    if (there) {
        if (now - walked >= 250) {walked = now; std::vector<Tracked> before; {std::lock_guard g(lock); before = tracked;} walk(link, before, next);}
        else {{std::lock_guard g(lock); next = tracked;} std::erase_if(next, [](auto& t) {return !refresh(t);}); for (auto& t : next) t.distance = float(std::hypot(t.at[0] - link[0], t.at[1] - link[1], t.at[2] - link[2]));}
    }
    {std::unordered_set<uint64_t> own; for (const auto& t : next) if (t.kind != kThing && !t.giant) own.insert(t.actor); std::lock_guard g(ground::standInLock); ground::standIns.swap(own);}
    publish(next); static uint64_t said = 0; if (there && now - said >= 2000) {said = now; int kinds[5]{}; for (auto& t : next) kinds[t.kind]++; note("{\"event\":\"actors\",\"enemies\":%d,\"people\":%d,\"animals\":%d,\"things\":%d,\"nearest\":\"%s\",\"distance\":%.1f,\"life\":%d}", kinds[1], kinds[2], kinds[3], kinds[4], next.empty() ? "" : next[0].name, next.empty() ? 0 : next[0].distance, next.empty() ? 0 : next[0].life);}
    std::lock_guard g(lock); tracked.swap(next);
}
// Once a frame, on the game's thread: blows go into the managers of who they are for.
static void frame() {
    std::vector<std::pair<Blow, Tracked>> now; {std::lock_guard g(lock); for (auto& b : blows) if (Manager m; !b.id && linkManager(m)) {
        auto to = reinterpret_cast<Manager*>(linkManagerAt()); to->damage += b.amount; to->impact += std::max(b.impact, 0); to->type = std::max(b.type, 0); to->rank = b.rank; to->f40 = 1; to->kind = 2;
        for (auto& t : tracked) if (t.kind == kEnemy) {memcpy(reinterpret_cast<char*>(to) + kStriker, t.name, 40); break;}   // by the nearest
    } for (auto& b : blows) for (auto& t : tracked) if (t.id == b.id) now.push_back({b, t}); blows.clear();}
    for (auto& [b, t] : now) {
        Head h; if (!get(t.actor, h) || h.id != t.id || h.table != t.table) continue; const uint64_t at = managerOf(t); if (!at) {note("{\"event\":\"no_manager\",\"name\":\"%s\"}", t.name); continue;}
        auto m = reinterpret_cast<Manager*>(at); m->damage += b.amount; m->impact += b.impact >= 0 ? b.impact : b.strong ? b.amount * 3 / 2 : b.amount;
        // As the game writes a blow of Link's sword (watched in the record of a struck Bokoblin), so that the creature
        // takes it as one. The rank is how hard it is taken: 15 a flinch, 22 (the last of a combo, a charged one) off its feet.
        // Skeletons (Stal Bokoblins, Moblins, Lizalfos) shrug off a flinch: only from 20 or so on do they fall apart and lose the
        // skull, without which they cannot be killed. Any blow of a weapon does it in the game.
        const size_t length = strlen(t.name); const bool bones = length > 12 && !strcmp(t.name + length - 12, "_Bone_Junior");
        const int rank = b.rank >= 0 ? b.rank : b.strong || bones ? 22 : 15; if (m->rank < rank) {
            m->type = b.type >= 0 ? b.type : 0; m->rank = rank; m->f40 = b.fire ? 6 : rank >= 22 ? 2 : 0; m->flags |= 0x10000;
            // The larger record of the game's creatures says where the blow's place and push are read from. 9 (the game's own
            // for a blow kept back by Stasis): from the record itself, place +0x90, push +0x9C and +0xA8, throw +0xB4.
            uint64_t placeOf = 0; if (get(m->table + 27 * 8, placeOf) && placeOf == calls::kMain + 0xb8d154) {
                auto at32 = [&](int o) {return reinterpret_cast<float*>(at + o);}; float now[12]; const float power = b.power >= 0 ? b.power : 600;
                *reinterpret_cast<int32_t*>(at + 0x7c) = b.amount; *reinterpret_cast<uint32_t*>(at + 0x8c) = b.bits;
                if (b.placed && get(t.actor + control::kActorMatrix, now)) {
                    for (int k = 0; k < 3; k++) {at32(0x90)[k] = now[3 + 4 * k] + b.place[k]; at32(0x9c)[k] = at32(0xa8)[k] = b.push[k]; at32(0xb4)[k] = b.push[k] * power;}
                    m->kind = 9; *reinterpret_cast<uint16_t*>(at + 0x216) |= 2;
                }
            }
        }
        note("{\"event\":\"blow\",\"name\":\"%s\",\"amount\":%d,\"life\":%d,\"strong\":%d}", t.name, b.amount, t.life, b.strong);
    }
}
}
