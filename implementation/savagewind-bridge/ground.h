// The game's solid world for Minecraft: what is fixed in regions of 8x8x8 blocks around Minecraft's player, and each
// body that moves in a message of its own, every frame that it moves.
//
// The Cemu bridge could read one region a frame, inside the game's own ray cast and within 5 ms. Here the game's
// memory is this program's: a thread of the bridge's reads whole shapes, keeps their triangles, and cuts the regions
// out of those. So there is no queue for reads, the ground reaches farther (kAcross), and a body's move is sent in
// the frame of the game that made it.
#pragma once
namespace ground {
namespace p = botwcraft::proto;
constexpr int kAcross = 8, kUp = 3;      // regions around the player: 64 blocks to each side, 24 up and down
constexpr uint64_t kCheckMs = 400;       // how often a fixed body is looked at again (a piece taken away, a door)
constexpr double kMoverRange = 64;       // blocks from Minecraft's player within which a moving body is sent
constexpr size_t kMoverTriangles = 8192, kRegionTriangles = 32768;
using Key = std::array<int, 3>;
struct Root {
    uint64_t shape = 0, sign = 0, revision = 0, checked = 0, seen = 0; uint32_t filter = 0; float xf[16]{};
    shapes::Whole made; bool good = false, tile = false;
};
struct Region {uint64_t from = 0, hash = 0; bool sent = false;};
struct Mover {bool grows = false; uint64_t shape = 0, sign = 0, checked = 0, seen = 0; uint32_t id = 0, serial = 0; bool told = false; float xf[16]{}, sentXf[16]{}; std::vector<p::ColTri> local; float reach = 0;};
static std::unordered_map<uint64_t, Root> roots;
static std::map<Key, Region> regions;
static std::unordered_map<uint64_t, Mover> movers;
static std::vector<uint32_t> gone;
static uint64_t revisions = 0;
static std::atomic<uint32_t> epoch{1};
static std::atomic<bool> restart{true};
struct Counts {uint64_t captures = 0, cut = 0, published = 0, unread = 0, moved = 0; double captureMs = 0, cutMs = 0, slowest = 0;};
static Counts counts;

static shapes::Affine toMinecraft() {shapes::Affine a; for (int k = 0; k < 3; k++) {a.c[k][k] = float(1 / kScale); a.t[k] = float(kOrigin[k] - kAnchor[k] / kScale);} return a;}
static bool push(uint32_t type, const std::vector<uint8_t>& bytes) {
    auto ring = ipcBase + p::kOffCollisionRing; auto& h = *reinterpret_cast<uint64_t*>(ring + p::kColRingHeadOff); auto& t = *reinterpret_cast<uint64_t*>(ring + p::kColRingTailOff);
    uint64_t head = std::atomic_ref(h).load(std::memory_order_relaxed), tail = std::atomic_ref(t).load(std::memory_order_acquire); const uint64_t room = p::kColRingDataBytes;
    if (head < tail || head - tail > room) return false;
    const uint64_t span = (sizeof(p::ColMsgHeader) + bytes.size() + 7) & ~7ull; uint64_t pos = head % room; const uint64_t pad = pos + span > room ? room - pos : 0;
    if (span + pad > room - (head - tail)) return false;
    auto data = ring + p::kColRingDataOff;
    if (pad) {p::ColMsgHeader none{}; memcpy(data + pos, &none, sizeof(none)); head += pad; pos = 0;}
    p::ColMsgHeader header{type, uint32_t(bytes.size())}; memcpy(data + pos, &header, sizeof(header)); memcpy(data + pos + sizeof(header), bytes.data(), bytes.size());
    std::atomic_ref(h).store(head + span, std::memory_order_release); return true;
}
template <class H, class T> static std::vector<uint8_t> message(const H& header, const std::vector<T>& values) {
    std::vector<uint8_t> out(sizeof(H) + values.size() * sizeof(T)); memcpy(out.data(), &header, sizeof(H));
    if (!values.empty()) memcpy(out.data() + sizeof(H), values.data(), values.size() * sizeof(T));
    return out;
}
// What the game's material word says of a triangle (the decompilation's physMaterialMask.h): wall codes 3, 4, 6 are
// ladders; 1, 5, 8 walls its player cannot climb, and so is the shrines' stone (material 2, sub-material 5 or 6).
static uint32_t marks(const shapes::Tri& t) {
    if (!t.known) return 0;
    const uint32_t wall = t.user >> 15 & 31, material = t.user & 63, sub = t.user >> 6 & 15;
    uint32_t flags = p::kTriUserKnown | wall << p::kTriWallShift | (t.user & 0x3FF) << p::kTriUserShift;
    if (wall == 1 || wall == 5 || wall == 8 || (material == 2 && (sub == 5 || sub == 6))) flags |= p::kTriNoClimb;
    if (wall == 3 || wall == 4 || wall == 6) flags |= p::kTriLadder;
    return flags;
}
// Each triangle of a shape that is solid for the player and reaches `box` (any, without one), placed.
template <class F> static void each(const shapes::Whole& w, const shapes::Box* box, F&& use) {
    for (const auto& i : w.parts) {
        if (box && !i.box.meets(*box)) continue;
        // A child's filter is its place's in the compound, with the bits of the mask from its own.
        const bool mixed = i.mask && !i.solid->tris.empty() && i.solid->tris[0].filter != shapes::kNoFilter;
        if (!mixed && i.filter && !physics::solidFor(i.filter)) continue;
        const bool flip = shapes::mirrored(i.at);
        for (const auto& part : i.solid->parts) {
            if (box && i.solid->parts.size() > 1 && !part.box.under(i.at).meets(*box)) continue;
            for (uint32_t n = part.first; n < part.first + part.count; n++) {
                const auto& t = i.solid->tris[n];
                if (mixed && t.filter != shapes::kNoFilter && !physics::solidFor((t.filter & i.mask) | i.filter)) continue;
                p::ColTri out{}; for (int k = 0; k < 3; k++) shapes::apply(i.at, t.v + 3 * k, out.v + 3 * (flip && k ? 3 - k : k));
                if (box) {
                    bool away = false; for (int k = 0; k < 3; k++) away |= std::max({out.v[k], out.v[3 + k], out.v[6 + k]}) < box->lo[k] || std::min({out.v[k], out.v[3 + k], out.v[6 + k]}) > box->hi[k];
                    if (away) continue;
                }
                out.flags = marks(t); use(out);
            }
        }
    }
}
static void clear() {
    roots.clear(); regions.clear(); movers.clear(); gone.clear(); shapes::kept.clear();
    std::vector<uint8_t> bytes(4); const uint32_t e = ++epoch; memcpy(bytes.data(), &e, 4);
    while (!push(p::kColClear, bytes)) Sleep(5);
    note("{\"event\":\"ground_clear\",\"epoch\":%u}", e);
}
// A creature has a stand-in in Minecraft, so its own bodies are not solid there as well: a Chuchu's sat where its
// stand-in is and took every look and blow as a wall. actors.h names those creatures. A body's owner: what the body's
// user data keeps at +0x80 has the actor at +8.
static std::mutex standInLock; static std::unordered_set<uint64_t> standIns;
static bool ofAStandIn(const physics::Body& b) {
    uint64_t keeper = 0, actor = 0; if (!b.user || !get(b.user + 0x80, keeper) || !keeper || !get(keeper + 8, actor) || !actor) return false;
    std::lock_guard g(standInLock); return standIns.count(actor);
}
// Bodies of the player's own group (what Link carries) are not in Steve's way.
static uint32_t ownGroup(const physics::List& list) {
    for (const auto& b : list.bodies) if (!(b.filter >> 31) && (b.filter & 31) == 3) return physics::groupOf(b.filter);
    return 0;
}
}
namespace walls {static bool mine(uint64_t body);}   // the bridge's own bodies for Minecraft's blocks
namespace ground {
static bool wanted(const physics::Body& b, uint32_t own) {return physics::solidFor(b.filter) && !walls::mine(b.user) && !(own && physics::groupOf(b.filter) == own);}
static bool rigid(const float* xf) {for (int j = 0; j < 3; j++) {if (!shapes::finite(xf + j * 4, 3) || std::abs(nativeGeometry::dot(xf + j * 4, xf + j * 4) - 1) > .01f) return false;} return shapes::finite(xf + 12, 3);}

static void capture(const physics::Body& b, Root& r, uint64_t now) {
    const auto start = physics::clockNow();
    r.shape = b.shape; r.filter = b.filter; std::copy_n(b.xf, 16, r.xf); r.checked = now; r.revision = ++revisions;
    r.made = {}; r.good = rigid(b.xf) && shapes::whole(b.shape, shapes::compose(toMinecraft(), shapes::transform(b.xf)), r.made, now, r.sign);
    if (!r.good) {r.made = {}; counts.unread++;}
    const uint32_t layer = physics::layerOf(b.filter);   // a tile of the land: 250 x 250 metres
    r.tile = r.good && layer >= 8 && layer <= 10 && r.made.box.hi[0] - r.made.box.lo[0] > 150 && r.made.box.hi[2] - r.made.box.lo[2] > 150;
    const double ms = physics::milliseconds(physics::clockNow() - start); counts.captures++; counts.captureMs += ms; counts.slowest = std::max(counts.slowest, ms);
}
static void fixedBodies(const physics::List& list, uint32_t own, uint64_t now) {
    std::vector<shapes::RawInstance> scratch; const auto start = physics::clockNow();
    for (const auto& b : list.bodies) {
        if (b.island || !wanted(b, own)) continue;
        auto& r = roots[b.entity]; r.seen = list.number;
        const bool same = r.shape == b.shape && r.filter == b.filter && !memcmp(r.xf, b.xf, 64);
        if (same && now - r.checked < kCheckMs) continue;
        if (physics::milliseconds(physics::clockNow() - start) > 30) {if (!same) r.good = false; continue;}   // the rest in the next turn
        r.checked = now; uint8_t type;
        if (same && r.good && shapes::signature(b.shape, type, scratch) == r.sign) continue;
        capture(b, r, now);
    }
    for (auto i = roots.begin(); i != roots.end();) if (i->second.seen != list.number) i = roots.erase(i); else ++i;
}
static bool send(const Key& key, std::vector<p::ColTri>& tris) {
    p::ColRegion h{}; h.minX = key[0] * 8; h.minY = key[1] * 8; h.minZ = key[2] * 8; h.maxX = h.minX + 7; h.maxY = h.minY + 7; h.maxZ = h.minZ + 7; h.epoch = epoch;
    std::vector<p::ColBlock> blocks; if (!nativeGeometry::voxelize(key, tris, blocks)) blocks.clear();
    h.count = uint32_t(tris.size()); if (!push(p::kColTris, message(h, tris))) return false;
    h.count = uint32_t(blocks.size()); while (!push(p::kColRegion, message(h, blocks))) Sleep(1);
    counts.published++; return true;
}
// The regions around `at`, the nearest first, for as long as this turn has time.
static void cut(const double* at, double budgetMs) {
    static std::vector<Key> order = [] {
        std::vector<Key> v; for (int x = -kAcross; x <= kAcross; x++) for (int z = -kAcross; z <= kAcross; z++) for (int y = -kUp; y <= kUp; y++) v.push_back({x, y, z});
        std::sort(v.begin(), v.end(), [](const Key& a, const Key& b) {auto d = [](const Key& k) {return k[0] * k[0] + k[2] * k[2] + 1.5 * k[1] * k[1];}; return d(a) < d(b);}); return v;
    }();
    const auto start = physics::clockNow(); const Key centre{int(std::floor(at[0] / 8)), int(std::floor(at[1] / 8)), int(std::floor(at[2] / 8))};
    bool tiles = false; for (const auto& [e, r] : roots) tiles |= r.tile;
    // Nothing to do while neither the player's region nor any body has changed since a turn that got through.
    static uint64_t settled = 0; const uint64_t state = shapes::mix(revisions + 1, centre.data(), sizeof(centre)) + roots.size() * 31 + epoch;
    if (settled == state) return;
    bool through = true;
    std::vector<p::ColTri> tris;
    for (const auto& o : order) {
        const Key key{centre[0] + o[0], centre[1] + o[1], centre[2] + o[2]};
        shapes::Box box; for (int k = 0; k < 3; k++) {box.lo[k] = float(key[k] * 8) - .5f; box.hi[k] = float(key[k] * 8 + 8) + .5f;}
        // Land that is not loaded looks like empty air: where there are tiles, every corner has to lie on one.
        uint64_t from = 1; bool pending = false; int corners = 0;
        for (const auto& [e, r] : roots) {
            if (!r.good && !r.revision) pending = true;
            if (!r.good) continue;
            if (r.tile) for (int c = 0; c < 4; c++) {const float x = c & 1 ? box.hi[0] : box.lo[0], z = c & 2 ? box.hi[2] : box.lo[2]; if (x >= r.made.box.lo[0] && x <= r.made.box.hi[0] && z >= r.made.box.lo[2] && z <= r.made.box.hi[2]) corners |= 1 << c;}
            if (r.made.box.meets(box)) from += (e ^ r.revision << 40) * 0x9E3779B97F4A7C15ull ^ r.revision;
        }
        if (pending) {through = false; continue;}
        if (tiles && corners != 15) continue;
        auto& g = regions[key]; if (g.from == from) continue;
        tris.clear();
        for (const auto& [e, r] : roots) if (r.good && r.made.box.meets(box)) each(r.made, &box, [&](const p::ColTri& t) {if (nativeGeometry::valid(t) && nativeGeometry::overlaps(t, box.lo, box.hi)) tris.push_back(t);});
        if (tris.size() > kRegionTriangles) {note("{\"event\":\"region_full\",\"key\":[%d,%d,%d],\"triangles\":%zu}", key[0], key[1], key[2], tris.size()); tris.resize(kRegionTriangles);}
        std::sort(tris.begin(), tris.end(), [](const auto& a, const auto& b) {return memcmp(&a, &b, sizeof(a)) < 0;});   // the bodies' order in the world does not matter
        const uint64_t hash = shapes::mix(tris.size() + 1, tris.data(), tris.size() * sizeof(p::ColTri)); counts.cut++;
        if (!g.sent || g.hash != hash) {if (!send(key, tris)) {through = false; break;} g.sent = true; g.hash = hash;}
        g.from = from;
        if (physics::milliseconds(physics::clockNow() - start) > budgetMs) {through = false; break;}
    }
    if (through) settled = state;
    // Far ones are forgotten; Minecraft keeps what it has of them until the player is back.
    for (auto i = regions.begin(); i != regions.end();) if (std::abs(i->first[0] - centre[0]) > kAcross + 2 || std::abs(i->first[2] - centre[2]) > kAcross + 2 || std::abs(i->first[1] - centre[1]) > kUp + 2) i = regions.erase(i); else ++i;
    counts.cutMs += physics::milliseconds(physics::clockNow() - start);
}
static void movingBodies(const physics::List& list, uint32_t own, const double* at, uint64_t now) {
    static uint32_t ids = 0; std::vector<shapes::RawInstance> scratch;
    for (const auto& b : list.bodies) {
        if (!b.island || !wanted(b, own) || !rigid(b.xf) || ofAStandIn(b)) continue;
        double away = 0; for (int k = 0; k < 3; k++) away = std::max(away, std::abs((b.xf[12 + k] - kAnchor[k]) / kScale + kOrigin[k] - at[k]));
        auto found = movers.find(b.entity);
        if (found == movers.end()) {if (away > kMoverRange + 32) continue; found = movers.emplace(b.entity, Mover{}).first; found->second.id = ++ids;}
        auto& m = found->second; m.seen = list.number;
        if (m.shape != b.shape || m.grows || now - m.checked >= kCheckMs) {
            uint8_t type = 0; const uint64_t sign = shapes::signature(b.shape, type, scratch); m.checked = now;
            m.grows = type == shapes::kConvexTransform;   // its scale can change from one step to the next: Cryonis's pillar
            if (m.shape != b.shape || sign != m.sign) {
                shapes::Whole w; m.shape = b.shape; m.local.clear(); m.told = false; m.reach = 0;
                if (shapes::whole(b.shape, {}, w, now, m.sign)) each(w, nullptr, [&](const p::ColTri& t) {if (m.local.size() < kMoverTriangles) m.local.push_back(t);}); else counts.unread++;
                for (const auto& t : m.local) for (int v = 0; v < 3; v++) m.reach = std::max(m.reach, std::sqrt(nativeGeometry::dot(t.v + 3 * v, t.v + 3 * v)));
                counts.captures++;
            }
        }
        std::copy_n(b.xf, 16, m.xf);
        if (m.local.empty() || away > kMoverRange + m.reach / kScale) continue;
        bool moved = !m.told; for (int i = 0; i < 15 && !moved; i++) if (i % 4 != 3) moved = std::abs(m.xf[i] - m.sentXf[i]) > (i < 12 ? 1e-5f : 1e-4f);
        if (!moved) continue;
        p::ColBody h{}; h.id = m.id; h.serial = ++m.serial; h.epoch = epoch; const auto place = shapes::compose(toMinecraft(), shapes::transform(b.xf));
        for (int k = 0; k < 3; k++) {for (int j = 0; j < 3; j++) h.transform[j * 3 + k] = b.xf[j * 4 + k]; h.transform[9 + k] = place.t[k];}
        std::vector<p::ColTri> tris;
        for (const auto& l : m.local) {p::ColTri t = l; for (int v = 0; v < 3; v++) shapes::apply(place, l.v + 3 * v, t.v + 3 * v); if (nativeGeometry::valid(t)) tris.push_back(t);}
        h.count = uint32_t(tris.size()); if (!push(p::kColBody, message(h, tris))) return;
        m.told = true; std::copy_n(b.xf, 16, m.sentXf); counts.moved++;
    }
    for (auto i = movers.begin(); i != movers.end();) {
        if (list.number - i->second.seen > 6) {if (i->second.told) gone.push_back(i->second.id); i = movers.erase(i);} else ++i;
    }
    while (!gone.empty()) {p::ColBody h{}; h.id = gone.back(); h.flags = p::kBodyGone; h.epoch = epoch; if (!push(p::kColBody, message(h, std::vector<p::ColTri>{}))) return; gone.pop_back();}
}
// The highest ground of what was sent under a place, for the log: NaN if there is none within `below`.
static double under(const double* at, double below) {
    double best = NAN; shapes::Box box; for (int k = 0; k < 3; k++) {box.lo[k] = float(at[k]) - (k == 1 ? float(below) : .01f); box.hi[k] = float(at[k]) + (k == 1 ? .6f : .01f);}
    for (const auto& [e, r] : roots) if (r.good && r.made.box.meets(box)) each(r.made, &box, [&](const p::ColTri& t) {
        const float *a = t.v, *b = t.v + 3, *c = t.v + 6; const double d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]); if (std::abs(d) < 1e-9) return;
        const double u = ((b[2] - c[2]) * (at[0] - c[0]) + (c[0] - b[0]) * (at[2] - c[2])) / d, v = ((c[2] - a[2]) * (at[0] - c[0]) + (a[0] - c[0]) * (at[2] - c[2])) / d;
        if (std::min({u, v, 1 - u - v}) < -1e-6) return;
        const double y = u * a[1] + v * b[1] + (1 - u - v) * c[1]; if (y <= at[1] + .6 && y >= at[1] - below && !(y <= best)) best = y;
    });
    return best;
}
// Whether Steve can be let go at a place: a world just loaded, or a warp, has its things a second later than Link.
struct Firm {double at[3]{}; bool sent = false; double drop = 1e9;};   // sent: the regions about it are with Minecraft; drop: how far down the ground is
static std::mutex firmLock; static Firm firm; static std::atomic<uint64_t> firmAsked{0};
static Firm firmAt() {firmAsked = GetTickCount64(); std::lock_guard g(firmLock); return firm;}
static double underMovers(const double* at, double below) {
    double best = NAN;
    for (const auto& [e, m] : movers) {
        if (!m.told) continue; const auto place = shapes::compose(toMinecraft(), shapes::transform(m.xf)); double away = 0; for (int k = 0; k < 3; k++) away = std::max(away, std::abs(place.t[k] - at[k])); if (away > m.reach + below) continue;
        for (const auto& l : m.local) {
            float t[9]; for (int v = 0; v < 3; v++) shapes::apply(place, l.v + 3 * v, t + 3 * v);
            const float *a = t, *b = t + 3, *c = t + 6; const double d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]); if (std::abs(d) < 1e-9) continue;
            const double u = ((b[2] - c[2]) * (at[0] - c[0]) + (c[0] - b[0]) * (at[2] - c[2])) / d, v = ((c[2] - a[2]) * (at[0] - c[0]) + (a[0] - c[0]) * (at[2] - c[2])) / d;
            if (std::min({u, v, 1 - u - v}) < -1e-6) continue;
            const double y = u * a[1] + v * b[1] + (1 - u - v) * c[1]; if (y <= at[1] + .6 && y >= at[1] - below && !(y <= best)) best = y;
        }
    }
    return best;
}
static void look(const double* at) {
    Firm f; std::copy_n(at, 3, f.at); const Key c{int(std::floor(at[0] / 8)), int(std::floor(at[1] / 8)), int(std::floor(at[2] / 8))};
    f.sent = true; for (int y = -1; y <= 0; y++) {auto r = regions.find({c[0], c[1] + y, c[2]}); f.sent &= r != regions.end() && r->second.sent;}
    for (double y : {under(at, 6), underMovers(at, 6)}) if (!std::isnan(y)) f.drop = std::min(f.drop, std::max(0., at[1] - y));
    std::lock_guard g(firmLock); firm = f;
}
// One turn of the bridge's ground thread. `at`: Minecraft's place that matters now.
static void turn(const double* at, bool there) {
    static uint64_t last = 0, said = 0; const uint64_t now = GetTickCount64();
    if (restart.exchange(false)) {clear(); last = 0;}
    auto list = physics::solids(); if (!there || !list || list->number == last) return;
    last = list->number; const uint32_t own = ownGroup(*list);
    movingBodies(*list, own, at, now); fixedBodies(*list, own, now); cut(at, 6);
    if (now - firmAsked < 500) look(at);
    if (now - said >= 1000) {
        said = now; size_t sent = 0, triangles = 0, good = 0, tiles = 0; for (const auto& [k, g] : regions) sent += g.sent;
        for (const auto& [s, k] : shapes::kept) if (k.solid) triangles += k.solid->tris.size();
        for (const auto& [e, r] : roots) {good += r.good; tiles += r.tile;}
        std::string failed; for (int i = 0; i < 33; i++) if (shapes::failures[i]) failed += (failed.empty() ? "[" : ",[") + std::to_string(i) + "," + std::to_string(shapes::failures[i]) + "]";
        note("{\"event\":\"ground\",\"bodies\":%zu,\"list_ms\":%.2f,\"fixed\":%zu,\"read\":%zu,\"tiles\":%zu,\"solids\":%zu,\"triangles\":%zu,\"movers\":%zu,\"regions\":%zu,\"captures\":%llu,\"capture_ms\":%.1f,\"slowest_ms\":%.1f,\"cut\":%llu,\"cut_ms\":%.1f,\"published\":%llu,\"moved\":%llu,\"unread\":%llu,\"failed\":[%s],\"world\":\"%llx\",\"at\":[%.3f,%.3f,%.3f],\"under\":%.4f}",
             list->bodies.size(), list->ms, roots.size(), good, tiles, shapes::kept.size(), triangles, movers.size(), sent, counts.captures, counts.captureMs, counts.slowest, counts.cut, counts.cutMs, counts.published, counts.moved, counts.unread, failed.c_str(), (unsigned long long)list->world, at[0], at[1], at[2], std::isnan(under(at, 6)) ? -9999. : under(at, 6));
        for (auto i = shapes::kept.begin(); i != shapes::kept.end();) {bool used = false; if (now - i->second.used > 20000) {for (const auto& [e, r] : roots) for (const auto& q : r.made.parts) used |= q.solid == i->second.solid; if (used) i->second.used = now;} else used = true; if (used) ++i; else i = shapes::kept.erase(i);}
    }
}
}
