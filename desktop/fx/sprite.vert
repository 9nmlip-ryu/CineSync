#version 440
// qsb --qt6 -b -o sprite.vert.qsb sprite.vert   (Qt 6.8.3; -b lets the scene graph batch)
layout(location=0) in vec2 pos;
layout(location=1) in vec3 cell;
layout(location=2) in vec4 tint;
layout(location=0) out vec3 spot;
layout(location=1) out vec4 colour;
layout(std140,binding=0) uniform buf {mat4 matrix;float opacity;};
void main(){
    spot=cell;
    colour=tint*opacity;
    gl_Position=matrix*vec4(pos,0,1);
}
