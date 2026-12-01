#pragma once
#include "Appearance.h"
#include "../render/ResourcePack.h"
#include "../vendor/stb_image.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// FaceComposer — paints a face from the resource pack's parts
// ══════════════════════════════════════════════════════════
// Faces are small painted images (80 × 80), put together from
// parts in <pack>/characters/:
//
//   face_eyes.png    eye shapes, lashes, whites, highlights
//                    row = eye style, column = state × side
//                    (open, surprised, closed, happy) × (L, R)
//   face_iris.png    same layout: where the eye colour goes,
//                    as a brightness (grey 127 = the colour
//                    itself, brighter = lighter)
//   face_brows.png   row = eye style; columns: normal,
//                    surprised, smug — tinted by hair colour
//   face_mouths.png  row 0 = classic styles, row 1 = anime and
//                    storybook styles; column = expression
//   face_extras.png  nose, light blush, classic blush
//   face_makeup.png  same layout as face_eyes: lids, blush, hearts,
//                    stars … as a brightness, in the makeup colour
//                    (the eye-sheet styles: tools/import_eye_sheets.py;
//                    optional, and blank for the hand-painted styles)
//
// A resource pack can repaint any of these; the layout is all
// the game needs. "L" here is the left of the picture (the
// character's right eye).
class FaceComposer {
public:
    static constexpr int R = 80;

    bool load() {
        bool ok = true;
        ok &= read("characters/face_eyes.png", eyes);
        ok &= read("characters/face_iris.png", iris);
        ok &= read("characters/face_brows.png", brows);
        ok &= read("characters/face_mouths.png", mouths);
        ok &= read("characters/face_extras.png", extras);
        hasMakeup = read("characters/face_makeup.png", makeup, true);
        loaded = ok;
        if (!ok) std::cerr << "Face parts missing from the resource pack — faces will be blank\n";
        return ok;
    }
    bool isLoaded() const { return loaded; }

    // How many mouth shapes a face is painted in: shut (the painted
    // mouth), a little open, open (talking: audio/VoiceSynth.h's mouth
    // track picks one)
    static constexpr int MOUTHS = 3;

    // blink = both eyes closed; talk = 0 shut … MOUTHS-1 wide.
    // out: R*R*4 bytes, RGBA.
    void compose(const Appearance& a, bool blink, std::vector<uint8_t>& out, int talk = 0) const {
        out.assign((size_t)R * R * 4, 0);
        if (!loaded) return;
        const int st = a.eyeStyle, ex = a.expression;
        const bool modern = st >= 4;
        // blush, nose, mouth
        over(out, extras, modern ? 1 : 2, 0);
        if (modern) over(out, extras, 0, 0);
        over(out, mouths, ex, modern ? 1 : 0);
        if (talk > 0) openMouth(out, mouths, ex, modern ? 1 : 0, talk);
        // brows in the hair colour
        // the eyes and brows move together with the eye height slider
        const int dy = a.eyeHeight;
        overTint(out, brows, ex == 3 ? 1 : ex == 4 ? 2 : 0, st, glm::vec3(a.hair), dy);
        // eyes: shapes, then the iris in the eye colour
        for (int side = 0; side < 2; side++) {
            int state = blink ? 2 : ex == 3 ? 1 : (ex == 2 && side == 0) ? 3 : 0;
            int col = state * 2 + side;
            over(out, eyes, col, st, dy);
            if (hasMakeup && a.makeupOn) overTint(out, makeup, col, st, glm::vec3(a.makeup), dy);
            overTint(out, iris, col, st, glm::vec3(a.eyes), dy);
        }
    }

private:
    struct Img { int w = 0, h = 0; std::vector<uint8_t> px; };

    // An open mouth over the painted one: a dark oval, centred where
    // the painted mouth is (any style, any pack), as wide as it and
    // taller the more open. A lighter lip edge keeps it soft.
    void openMouth(std::vector<uint8_t>& out, const Img& img, int col, int row, int talk) const {
        int x0 = R, y0 = R, x1 = -1, y1 = -1;
        for (int y = R / 2; y < R; y++) for (int x = 0; x < R; x++)     // the lower half: the mouth, not the brows
            if (const uint8_t* p = cell(img, col, row, x, y); p && p[3] > 60) {
                x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
        if (x1 < 0) { x0 = R / 2 - 4; x1 = R / 2 + 4; y0 = y1 = (int)(R * 0.72f); }
        float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f + 0.5f;
        float rx = std::max(3.0f, (x1 - x0 + 1) * (talk == 1 ? 0.42f : 0.5f));
        float ry = talk == 1 ? 2.2f : 4.2f;
        const uint8_t inside[4] = { 70, 28, 32, 255 }, lip[4] = { 120, 55, 55, 255 };
        for (int y = (int)(cy - ry - 2); y <= (int)(cy + ry + 2); y++)
            for (int x = (int)(cx - rx - 2); x <= (int)(cx + rx + 2); x++) {
                if (x < 0 || y < 0 || x >= R || y >= R) continue;
                float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry, d = dx * dx + dy * dy;
                if (d <= 1.0f) blend(out, ((size_t)y * R + x) * 4, inside, inside[0], inside[1], inside[2]);
                else if (d <= 1.45f) blend(out, ((size_t)y * R + x) * 4, lip, lip[0], lip[1], lip[2]);
            }
    }
    Img eyes, iris, brows, mouths, extras, makeup;
    bool loaded = false, hasMakeup = false;

    static bool read(const std::string& rel, Img& img, bool optional = false) {
        auto path = gResourcePacks.findFile(rel);
        int w, h, n;
        stbi_set_flip_vertically_on_load(false);
        unsigned char* d = stbi_load(path.string().c_str(), &w, &h, &n, 4);
        if (!d) { if (!optional) std::cerr << "Cannot load " << path << "\n"; return false; }
        img.w = w; img.h = h;
        img.px.assign(d, d + (size_t)w * h * 4);
        stbi_image_free(d);
        return true;
    }

    // Straight-alpha "over" of one atlas cell onto the face
    static void blend(std::vector<uint8_t>& out, size_t o, const uint8_t* s, float sr, float sg, float sb) {
        float sa = s[3] / 255.0f;
        if (sa <= 0.0f) return;
        float da = out[o + 3] / 255.0f, oa = sa + da * (1 - sa);
        auto mix = [&](float sc, uint8_t dc) { return (uint8_t)std::clamp((sc * sa + dc * da * (1 - sa)) / oa, 0.0f, 255.0f); };
        out[o] = mix(sr, out[o]); out[o + 1] = mix(sg, out[o + 1]); out[o + 2] = mix(sb, out[o + 2]);
        out[o + 3] = (uint8_t)std::clamp(oa * 255.0f, 0.0f, 255.0f);
    }
    static const uint8_t* cell(const Img& img, int col, int row, int x, int y) {
        int px = col * R + x, py = row * R + y;
        if (px >= img.w || py >= img.h) return nullptr;
        return &img.px[((size_t)py * img.w + px) * 4];
    }
    // dy: drawn this many pixels lower (negative: higher)
    static void over(std::vector<uint8_t>& out, const Img& img, int col, int row, int dy = 0) {
        for (int y = 0; y < R; y++) for (int x = 0; x < R; x++) {
            int ty = y + dy;
            if (ty < 0 || ty >= R) continue;
            if (const uint8_t* s = cell(img, col, row, x, y))
                blend(out, ((size_t)ty * R + x) * 4, s, s[0], s[1], s[2]);
        }
    }
    // Brightness map × colour (grey 127.5 = exactly the colour)
    static void overTint(std::vector<uint8_t>& out, const Img& img, int col, int row, glm::vec3 c, int dy = 0) {
        for (int y = 0; y < R; y++) for (int x = 0; x < R; x++) {
            int ty = y + dy;
            if (ty < 0 || ty >= R) continue;
            if (const uint8_t* s = cell(img, col, row, x, y)) {
                float k = s[0] / 127.5f;
                blend(out, ((size_t)ty * R + x) * 4, s, std::min(255.0f, c.r * k), std::min(255.0f, c.g * k), std::min(255.0f, c.b * k));
            }
        }
    }
};

inline FaceComposer gFaces;
