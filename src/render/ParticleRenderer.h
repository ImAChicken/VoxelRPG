#pragma once
#include <functional>
// Draws render/Particles.h: every particle is one instance of a quad,
// built in the vertex shader (a square facing the camera, or a streak
// along its velocity for a spark). Two draws a frame: the laid-over
// ones (puffs, dust, splats), then the glowing ones added on top.
// Depth-tested against the world, never written (so they don't cut
// holes in each other), and fogged like the world.

#include "render/Particles.h"
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <vector>

class ParticleRenderer {
public:
    bool init() {
        const char* vs = R"(#version 460 core
layout(location=0) in vec4 iPos;      // xyz, size
layout(location=1) in vec4 iVel;      // xyz velocity, stretch (s) — 0: a square
layout(location=2) in vec4 iColor;
uniform mat4 uViewProj;
uniform vec3 uCam;
out vec4 vColor;
out vec2 vUV;
out float vDist;
void main() {
    vec2 c = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0);
    vec3 toCam = normalize(uCam - iPos.xyz);
    vec3 p;
    float len = length(iVel.xyz) * iVel.w;
    if(iVel.w<=-3.0) {
        vec3 axis=iVel.xyz;
        vec3 up=vec3(0,1,0);
        bool tail=iVel.w==-4.0;
        float along=tail?(-0.96+0.30*c.x):c.x*0.74;
        float width=tail?0.2-0.14*c.x:0.28;
        p=iPos.xyz+iPos.w*(axis*along+up*c.y*width);
    } else if(iVel.w<0.0) {
        vec3 forward=normalize(vec3(-iVel.z,0,iVel.x))*(iVel.w==-1.0?-1.0:1.0);
        float span=c.x*0.5+0.5;
        bool gull=iPos.w>1.0;
        float chord=gull?mix(0.28,0.045,span):mix(0.15,0.61,span);
        if(!gull && c.y<0.) span*=0.72;
        p=iPos.xyz+iPos.w*(span*normalize(iVel.xyz)+forward*(c.y*chord-(gull?0.21:0.0)*span));
    } else if (iVel.w > 0.0 && len > 1e-3) {
        // a streak: long along its motion, thin across, turned to face you
        vec3 along = normalize(iVel.xyz);
        vec3 across = normalize(cross(along, toCam));
        p = iPos.xyz + along * (c.y * max(len, iPos.w) * 0.5) + across * (c.x * iPos.w * 0.5);
    } else {
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toCam));
        if (abs(dot(toCam, vec3(0.0, 1.0, 0.0))) > 0.99) right = vec3(1.0, 0.0, 0.0);
        vec3 up = cross(toCam, right);
        p = iPos.xyz + (right * c.x + up * c.y) * (iPos.w * 0.5);
    }
    vColor = iColor;
    vUV = c;
    vDist = length(uCam - p);
    gl_Position = uViewProj * vec4(p, 1.0);
}
)";
        const char* fs = R"(#version 460 core
in vec4 vColor;
in vec2 vUV;
in float vDist;
uniform int uAdditive;
uniform vec3 uFogColor;
uniform float uFogDensity;
out vec4 outColor;
void main() {
    // chunky: a square with its corners softened a little, matching the voxels
    float edge = max(abs(vUV.x), abs(vUV.y));
    float a = vColor.a * (1.0 - smoothstep(0.8, 1.0, edge));
    float fog = exp(-vDist * uFogDensity);       // how much shows through (as the props fog)
    if (uAdditive != 0) outColor = vec4(vColor.rgb * a * fog, 1.0);
    else outColor = vec4(mix(uFogColor, vColor.rgb, fog), a);
    if (a <= 0.003) discard;
}
)";
        GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) return false;
        program = glCreateProgram();
        glAttachShader(program, v); glAttachShader(program, f);
        glLinkProgram(program);
        glDeleteShader(v); glDeleteShader(f);
        GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) { char log[512]; glGetProgramInfoLog(program, 512, nullptr, log); std::cerr << "particles: " << log << "\n"; return false; }
        uViewProj = glGetUniformLocation(program, "uViewProj");
        uCam = glGetUniformLocation(program, "uCam");
        uAdditive = glGetUniformLocation(program, "uAdditive");
        uFogColor = glGetUniformLocation(program, "uFogColor");
        uFogDensity = glGetUniformLocation(program, "uFogDensity");

        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        for (int i = 0; i < 3; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(sizeof(glm::vec4) * i));
            glVertexAttribDivisor(i, 1);
        }
        glBindVertexArray(0);
        return true;
    }

    void draw(const fx::Particles& ps, const glm::mat4& viewProj, glm::vec3 cam, glm::vec3 fogColor, float fogDensity, bool coastal=false, float time=0, float daylight=1, const std::function<bool(glm::vec3)>& water={}) {
        if (!program || (ps.count() == 0 && !coastal)) return;
        solid.clear(); glow.clear();
        // One instance per articulated wing. No extra draw call or simulation entity.
        if(coastal && daylight>0.01f) {
            if(water) for(int school=0;school<12;school++) {
                glm::vec3 home(1850.f+school*34.f,155.f,2200.f+12.f*(school%3));
                if(glm::length(home-cam)>95.f) continue;
                for(int j=0;j<7;j++) {
                    float a=time*.47f+school+.23f*j;
                    float radius=5.f+j%3*1.6f;
                    glm::vec3 pos=home+glm::vec3(radius*std::cos(a),.8f*std::sin(3*a+j),radius*std::sin(a));
                    glm::vec3 dir(-std::sin(a),0,std::cos(a));
                    if(!water(pos)||!water(pos-dir)||!water(pos+dir)) continue;
                    float alpha=daylight*(1.f-glm::smoothstep(50.f,82.f,glm::length(pos-cam)));
                    if(alpha<=0) continue;
                    auto tint=school%2?glm::vec3(1,.64,.10):glm::vec3(.13,.78,.86);
                    solid.push_back({glm::vec4(pos,.82f),glm::vec4(dir,-3.f),glm::vec4(tint,alpha)});
                    float flick=.29f*std::sin(time*11+j);
                    solid.push_back({glm::vec4(pos,.82f),glm::vec4(-std::sin(a+flick),0,std::cos(a+flick),-4.f),glm::vec4(tint*.7f,alpha)});
                }
            }
            auto wingPair=[&](glm::vec3 center,float yaw,float lift,float size,glm::vec3 pigment,float range) {
                float fade=std::clamp((range-glm::length(center-cam))/(range*0.24f),0.f,1.f);
                if(fade<=0) return;
                for(float side:{-1.f,1.f}) {
                    glm::vec3 wing(side*std::cos(yaw),lift,side*std::sin(yaw));
                    solid.push_back({glm::vec4(center,size),glm::vec4(wing,side<0?-1.f:-2.f),
                                     glm::vec4(pigment,fade*daylight)});
                }
            };
            for(int i=0;i<9;i++) {
                float a=time*(0.098f+i*0.002f)+float(i%3)*0.13f+float(i/3)*2.1f;
                float radius=66.f+float(i%3)*9;
                glm::vec3 p(2048.f+radius*std::cos(a)+(i/3-1)*104,
                            213.f+6*std::sin(a*3)+i*1.6f,2172.f+radius*std::sin(a));
                wingPair(p,a,0.12f+0.48f*std::sin(6*time+i)*std::max(0.f,std::sin(time+i)),2.5f,
                         glm::vec3(0.94f,0.94f,0.87f),290.f);
            }
            for(int i=0;i<18;i++){
                float a=time*(0.82f+i*0.017f)+i*3.1f;
                float x=2048.f+(i%6)*52-130.f, z=2048.f+46.f+(i/6)*11.f;
                glm::vec3 p(x+5*std::cos(a),169.f+1.8f*std::sin(a*2),z+3*std::sin(a));
                wingPair(p,a,1.1f*std::sin(time*25+i),0.57f,i%2?glm::vec3(1,.46f,.075f):glm::vec3(.2f,.88f,1),55.f);
            }
        }

        for (const fx::Particle& p : ps.all()) {
            glm::vec4 c = p.color();
            if (!p.additive) c = glm::vec4(glm::vec3(c) * (0.25f + 0.75f * p.light), c.a);
            else c.a *= 0.4f + 0.6f * p.light;
            Inst in{ glm::vec4(p.p, p.size()), glm::vec4(p.v, p.shape == fx::Shape::Spark ? p.stretch : 0.0f), c };
            (p.additive ? glow : solid).push_back(in);
        }
        glUseProgram(program);
        glUniformMatrix4fv(uViewProj, 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniform3fv(uCam, 1, glm::value_ptr(cam));
        glUniform3fv(uFogColor, 1, glm::value_ptr(fogColor));
        glUniform1f(uFogDensity, fogDensity);
        glBindVertexArray(vao);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        auto batch = [&](const std::vector<Inst>& v, bool add) {
            if (v.empty()) return;
            glBlendFunc(add ? GL_ONE : GL_SRC_ALPHA, add ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            glUniform1i(uAdditive, add ? 1 : 0);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Inst), v.data(), GL_STREAM_DRAW);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)v.size());
        };
        batch(solid, false);
        batch(glow, true);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glBindVertexArray(0);
    }

    // Called before the GL context goes (main.cpp's shutdown): after it,
    // deleting would call into a dead context (it crashed on quit)
    void release() {
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (program) glDeleteProgram(program);
        vbo = vao = 0; program = 0;
    }
    ~ParticleRenderer() { release(); }

private:
    struct Inst { glm::vec4 pos, vel, color; };
    std::vector<Inst> solid, glow;
    GLuint program = 0, vao = 0, vbo = 0;
    GLint uViewProj = -1, uCam = -1, uAdditive = -1, uFogColor = -1, uFogDensity = -1;

    static GLuint compile(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512]; glGetShaderInfoLog(s, 512, nullptr, log); std::cerr << "particles shader: " << log << "\n"; glDeleteShader(s); return 0; }
        return s;
    }
};
