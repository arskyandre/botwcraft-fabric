// The game's frame as Vulkan sees it: which passes it has and what they draw into, and where the drawing is told
// the camera. savagewind.exe takes Vulkan from vulkan-1.dll, so the bridge stands before the few calls it needs;
// passes are watched at rec_CmdBeginRendering, on the runtime's drawing thread, where its own state can be read.
#pragma once
namespace frame {
struct Image {VkImage image; VkFormat format; uint32_t width, height, layers, mips; VkImageUsageFlags usage;};
struct View {Image of; VkFormat format; uint32_t layer = 0, mip = 0; uint64_t number = 0;};   // number: which of all views made, as handles come back
static std::shared_mutex imagesLock; static std::unordered_map<VkImage, Image> images; static std::unordered_map<VkImageView, View> views; static uint64_t viewsMade = 0;
static VKAPI_ATTR VkResult VKAPI_CALL createImage(VkDevice d, const VkImageCreateInfo* info, const VkAllocationCallbacks* a, VkImage* out) {
    const auto r = vkCreateImage(d, info, a, out);
    if (r == VK_SUCCESS) {std::unique_lock g(imagesLock); images[*out] = {*out, info->format, info->extent.width, info->extent.height, info->arrayLayers, info->mipLevels, info->usage};}
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL createView(VkDevice d, const VkImageViewCreateInfo* info, const VkAllocationCallbacks* a, VkImageView* out) {
    const auto r = vkCreateImageView(d, info, a, out);
    if (r == VK_SUCCESS) {std::unique_lock g(imagesLock); auto i = images.find(info->image); views[*out] = {i != images.end() ? i->second : Image{}, info->format, info->subresourceRange.baseArrayLayer, info->subresourceRange.baseMipLevel, ++viewsMade};}
    return r;
}
static View view(VkImageView v) {std::shared_lock g(imagesLock); auto i = views.find(v); return i == views.end() ? View{} : i->second;}

// The runtime's drawing state (exec.c's `st`), at its place in this build: the buffers of constants of the last draw.
struct Range {uint64_t at, size;};
static const Range* constants() {return control::known ? reinterpret_cast<const Range*>(reinterpret_cast<uint8_t*>(control::exe) + 0x1822620) : nullptr;}   // [6 stages][18]

// The game's own look-at of the last frames, as control.h left it.
struct Look {uint64_t frame = 0; float rows[12]{}, eye[3]{}, feet[3]{}; bool third = false, body = false;};
static std::mutex looksLock; static Look looks[16]; static uint64_t looked = 0;
static void look(const float* v) {   // eye, target, up
    float back[3]{v[0] - v[3], v[1] - v[4], v[2] - v[5]}, l = std::hypot(back[0], back[1], back[2]); if (!(l > 1e-4f)) return; for (float& x : back) x /= l;
    float right[3]{v[7] * back[2] - v[8] * back[1], v[8] * back[0] - v[6] * back[2], v[6] * back[1] - v[7] * back[0]}; l = std::hypot(right[0], right[1], right[2]); if (!(l > 1e-4f)) return; for (float& x : right) x /= l;
    const float up[3]{back[1] * right[2] - back[2] * right[1], back[2] * right[0] - back[0] * right[2], back[0] * right[1] - back[1] * right[0]};
    Look k; const float* axes[3]{right, up, back};
    for (int r = 0; r < 3; r++) {for (int c = 0; c < 3; c++) k.rows[r * 4 + c] = axes[r][c]; k.rows[r * 4 + 3] = -(axes[r][0] * v[0] + axes[r][1] * v[1] + axes[r][2] * v[2]);}
    std::copy_n(v, 3, k.eye); const auto a = control::now(); k.body = a.valid; k.third = a.valid && a.state.cameraMode; for (int c = 0; c < 3; c++) k.feet[c] = float(a.feet[c]);
    std::lock_guard g(looksLock); k.frame = ++looked; looks[looked % 16] = k;
}

// One frame, written down (lab/survey.txt: a new number).
static FILE* survey = nullptr; static std::atomic<bool> surveyAsked{false}; static std::atomic<uint64_t> presents{0}; static uint64_t surveyFrame = 0; static int passNumber = 0;
static void describe(const char* what, VkImageView v, VkAttachmentLoadOp load) {
    if (!v) return; const auto i = view(v);
    fprintf(survey, "  %s %p view %p fmt %d(%d) %ux%u layer %u/%u mip %u/%u load %d usage %x\n", what, (void*)i.of.image, (void*)v, i.format, i.of.format, i.of.width, i.of.height, i.layer, i.of.layers, i.mip, i.of.mips, load, i.of.usage);
}
static void findCamera() {
    const auto all = constants(); if (!all) return; static std::vector<float> f;
    for (int stage = 0; stage < 6; stage++) for (int slot = 0; slot < 18; slot++) {
        const auto r = all[stage * 18 + slot]; if (!r.at || !r.size) continue;
        f.resize(std::min<uint64_t>(r.size, 0x1000) / 4); if (f.size() < 16 || !read(r.at, f.data(), f.size() * 4)) continue;
        std::lock_guard g(looksLock);
        for (size_t i = 0; i + 12 <= f.size(); i++) for (auto& k : looks) if (k.frame) {
            bool same = true; for (int n = 0; n < 12 && same; n++) same = std::abs(f[i + n] - k.rows[n]) < (n % 4 == 3 ? .05f : .0005f);
            if (same) {
                fprintf(survey, "    camera: stage %d slot %d at +0x%zx (%llx, size %llx), look %llu of %llu\n", stage, slot, i * 4, (unsigned long long)r.at, (unsigned long long)r.size, (unsigned long long)k.frame, (unsigned long long)looked);
                static int dumps = 0; static uint64_t dumped = 0; if (dumped != surveyFrame) {dumped = surveyFrame; dumps = 0;}
                if (dumps++ < 3) for (size_t n = 0; n < f.size() && n < 160; n += 4) fprintf(survey, "      +0x%03zx %14.6g %14.6g %14.6g %14.6g\n", n * 4, f[n], f[n + 1], f[n + 2], f[n + 3]);
            }
        }
    }
}
static uint64_t (*drawTotal)() = nullptr;
static void surveyed(const VkRenderingInfo* info) {
    if (surveyAsked && !survey) {
        static uint64_t at = ~0ull; if (at == ~0ull) at = presents; if (presents == at) return;   // from a frame's start
        at = ~0ull; surveyAsked = false; surveyFrame = presents; passNumber = 0; survey = fopen((directory + "/survey-" + std::to_string(presents) + ".txt").c_str(), "w");
    }
    if (!survey) return;
    if (presents != surveyFrame) {fclose(survey); survey = nullptr; return;}
    findCamera();
    fprintf(survey, "pass %d draws so far %llu area %ux%u layers %u\n", passNumber++, drawTotal ? (unsigned long long)drawTotal() : 0, info->renderArea.extent.width, info->renderArea.extent.height, info->layerCount);
    for (uint32_t i = 0; i < info->colorAttachmentCount; i++) describe("colour", info->pColorAttachments[i].imageView, info->pColorAttachments[i].loadOp);
    if (info->pDepthAttachment) describe("depth", info->pDepthAttachment->imageView, info->pDepthAttachment->loadOp);
}
// The pictures of a pass that has ended, for lab/ (survey only): raw, as they lie in the target.
struct Kept {VkImage image; VkFormat format; VkImageLayout layout; uint32_t w, h, layer, mip; bool depth; VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; void* at = nullptr; size_t size = 0; std::string name;};
using scene::device, scene::memoryType;
static void (*custom)(void (*)(void*), void*) = nullptr;   // the runtime's recorder: a function in the order of its commands
static std::vector<Kept> kept; static uint64_t keptAt = 0; static VkCommandBuffer keptInto;
static void keep(void*) {
    VkMemoryBarrier all{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(keptInto, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &all, 0, nullptr, 0, nullptr);
    for (auto& k : kept) if (!k.buffer) {
        const uint32_t texel = k.format == VK_FORMAT_D16_UNORM || k.format == VK_FORMAT_R8G8_UNORM ? 2 : k.format == VK_FORMAT_R8_UNORM ? 1 : k.format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8 : 4; k.size = size_t(k.w) * k.h * texel;
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; b.size = k.size; b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; if (vkCreateBuffer(device(), &b, nullptr, &k.buffer)) continue;
        VkMemoryRequirements r; vkGetBufferMemoryRequirements(device(), k.buffer, &r);
        VkMemoryAllocateInfo m{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
        if (vkAllocateMemory(device(), &m, nullptr, &k.memory) || vkBindBufferMemory(device(), k.buffer, k.memory, 0) || vkMapMemory(device(), k.memory, 0, k.size, 0, &k.at)) continue;
        VkBufferImageCopy c{}; c.imageSubresource = {VkImageAspectFlags(k.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), k.mip, k.layer, 1}; c.imageExtent = {k.w, k.h, 1};
        vkCmdCopyImageToBuffer(keptInto, k.image, k.layout, k.buffer, 1, &c);
    }
}
static void keepLast(VkCommandBuffer cb, const std::vector<std::pair<VkRenderingAttachmentInfo, bool>>& last, const char* name) {
    int n = 0;
    for (auto& [a, depth] : last) {
        const auto v = view(a.imageView); Kept k{v.of.image, v.format, a.imageLayout, std::max(1u, v.of.width >> v.mip), std::max(1u, v.of.height >> v.mip), v.layer, v.mip, depth};
        k.name = std::string(name) + "-" + (depth ? "depth" : std::to_string(n)) + "-fmt" + std::to_string(v.format) + "-" + std::to_string(k.w) + "x" + std::to_string(k.h) + ".raw"; n++;
        if (k.image) kept.push_back(k);
    }
    keptAt = presents; keptInto = cb; custom(keep, nullptr);
    if (auto all = constants()) for (int stage : {0, 5}) for (int slot = 0; slot < 18; slot++) {   // what its last draw was told
        const auto r = all[stage * 18 + slot]; std::vector<uint8_t> f(std::min<uint64_t>(r.size, 0x4000)); if (!r.at || f.empty() || !read(r.at, f.data(), f.size())) continue;
        if (FILE* o = fopen((directory + "/" + name + "-stage" + std::to_string(stage) + "-slot" + std::to_string(slot) + ".bin").c_str(), "wb")) {fwrite(f.data(), 1, f.size(), o); fclose(o);}
    }
}
static void writeKept() {
    if (kept.empty() || presents < keptAt + 10) return;
    for (auto& k : kept) {if (k.at) if (FILE* f = fopen((directory + "/" + k.name).c_str(), "wb")) {fwrite(k.at, 1, k.size, f); fclose(f);} vkDestroyBuffer(device(), k.buffer, nullptr); vkFreeMemory(device(), k.memory, nullptr);}
    kept.clear();
}

// What a pass draws into, by its targets.
enum Kind {kOther, kGeometry, kLinearDepth, kShadow, kLighting, kComposite, kSmallColour};
struct Pass {int kind = kOther; uint32_t w = 0, h = 0, layer = 0; std::vector<std::pair<VkRenderingAttachmentInfo, bool>> targets;};
static Pass passOf(const VkRenderingInfo* info) {
    Pass p; int hdr = 0, r32 = 0, n = 0; VkFormat depth = VK_FORMAT_UNDEFINED; View first{}, d{};
    for (uint32_t i = 0; i < info->colorAttachmentCount; i++) if (info->pColorAttachments[i].imageView) {
        const auto v = view(info->pColorAttachments[i].imageView); if (!n++) first = v; hdr += v.format == VK_FORMAT_B10G11R11_UFLOAT_PACK32; r32 += v.format == VK_FORMAT_R32_SFLOAT; p.targets.push_back({info->pColorAttachments[i], false});
    }
    if (info->pDepthAttachment && info->pDepthAttachment->imageView) {d = view(info->pDepthAttachment->imageView); depth = d.format; p.targets.push_back({*info->pDepthAttachment, true});}
    p.w = info->renderArea.extent.width; p.h = info->renderArea.extent.height; const bool full = p.w >= 1024 && p.h >= 512;
    if (full && n >= 5 && hdr == 1 && depth == VK_FORMAT_D32_SFLOAT) p.kind = kGeometry;
    else if (full && n == 1 && r32 == 1 && depth == VK_FORMAT_D32_SFLOAT) p.kind = kLinearDepth;
    else if (!n && depth == VK_FORMAT_D16_UNORM && d.of.layers > 1) {p.kind = kShadow; p.layer = d.layer;}
    else if (n == 6 && depth == VK_FORMAT_D16_UNORM && hdr >= 2) p.kind = kLighting;
    else if (full && n == 1 && hdr == 1 && depth == VK_FORMAT_D16_UNORM) p.kind = kComposite;
    else if (n == 1 && hdr == 1) p.kind = kSmallColour;
    return p;
}
static Pass before;   // the pass that has just ended

// ---- where in the frame Minecraft goes (draw.h) ---------------------------------------------------------------------------
// The first view of a frame only: the pictures the game makes for its own use (the slate's camera, an album) stay its own.
struct Target {VkRenderingAttachmentInfo a{}; View v{};};
static struct Now {
    uint64_t frame = ~0ull; bool geometry = false, solid = false, composite = false, blended = false; Target material, albedo, normal, light, depth; VkExtent2D size{}; draw::View view; uint32_t cast = 0; Target shade; float sun[3]{}, sunColour[3]{}; bool sunKnown = false;   // sun: the way to it
} now;
static struct {std::atomic<uint64_t> noCamera{0}, noLight{0};} missed;
static bool finite(const float* v, int n) {for (int i = 0; i < n; i++) if (!std::isfinite(v[i])) return false; return true;}
// The scene's own constants: view, projection, view-projection (4x4, rows), ..., the eye at +0x110, near and far at +0x120.
static bool camera(draw::View& out) {
    const auto all = constants(); if (!all) return false;
    for (int stage : {0, 5, 1}) for (int slot : {5, 1, 0}) {
        const auto r = all[stage * 18 + slot]; float f[80]; if (!r.at || r.size < sizeof(f) || !read(r.at, f, sizeof(f)) || !finite(f, 76)) continue;
        if (f[12] || f[13] || f[14] || f[15] != 1 || !(f[72] > 0 && f[73] > f[72] * 100)) continue;   // the view's last row, near and far
        bool turn = true; for (int i = 0; i < 3; i++) for (int j = i; j < 3; j++) {float d = 0; for (int k = 0; k < 3; k++) d += f[i * 4 + k] * f[j * 4 + k]; turn &= std::abs(d - (i == j)) < 2e-3f;} if (!turn) continue;
        std::copy_n(f + 32, 16, out.matrix); std::copy_n(f, 3, out.right); std::copy_n(f + 4, 3, out.up); std::copy_n(f + 68, 3, out.eye); out.third = out.body = false;
        std::lock_guard g(looksLock); const Look* same = nullptr;   // the game's frame this picture is of
        for (auto& k : looks) if (k.frame && std::abs(k.eye[0] - out.eye[0]) + std::abs(k.eye[1] - out.eye[1]) + std::abs(k.eye[2] - out.eye[2]) < .003f && (!same || k.frame > same->frame)) same = &k;
        if (same) {out.third = same->third; out.body = same->body; std::copy_n(same->feet, 3, out.feet);}
        return true;
    }
    return false;
}
// The sun's: matrices from the world to each shadow layer's picture at +0x30 (4x4, rows), the way its light goes at +0x1C0.
static bool light(float (&f)[156]) {const auto all = constants(); if (!all) return false; for (int stage : {5, 0}) {const auto r = all[stage * 18 + 12]; if (r.at && r.size == sizeof(f) && read(r.at, f, sizeof(f)) && finite(f + 12, 48) && finite(f + 112, 4)) return true;} return false;}
static VkDescriptorSet shadeSet(const Target& t) {
    static uint64_t number = 0; static VkDescriptorSet set = VK_NULL_HANDLE; if (t.v.number == number) return set;
    if (set) scene::whenDone([old = set] {std::lock_guard g(scene::setsLock); vkFreeDescriptorSets(device(), scene::sets, 1, &old);});
    number = t.v.number; return set = scene::describe(scene::smooth, t.a.imageView, t.a.imageLayout);
}
static void place(VkCommandBuffer cb, const Pass& next) {
    static std::string unplaced;   // the targets of a frame's passes that were not taken
    if (now.frame != presents) {
        // A whole frame in which the blocks had no place: they were not drawn (the game changed its targets once: Magnesis).
        static uint64_t said = 0; if (!now.geometry && !now.solid && !unplaced.empty() && GetTickCount64() - said > 5000) {said = GetTickCount64(); note("{\"event\":\"no_place\",\"formats\":[%s]}", unplaced.c_str());}
        unplaced.clear(); now = {}; now.frame = presents; draw::open(cb);}
    if (!game::latest().there || !draw::ready()) return;
    if (before.kind == kGeometry && !now.solid) {   // its targets: the material (RGBA, or two channels), the normal (RGBA), one sRGB, the HDR light
        Target t[5]; int plain = 0, found = 0;
        for (auto& [a, depth] : before.targets) {
            const auto v = view(a.imageView); int to = depth ? 4 : v.format == VK_FORMAT_R8G8B8A8_SRGB ? 1 : v.format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 ? 3 : v.format == VK_FORMAT_R8G8_UNORM ? 0 : v.format != VK_FORMAT_R8G8B8A8_UNORM ? -1 : !plain ? 0 : v.of.image == t[0].v.of.image ? -1 : 2;
            if (to < 0 || t[to].a.imageView) continue;   // some are there twice
            t[to] = {a, v}; found++; plain += to == 0;
        }
        if (found == 5) {now.material = t[0]; now.albedo = t[1]; now.normal = t[2]; now.light = t[3]; now.depth = t[4]; now.size = {before.w, before.h}; now.geometry = true;}
        else {unplaced.clear(); for (auto& [a, depth] : before.targets) unplaced += (unplaced.empty() ? "" : ",") + std::to_string(int(view(a.imageView).format));}
    }
    if (next.kind == kLinearDepth && now.geometry && !now.solid) {
        now.solid = true; if (!camera(now.view)) {missed.noCamera++; now.geometry = false; return;}
        const VkRenderingAttachmentInfo four[4]{now.material.a, now.albedo.a, now.normal.a, now.light.a}; draw::solids(cb, now.size, now.view, four, now.depth.a, now.material.v.format == VK_FORMAT_R8G8_UNORM);
    }
    if (!now.solid || !now.geometry) return;
    if (before.kind == kShadow && before.layer < 3 && !(now.cast >> before.layer & 1) && (next.kind != kShadow || next.layer != before.layer)) {
        float f[156]; now.cast |= 1u << before.layer;
        if (light(f)) {draw::casters(cb, {before.w, before.h}, now.view, f + 12 + before.layer * 16, before.targets[0].first, before.layer); for (int k = 0; k < 3; k++) now.sun[k] = -f[112 + k];} else missed.noLight++;
    }
    if (before.kind == kLighting && !now.shade.a.imageView) {
        now.shade = {before.targets[0].first, view(before.targets[0].first.imageView)};
        // The lighting shaders' own block: the way of the sun's light in view space at +0x40, the sun's colour at +0x50.
        const auto r = constants()[5 * 18 + 6]; float f[8], w[156]; if (r.at && r.size >= 0x60 && read(r.at + 0x40, f, sizeof(f)) && finite(f, 8) && light(w)) {
            float same = 0; const float* rows[2]{now.view.right, now.view.up}; for (int i = 0; i < 2; i++) {float d = 0; for (int k = 0; k < 3; k++) d += rows[i][k] * w[112 + k]; same = std::max(same, std::abs(std::abs(d) - std::abs(f[i])));}
            now.sunKnown = same < .02f && f[4] >= 0 && f[5] >= 0 && f[6] >= 0 && f[4] + f[5] + f[6] < 300; for (int k = 0; k < 3; k++) {now.sun[k] = -w[112 + k]; now.sunColour[k] = f[4 + k];}
            if (!now.sunKnown) {static uint64_t said = 0; if (GetTickCount64() - said > 2000) {said = GetTickCount64(); note("{\"event\":\"no_sun\",\"off\":%.4f,\"block\":[%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f],\"light\":[%.4f,%.4f,%.4f]}", same, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], w[112], w[113], w[114]);}}
        }
    }
    now.composite |= before.kind == kComposite;
    if (now.composite && !now.blended && next.kind == kSmallColour && next.w * 2 < now.size.width) {
        now.blended = true; if (!now.sunKnown) missed.noLight++;
        if (now.sunKnown && now.shade.a.imageView) draw::blended(cb, now.size, now.view, now.sun, now.sunColour, shadeSet(now.shade), now.light.a, now.depth.a);
    }
}
static void (*presentDrawBefore)(VkCommandBuffer, void*, float, float, float, float, const void*) = nullptr;
static void presentDraw(VkCommandBuffer cb, void* picture, float x, float y, float w, float h, const void* v) {presentDrawBefore(cb, picture, x, y, w, h, v); draw::window(cb);}

static void (*beginBefore)(VkCommandBuffer, const VkRenderingInfo*) = nullptr;
static void begin(VkCommandBuffer cb, const VkRenderingInfo* info) {
    surveyed(info); auto pass = passOf(info);
    if (survey && custom && (before.kind != pass.kind || before.layer != pass.layer) && (before.kind != kGeometry || pass.kind == kLinearDepth)) {
        const char* names[]{"", "geometry", "linear", "shadow", "lighting", "composite", ""}; std::string name = names[before.kind]; if (before.kind == kShadow) name += std::to_string(before.layer);
        if (!name.empty() && std::none_of(kept.begin(), kept.end(), [&](auto& k) {return k.name.starts_with(name);})) keepLast(cb, before.targets, name.c_str());
    }
    if (!survey) writeKept();
    if (custom) place(cb, pass);
    before = std::move(pass); beginBefore(cb, info);
}
static VKAPI_ATTR VkResult VKAPI_CALL present(VkQueue q, const VkPresentInfoKHR* info) {
    static uint64_t last = 0; const uint64_t time = GetTickCount64(); if (last && time - last > 150) note("{\"event\":\"gap\",\"long_ms\":%llu,\"present\":%llu}", (unsigned long long)(time - last), (unsigned long long)presents); last = time;
    presents++; return vkQueuePresentKHR(q, info);
}
static int hook() {
    int placed = 0; auto say = [&](const char* name, bool good) {if (good) placed++; else note("{\"event\":\"missing\",\"name\":\"%s\"}", name);};
    auto exe = control::exe; const char* vk = "vulkan-1.dll";
    say("vkCreateImage", replaceImport(exe, "vkCreateImage", (void*)createImage, vk)); say("vkCreateImageView", replaceImport(exe, "vkCreateImageView", (void*)createView, vk));
    say("vkQueuePresentKHR", replaceImport(exe, "vkQueuePresentKHR", (void*)present, vk));
    custom = control::runtime<void (*)(void (*)(void*), void*)>("rec_custom"); control::looked = look; draw::custom = custom; draw::forget = control::runtime<void (*)()>("vk_dyn_forget"); drawTotal = control::runtime<uint64_t (*)()>("vk_draw_total");
    presentDrawBefore = reinterpret_cast<decltype(presentDrawBefore)>(standBefore((void*)GetProcAddress(exe, "vk_present_draw"), (void*)presentDraw, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55}));
    if (!presentDrawBefore) note("{\"event\":\"missing\",\"name\":\"vk_present_draw\"}");
    beginBefore = reinterpret_cast<void (*)(VkCommandBuffer, const VkRenderingInfo*)>(standBefore((void*)GetProcAddress(exe, "rec_CmdBeginRendering"), (void*)begin, {-1, -1, -1, -1, 0x41, 0x55}));
    say("rec_CmdBeginRendering", beginBefore); return placed;
}
static void poll() {
    static std::string last; std::ifstream f(directory + "/survey.txt"); std::string now; static bool first = true; if (f >> now && now != last) {last = now; surveyAsked = !first;} first = false;
}
}
