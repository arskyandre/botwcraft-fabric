#version 450
layout(binding=0) uniform sampler2D overlay;
layout(constant_id=0) const bool kLinear=false;   // the window's format encodes to sRGB by itself
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outputColor;
vec3 toLinear(vec3 c){return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),c));}
void main(){   // the colour is premultiplied by its alpha
    vec4 t=texture(overlay,uv);if(!kLinear){outputColor=t;return;}
    vec3 colour=t.a>0.0?clamp(t.rgb/t.a,0.0,1.0):vec3(0);
    outputColor=vec4(toLinear(colour)*t.a,t.a);
}
