// Geometry for what Minecraft names in its table of world entities (arrows, dropped items, block cracks, the outline of
// the block looked at): made here from the table, as in SkyCraft's WorldRender.cpp (MIT).
#pragma once
namespace things {
namespace p = botwcraft::proto;
// Vertex flags: the protocol has 1 cutout, 2 translucent, bits 4-6 the normal; the others are this renderer's own.
constexpr uint32_t kCutout=1,kTranslucent=2,kUntextured=4,kNoMip=8,kNormalFromFaces=7u<<4,kLine=1u<<8,kLineFlip=1u<<9;
constexpr uint32_t kFullSky=15u<<8;
static std::vector<p::RenVertex> rows;
static void quad(const float q[4][3],const float uv[4],uint32_t color=0xFFFFFFFFu,uint32_t flags=kCutout){
    const float t[4][2]={{uv[0],uv[1]},{uv[2],uv[1]},{uv[2],uv[3]},{uv[0],uv[3]}};
    for(int k:{0,1,2,0,2,3})rows.push_back({q[k][0],q[k][1],q[k][2],t[k][0],t[k][1],color,kFullSky,flags});
}
// A brightness times a tint, as a vertex colour.
static uint32_t shade(float s,uint32_t tint=0){
    float r=s,g=s,b=s;if(tint){r*=float(tint&255)/255;g*=float((tint>>8)&255)/255;b*=float((tint>>16)&255)/255;}
    return 0xFF000000u|(uint32_t(b*255)<<16)|(uint32_t(g*255)<<8)|uint32_t(r*255);
}
// An axis-aligned box turned `yaw` about its vertical centre line: sides, top, bottom.
static void box(const float lo[3],const float size[3],float yaw,const float* side,const float* top,const float* bottom,uint32_t topTint,uint32_t flags,bool shaded){
    const float cx=lo[0]+size[0]*.5f,cz=lo[2]+size[2]*.5f,c=std::cos(yaw),s=std::sin(yaw);
    auto corner=[&](int i,float out[3]){const float lx=((i&1)?.5f:-.5f)*size[0],lz=((i&4)?.5f:-.5f)*size[2];out[0]=cx+lx*c-lz*s;out[1]=lo[1]+((i&2)?size[1]:0);out[2]=cz+lx*s+lz*c;};
    // corner bits: 1 = +x, 2 = +y, 4 = +z; each face TL, TR, BR, BL seen from outside
    static constexpr int faces[6][4]={{6,7,5,4},{3,2,0,1},{7,3,1,5},{2,6,4,0},{2,3,7,6},{4,5,1,0}};
    for(int f=0;f<6;f++){float q[4][3];for(int k=0;k<4;k++)corner(faces[f][k],q[k]);
        quad(q,f==4?top:f==5?bottom:side,shaded?shade(1,f==4?topTint:0):0xFFFFFFFFu,flags|kNormalFromFaces);}
}
// Minecraft's arrow model is 0.9 blocks long with fins 0.22 wide. SkyCraft
// shrinks it to 0.55 next to Skyrim's people; here Steve is the measure, so
// it keeps Minecraft's size.
constexpr float kArrowScale=1;
// Minecraft's arrow (or a trident) at a position, flying along d (unit length).
static void arrow(float px,float py,float pz,const float d[3],const float* uvSide,const float* uvBack,bool trident){
    float s[3]={d[2],0,-d[0]},sl=std::sqrt(s[0]*s[0]+s[2]*s[2]);if(sl<1e-3f){s[0]=1;s[2]=0;sl=1;}s[0]/=sl;s[2]/=sl;
    const float u[3]={s[1]*d[2]-s[2]*d[1],s[2]*d[0]-s[0]*d[2],s[0]*d[1]-s[1]*d[0]};constexpr float r=.70710678f;
    const float fins[2][3]={{(u[0]+s[0])*r,(u[1]+s[1])*r,(u[2]+s[2])*r},{(u[0]-s[0])*r,(u[1]-s[1])*r,(u[2]-s[2])*r}};
    auto at=[&](float along,const float* a,float sa,const float* b,float sb,float out[3]){for(int k=0;k<3;k++)out[k]=(k==0?px:k==1?py:pz)+d[k]*along+a[k]*sa+(b?b[k]*sb:0);};
    if(!trident){
        // ArrowModel (1/16 block units, scaled 0.9): two fins 16 long and 4 wide from -12 to +4, a 4x4 back plate at -11.
        constexpr float k=.9f/16*kArrowScale;
        for(const auto& f:fins){float q[4][3];at(-12*k,f,-2*k,nullptr,0,q[0]);at(4*k,f,-2*k,nullptr,0,q[1]);at(4*k,f,2*k,nullptr,0,q[2]);at(-12*k,f,2*k,nullptr,0,q[3]);quad(q,uvSide,0xFFFFFFFFu,kCutout|kNoMip);}
        float q[4][3];at(-11*k,fins[0],-2*k,fins[1],-2*k,q[0]);at(-11*k,fins[0],2*k,fins[1],-2*k,q[1]);at(-11*k,fins[0],2*k,fins[1],2*k,q[2]);at(-11*k,fins[0],-2*k,fins[1],2*k,q[3]);quad(q,uvBack,0xFFFFFFFFu,kCutout|kNoMip);
    }else{
        // Tridents: the item icon, whose diagonal runs handle (bottom-left) to tip (top-right).
        constexpr float h=.9f;
        for(const auto& f:fins){float q[4][3];at(0,f,h,nullptr,0,q[0]);at(h,f,0,nullptr,0,q[1]);at(0,f,-h,nullptr,0,q[2]);at(-h,f,0,nullptr,0,q[3]);quad(q,uvSide,0xFFFFFFFFu,kCutout|kNoMip);}
    }
}
// One edge of the outline as a screen-space quad: each row carries its own end
// and the vector to the other end (u, v and the light word hold x, y and z);
// mesh.vert widens it by a fixed number of pixels.
static void line(const float a[3],const float b[3],uint32_t color){
    auto row=[&](const float from[3],const float to[3],bool flip){
        p::RenVertex v{from[0],from[1],from[2],to[0]-from[0],to[1]-from[1],color,0,kUntextured|kTranslucent|kLine|(flip?kLineFlip:0)};
        float dz=to[2]-from[2];memcpy(&v.light,&dz,4);rows.push_back(v);
    };
    // Seen from a to b: left is "not flipped" at a and flipped at b.
    row(a,b,false);row(a,b,true);row(b,a,false);row(a,b,false);row(b,a,false);row(b,a,true);
}
// Rows relative to `origin`, in three groups: solid things, cracks (blended), the outline (lines).
struct Built {double origin[3]{}; uint32_t solid = 0, cracks = 0, outline = 0;};
static bool build(const p::WorldEntities& table, Built& out) {
    constexpr float kPi = 3.14159265f; std::vector<p::RenVertex> cracks; rows.clear(); out = {};
    bool any = table.hasSelection; double first[3]{}; if (any) for (int k = 0; k < 3; k++) first[k] = table.selMin[k];
    for (uint32_t i = 0; i < table.count && !any; i++) if (table.entities[i].kind != p::kWeShadow) {any = true; first[0] = table.entities[i].x; first[1] = table.entities[i].y; first[2] = table.entities[i].z;}
    if (!any) return false;
    for (int k = 0; k < 3; k++) out.origin[k] = std::floor(first[k]);
    for (uint32_t i = 0; i < table.count; i++) {
        const auto& e = table.entities[i]; const float px = float(e.x - out.origin[0]), py = float(e.y - out.origin[1]), pz = float(e.z - out.origin[2]);
        if (e.kind == p::kWeBlock) {   // a dropped block: a small cube turning about its centre
            const float s = e.scale, lo[3] = {px - s * .5f, py - s * .5f, pz - s * .5f}, size[3] = {s, s, s};
            box(lo, size, e.yaw * kPi / 180, e.uv[0], e.uv[1], e.uv[2], e.tint, kCutout | kNoMip, true);
        } else if (e.kind == p::kWeCrack) {
            const float lo[3] = {px, py, pz}; const auto before = rows.size(); box(lo, e.ext, 0, e.uv[0], e.uv[0], e.uv[0], 0, kTranslucent | kNoMip, false);
            cracks.insert(cracks.end(), rows.begin() + ptrdiff_t(before), rows.end()); rows.resize(before);
        } else if (e.kind == p::kWeArrow || e.kind == p::kWeTrident) {   // they face (sin yaw, sin pitch, cos yaw)
            const float yaw = e.yaw * kPi / 180, pitch = e.pitch * kPi / 180, d[3] = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
            arrow(px, py, pz, d, e.uv[0], e.uv[1], e.kind == p::kWeTrident);
        } else if (e.kind == p::kWeItem) {   // a flat picture turning about the vertical
            const float spin = e.yaw * kPi / 180, half = e.scale * .5f, rx = std::cos(spin) * half, rz = std::sin(spin) * half;
            const float q[4][3] = {{px - rx, py + half, pz - rz}, {px + rx, py + half, pz + rz}, {px + rx, py - half, pz + rz}, {px - rx, py - half, pz - rz}};
            quad(q, e.uv[0], 0xFFFFFFFFu, kCutout | kNoMip);
        }
    }
    out.solid = uint32_t(rows.size()); out.cracks = uint32_t(cracks.size()); rows.insert(rows.end(), cracks.begin(), cracks.end());
    if (table.hasSelection) {
        constexpr float g = .002f; float lo[3], hi[3]; for (int k = 0; k < 3; k++) {lo[k] = float(table.selMin[k] - out.origin[k]) - g; hi[k] = float(table.selMax[k] - out.origin[k]) + g;}
        auto corner = [&](int i, float c[3]) {c[0] = (i & 1) ? hi[0] : lo[0]; c[1] = (i & 2) ? hi[1] : lo[1]; c[2] = (i & 4) ? hi[2] : lo[2];};
        static constexpr int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto& edge : edges) {float a[3], b[3]; corner(edge[0], a); corner(edge[1], b); line(a, b, 0x66000000u);}   // black, 40 %: Minecraft's own outline
    }
    out.outline = uint32_t(rows.size()) - out.solid - out.cracks; return true;
}
}
