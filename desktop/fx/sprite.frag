#version 440
// qsb --qt6 -o sprite.frag.qsb sprite.frag   (Qt 6.8.3)
layout(location=0) in vec3 spot;
layout(location=1) in vec4 colour;
layout(location=0) out vec4 result;
layout(std140,binding=0) uniform buf {mat4 matrix;float opacity;};
layout(binding=1) uniform sampler2D pieces;
layout(binding=2) uniform sampler2D stains;
// Both pictures belong to one material, so that everything goes out as one batch.
void main(){
    result=mix(texture(pieces,spot.xy,-.4),texture(stains,spot.xy,-.4),spot.z)*colour;
}
