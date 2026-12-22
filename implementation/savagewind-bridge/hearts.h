// One life for two players: Link's hearts are Steve's, and only Steve is hurt.
// The game asks the runtime before it stores a new life or stamina of Link's (rt_link_life, rt_stamina: the old value,
// the new one; what comes back is stored). While Minecraft's player leads, a loss is not stored but goes to Minecraft,
// where armour and its other rules count. What Link gains (food, a fairy, a load) is seen as a rise of his life from one
// frame to the next and goes to Minecraft too. The other way, Link's life is kept at Steve's health.
// Link's life is in quarter hearts; a heart of the game's is a heart of Minecraft's (two points of health).
#pragma once
namespace hearts {
namespace p = botwcraft::proto;
constexpr uint64_t kMostLife = 0xA0, kStamina = 0xA4, kMostStamina = 0xA8;   // PlayerInfo, floats; a wheel is 1000
constexpr float kWheelBlocks = 25;       // blocks of height a wheel of stamina is good for on a wall
constexpr float kRefill = 300;           // units a second, when the game itself does not fill it
static std::atomic<uint32_t> owed{0}, refused{0}; static std::atomic<uint64_t> diedAt{0}, climbedAt{0}, roseAt{0}, dashedAt{0}; static std::atomic<uint32_t> cause{0};
static bool guarding() {return control::wanted && control::minecraftThere && control::link && game::latest().there;}

// The blow Link is being given. How hard the game takes it is its rank: 22 and more throw him off his feet, where he lies
// for a second or two while Steve stands. So it is kept at a stagger, and Steve is pushed the harder by Minecraft.
constexpr int kStagger = 17, kThrows = 22; static std::atomic<bool> steady{true};   // steady: lab, "steady 0" for comparison
struct Hit {char by[40]{}, with[40]{}; int rank = 0, type = 0, kind = 0;}; static std::mutex hitLock; static Hit hit;
static void taken() {
    actors::Manager m; const uint64_t at = actors::linkManagerAt(); if (!actors::linkManager(m)) return; Hit h; h.rank = m.rank; h.type = m.type; h.kind = m.kind;
    auto name = [&](uint64_t o, char (&to)[40]) {if (!get(at + o, to)) to[0] = 0; to[39] = 0; for (char c : to) {if (!c) break; if (c < 32 || c > 126) {to[0] = 0; break;}}}; name(actors::kStriker, h.by); name(actors::kStrikerWeapon, h.with);
    if (steady && m.rank > kStagger) reinterpret_cast<actors::Manager*>(at)->rank = kStagger;
    std::lock_guard g(hitLock); hit = h;
}
// Steve's death as a last blow of the game's own, so that the game picks Link's death by its own rules: a creature's (he
// sinks down on his hands), fire's (he staggers and falls), a shot's (he spins round), a blast's (off his feet). The rank
// decides it: under 15 he does not react, and falls as from any cause. Every other cause has
// the plain one, his life at 0, which the game shows by where he is (in water: the swimmer's).
static std::atomic<uint64_t> dying{0};   // since when that blow is under way: his life is let go
struct Codes {int16_t kind = 0, type = 0, rank = 0, f40 = 0;}; static std::atomic<Codes> tried{};   // tried: the lab's, for every cause
static bool lastBlow() {
    Codes c; actors::Manager m; if (!actors::linkManager(m)) return false;
    switch (cause.load()) {
        case p::kDeathAttack: c = {2, 5, 15, 0}; break;
        case p::kDeathFire: c = {6, 9, 15, 0}; break;
        case p::kDeathProjectile: c = {4, 6, 17, 1}; break;
        case p::kDeathExplosion: c = {4, 6, 22, 1}; break;
        default: return false;
    }
    if (const Codes t = tried; t.kind) c = t;
    calls::later([c] {   // by the manager's own addDamage(kind, damage, impact, least, type, rank, f40); 400 quarters: more than any life
        actors::Manager now; const uint64_t at = actors::linkManagerAt(); uint64_t add = 0; if (!actors::linkManager(now) || !get(now.table + 47 * 8, add) || add <= calls::kMain || add - calls::kMain > 0x2000000) return;
        const uint64_t took = calls::call(uint32_t(add - calls::kMain), {at, uint64_t(c.kind), 400, 0, 0, uint64_t(c.type), uint64_t(c.rank), uint64_t(c.f40)});
        actors::Manager then; get(at, then); note("{\"event\":\"last_blow\",\"took\":%d,\"damage\":%d,\"type\":%d,\"rank\":%d,\"kind\":%d,\"f40\":%d}", int(took & 1), then.damage, then.type, then.rank, then.kind, then.f40);
    }); return true;
}
static int32_t (*lifeBefore)(int32_t, int32_t) = nullptr;
static int32_t lifeOurs(int32_t was, int32_t next) {
    const int32_t kept = lifeBefore(was, next); if (kept >= was || was <= 0 || was > 4096 || !guarding() || dying) return kept;
    taken(); owed += uint32_t(was - kept); refused++; note("{\"event\":\"hurt\",\"was\":%d,\"next\":%d}", was, kept); return was;
}
static uint32_t (*staminaBefore)(uint32_t, uint32_t) = nullptr;
static uint32_t staminaOurs(uint32_t wasBits, uint32_t nextBits) {
    const uint32_t keptBits = staminaBefore(wasBits, nextBits); const float was = std::bit_cast<float>(wasBits), kept = std::bit_cast<float>(keptBits); if (!guarding()) return keptBits;
    const uint64_t now = GetTickCount64();
    if (kept < was && now - dashedAt > 300) return wasBits;      // the game's dash pays its own
    if (kept > was) {if (now - climbedAt < 250) return wasBits; roseAt = now;}
    return keptBits;
}

static void stamina(uint64_t info, const p::McState& mc, uint64_t now) {
    static double lastY = NAN; static uint64_t last = 0, toldAt = 0; static float told[2]{-1, -1}; const float seconds = float(std::min<uint64_t>(now - last, 100)) * .001f; last = now;
    float has, most; if (!get(info + kStamina, has) || !get(info + kMostStamina, most) || !(most >= 100 && most <= 10000) || !(has >= 0 && has <= most)) return;
    const double rose = mc.curY > lastY && mc.curY - lastY < 3 ? mc.curY - lastY : 0; lastY = mc.curY; const float was = has;
    if (mc.flags & p::kMcSprinting) dashedAt = now;
    if ((mc.flags & p::kMcClimbing) && !(mc.flags & p::kMcDead)) {climbedAt = now; has = std::max(0.f, has - float(rose) * 1000 / kWheelBlocks);}
    else if (has < most && (mc.flags & p::kMcOnGround) && now - climbedAt >= 1500 && now - roseAt >= 1500 && now - dashedAt >= 1500) has = std::min(most, has + kRefill * seconds);
    if (has != was) *reinterpret_cast<float*>(info + kStamina) = has;
    if (now - toldAt >= (std::abs(has - told[0]) >= 1 || most != told[1] ? 100u : 1000u)) {toldAt = now; told[0] = has; told[1] = most; control::give({p::kInStamina, 0, int(has * 10 + .5f), int(most * 10 + .5f), 0});}
}
// Steve falls as far without harm as Link does (20 metres): Link's own height, FallDamageStartHeight of his damage
// parameters, is told to Minecraft in blocks. While Steve leads, the game itself hurts nobody for a fall: Minecraft does,
// and the same fall would count twice.
constexpr uint64_t kParameters = 0x570, kDamage = 0xd8, kFallHash = 0x688, kFallHeight = 0x698; constexpr uint32_t kFallName = 0x4CAF950A; constexpr float kNever = 1e6f;
static void falls(uint64_t now) {
    static float own = 0; static uint64_t toldAt = 0; static int was = -1; uint64_t parameters = 0, damage = 0; uint32_t name = 0; float height = 0;
    if (!control::link || !get(control::link + kParameters, parameters) || !parameters || !get(parameters + kDamage, damage) || !damage || !get(damage + kFallHash, name) || name != kFallName || !get(damage + kFallHeight, height)) return;
    if (height > 0 && height < 5000) own = height;   // else it is still raised, from before a load
    const bool raise = own > 0 && control::mode == control::kLead; const float want = raise ? kNever : own; if (own > 0 && height != want) *reinterpret_cast<float*>(damage + kFallHeight) = want;
    if (was != int(raise)) {was = raise; if (raise) toldAt = 0;}
    if (raise && now - toldAt >= 5000) {static bool noted = false; if (!noted) {noted = true; note("{\"event\":\"fall_height\",\"metres\":%.2f}", own);} toldAt = now; control::give({p::kInSafeFall, 0, int(own / float(kScale) * 100 + .5f), 0, 0});}
}
// What Link has eaten works on Steve too, where Minecraft has a match (BotwFood.mirror). The game keeps each effect that
// works now on Link: a level, and the time left in its updates (30 a second). A time that rose is a thing just eaten, or
// an effect a load brought back. It waits while a menu is open: Steve gets it when he leads again.
struct Food {int id, place;}; constexpr Food kFoods[]{{13, 0}, {10, 5}, {11, 6}, {4, 7}, {5, 8}, {16, 9}, {6, 11}, {12, 13}};   // the game's effect id (speed, attack, defence, heat, cold, fireproof, shock, quiet), its place in the lists; those Minecraft has no match for still end the one before
constexpr uint64_t kFoodLevels = 0x1FF0, kFoodTimes = 0x1EDC; constexpr uint64_t kActorMost = 0x1868; constexpr uint32_t kSaveYellow = 0xd37560;   // his most life with the yellow hearts; their number for the save
static void food(uint64_t actor) {
    static uint64_t of = 0; static float left[std::size(kFoods)]{}; if (of != actor) {of = actor; for (auto& l : left) l = 0;}
    for (size_t k = 0; k < std::size(kFoods); k++) {
        int32_t level = 0; float time = 0; if (!get(actor + kFoodLevels + 4 * kFoods[k].place, level) || !get(actor + kFoodTimes + 12 * kFoods[k].place, time)) return;
        if (!(time > 0 && time <= 1080000) || level < 1 || level > 9) {left[k] = 0; continue;}
        if (time > left[k] + 30) {
            if (control::mode != control::kLead) continue;
            const int seconds = int(time / 30 + .5f); control::give({p::kInEffect, uint16_t(kFoods[k].id), level, seconds, 0}); note("{\"event\":\"effect_sent\",\"id\":%d,\"level\":%d,\"seconds\":%d}", kFoods[k].id, level, seconds);
        }
        left[k] = time;
    }
}
// Once a frame, on the game's thread.
static void frame() {
    static uint64_t of = 0, anewAt = 0, hold = 0, askedMost = 0; static int32_t known = 0; static uint32_t healing = 0; static int32_t yellowNew = 0; static bool anew = false;
    const uint64_t actor = control::link, now = GetTickCount64(); uint64_t info = 0; float mostFloat = 0; int32_t life = 0; p::McState mc{};
    falls(now); static uint64_t offAt = 0; if (control::mode == control::kOff) offAt = now;   // the last moment of a load, a scene or a menu
    if (!guarding() || !get(game::playerInfo, info) || !get(info + kMostLife, mostFloat) || !(mostFloat >= 4 && mostFloat <= 160) || !get(actor + control::kActorLife, life)) {of = 0; return;}
    const int32_t most = int32_t(mostFloat + .5f); if (life <= 0 || control::mode != control::kLead) dying = 0;
    if (of != actor || known <= 0) {if (life > 0) {anew = true; anewAt = now; healing = 0; yellowNew = 0; owed = 0;} of = actor; known = life;}   // a load, or the game's own revive
    if (life > known) {if (anew) anewAt = now; else {healing += uint32_t(life - known); if (life > most) yellowNew = std::min(life - most, 120);}}   // over his most life: yellow hearts
    known = life;
    // Both fall out of the world while Steve only follows (a load or a jump to where nothing is): no ground will ever come to
    // give him the lead back, and he would die again and again. So this death counts then too, but not right after a load, where
    // Minecraft's player may still hang in the emptiness he died in.
    if (cause == p::kDeathVoid && now - offAt <= 3000) diedAt = 0;
    if (control::mode == control::kFollow && life > 0 && cause == p::kDeathVoid && now - diedAt < 2000) {diedAt = 0; note("{\"event\":\"died\",\"cause\":%u,\"life\":%d,\"blow\":0,\"following\":1}", cause.load(), life); *reinterpret_cast<int32_t*>(actor + control::kActorLife) = 0; known = 0; return;}
    if (control::mode != control::kLead || !control::minecraft(mc) || life <= 0) return;
    stamina(info, mc, now);
    if (!anew) food(actor);
    auto keep = [&](int32_t value) {*reinterpret_cast<int32_t*>(actor + control::kActorLife) = value; known = value;};
    if (const uint64_t died = diedAt.exchange(0); died && now - died < 2000) {const bool blow = lastBlow(); note("{\"event\":\"died\",\"cause\":%u,\"life\":%d,\"blow\":%d}", cause.load(), life, blow); if (blow) dying = now; else keep(0); return;}   // Steve's death is Link's: the game plays its own
    if (const uint64_t since = dying) {if (now - since > 700) {dying = 0; note("{\"event\":\"blow_refused\",\"life\":%d}", life); keep(0);} return;}
    if (const uint32_t q = owed.exchange(0)) {
        Hit h; {std::lock_guard g(hitLock); h = hit; hit = {};} uint32_t by = 0; float away = 0; hold = now + 700;
        if (h.by[0]) actors::named(h.by, by, away); else {char name[40]; actors::nearest(by, name);}
        const auto thing = [&](const char* s) {return !strncmp(h.with, s, strlen(s));};
        // What burns (a camp's fire, a burning thing, his own clothes): Minecraft's fire, so that its fire protection counts.
        const bool burns = h.kind == 6 && h.type == 9 && h.rank <= 0; if (burns) by = 0;
        const auto kind = burns ? p::kHurtFire : !by ? p::kHurtOther : strstr(h.with, "Arrow") || strstr(h.with, "Bow") ? p::kHurtProjectile : away > 12 || ((thing("Obj_") || thing("Item_") || thing("Enemy_")) && strcmp(h.with, h.by)) ? p::kHurtThrown : p::kHurtMelee;
        control::give({p::kInHurt, uint16_t(kind), int(q) * 250, int(by), h.rank >= kThrows ? int(p::kHurtPowerAttack) : 0});
        note("{\"event\":\"hurt_sent\",\"quarters\":%u,\"by\":%u,\"name\":\"%s\",\"with\":\"%s\",\"rank\":%d,\"type\":%d,\"way\":%d,\"kind\":%d,\"far\":%.1f}", q, by, h.by, h.with, h.rank, h.type, h.kind, int(kind), away);
    }
    if (std::abs(mc.maxHealth - most * .5f) > .01f) {if (now - askedMost >= 1000) {askedMost = now; control::give({p::kInMaxHealth, 0, most * 50, 0, 0});} return;}
    if (anew) {if (now - anewAt >= 300) {
        const int32_t red = std::min(life, most), yellow = std::min(life - red, 120); anew = false; hold = now + 1500;
        control::give({p::kInLife, 0, red * 50, yellow * 50, 0}); note("{\"event\":\"life_sent\",\"life\":%d,\"most\":%d,\"steve\":%.2f}", life, most, mc.health);
    } return;}
    if (healing) {control::give({p::kInHeal, 0, int(healing) * 50, 0, 0}); note("{\"event\":\"heal_sent\",\"quarters\":%u}", healing); healing = 0; hold = now + 700;}
    if (yellowNew) {control::give({p::kInEffect, 2, yellowNew, 0, 0}); note("{\"event\":\"yellow_sent\",\"quarters\":%d}", yellowNew); yellowNew = 0;}
    if (now < hold || !(mc.health > 0)) return;
    int32_t want = std::clamp(int32_t(std::ceil(mc.health * 2 - 1e-3f)), 1, most); if (want == most && mc.absorption > 0) want += std::min(int32_t(mc.absorption * 2 + .5f), 120);   // yellow hearts are life over the most
    // The room for yellow hearts, in whole hearts, is what Steve has: without it the game cuts them off, and with too much its menu shows empty ones.
    const int32_t room = (std::min(int32_t(mc.absorption * 2 + .5f), 120) + 3) / 4 * 4; int32_t had = 0;
    if (get(actor + kFoodLevels + 4 * 3, had) && had != room) {
        *reinterpret_cast<int32_t*>(actor + kFoodLevels + 4 * 3) = room; *reinterpret_cast<int32_t*>(actor + kActorMost) = most + room;
        calls::later([room] {calls::call(kSaveYellow, {uint64_t(room), 0});}); note("{\"event\":\"yellow_room\",\"from\":%d,\"to\":%d}", had, room);
    }
    if (want != life) keep(want);
}
static int hook(HMODULE gameLibrary) {
    int placed = 0; auto say = [&](const char* name, bool good) {if (good) placed++; else note("{\"event\":\"missing\",\"name\":\"%s\"}", name);};
    lifeBefore = control::runtime<int32_t (*)(int32_t, int32_t)>("rt_link_life"); say("rt_link_life", lifeBefore && replaceImport(gameLibrary, "rt_link_life", (void*)lifeOurs));
    staminaBefore = control::runtime<uint32_t (*)(uint32_t, uint32_t)>("rt_stamina"); say("rt_stamina", staminaBefore && replaceImport(gameLibrary, "rt_stamina", (void*)staminaOurs)); return placed;
}
}
