#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <string>
#include <iostream>
#include "../vendor/stb_image.h"
#include "../render/ResourcePack.h"

class UIRenderer {
public:
    bool init(int screenW, int screenH);

    void resize(int w, int h) {
        width = w; height = h;
        updateProjection();
    }

    bool loadFont();

    void begin();

    void end() {
        flush();
        glEnable(GL_DEPTH_TEST);
    }

    void drawRect(float x, float y, float w, float h,
                  const float* color) {
        float r = color[0]/255.f, g = color[1]/255.f,
              b = color[2]/255.f, a = color[3]/255.f;
        pushQuad(x, y, w, h, 0,0,1,1, r,g,b,a, false);
    }

    // A filled triangle (screen pixels), for round things: the fishing
    // pool, its arc, a fish (ui/FishingView.h)
    void drawTriangle(glm::vec2 a, glm::vec2 b, glm::vec2 c, const float* color);

    void drawBorder(float x, float y, float w, float h,
                    const float* color,
                    float thickness = 1.0f) {
        drawRect(x, y, w, thickness, color);
        drawRect(x, y+h-thickness, w, thickness, color);
        drawRect(x, y, thickness, h, color);
        drawRect(x+w-thickness, y, thickness, h, color);
    }

    // A picture from any texture (block icons from the world
    // atlas): a four-cornered shape p[0..3] (clockwise from top
    // left) showing uv[0..3], its colour times 'shade', 'alpha'
    // (0-255) see-through. Drawn at once.
    void drawTexturedQuad(GLuint tex, const glm::vec2 p[4], const glm::vec2 uv[4],
                          float shade = 1.0f, float alpha = 255.0f);

    void drawText(const std::string& text,
                  float x, float y,
                  const float* color,
                  int scale = 2);

    int textWidth(const std::string& text,
                  int scale = 2) const {
        return (int)text.size() * fontCharW * scale;
    }

    int textHeight(int scale = 2) const {
        return fontCharH * scale;
    }

    void drawTextCentered(const std::string& text,
                          float rx, float ry,
                          float rw, float rh,
                          const float* color,
                          int scale = 2);

    void cleanup() {
        if (vao)    { glDeleteVertexArrays(1,&vao); vao=0; }
        if (vbo)    { glDeleteBuffers(1,&vbo);      vbo=0; }
        if (program){ glDeleteProgram(program); program=0; }
        if (fontTex){ glDeleteTextures(1,&fontTex); fontTex=0;}
    }

    int getWidth()  const { return width;  }
    int getHeight() const { return height; }

private:
    struct UIVertex {
        float x, y, u, v, r, g, b, a;
    };

    GLuint vao = 0, vbo = 0, program = 0;
    GLuint fontTex  = 0;
    int    width    = 1280, height = 720;
    int    fontW    = 128,  fontH  = 64;
    int    fontCharW= 8,    fontCharH = 8;
    int    fontCols = 16,   fontFirst = 32;
    glm::mat4 proj;
    std::vector<UIVertex> verts;
    bool useTexture = false;
    int  texMode = 1;        // 1: font (alpha mask), 2: a picture (drawTexturedQuad)

    void updateProjection() {
        proj = glm::ortho(
            0.f, (float)width,
            (float)height, 0.f,
            -1.f, 1.f);
    }

    void pushQuad(float x, float y,
                  float w, float h,
                  float u0, float v0,
                  float u1, float v1,
                  float r,  float g,
                  float b,  float a,
                  bool tex);

    void flushColored() {
        if (!verts.empty() && !useTexture) flush();
    }

    void flush();

    bool checkShader(GLuint s, const char* name);
};
