// Minecraft inside the game's own frame (report 44's way, on Savage Wind): its solid geometry goes into the game's
// G-buffer, so the game lights, shadows and fogs it as its own; it casts into the game's shadow layers; its water and
// glass go into the HDR picture before the bloom; its hand, HUD and screens go on the window itself, at full size.
//
// frame.h says where in the frame we are. What to draw is chosen on the runtime's drawing thread (`Job`) and written
// into its command buffer by rec_custom, in the order of its own commands.
#pragma once
#include "build/shaders.h"
namespace draw {
namespace p = botwcraft::proto; using scene::check, scene::device;
struct Push {float matrix[16], anchor[4], params[4], extra[8];}; static_assert(sizeof(Push) == 128);
// How Minecraft's things look in the game's light: approved by eye with the Cemu bridge (report 45).
constexpr float kMaterialClass = 4, kNormalAlpha = 47, kSkyFloor = .25f, kBlockLight = 3, kAmbient = .15f, kAlbedo = .45f;

static VkPipelineLayout layout = VK_NULL_HANDLE; static VkPipeline solid = VK_NULL_HANDLE, solidTwo = VK_NULL_HANDLE, caster = VK_NULL_HANDLE, blend = VK_NULL_HANDLE, blendCull = VK_NULL_HANDLE, hud = VK_NULL_HANDLE; static VkFormat hudFormat = VK_FORMAT_UNDEFINED;
static VkShaderModule module(const uint32_t* code, size_t bytes) {VkShaderModuleCreateInfo i{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, bytes, code}; VkShaderModule m = VK_NULL_HANDLE; check(vkCreateShaderModule(device(), &i, nullptr, &m), "shader"); return m;}
enum Mix {kNoMix, kAlpha, kPremultiplied};
static VkPipeline pipeline(VkShaderModule vert, VkShaderModule frag, std::initializer_list<VkFormat> colours, VkFormat depthFormat, Mix mix, bool cull, bool bias, bool mesh, const VkSpecializationInfo* constants = nullptr) {
    VkPipelineShaderStageCreateInfo stages[2]{{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", constants}};
    VkVertexInputBindingDescription binding{0, sizeof(p::RenVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription in[5]{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32_SFLOAT, 12}, {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 20}, {3, 0, VK_FORMAT_R32_UINT, 24}, {4, 0, VK_FORMAT_R32_UINT, 28}};
    VkPipelineVertexInputStateCreateInfo vertex{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; if (mesh) {vertex.vertexBindingDescriptionCount = 1; vertex.pVertexBindingDescriptions = &binding; vertex.vertexAttributeDescriptionCount = 5; vertex.pVertexAttributeDescriptions = in;}
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr};
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; raster.cullMode = cull ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE; raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; raster.lineWidth = 1;
    if (bias) {   // into a shadow layer: what is nearer to the sun than the layer begins still casts, as the game's own things do
        raster.depthClampEnable = VK_TRUE; raster.depthBiasEnable = VK_TRUE; raster.depthBiasConstantFactor = 4; raster.depthBiasSlopeFactor = 2;}
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; if (depthFormat) {depth.depthTestEnable = VK_TRUE; depth.depthWriteEnable = mix == kNoMix; depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;}
    VkPipelineColorBlendAttachmentState mixes[4]{}; for (auto& m : mixes) {
        m.colorWriteMask = 15; if (!mix) continue;
        m.blendEnable = VK_TRUE; m.srcColorBlendFactor = mix == kAlpha ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE; m.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; m.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; m.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    }
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; blending.attachmentCount = uint32_t(colours.size()); blending.pAttachments = mixes;
    VkDynamicState changing[2]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, changing};
    VkPipelineRenderingCreateInfo into{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, nullptr, 0, uint32_t(colours.size()), colours.begin(), depthFormat, VK_FORMAT_UNDEFINED};
    VkGraphicsPipelineCreateInfo i{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &into}; i.stageCount = 2; i.pStages = stages; i.pVertexInputState = &vertex; i.pInputAssemblyState = &assembly; i.pViewportState = &viewport; i.pRasterizationState = &raster; i.pMultisampleState = &samples; i.pDepthStencilState = &depth; i.pColorBlendState = &blending; i.pDynamicState = &dynamic; i.layout = layout;
    VkPipeline out = VK_NULL_HANDLE; check(vkCreateGraphicsPipelines(device(), VK_NULL_HANDLE, 1, &i, nullptr, &out), "pipeline"); return out;
}
static VkShaderModule overlayVert, overlayFrag;
static bool ready() {
    static bool made = false; if (made || scene::failed || !scene::setLayout || !scene::sets) return made && !scene::failed;
    VkDescriptorSetLayout two[2]{scene::setLayout, scene::setLayout}; VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)}; VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 2, two, 1, &push};
    if (!check(vkCreatePipelineLayout(device(), &l, nullptr, &layout), "pipeline layout")) return false;
    const auto vert = module(spv::mesh_vert, sizeof(spv::mesh_vert)); constexpr auto kHdr = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    // The first target, the material, has four channels until Magnesis is first out, and two from then on. Two are written.
    const auto deep = module(spv::gbuffer_frag, sizeof(spv::gbuffer_frag)); auto opaque = [&](VkFormat material) {return pipeline(vert, deep, {material, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM, kHdr}, VK_FORMAT_D32_SFLOAT, kNoMix, false, false, true);};
    solid = opaque(VK_FORMAT_R8G8B8A8_UNORM); solidTwo = opaque(VK_FORMAT_R8G8_UNORM);
    caster = pipeline(vert, module(spv::shadow_frag, sizeof(spv::shadow_frag)), {}, VK_FORMAT_D16_UNORM, kNoMix, false, true, true);
    const auto lit = module(spv::hdr_frag, sizeof(spv::hdr_frag)); blendCull = pipeline(vert, lit, {kHdr}, VK_FORMAT_D32_SFLOAT, kAlpha, true, false, true); blend = pipeline(vert, lit, {kHdr}, VK_FORMAT_D32_SFLOAT, kAlpha, false, false, true);
    overlayVert = module(spv::overlay_vert, sizeof(spv::overlay_vert)); overlayFrag = module(spv::overlay_frag, sizeof(spv::overlay_frag));
    return made = !scene::failed;
}

// ---- one piece of work in the runtime's command buffer --------------------------------------------------------------------
struct Row {VkPipeline pipeline; VkDescriptorSet set; VkBuffer buffer; VkDeviceSize at; uint32_t first, count; float anchor[4];};
struct Job {
    VkCommandBuffer cb; scene::World world; std::vector<scene::Upload> uploads;   // held until the card is done
    std::vector<VkRenderingAttachmentInfo> colours; VkRenderingAttachmentInfo depth{}; bool hasDepth = false, own = true;   // own: a pass of its own; else inside the one that is open
    VkExtent2D size{}; bool flip = true; Push push{}; VkDescriptorSet shade = VK_NULL_HANDLE; std::vector<Row> rows; bool window = false, two = false;   // two: the material target has two channels
   
};
static void barrier(VkCommandBuffer cb) {
    VkMemoryBarrier all{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &all, 0, nullptr, 0, nullptr);
}
static void record(void* what) {
    auto& j = *static_cast<Job*>(what); const auto cb = j.cb;
    if (!j.uploads.empty()) {
        std::vector<VkImageMemoryBarrier> fresh; for (auto& u : j.uploads) if (u.fresh) fresh.push_back({VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, u.image->image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}});
        barrier(cb); if (!fresh.empty()) vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, uint32_t(fresh.size()), fresh.data());
        std::vector<VkImage> written;
        for (auto& u : j.uploads) {
            if (u.to) {VkBufferCopy c{u.from->at, u.to->at, u.bytes}; vkCmdCopyBuffer(cb, u.from->of->buffer, u.to->of->buffer, 1, &c); continue;}
            if (!u.apart && std::find(written.begin(), written.end(), u.image->image) != written.end()) {barrier(cb); written.clear();}   // two writes to one image keep their order
            written.push_back(u.image->image); VkBufferImageCopy c{u.from->at, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {u.x, u.y, 0}, {u.w, u.h, 1}}; vkCmdCopyBufferToImage(cb, u.from->of->buffer, u.image->image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        }
        barrier(cb);
    }
    if (j.rows.empty()) return;
    if (j.own) {
        barrier(cb); VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO}; r.renderArea.extent = j.size; r.layerCount = 1; r.colorAttachmentCount = uint32_t(j.colours.size()); r.pColorAttachments = j.colours.data(); if (j.hasDepth) r.pDepthAttachment = &j.depth;
        vkCmdBeginRendering(cb, &r);
    }
    const float w = float(j.size.width), h = float(j.size.height); VkViewport v = j.flip ? VkViewport{0, h, w, -h, 0, 1} : VkViewport{0, 0, w, h, 0, 1}; VkRect2D s{{0, 0}, j.size}; vkCmdSetViewport(cb, 0, 1, &v); vkCmdSetScissor(cb, 0, 1, &s);
    constexpr auto kStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT; vkCmdPushConstants(cb, layout, kStages, 0, sizeof(Push), &j.push);
    if (j.shade) vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &j.shade, 0, nullptr);
    VkPipeline pipe = VK_NULL_HANDLE; VkDescriptorSet set = VK_NULL_HANDLE; VkBuffer buffer = VK_NULL_HANDLE; VkDeviceSize at = 0;
    for (auto& r : j.rows) {
        if (r.pipeline != pipe) vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe = r.pipeline);
        if (r.set != set) {set = r.set; vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);}
        if (r.buffer && (r.buffer != buffer || r.at != at)) {buffer = r.buffer; at = r.at; vkCmdBindVertexBuffers(cb, 0, 1, &buffer, &at);}
        if (r.buffer) vkCmdPushConstants(cb, layout, kStages, offsetof(Push, anchor), 16, r.anchor);
        vkCmdDraw(cb, r.count, 1, r.first, 0);
    }
    if (j.own) {vkCmdEndRendering(cb); barrier(cb);}
}
static void (*custom)(void (*)(void*), void*) = nullptr; static void (*forget)() = nullptr;
static std::deque<std::pair<uint64_t, std::unique_ptr<Job>>> jobs;   // the drawing thread's
static void send(std::unique_ptr<Job> job) {auto j = job.get(); jobs.push_back({scene::pending() + 2, std::move(job)}); custom(record, j); forget();}

// ---- what is in the picture ------------------------------------------------------------------------------------------------
struct View {float matrix[16]{}, right[3]{}, up[3]{}, eye[3]{}; bool third = false, body = false; float feet[3]{};};   // body: Steve stands at `feet`; seen in third person, else only his shadow. matrix: rows, world of the game to clip space (depth -1 to 1)
static float toGame(double v, int k) {return float((v - kOrigin[k]) * kScale + kAnchor[k]);}
struct Planes {
    float n[6][4];
    explicit Planes(const float* m) {for (int i = 0; i < 6; i++) {float l = 0; for (int k = 0; k < 4; k++) n[i][k] = m[12 + k] + (i & 1 ? -1 : 1) * m[i / 2 * 4 + k]; for (int k = 0; k < 3; k++) l += n[i][k] * n[i][k]; l = std::sqrt(l); if (l > 1e-9f) for (float& f : n[i]) f /= l;}}
    bool holds(const float* c, float radius, bool nearer = false) const {for (auto& q : n) if (!(nearer && &q == &n[4]) && q[0] * c[0] + q[1] * c[1] + q[2] * c[2] + q[3] < -radius) return false; return true;}
};
static scene::World frame;   // this frame's
static std::shared_ptr<const scene::Batches> posed; static float posedFeet[3]{};   // Steve in Link's place, in a scene of the game's
enum Which {kSolid, kCaster, kBlended};
static uint32_t gather(Job& j, const View& view, Which which) {
    const auto& w = j.world; if (!w.atlas || !w.textures) return 0;
    const Planes planes(j.push.matrix); constexpr float g = float(kScale), radius = 8 * 1.7320508f * g; const VkPipeline main = which == kSolid ? j.two ? solidTwo : solid : which == kCaster ? caster : blend; uint32_t total = 0;
    auto add = [&](VkPipeline pipe, VkDescriptorSet set, const scene::Mem& mem, uint32_t first, uint32_t count, const float* at) {if (count) {j.rows.push_back({pipe, set, mem->of->buffer, mem->at, first, count, {at[0], at[1], at[2], g}}); total += count;}};
    auto place = [&](const double* o, float* at) {for (int k = 0; k < 3; k++) at[k] = toGame(o[k], k);};
    if (w.sections) {
        static std::vector<std::pair<float, const scene::Section*>> seen; seen.clear();
        for (auto& s : *w.sections) {
            if (which == kBlended ? s.count == s.split : !s.split) continue;
            float c[3], away = 0; for (int k = 0; k < 3; k++) {c[k] = toGame(s.at[k] * 16. + 8, k); const float d = c[k] - view.eye[k]; away += d * d;}
            if (planes.holds(c, radius, which == kCaster)) seen.push_back({away, &s});
        }
        if (which == kBlended) std::sort(seen.begin(), seen.end(), [](auto& a, auto& b) {return a.first > b.first;});   // the farthest first
        else if (which == kSolid) std::sort(seen.begin(), seen.end(), [](auto& a, auto& b) {return a.first < b.first;});  // the nearest first: less is painted over
        for (auto& [away, s] : seen) {const double o[3]{s->at[0] * 16., s->at[1] * 16., s->at[2] * 16.}; float at[3]; place(o, at); if (which == kBlended) add(blendCull, w.atlas->set, s->mem, s->split, s->count - s->split, at); else add(main, w.atlas->set, s->mem, 0, s->split, at);}
    }
    auto batches = [&](const std::shared_ptr<const scene::Batches>& b, const float* at) {
        for (auto& one : b->list) {
            if (bool(one.flags & 1) != (which == kBlended)) continue;
            VkDescriptorSet set = w.atlas->set; if (one.texture) {auto t = w.textures->find(one.texture); if (t == w.textures->end()) continue; set = t->second->set;}
            add(main, set, b->mem, one.first, one.count, at);
        }
    };
    float at[3]; if (control::inScene) {if (posed) batches(posed, posedFeet);} else if (w.avatar && (view.third || (which == kCaster && view.body))) batches(w.avatar, view.feet);
    if (w.entities) {place(w.entities->origin, at); batches(w.entities, at);}
    if (w.small) {auto& b = w.small->is; place(b.origin, at); if (which == kBlended) add(main, w.atlas->set, w.small->mem, b.solid, b.cracks + b.outline, at); else add(main, w.atlas->set, w.small->mem, 0, b.solid, at);}
    return total;
}
static VkRenderingAttachmentInfo kept(VkRenderingAttachmentInfo a) {a.pNext = nullptr; a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE; a.resolveMode = VK_RESOLVE_MODE_NONE; a.resolveImageView = VK_NULL_HANDLE; return a;}

static struct {std::atomic<uint32_t> solid{0}, blended{0}, cast{0}, layers{0}; std::atomic<uint64_t> frames{0}, huds{0};} told;
// At the first pass of a frame: what Minecraft sent since the last one goes to the card.
static void open(VkCommandBuffer cb) {
    if (!custom || !ready()) return;
    scene::sweep(); const uint64_t done = scene::completed(); while (!jobs.empty() && jobs.front().first <= done) jobs.pop_front();
    auto j = std::make_unique<Job>(); j->cb = cb; scene::World old;
    {std::lock_guard g(scene::worldLock); old = std::exchange(frame, scene::world); j->uploads = std::exchange(scene::uploads, {}); scene::overlayWaits = false;}
    posed = control::inScene ? demo::pose(frame, posedFeet) : nullptr; j->world = std::move(old); if (!j->uploads.empty()) send(std::move(j)); else jobs.push_back({scene::pending() + 2, std::move(j)});   // the last frame's things wait there too
}
static std::unique_ptr<Job> job(VkCommandBuffer cb, VkExtent2D size, const float* matrix) {
    auto j = std::make_unique<Job>(); j->cb = cb; j->world = frame; j->size = size; std::copy_n(matrix, 16, j->push.matrix);
    j->push.params[0] = float(size.width); j->push.params[1] = float(size.height); j->push.params[2] = std::max(1.f, size.height / 1080.f * 1.25f); return j;
}
static void solids(VkCommandBuffer cb, VkExtent2D size, const View& view, const VkRenderingAttachmentInfo (&targets)[4], const VkRenderingAttachmentInfo& depth, bool two) {
    if (!ready()) return; auto j = job(cb, size, view.matrix); j->two = two; j->push.params[2] = kAlbedo; j->push.params[3] = kBlockLight;
    for (int k = 0; k < 3; k++) {j->push.extra[k] = view.right[k]; j->push.extra[4 + k] = view.up[k];} j->push.extra[3] = kMaterialClass; j->push.extra[7] = kNormalAlpha + 256 * std::round(kSkyFloor * 255);
    for (auto& t : targets) j->colours.push_back(kept(t)); j->depth = kept(depth); j->hasDepth = true;
    told.solid = gather(*j, view, kSolid); told.frames++; if (!j->rows.empty()) send(std::move(j));
}
// `matrix`: world of the game to the layer's own picture, all three from 0 to 1.
static void casters(VkCommandBuffer cb, VkExtent2D size, const View& view, const float* m, const VkRenderingAttachmentInfo& depth, uint32_t layer) {
    if (!ready()) return; float clip[16]; for (int r = 0; r < 4; r++) for (int k = 0; k < 4; k++) clip[r * 4 + k] = r < 3 ? 2 * m[r * 4 + k] - m[12 + k] : m[12 + k];
    auto j = job(cb, size, clip); j->flip = false; j->depth = kept(depth); j->hasDepth = true;
    if (!layer) {told.cast = 0; told.layers = 0;} told.cast += gather(*j, view, kCaster); told.layers++; if (!j->rows.empty()) send(std::move(j));
}
static void blended(VkCommandBuffer cb, VkExtent2D size, const View& view, const float* sun, const float* sunColour, VkDescriptorSet shade, const VkRenderingAttachmentInfo& colour, const VkRenderingAttachmentInfo& depth) {
    if (!ready() || !shade) return; auto j = job(cb, size, view.matrix); j->shade = shade; j->colours.push_back(kept(colour)); j->depth = kept(depth); j->hasDepth = true;
    for (int k = 0; k < 3; k++) {j->push.extra[k] = sun[k]; j->push.extra[4 + k] = sunColour[k] * kAlbedo;} j->push.extra[3] = kAmbient; j->push.extra[7] = kBlockLight;
    told.blended = gather(*j, view, kBlended); if (!j->rows.empty()) send(std::move(j));
}
// Inside the runtime's own pass into the window, after it put the game's picture there.
static void window(VkCommandBuffer cb) {
    if (!custom || !ready() || control::mode == control::kOff || control::inScene) return;
    static auto g = control::runtime<uint8_t*>("g_vk"); const auto format = *reinterpret_cast<VkFormat*>(g + 0x3c8); const auto size = *reinterpret_cast<VkExtent2D*>(g + 0x3cc);
    if (!frame.overlay || !size.width || !size.height) return;
    if (format != hudFormat) {
        const VkBool32 linear = format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB; const VkSpecializationMapEntry e{0, 0, 4}; const VkSpecializationInfo c{1, &e, 4, &linear};
        if (hud) scene::whenDone([old = hud] {vkDestroyPipeline(device(), old, nullptr);});
        hud = pipeline(overlayVert, overlayFrag, {format}, VK_FORMAT_UNDEFINED, kPremultiplied, false, false, false, &c); hudFormat = format; note("{\"event\":\"window\",\"format\":%d,\"size\":[%u,%u]}", format, size.width, size.height);
    }
    if (!hud) return; const float none[16]{}; auto j = job(cb, size, none); j->own = false; j->flip = false; j->rows.push_back({hud, frame.overlay->set, VK_NULL_HANDLE, 0, 0, 3, {}}); send(std::move(j)); told.huds++;
}
}
