// What Minecraft draws, on the graphics card: its messages (render ring, world entities, overlay) become buffers and
// textures here, on the link's thread. The drawing thread takes a finished picture of it all (`World`) once a frame.
//
//  - A 16-block section's mesh is copied to the card once and stays there until it changes.
//  - Nothing is waited for: memory no longer used is kept until the runtime's own count of finished submissions
//    (vk_completed_seq) has passed the last frame that could read it.
#pragma once
namespace scene {
namespace p = botwcraft::proto;
static VkDevice device() {static auto g = control::runtime<VkDevice*>("g_vk"); return g ? g[2] : VK_NULL_HANDLE;}
static VkPhysicalDevice physical() {static auto g = control::runtime<VkPhysicalDevice*>("g_vk"); return g ? g[1] : VK_NULL_HANDLE;}
static uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want) {
    static const auto props = [] {VkPhysicalDeviceMemoryProperties m; vkGetPhysicalDeviceMemoryProperties(physical(), &m); return m;}();
    for (uint32_t i = 0; i < props.memoryTypeCount; i++) if (bits >> i & 1 && (props.memoryTypes[i].propertyFlags & want) == want) return i;
    return ~0u;
}
static bool failed = false;
static bool check(VkResult r, const char* what) {if (r == VK_SUCCESS) return true; if (!failed) note("{\"event\":\"draw_error\",\"what\":\"%s\",\"result\":%d}", what, r); failed = true; return false;}

// ---- when the card is done with something -----------------------------------------------------------------------------
static uint64_t pending() {static auto f = control::runtime<uint64_t (*)()>("vk_pending_seq"); return f ? f() : 0;}
static uint64_t completed() {static auto f = control::runtime<uint64_t (*)()>("vk_completed_seq"); return f ? f() : 0;}
static std::mutex laterLock; static std::deque<std::pair<uint64_t, std::function<void()>>> later;
static void whenDone(std::function<void()> f) {std::lock_guard g(laterLock); later.push_back({pending() + 2, std::move(f)});}   // +2: the frame being recorded, and one submitted within it
static void sweep() {
    const uint64_t done = completed(); std::vector<std::function<void()>> now;
    {std::lock_guard g(laterLock); while (!later.empty() && later.front().first <= done) {now.push_back(std::move(later.front().second)); later.pop_front();}}
    for (auto& f : now) f();
}

// ---- memory: one buffer on the card for the sections, one of the computer's for what is copied or changes each frame ------
struct Arena {
    VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; uint8_t* at = nullptr; VkDeviceSize size = 0, used = 0; std::map<VkDeviceSize, VkDeviceSize> open; std::mutex lock;
    bool create(VkDeviceSize n, bool card) {
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; b.size = n; b.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | (card ? VK_BUFFER_USAGE_TRANSFER_DST_BIT : VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        if (!check(vkCreateBuffer(device(), &b, nullptr, &buffer), "buffer")) return false;
        VkMemoryRequirements r; vkGetBufferMemoryRequirements(device(), buffer, &r);
        VkMemoryAllocateInfo m{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, memoryType(r.memoryTypeBits, card ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
        if (!check(vkAllocateMemory(device(), &m, nullptr, &memory), "memory") || !check(vkBindBufferMemory(device(), buffer, memory, 0), "bind")) return false;
        if (!card && !check(vkMapMemory(device(), memory, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void**>(&at)), "map")) return false;
        size = n; open[0] = n; return true;
    }
    bool take(VkDeviceSize n, VkDeviceSize& where) {
        std::lock_guard g(lock);
        for (auto i = open.begin(); i != open.end(); ++i) if (i->second >= n) {where = i->first; const auto left = i->second - n; open.erase(i); if (left) open[where + n] = left; used += n; return true;}
        return false;
    }
    void give(VkDeviceSize where, VkDeviceSize n) {
        std::lock_guard g(lock); used -= n; auto next = open.lower_bound(where);
        if (next != open.end() && where + n == next->first) {n += next->second; next = open.erase(next);}
        if (next != open.begin()) {auto before = std::prev(next); if (before->first + before->second == where) {before->second += n; return;}}
        open[where] = n;
    }
};
static Arena card, host;
struct Range {
    Arena* of; VkDeviceSize at, size;
    ~Range() {whenDone([of = of, at = at, size = size] {of->give(at, size);});}
    uint8_t* data() const {return of->at + at;}
};
using Mem = std::shared_ptr<Range>;
static Mem take(Arena& a, size_t n) {n = (std::max<size_t>(n, 1) + 255) & ~size_t(255); VkDeviceSize at; if (!a.take(n, at)) return nullptr; auto r = std::make_shared<Range>(); r->of = &a; r->at = at; r->size = n; return r;}

// ---- textures ----------------------------------------------------------------------------------------------------------
static VkSampler nearest = VK_NULL_HANDLE, smooth = VK_NULL_HANDLE; static VkDescriptorSetLayout setLayout = VK_NULL_HANDLE; static VkDescriptorPool sets = VK_NULL_HANDLE; static std::mutex setsLock;
static VkDescriptorSet describe(VkSampler sampler, VkImageView view, VkImageLayout layout) {
    std::lock_guard g(setsLock); VkDescriptorSet s = VK_NULL_HANDLE; VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, sets, 1, &setLayout};
    if (!check(vkAllocateDescriptorSets(device(), &a, &s), "descriptor set")) return VK_NULL_HANDLE;
    VkDescriptorImageInfo i{sampler, view, layout}; VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &i, nullptr, nullptr};
    vkUpdateDescriptorSets(device(), 1, &w, 0, nullptr); return s;
}
struct Texture {
    VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkDescriptorSet set = VK_NULL_HANDLE; uint32_t w = 0, h = 0;
    ~Texture() {whenDone([image = image, memory = memory, view = view, set = set] {
        if (set) {std::lock_guard g(setsLock); vkFreeDescriptorSets(device(), sets, 1, &set);}
        vkDestroyImageView(device(), view, nullptr); vkDestroyImage(device(), image, nullptr); vkFreeMemory(device(), memory, nullptr);
    });}
};
using Tex = std::shared_ptr<Texture>;
static Tex texture(uint32_t w, uint32_t h, VkSampler sampler) {
    auto t = std::make_shared<Texture>(); t->w = w; t->h = h;
    VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; i.imageType = VK_IMAGE_TYPE_2D; i.format = VK_FORMAT_R8G8B8A8_UNORM; i.extent = {w, h, 1}; i.mipLevels = i.arrayLayers = 1; i.samples = VK_SAMPLE_COUNT_1_BIT; i.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!check(vkCreateImage(device(), &i, nullptr, &t->image), "image")) return nullptr;
    VkMemoryRequirements r; vkGetImageMemoryRequirements(device(), t->image, &r); VkMemoryAllocateInfo m{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    if (!check(vkAllocateMemory(device(), &m, nullptr, &t->memory), "image memory") || !check(vkBindImageMemory(device(), t->image, t->memory, 0), "image bind")) return nullptr;
    VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; v.image = t->image; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = i.format; v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (!check(vkCreateImageView(device(), &v, nullptr, &t->view), "image view")) return nullptr;
    t->set = describe(sampler, t->view, VK_IMAGE_LAYOUT_GENERAL); return t->set ? t : nullptr;   // these stay in the general layout all their life
}

// ---- the world as it is drawn --------------------------------------------------------------------------------------------
struct Upload {Mem from, to; size_t bytes = 0; Tex image; bool fresh = false; int32_t x = 0, y = 0; uint32_t w = 0, h = 0; bool apart = false;};   // apart: touches nothing that an earlier one of this frame wrote
struct Section {int32_t at[3]; Mem mem; uint32_t split = 0, count = 0;};   // split: vertices before it are opaque or cut out, those after it blended
struct Still {std::vector<p::RenBatch> list; std::vector<p::RenVertex> rows;};   // the player's body standing: the computer's own copy (demo.h poses it)
struct Batches {Mem mem; uint32_t count = 0; std::vector<p::RenBatch> list; double origin[3]{};};
struct Things {Mem mem; things::Built is;};
struct World {
    std::shared_ptr<const std::vector<Section>> sections; std::shared_ptr<const std::map<uint32_t, Tex>> textures; Tex atlas, overlay;
    std::shared_ptr<const Batches> entities, avatar; std::shared_ptr<const Still> standing; std::shared_ptr<const Things> small;
};
static std::mutex worldLock; static World world; static std::vector<Upload> uploads;   // for the drawing thread
static std::atomic<bool> overlayWaits{false};   // a picture of Minecraft's is on its way to the card: the next one after the next frame
static World working; static std::vector<Upload> queued; static std::map<std::tuple<int32_t, int32_t, int32_t>, Section> sections; static std::map<uint32_t, Tex> textures;
static bool sectionsChanged = false, texturesChanged = false, changed = false;
static struct {std::atomic<uint64_t> bytes{0}, refused{0}, messages{0}; std::atomic<uint32_t> sections{0}, textures{0}, vertices{0};} told;

// The device is there once the runtime made it; then once.
static bool ready() {
    static bool made = false; if (made || failed) return made;
    static auto window = control::runtime<uint8_t*>("g_vk"); if (!window || !device() || !*reinterpret_cast<uint32_t*>(window + 0x3cc) || !pending()) return false;
    if (!card.create(256u << 20, true) || !host.create(160u << 20, false)) return false;
    VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (!check(vkCreateSampler(device(), &s, nullptr, &nearest), "sampler")) return false;
    s.magFilter = s.minFilter = VK_FILTER_LINEAR; if (!check(vkCreateSampler(device(), &s, nullptr, &smooth), "sampler")) return false;
    VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}; VkDescriptorSetLayoutCreateInfo l{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 1, &b};
    if (!check(vkCreateDescriptorSetLayout(device(), &l, nullptr, &setLayout), "set layout")) return false;
    VkDescriptorPoolSize n{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2048}; VkDescriptorPoolCreateInfo q{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 2048, 1, &n};
    if (!check(vkCreateDescriptorPool(device(), &q, nullptr, &sets), "pool")) return false;
    note("{\"event\":\"draw_ready\"}"); return made = true;
}

// ---- Minecraft's messages ----------------------------------------------------------------------------------------------
enum Answer {kDone, kWait /* no memory free yet: the same message again later */, kBad};
template <class T> static bool head(const uint8_t* data, size_t n, T& out) {if (n < sizeof(T)) return false; memcpy(&out, data, sizeof(T)); return true;}
static bool rowsFine(const uint8_t* rows, uint32_t count) {
    if (count % 3) return false;
    for (uint32_t i = 0; i < count; i++) {
        p::RenVertex v; memcpy(&v, rows + size_t(i) * sizeof(v), sizeof(v));
        if (!std::isfinite(v.x + v.y + v.z) || !(v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1)) return false;
    }
    return true;
}
static Answer pixels(const uint8_t* data, uint32_t w, uint32_t h, Tex& into, VkSampler sampler, bool part, int32_t x, int32_t y) {
    const size_t n = size_t(w) * h * 4; auto from = take(host, n); if (!from) return n > host.size / 4 ? kBad : kWait;
    bool fresh = false; if (!part && (!into || into->w != w || into->h != h)) {into = texture(w, h, sampler); if (!into) return kBad; fresh = true;}
    if (!into) return kBad;
    memcpy(from->data(), data, n); queued.push_back({from, nullptr, n, into, fresh, x, y, w, h}); told.bytes += n; changed = true; return kDone;
}
static Answer batches(const uint8_t* data, size_t n, size_t header, uint32_t batchCount, uint32_t vertexCount, std::shared_ptr<const Batches>& out, const double* origin) {
    const size_t rows = header + size_t(batchCount) * sizeof(p::RenBatch), bytes = size_t(vertexCount) * sizeof(p::RenVertex); if (rows + bytes != n) return kBad;
    if (!batchCount || !vertexCount) {if (out) changed = true; out.reset(); return kDone;}
    if (!rowsFine(data + rows, vertexCount)) return kBad;
    auto b = std::make_shared<Batches>(); b->list.resize(batchCount); memcpy(b->list.data(), data + header, size_t(batchCount) * sizeof(p::RenBatch));
    for (auto& one : b->list) if (one.count % 3 || uint64_t(one.first) + one.count > vertexCount) return kBad;
    if (!(b->mem = take(host, bytes))) return kWait;
    memcpy(b->mem->data(), data + rows, bytes); b->count = vertexCount; if (origin) std::copy_n(origin, 3, b->origin); out = b; changed = true; return kDone;
}
static void clear() {sections.clear(); textures.clear(); working = {}; queued.clear(); sectionsChanged = texturesChanged = changed = true;}
static Answer accept(uint32_t type, const uint8_t* data, size_t n) {
    switch (type) {
    case p::kRenClearAll: clear(); walls::clear(); return kDone;
    case p::kRenSolids: {p::RenSolids a; if (!head(data, n, a) || (a.count && n < sizeof(a) + 512)) return kBad; walls::section(a, data + sizeof(a)); return kDone;}
    case p::kRenAtlas: {p::RenAtlas a; if (!head(data, n, a) || !a.width || !a.height || a.width > 8192 || a.height > 8192 || sizeof(a) + size_t(a.width) * a.height * 4 != n) return kBad; return pixels(data + sizeof(a), a.width, a.height, working.atlas, nearest, false, 0, 0);}
    case p::kRenAtlasRegion: {
        p::RenAtlasRegion r; if (!head(data, n, r) || !working.atlas || !r.width || !r.height || uint64_t(r.x) + r.width > working.atlas->w || uint64_t(r.y) + r.height > working.atlas->h || sizeof(r) + size_t(r.width) * r.height * 4 != n) return kBad;
        return pixels(data + sizeof(r), r.width, r.height, working.atlas, nearest, true, int32_t(r.x), int32_t(r.y));
    }
    case p::kRenTexture: {
        p::RenTexture t; if (!head(data, n, t) || !t.id || !t.width || !t.height || t.width > 8192 || t.height > 8192 || sizeof(t) + size_t(t.width) * t.height * 4 != n) return kBad;
        if (!textures.count(t.id) && textures.size() >= 1536) return kDone;
        auto& into = textures[t.id]; const auto was = into; const auto r = pixels(data + sizeof(t), t.width, t.height, into, nearest, false, 0, 0); if (!into) textures.erase(t.id); if (r == kDone && was != textures[t.id]) texturesChanged = true; return r;
    }
    case p::kRenSection: {
        p::RenSection s; if (!head(data, n, s) || sizeof(s) + size_t(s.vertexCount) * sizeof(p::RenVertex) != n) return kBad;
        const std::tuple key{s.sx, s.sy, s.sz}; if (!s.vertexCount) {if (sections.erase(key)) sectionsChanged = changed = true; return kDone;}
        const auto rows = data + sizeof(s); const size_t bytes = n - sizeof(s); if (!rowsFine(rows, s.vertexCount)) return kBad;
        auto from = take(host, bytes); if (!from) return kWait;
        auto to = take(card, bytes); if (!to) {told.refused++; return kDone;}   // the card's part is full: this section is not shown
        Section out{{s.sx, s.sy, s.sz}, to, 0, s.vertexCount}; constexpr size_t kTriangle = 3 * sizeof(p::RenVertex); size_t at = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (size_t t = 0; t < bytes; t += kTriangle) {uint32_t flags; memcpy(&flags, rows + t + offsetof(p::RenVertex, flags), 4); if (bool(flags & things::kTranslucent) == (pass == 1)) {memcpy(from->data() + at, rows + t, kTriangle); at += kTriangle;}}
            if (!pass) out.split = uint32_t(at / sizeof(p::RenVertex));
        }
        queued.push_back({from, to, bytes, nullptr}); sections[key] = out; told.bytes += bytes; sectionsChanged = changed = true; return kDone;
    }
    case p::kRenScene: {p::RenScene s; if (!head(data, n, s) || !std::isfinite(s.originX + s.originY + s.originZ)) return kBad; const double o[3]{s.originX, s.originY, s.originZ}; return batches(data, n, sizeof(s), s.batchCount, s.vertexCount, working.entities, o);}
    case p::kRenAvatar: {p::RenAvatar a; if (!head(data, n, a)) return kBad; return batches(data, n, sizeof(a), a.batchCount, a.vertexCount, working.avatar, nullptr);}
    case p::kRenRagdoll: {
        p::RenAvatar a; if (!head(data, n, a)) return kBad; const size_t rows = sizeof(a) + size_t(a.batchCount) * sizeof(p::RenBatch), bytes = size_t(a.vertexCount) * sizeof(p::RenVertex);
        if (rows + bytes != n || !rowsFine(data + rows, a.vertexCount)) return kBad; if (!a.batchCount || !a.vertexCount) return kDone;
        auto still = std::make_shared<Still>(); still->list.resize(a.batchCount); memcpy(still->list.data(), data + sizeof(a), rows - sizeof(a)); still->rows.resize(a.vertexCount); memcpy(still->rows.data(), data + rows, bytes);
        for (auto& one : still->list) if (one.count % 3 || uint64_t(one.first) + one.count > a.vertexCount) return kBad;
        working.standing = still; changed = true; return kDone;
    }
    default: return type <= p::kRenDug ? kDone : kBad;   // lights, dug cells: not drawn
    }
}
static void publish() {
    if (!changed) return;
    if (sectionsChanged || !working.sections) {
        auto all = std::make_shared<std::vector<Section>>(); all->reserve(sections.size()); uint32_t vertices = 0; for (auto& [key, s] : sections) {all->push_back(s); vertices += s.count;}
        working.sections = all; told.sections = uint32_t(all->size()); told.vertices = vertices;
    }
    if (texturesChanged || !working.textures) {working.textures = std::make_shared<std::map<uint32_t, Tex>>(textures); told.textures = uint32_t(textures.size());}
    sectionsChanged = texturesChanged = changed = false; World old;   // let go of outside the lock
    {std::lock_guard g(worldLock); old = std::exchange(world, working); uploads.insert(uploads.end(), std::make_move_iterator(queued.begin()), std::make_move_iterator(queued.end()));} queued.clear();
}

// One turn of the link's thread, with Minecraft there.
static void ring() {
    auto r = ipcBase + p::kOffRenderRing; std::atomic_ref h(*reinterpret_cast<uint64_t*>(r)), t(*reinterpret_cast<uint64_t*>(r + 0x40)); constexpr uint64_t kSize = p::kRenRingDataBytes;
    uint64_t end = h.load(std::memory_order_acquire), at = t.load(std::memory_order_relaxed), used = 0; const char* bad = nullptr;
    if (end - at > kSize) bad = "distance";
    while (!bad && at < end && used < (8u << 20)) {
        const uint64_t pos = at % kSize; if (kSize - pos < 8 || end - at < 8) {bad = "header"; break;}
        p::ColMsgHeader m; memcpy(&m, r + 0x80 + pos, 8);
        if (m.type == p::kRenPad) {if (end - at < kSize - pos) {bad = "pad"; break;} at += kSize - pos; continue;}
        const uint64_t span = (8ull + m.payloadBytes + 7) & ~7ull; if (span > kSize - pos || span > end - at) {bad = "span"; break;}
        const auto answer = accept(m.type, r + 0x88 + pos, m.payloadBytes); if (answer == kWait) break;
        if (answer == kBad) note("{\"event\":\"bad_message\",\"type\":%u,\"bytes\":%u}", m.type, m.payloadBytes);   // left out; the next one starts where this ends
        told.messages++; at += span; used += span; t.store(at, std::memory_order_release);
    }
    if (bad) {note("{\"event\":\"render_ring\",\"bad\":\"%s\"}", bad); at = end;}
    t.store(at, std::memory_order_release);
}
static void overlay() {
    static uint32_t front = 1; auto ctl = reinterpret_cast<p::OverlayCtl*>(ipcBase + p::kOffOverlayCtl); std::atomic_ref state(ctl->state);
    if (overlayWaits || !(state.load(std::memory_order_acquire) & p::kOverlayDirty) || host.size - host.used < (48u << 20)) return;
    front = state.exchange(front, std::memory_order_acq_rel) & 3; if (front > 2) {front = 1; return;}
    const auto slot = *reinterpret_cast<p::OverlaySlotHdr*>(ipcBase + p::kOffOverlaySlotHdr + front * sizeof(p::OverlaySlotHdr));
    if (!slot.width || !slot.height || slot.width > p::kMaxOverlayW || slot.height > p::kMaxOverlayH) return;
    // Only what is not as in the last picture goes to the card: most of it is empty, and much of the rest stands still.
    static std::vector<uint8_t> last; const auto now = ipcBase + p::kOffOverlayPixels + front * p::kOverlaySlotBytes; const uint32_t w = slot.width, h = slot.height; const size_t line = size_t(w) * 4;
    if (!working.overlay || working.overlay->w != w || working.overlay->h != h || last.size() != line * h) {
        last.clear(); if (pixels(now, w, h, working.overlay, smooth, false, 0, 0) == kDone) {last.assign(now, now + line * h); overlayWaits = true;}
        return;
    }
    constexpr uint32_t kBand = 32, kStep = 64; bool first = true;   // rows, and bytes along a row
    for (uint32_t y = 0; y < h; y += kBand) {
        const uint32_t rows = std::min(kBand, h - y); const size_t at = line * y; if (!memcmp(now + at, last.data() + at, line * rows)) continue;
        size_t from = line, to = 0; for (uint32_t i = 0; i < rows; i++) {
            const auto a = now + at + line * i, o = last.data() + at + line * i;
            for (size_t k = 0; k < from; k += kStep) if (memcmp(a + k, o + k, std::min<size_t>(kStep, line - k))) {from = k; break;}
            for (size_t k = (line - 1) / kStep * kStep; k + kStep > to; k -= kStep) {if (memcmp(a + k, o + k, std::min<size_t>(kStep, line - k))) {to = std::min(line, k + kStep); break;} if (!k) break;}
        }
        if (from >= to) continue;
        const size_t wide = to - from; auto mem = take(host, wide * rows); if (!mem) {last.clear(); break;}   // all of it the next time
        for (uint32_t i = 0; i < rows; i++) {memcpy(mem->data() + wide * i, now + at + line * i + from, wide); memcpy(last.data() + at + line * i + from, now + at + line * i + from, wide);}
        queued.push_back({mem, nullptr, wide * rows, working.overlay, false, int32_t(from / 4), int32_t(y), uint32_t(wide / 4), rows, !first}); told.bytes += wide * rows; first = false; changed = overlayWaits = true;
    }
}
static void entities() {
    static uint32_t seen = 0; static auto table = std::make_unique<p::WorldEntities>(); auto from = reinterpret_cast<p::WorldEntities*>(ipcBase + p::kOffWorldEntities); std::atomic_ref seq(from->seq);
    const uint32_t first = seq.load(std::memory_order_acquire); if (first & 1 || first == seen) return;
    memcpy(table.get(), from, sizeof(*table)); std::atomic_thread_fence(std::memory_order_acquire); if (seq.load(std::memory_order_relaxed) != first) return;
    if (table->count > p::kMaxWorldEntities) return;
    things::Built built; const bool any = things::build(*table, built); const size_t bytes = things::rows.size() * sizeof(p::RenVertex);
    if (!any || !bytes) {if (working.small) {working.small.reset(); changed = true;} seen = first; return;}
    if (auto mem = take(host, bytes)) {memcpy(mem->data(), things::rows.data(), bytes); working.small = std::make_shared<Things>(Things{mem, built}); changed = true; seen = first;}
}
static void turn() {if (failed || !ready()) return; ring(); overlay(); entities(); publish();}
static void gone() {clear(); overlayWaits = false; publish();}
}
