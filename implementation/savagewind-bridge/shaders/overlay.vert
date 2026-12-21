#version 450
// Minecraft's own picture (hand, HUD, screens) over the whole window; its rows come bottom-up.
layout(location=0) out vec2 uv;
void main(){
    vec2 at=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);uv=vec2(at.x,1-at.y);
    gl_Position=vec4(at*2-1,0,1);
}
