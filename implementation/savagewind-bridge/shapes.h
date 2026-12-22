// Havok's shapes to triangles, read on the bridge's own thread from the game's memory (a shape that is gone meanwhile
// gives nothing). The rules are the Cemu bridge's (native_mesh.h, native_shapes.h), where they were checked against
// what the game's own queries return; the offsets are those of the 64-bit Havok (havok_layout.py).
#pragma once
namespace shapes {
enum Type : uint8_t {kSphere = 0, kCylinder = 1, kTriangle = 2, kBox = 3, kCapsule = 4, kHull = 5, kList = 8, kConvexTranslate = 10, kConvexTransform = 11, kTransformed = 14, kCompound = 16, kMesh = 17};
struct Affine {float c[3][3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, t[3]{};};   // out = t + sum of c[j]*in[j]
static void apply(const Affine& a, const float* in, float* out) {
    for (int k = 0; k < 3; k++) out[k] = a.t[k] + a.c[0][k] * in[0] + a.c[1][k] * in[1] + a.c[2][k] * in[2];
}
static Affine compose(const Affine& p, const Affine& c) {
    Affine r; apply(p, c.t, r.t);
    for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) r.c[j][k] = p.c[0][k] * c.c[j][0] + p.c[1][k] * c.c[j][1] + p.c[2][k] * c.c[j][2];
    return r;
}
static bool mirrored(const Affine& a) {float x[3]; nativeGeometry::cross(a.c[0], a.c[1], x); return nativeGeometry::dot(x, a.c[2]) < 0;}
static Affine rotation(const float* q, const float* scale, const float* t) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float m[3][3]{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                        {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                        {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};   // rows
    Affine a;
    for (int j = 0; j < 3; j++) {a.t[j] = t[j]; for (int k = 0; k < 3; k++) a.c[j][k] = m[k][j] * scale[j];}
    return a;
}
static Affine transform(const float* xf) {
    Affine a;
    for (int j = 0; j < 3; j++) {a.t[j] = xf[12 + j]; for (int k = 0; k < 3; k++) a.c[j][k] = xf[j * 4 + k];}
    return a;
}
struct Box {
    float lo[3]{INFINITY, INFINITY, INFINITY}, hi[3]{-INFINITY, -INFINITY, -INFINITY};
    void add(const float* p) {for (int k = 0; k < 3; k++) {lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]);}}
    bool empty() const {return !(lo[0] <= hi[0]);}
    bool meets(const Box& b) const {for (int k = 0; k < 3; k++) if (!(lo[k] <= b.hi[k] && hi[k] >= b.lo[k])) return false; return true;}
    Box under(const Affine& a) const {
        Box r; if (empty()) return r;
        for (int i = 0; i < 8; i++) {float p[3]{i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2]}, q[3]; apply(a, p, q); r.add(q);}
        return r;
    }
};
constexpr uint32_t kNoFilter = 0xFFFFFFFE;
struct Tri {float v[9]; uint32_t filter = kNoFilter, user = 0; bool known = false;};   // user: the game's material word
struct Part {Box box; uint32_t first = 0, count = 0;};
struct Solid {std::vector<Tri> tris; std::vector<Part> parts; Box box;};
static uint64_t failures[33]{};   // by shape type: what could not be read
static bool finite(const float* v, int n) {for (int i = 0; i < n; i++) if (!std::isfinite(v[i]) || std::abs(v[i]) > 1e6f) return false; return true;}
static void close(Solid& out, Part& part) {
    part.count = uint32_t(out.tris.size()) - part.first; if (!part.count) return;
    out.box.add(part.box.lo); out.box.add(part.box.hi); out.parts.push_back(part);
}

template <class T> static bool array(uint64_t address, std::vector<T>& out, uint32_t most) {
    physics::Array a; if (!get(address, a) || a.size < 0 || uint32_t(a.size) > most) return false;
    out.resize(size_t(a.size)); return out.empty() || read(a.data, out.data(), out.size() * sizeof(T));
}
struct Section {float nodes[4], lo[4], hi[4], origin[3], scale[3]; uint32_t firstPacked, shared, prims, runs; uint8_t packed, sharedIndices; uint16_t leaf; uint8_t page, flags, layer, unused;};
static_assert(sizeof(Section) == 0x60);
struct Run {uint32_t value; uint8_t index, count; uint16_t pad;};
// hkpBvCompressedMeshShape: palettes of filters +0x30 and of material words +0x40; hkcdDefaultStaticMeshTree at +0x60:
// its bounds +0x10, sections +0x40, primitives +0x50, shared vertices' places +0x60, packed vertices +0x70, shared
// vertices +0x80, runs of the primitives' data +0x90.
static bool mesh(uint64_t shape, Solid& out) {
    float bounds[8]; std::vector<Section> sections; std::vector<uint32_t> prims, packed, filters, users;
    std::vector<uint16_t> places; std::vector<uint64_t> shared; std::vector<Run> runs;
    const uint64_t tree = shape + 0x60;
    if (!get(tree + 0x10, bounds) || !finite(bounds, 3) || !finite(bounds + 4, 3) || !array(tree + 0x40, sections, 1 << 20) || !array(tree + 0x50, prims, 1 << 24) ||
        !array(tree + 0x60, places, 1 << 24) || !array(tree + 0x70, packed, 1 << 24) || !array(tree + 0x80, shared, 1 << 24)) return false;
    uint8_t coloured = 0; get(shape + 0x2D, coloured);
    if (!array(tree + 0x90, runs, 1 << 24) || !array(shape + 0x30, filters, 256) || !array(shape + 0x40, users, 256)) {runs.clear(); filters.clear(); users.clear();}
    if (!coloured) filters.clear();
    const float *lo = bounds, *hi = bounds + 4;
    for (const auto& s : sections) {
        const uint32_t first = s.prims >> 8, count = s.prims & 0xFF, run = s.runs >> 8, runCount = s.runs & 0xFF, sharedFirst = s.shared >> 8;
        if (uint64_t(first) + count > prims.size()) return false;
        // A section's runs cover its primitives in order; else nothing is said of them.
        uint8_t place[256], material[256]; bool known = runCount && uint64_t(run) + runCount <= runs.size(); uint32_t next = 0;
        for (uint32_t j = 0; known && j < runCount; j++) {
            const auto& r = runs[run + j]; if (r.index != next || !r.count || next + r.count > count) {known = false; break;}
            for (uint32_t n = 0; n < r.count; n++, next++) {place[next] = uint8_t(r.value); material[next] = uint8_t(r.value >> 8);}
        }
        known = known && next == count;
        Part part; part.first = uint32_t(out.tris.size());
        auto vertex = [&](uint32_t index, float* v) {
            if (index < s.packed) {
                if (uint64_t(s.firstPacked) + index >= packed.size()) return false;
                const uint32_t p = packed[s.firstPacked + index], q[3]{p & 0x7FF, (p >> 11) & 0x7FF, p >> 22};
                for (int k = 0; k < 3; k++) v[k] = s.origin[k] + s.scale[k] * float(q[k]);
            } else {
                const uint64_t slot = uint64_t(sharedFirst) + index - s.packed; if (slot >= places.size() || places[slot] >= shared.size()) return false;
                const uint64_t p = shared[places[slot]]; const uint32_t q[3]{uint32_t(p & 0x1FFFFF), uint32_t((p >> 21) & 0x1FFFFF), uint32_t(p >> 42)};
                static constexpr float span[3]{float(0x1FFFFF), float(0x1FFFFF), float(0x3FFFFF)};
                for (int k = 0; k < 3; k++) v[k] = lo[k] + (hi[k] - lo[k]) * (float(q[k]) / span[k]);
            }
            return finite(v, 3);
        };
        for (uint32_t n = 0; n < count; n++) {
            uint8_t i[4]; memcpy(i, &prims[first + n], 4); const bool quad = i[2] != i[3];
            if (i[0] == i[1] || i[1] == i[2] || i[0] == i[2]) continue;
            for (int second = 0; second <= int(quad); second++) {
                Tri t; const uint8_t c[3]{i[0], second ? i[2] : i[1], second ? i[3] : i[2]};
                for (int k = 0; k < 3; k++) if (!vertex(c[k], t.v + k * 3)) return false;
                if (known && place[n] < filters.size()) t.filter = filters[place[n]];
                if (known && material[n] < users.size()) {t.user = users[material[n]]; t.known = true;}
                for (int k = 0; k < 3; k++) part.box.add(t.v + k * 3);
                out.tris.push_back(t);
            }
        }
        close(out, part);
    }
    return true;
}
// A convex piece: the hull around its corner points.
static bool piece(const std::vector<float>& points, const Affine& a, Solid& out) {
    std::vector<float> placed(points.size()); Box box;
    for (size_t i = 0; i < points.size(); i += 3) {apply(a, &points[i], &placed[i]); box.add(&placed[i]);}
    if (!finite(placed.data(), int(placed.size()))) return false;
    std::vector<std::array<float, 9>> faces;
    if (!hull::hullTriangles(placed.data(), uint32_t(placed.size() / 3), faces)) {   // no solid: the box around them
        std::vector<float> corners;
        for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) corners.push_back(i >> k & 1 ? box.hi[k] + .005f : box.lo[k] - .005f);
        faces.clear(); if (!hull::hullTriangles(corners.data(), 8, faces)) return false;
    }
    Part part; part.first = uint32_t(out.tris.size());
    for (const auto& f : faces) {Tri t; std::copy_n(f.data(), 9, t.v); for (int k = 0; k < 3; k++) part.box.add(t.v + k * 3); out.tris.push_back(t);}
    close(out, part); return true;
}
// Round pieces have twelve sides, their corners on the circle.
static bool round(uint8_t type, const float* a, const float* b, float r, const Affine& at, Solid& out) {
    if (!std::isfinite(r) || r <= 0 || r > 1000 || !finite(a, 3) || !finite(b, 3)) return false;
    constexpr int kSides = 12; float axis[3]{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, u[3], w[3]; std::vector<float> points;
    const float length = std::sqrt(nativeGeometry::dot(axis, axis));
    if (length < 1e-5f) {axis[0] = axis[2] = 0; axis[1] = 1;} else for (float& x : axis) x /= length;
    const float other[3]{std::abs(axis[0]) < .9f ? 1.f : 0.f, std::abs(axis[0]) < .9f ? 0.f : 1.f, 0}; nativeGeometry::cross(axis, other, u);
    const float lu = std::sqrt(nativeGeometry::dot(u, u)); for (float& x : u) x /= lu;
    nativeGeometry::cross(axis, u, w);
    auto ring = [&](const float* c, float along, float size) {
        for (int i = 0; i < kSides; i++) {const float q = 6.2831853f * i / kSides; for (int k = 0; k < 3; k++) points.push_back(c[k] + axis[k] * along + size * (u[k] * std::cos(q) + w[k] * std::sin(q)));}
    };
    auto pole = [&](const float* c, float along) {for (int k = 0; k < 3; k++) points.push_back(c[k] + axis[k] * along);};
    if (type == kCylinder) {ring(a, 0, r); ring(b, 0, r);}
    else {const float h = .70710678f; ring(a, 0, r); ring(a, -r * h, r * h); pole(a, -r); ring(b, 0, r); ring(b, r * h, r * h); pole(b, r);}
    return piece(points, at, out);
}
static size_t sizeOf(uint8_t type) {
    return type == kSphere ? 0x28 : type == kBox ? 0x30 : type == kCapsule ? 0x40 : type == kConvexTranslate ? 0x50 : type == kTriangle ? 0x60 : type == kHull || type == kCylinder ? 0x70 : 0x80;
}
static bool solid(uint64_t shape, const Affine& at, Solid& out, int depth = 0) {
    alignas(16) uint8_t h[0x80]{}; if (depth > 4 || !read(shape, h, 0x20)) return false;
    const uint8_t type = h[0xC];
    const size_t size = sizeOf(type);
    auto word = [&](int o) {uint32_t f; memcpy(&f, h + o, 4); return f;};
    auto pointer = [&](int o) {uint64_t f; memcpy(&f, h + o, 8); return f;};
    auto real = [&](int o) {return reinterpret_cast<const float*>(h + o);};
    auto done = [&](bool good) {if (!good) failures[std::min<int>(type, 32)]++; return good;};
    if (type == kMesh) return done(!depth && mesh(shape, out));   // a mesh stands alone or in a compound
    if (!read(shape, h, size)) return done(false);
    const float radius = *real(0x18);
    switch (type) {
    case kBox: {
        if (!(radius >= 0 && radius < 10) || !finite(real(0x20), 3)) return done(false);
        std::vector<float> p;
        for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) {const float half = real(0x20)[k] + radius; p.push_back(i >> k & 1 ? half : -half);}
        return done(piece(p, at, out));
    }
    case kHull: {   // its points in groups of four: four x, four y, four z
        const uint32_t n = word(0x50), groups = word(0x48); if (n < 4 || n > hull::kPiecePoints || groups != (n + 3) / 4) return done(false);
        std::vector<float> raw(groups * 12), p; if (!read(pointer(0x40), raw.data(), raw.size() * 4)) return done(false);
        for (uint32_t i = 0; i < n; i++) for (int k = 0; k < 3; k++) p.push_back(raw[i / 4 * 12 + k * 4 + i % 4]);
        return done(piece(p, at, out));
    }
    case kTriangle: {
        Tri t; Part part; part.first = uint32_t(out.tris.size());
        for (int k = 0; k < 3; k++) {apply(at, real(0x20 + 0x10 * k), t.v + 3 * k); part.box.add(t.v + 3 * k);}
        if (!finite(t.v, 9)) return done(false);
        out.tris.push_back(t); close(out, part); return true;
    }
    case kSphere: {const float zero[3]{}; return done(round(type, zero, zero, radius, at, out));}
    case kCapsule: return done(round(type, real(0x20), real(0x30), radius, at, out));
    case kCylinder: return done(round(type, real(0x30), real(0x40), *real(0x1C) + radius, at, out));
    case kList: {
        const uint32_t count = word(0x30); if (!count || count > 256) return done(false);
        std::vector<uint8_t> children(count * 0x20); if (!read(pointer(0x28), children.data(), children.size())) return done(false);
        for (uint32_t i = 0; i < count; i++) {
            if (!(word(0x60 + int(i / 32) * 4) >> (i % 32) & 1)) continue;   // a child the game has switched off
            uint64_t c; memcpy(&c, &children[i * 0x20], 8); if (!solid(c, at, out, depth + 1)) return false;
        }
        return true;
    }
    case kConvexTranslate: {
        Affine c; std::copy_n(real(0x40), 3, c.t); if (!finite(c.t, 3)) return done(false);
        return solid(pointer(0x28), compose(at, c), out, depth + 1);
    }
    case kConvexTransform:
        if (!finite(real(0x40), 3) || !finite(real(0x50), 4) || !finite(real(0x60), 3)) return done(false);
        return solid(pointer(0x28), compose(at, rotation(real(0x50), real(0x60), real(0x40))), out, depth + 1);
    case kTransformed: {
        float xf[16]; if (!get(shape + 0x40, xf) || !finite(xf + 12, 3)) return done(false);
        return solid(pointer(0x20), compose(at, transform(xf)), out, depth + 1);
    }
    default: return done(false);
    }
}

// A body's whole shape: one solid, or a compound's children, each under its own transform.
struct Instance {std::shared_ptr<const Solid> solid; Affine at; uint32_t filter = 0, mask = ~0u; Box box;};
struct Whole {std::vector<Instance> parts; Box box; size_t missing = 0;};
struct Kept {std::shared_ptr<const Solid> solid; uint64_t header = 0, used = 0;};
static std::unordered_map<uint64_t, Kept> kept;   // solids by their address: many instances share one
static uint64_t mix(uint64_t h, const void* data, size_t n) {
    auto p = static_cast<const uint8_t*>(data);
    for (; n >= 8; p += 8, n -= 8) {uint64_t w; memcpy(&w, p, 8); h = (h ^ w) * 0x9E3779B97F4A7C15ull; h ^= h >> 29;}
    for (; n; p++, n--) h = (h ^ *p) * 1099511628211ull;
    return h;
}
// A plain shape is hashed whole, with the one it wraps: Cryonis's pillar grows by a scale the game writes in place.
static uint64_t headerHash(uint64_t shape, uint8_t* type = nullptr, int depth = 0) {
    uint8_t h[0x100]; if (!read(shape, h, 0x20)) return 0;
    if (type) *type = h[0xC];
    const size_t n = h[0xC] == kMesh ? 0x100 : h[0xC] == kCompound ? 0x90 : h[0xC] == kList ? 0x70 : h[0xC] <= kConvexTransform || h[0xC] == kTransformed ? sizeOf(h[0xC]) : 0x28;
    if (!read(shape, h, n)) return 0;
    uint64_t inner = 1, child = 0;
    if (depth < 4 && (h[0xC] == kConvexTranslate || h[0xC] == kConvexTransform || h[0xC] == kTransformed)) {memcpy(&child, h + (h[0xC] == kTransformed ? 0x20 : 0x28), 8); inner = headerHash(child, nullptr, depth + 1);}
    memset(h + 8, 0, 4); return mix(inner, h, n) | 1;   // +8: the count of references changes
}
static std::shared_ptr<const Solid> solidOf(uint64_t shape, uint64_t now) {
    const uint64_t header = headerHash(shape); if (!header) return nullptr;
    auto& k = kept[shape]; k.used = now; if (k.header == header) return k.solid;   // also one that could not be read: not again
    auto s = std::make_shared<Solid>(); const bool good = solid(shape, {}, *s);
    if (headerHash(shape) != header) {k = {}; return nullptr;}
    k.header = header; k.solid = good ? s : nullptr; return k.solid;
}
struct RawInstance {float t[4], q[4], s[4]; uint64_t shape; uint32_t filter, mask; uint64_t user, pad;};
static_assert(sizeof(RawInstance) == 0x50);
// What a body's shape is made of, as one number: it changes when the game takes a piece of a compound away.
static uint64_t signature(uint64_t shape, uint8_t& type, std::vector<RawInstance>& instances) {
    const uint64_t h = headerHash(shape, &type); instances.clear();
    if (!h || type != kCompound) return h;
    return array(shape + 0x30, instances, 65536) ? mix(h, instances.data(), instances.size() * sizeof(RawInstance)) | 1 : 0;
}
static bool whole(uint64_t shape, const Affine& at, Whole& out, uint64_t now, uint64_t& sign) {
    std::vector<RawInstance> list, again; uint8_t type = 0; sign = signature(shape, type, list); if (!sign) return false;
    auto add = [&](std::shared_ptr<const Solid> s, const Affine& a, uint32_t filter, uint32_t mask) {
        if (s->tris.empty()) return;
        Instance i; i.at = compose(at, a); i.filter = filter; i.mask = mask; i.box = s->box.under(i.at); i.solid = std::move(s);
        out.box.add(i.box.lo); out.box.add(i.box.hi); out.parts.push_back(std::move(i));
    };
    if (type != kCompound) {auto s = solidOf(shape, now); if (!s) return false; add(s, {}, 0, ~0u); return true;}
    for (const auto& r : list) {
        uint32_t flags; memcpy(&flags, &r.t[3], 4);   // 1 leaf, 2 has a translation, 4 a scale, 0x10 switched off
        if (flags & 0x10) continue;
        if (!finite(r.t, 3) || !finite(r.q, 4) || !finite(r.s, 3)) return false;
        auto s = solidOf(r.shape, now); if (!s) {out.missing++; continue;}
        add(s, rotation(r.q, r.s, r.t), r.filter, r.mask);
    }
    return signature(shape, type, again) == sign;
}
}
