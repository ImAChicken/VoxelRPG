#pragma once
#include <glad/glad.h>
#include "../world/DayClock.h"
#include "SkyState.h"
#include "SkyBox.h"
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>

// ══════════════════════════════════════════════════════════
// Sky — time of day, sun and moon, the sky dome, fog colour
// ══════════════════════════════════════════════════════════
// One clock drives everything that changes with the hour:
//
//   sun / moon   direction and the colour of their light. The
//                baked light layer stores how much sky a spot
//                sees; shaders multiply that by skyLight, so
//                noon, dusk and a blue moonlit night are only a
//                change of colour, never a rebake
//   sky          a gradient dome, horizon to zenith, with the
//                sun, its glow, the moon and stars
//   fog          the horizon colour in the direction you look
//                (warmer toward a low sun), so haze matches the
//                sky behind it. Kept thin: distance stays clear
//
// time: 0 midnight · 0.25 sunrise · 0.5 noon · 0.75 sunset

// The sky dome: one full-screen triangle drawn behind everything
// The painted sky as the water reflects it (shaders/chunk.frag): the
// panoramas and how much / how far turned each is this frame, set by
// SkyRenderer::draw (off with Settings > Sky: Gradient)
struct SkyReflection {
    GLuint tex[3] = { 0, 0, 0 };
    glm::vec3 w{ 0.0f }, turn{ 0.0f };
    bool on = false;
};
inline SkyReflection gSkyRefl;

class SkyRenderer {
public:
    bool init() {
        const char* vs = R"(#version 460 core
const vec2 P[3] = vec2[3](vec2(-1,-1), vec2(3,-1), vec2(-1,3));
out vec2 vNdc;
void main() { vNdc = P[gl_VertexID]; gl_Position = vec4(P[gl_VertexID], 0.9999, 1.0); })";
        const char* fs = R"(#version 460 core
in vec2 vNdc;
uniform mat4 uInvViewProj;
uniform vec3 uZenith, uHorizon, uSunGlow, uSunDir, uMoonDir;
uniform float uNight;
// painted skies (render/SkyBox.h): night, morning, day, how much of each,
// and how far each is turned (its sun, or moon, where ours is)
uniform int uPainted;
// the corruption (world/Corruption.h): how red the sky is; the ring's wall of mist, seen against the sky (shaders/corrupt.glsl)
uniform float uRed;
uniform vec3 uMoonCloud, uMoonGlow, uMoonLight, uMoonDark, uMoonRim;   // the encounter's moon (SkyState.h MoonPaint)
uniform vec3 uCamPos;
uniform vec4 uCorruptA, uCorruptB;
uniform sampler2D uPano0, uPano1, uPano2;
uniform vec3 uPanoW, uPanoTurn;
out vec4 outColor;
vec3 pano(sampler2D t, vec3 d, float turn) {
    float c = cos(turn), s = sin(turn);
    vec3 r = vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);      // turned back by 'turn' round the up axis
    float u = atan(r.z, r.x) / 6.2831853 + 0.5;
    float v = acos(clamp(r.y, -1.0, 1.0)) / 3.14159265;
    return textureLod(t, vec2(u, v), 0.0).rgb;
}
float hash(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
void main() {
    vec4 w = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 d = normalize(w.xyz / w.w - (uInvViewProj * vec4(vNdc, -1.0, 1.0)).xyz / (uInvViewProj * vec4(vNdc, -1.0, 1.0)).w);
    float up = clamp(d.y, -1.0, 1.0);
    vec3 col = mix(uHorizon, uZenith, pow(max(up, 0.0), 0.55));
    if (up < 0.0) col = mix(uHorizon, uHorizon * 0.7, min(1.0, -up * 3.0));     // below the horizon (ocean edge)
    if (uPainted == 1) {
        col = vec3(0.0);
        if (uPanoW.x > 0.001) col += uPanoW.x * pano(uPano0, d, uPanoTurn.x);
        if (uPanoW.y > 0.001) col += uPanoW.y * pano(uPano1, d, uPanoTurn.y);
        if (uPanoW.z > 0.001) col += uPanoW.z * pano(uPano2, d, uPanoTurn.z);
    }
    float s = max(dot(d, uSunDir), 0.0);
    col += uSunGlow * (pow(s, 8.0) * 0.35 + pow(s, 64.0) * 0.4) * (1.0 - uNight * 0.85);
    if (s > 0.9994) col = mix(col, vec3(1.0, 0.97, 0.88), 1.0 - uNight);          // sun disc
    float m = dot(d, uMoonDir);
    if (m > 0.9990) col = mix(col, vec3(0.82, 0.86, 0.95), uNight);               // moon disc
    col += vec3(0.25, 0.3, 0.45) * pow(max(m, 0.0), 32.0) * 0.15 * uNight;          // moon glow
    if (uPainted == 0 && uNight > 0.01 && up > 0.02) {                             // stars (the painted night has its own)
        vec3 g = floor(d * 380.0);
        float h = hash(g);
        if (h > 0.9965) col += vec3(0.75 + 0.25 * hash(g + 3.1)) * uNight * (h - 0.9965) / 0.0035 * smoothstep(0.02, 0.2, up);
    }
    if (uRed > 0.001) {
        // The pole replaces both celestial discs. Preserve painted sky detail
        // outside the moon and anchor its mottling to the direction of the ray.
        float radius = length(d - uMoonDir);
        float cloud = uPainted == 1 ? dot(col, vec3(0.3, 0.5, 0.2)) : 0.0;
        vec3 sky = mix(uHorizon, uZenith, smoothstep(0.0, 0.68, max(up, 0.0)));
        sky += uMoonCloud * cloud;
        sky += uMoonGlow * exp(-7.0 * radius);
        vec2 uv = vec2(dot(d, normalize(cross(vec3(0,1,0), uMoonDir))), d.y - uMoonDir.y) / 0.145;
        float veins = sin(uv.x * 8.0 + sin(uv.y * 11.0)) + cos(uv.y * 7.0 - uv.x * 3.0);
        float grain = hash(floor(d * 210.0));
        float maria = smoothstep(0.6, 1.1, veins + grain * 0.42);
        vec3 disc = mix(uMoonLight, uMoonDark, maria * 0.65);
        disc += uMoonRim * smoothstep(0.121, 0.145, radius);
        col = mix(sky, disc, 1.0 - smoothstep(0.143, 0.146, radius));
    }
    if (uCorruptB.w > 0.001) {                                                     // the mist wall, against the sky (corrupt.glsl corruptVeilAmount, the ray out to 4000)
        vec3 D = d * 4000.0;
        vec2 oc = uCamPos.xz - uCorruptA.xy;
        float a = dot(D.xz, D.xz), b = dot(D.xz, oc);
        float ro = uCorruptB.x + 48.0, ri = uCorruptB.x;
        float d0 = b * b - a * (dot(oc, oc) - ro * ro), d1 = b * b - a * (dot(oc, oc) - ri * ri);
        if (a > 1e-6 && d0 > 0.0) {
            float s0 = sqrt(d0);
            vec2 o = vec2(max((-b - s0) / a, 0.0), min((-b + s0) / a, 1.0));
            vec2 i = vec2(1.0, 0.0);
            if (d1 > 0.0) { float s1 = sqrt(d1); i = vec2(max((-b - s1) / a, 0.0), min((-b + s1) / a, 1.0)); }
            float t = (o.y - o.x) - max(i.y - i.x, 0.0);
            float enter = (i.y > i.x && i.x <= 0.0) ? i.y : o.x;
            float low = min(uCamPos.y + D.y * enter, uCamPos.y + D.y * o.y);
            float h = 1.0 - smoothstep(uCorruptB.y - 40.0, uCorruptB.y, low);
            if (t > 0.0 && h > 0.0)
                col = mix(col, mix(vec3(0.50, 0.15, 0.14), vec3(0.15, 0.035, 0.045), uNight), (1.0 - exp(-t * 4000.0 * 0.2)) * h * uCorruptB.w);
        }
    }
    outColor = vec4(col, 1.0);
})";
        prog = link(vs, fs);
        glGenVertexArrays(1, &vao);
        return prog != 0;
    }
    void draw(const glm::mat4& viewProj, const SkyState& s, bool localWorld = true) {
        if (!prog) return;
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        glUseProgram(prog);
        glm::mat4 inv = glm::inverse(viewProj);
        glUniformMatrix4fv(glGetUniformLocation(prog, "uInvViewProj"), 1, GL_FALSE, glm::value_ptr(inv));
        auto v3 = [&](const char* n, glm::vec3 v) { glUniform3f(glGetUniformLocation(prog, n), v.x, v.y, v.z); };
        v3("uZenith", s.zenith); v3("uHorizon", s.horizon); v3("uSunGlow", s.sunGlow);
        v3("uSunDir", s.sunDir); v3("uMoonDir", s.moonDir);
        glUniform1f(glGetUniformLocation(prog, "uNight"), s.night);
        glUniform1f(glGetUniformLocation(prog, "uRed"), localWorld ? red : 0.0f);
        v3("uMoonCloud", moon.cloud); v3("uMoonGlow", moon.glow); v3("uMoonLight", moon.light); v3("uMoonDark", moon.dark); v3("uMoonRim", moon.rim);
        glUniform3f(glGetUniformLocation(prog, "uCamPos"), camPos.x, camPos.y, camPos.z);
        glUniform4f(glGetUniformLocation(prog, "uCorruptA"), corruptA.x, corruptA.y, corruptA.z, corruptA.w);
        glUniform4f(glGetUniformLocation(prog, "uCorruptB"), corruptB.x, corruptB.y, corruptB.z, localWorld ? corruptB.w : 0.0f);
        // painted skies (Settings > Sky: Painted)
        int painted = 0;
        gSkyRefl.on = false;
        if (style == 1) {
            panos.ensure();
            if (panos.ready()) {
                painted = 1;
                const glm::vec3 w = skybox::weights(s.sunDir);
                const float sunAz = std::atan2(s.sunDir.z, s.sunDir.x), moonAz = std::atan2(s.moonDir.z, s.moonDir.x);
                const skybox::Pano* P[3] = { &panos.night, &panos.morning, &panos.day };
                for (int k = 0; k < 3; k++) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_2D, P[k]->tex); }
                glActiveTexture(GL_TEXTURE0);
                glUniform1i(glGetUniformLocation(prog, "uPano0"), 0);
                glUniform1i(glGetUniformLocation(prog, "uPano1"), 1);
                glUniform1i(glGetUniformLocation(prog, "uPano2"), 2);
                glUniform3f(glGetUniformLocation(prog, "uPanoW"), w.x, w.y, w.z);
                glUniform3f(glGetUniformLocation(prog, "uPanoTurn"), moonAz - panos.night.yaw, sunAz - panos.morning.yaw, sunAz - panos.day.yaw);
                gSkyRefl.on = true;
                for (int k = 0; k < 3; k++) gSkyRefl.tex[k] = P[k]->tex;
                gSkyRefl.w = w;
                gSkyRefl.turn = glm::vec3(moonAz - panos.night.yaw, sunAz - panos.morning.yaw, sunAz - panos.day.yaw);
            }
        }
        glUniform1i(glGetUniformLocation(prog, "uPainted"), painted);
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
    }
    // Settings > Sky: 0 the gradient, 1 painted (render/SkyBox.h); main sets it each frame
    int style = 1;
    // the corruption (world/Corruption.h): how red, the eye, the veil (main sets them each frame)
    float red = 0.0f;
    MoonPaint moon;                  // its colours (red, or another encounter's: render/EncounterSky.h)
    glm::vec3 camPos{ 0.0f };
    glm::vec4 corruptA{ 0.0f }, corruptB{ 0.0f };
    // With painted skies, the haze's colours from them (so the far land fades
    // into the painting); call after SkyState::at, before anything uses it
    void tint(SkyState& s) {
        if (style != 1) return;
        panos.ensure();
        if (!panos.ready()) return;
        const glm::vec3 w = skybox::weights(s.sunDir);
        const glm::vec3 hz = panos.night.horizon * w.x + panos.morning.horizon * w.y + panos.day.horizon * w.z;
        const glm::vec3 zn = panos.night.zenith * w.x + panos.morning.zenith * w.y + panos.day.zenith * w.z;
        s.horizon = SkyState::mix3(s.horizon, hz, 0.85f);
        s.zenith = SkyState::mix3(s.zenith, zn, 0.85f);
    }
    void cleanup() {
        panos.cleanup();
        if (prog) glDeleteProgram(prog);
        if (vao) glDeleteVertexArrays(1, &vao);
        prog = vao = 0;
    }
private:
    GLuint prog = 0, vao = 0;
    skybox::Set panos;
    static GLuint compile(GLenum t, const char* src) {
        GLuint s = glCreateShader(t);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[1024]; glGetShaderInfoLog(s, 1024, nullptr, log); std::cerr << "Sky shader: " << log << "\n"; return 0; }
        return s;
    }
    static GLuint link(const char* vs, const char* fs) {
        GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) return 0;
        GLuint p = glCreateProgram();
        glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
        glDeleteShader(v); glDeleteShader(f);
        return p;
    }
};

namespace terrainlight { class Map; }
// Lighting values shared by every shader this frame
struct FrameLight {
    const terrainlight::Map* terrain = nullptr;   // the land's sun and shade (render/TerrainLight.h), or none
    SkyState sky;
    float fogDensity = 0.0f;       // the thin, clear haze
    float seamStart  = 0.0f;       // voxels: where the haze at the voxel / far-terrain border begins
    float seamEnd    = 0.0f;       //         … and reaches its full strength
    float seamHaze   = 0.0f;       // how much haze from there on (0..1)
    // the corruption (world/Corruption.h; shaders/corrupt.glsl): the pole's x, z, how red, the mode (0 none,
    // 1 spreading, 2 the veil, 3 a pocket world); the mist wall's radius, top, density and how much of it
    glm::vec4 corruptA{ 0.0f }, corruptB{ 0.0f };
};
inline FrameLight gFrameLight;
