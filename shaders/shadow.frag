#version 460 core
// The sun's shadow maps, solid cubes only (render/Shadows.h; OpenGLRenderer
// drawShadow, part Solid): depth only. With no discard anywhere in it the
// GPU can test depth before running it (chunk.frag throws away cut-out
// pixels, which turns that early test off for everything drawn with it)
layout(location = 0) out vec4 outColor;
void main() { outColor = vec4(0.0); }
