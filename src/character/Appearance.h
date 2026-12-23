#pragma once
#include "../audio/Voice.h"
#include "AvatarStyle.h"
#include <glm/glm.hpp>
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <ostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// Appearance — how a human looks
// ══════════════════════════════════════════════════════════
// Only looks: every human collides as the same 17-voxel
// capsule (Human.h) whatever its body, so they all fit the
// same doorways. Combat hitboxes may follow the body later.
//
// Everything about the body is generated from these settings
// (CharacterModel.h). Faces are put together from painted
// parts in the resource pack (FaceComposer.h).
//
// Colours are stored as the colour itself, not as a swatch
// number, so changing the palettes file never changes a
// character that already exists.

namespace look {
    inline constexpr const char* BUILDS[]     = { "Slim", "Average", "Sturdy" };
    inline constexpr const char* HEIGHTS[]    = { "5'4\"", "5'8\"", "6'0\"" };
    inline constexpr const char* FACES[]      = { "Soft", "Pointed", "Round", "Square", "Long" };
    inline constexpr const char* EYES[]       = { "Classic", "Sparkle", "Fantasy", "Sharp", "Anime",
                                                  "Gentle", "Fierce", "Sleepy", "Starry", "Tsurime",
                                                  "Tareme", "Dull", "Noble", "Wide",
                                                  "Story Round", "Story Almond", "Story Lidded",
                                                  "Story Bright", "Story Sly",
                                                  // from the eye sheets (art/eye_sheets/, tools/import_eye_sheets.py):
                                                  // an iris in the eye colour, lids and accents in the makeup colour
                                                  "Bold Round", "Bold Lidded", "Bold Sharp", "Bold Glare", "Tilted",
                                                  "Almond", "Almond Lidded", "Wide Ring", "Classic Lash", "Narrow",
                                                  "Glare", "Wide Round", "Sparkle", "Sparkle Hearts", "Sleepy Blush",
                                                  "Star", "Dotty", "Chibi Gem", "Chibi Lidded", "Soft Gem",
                                                  "Soft Gem Blush", "Crystal", "Crystal Sparkle", "Crystal Gentle",
                                                  "Crystal Blush", "Heavy Lid", "Drowsy", "Soft Sleepy", "Lash Lid",
                                                  "Shadow", "Shadow Wide", "Spiky", "Edge", "Edge Round",
                                                  "Edge Slant", "Cat", "Cat Hooded", "Cat Round", "Cat Lidded",
                                                  "Cat Slant", "Cat Wide", "Cat Capped", "Dragon", "Dragon Wide",
                                                  "Dragon Glare" };
    inline constexpr const char* EXPRESSIONS[] = { "Smile", "Grin", "Wink", "Surprised", "Smug" };
    inline constexpr const char* HAIRSTYLES[] = { "Bob", "Spiky", "Long", "Twin tails", "Ponytail", "Messy",
                                                  "Hime", "Side swept", "Bun", "Braids", "Shonen", "Pixie",
                                                  "Crew cut", "Undercut", "Slicked back", "Curtains", "Mohawk",
                                                  "Mullet", "Bald" };
    inline constexpr const char* EXTRAS[]     = { "None", "Cat ears", "Horns", "Witch hat", "Straw hat", "Headscarf" };
    inline constexpr const char* TOPS[]       = { "Tee", "Hoodie", "Crop jacket", "Tunic", "Vest", "Bodice" };
    inline constexpr const char* BOTTOMS[]    = { "Skirt", "Shorts", "Pants", "Overalls", "Long skirt" };
    inline constexpr const char* SHOES[]      = { "Sneakers", "Boots", "Clogs" };
    // the character builder's base models (character/Avatar.h), drawn instead of the built body
    inline constexpr const char* AVATARS[]    = { "Woman", "Thick woman", "Young man", "Buffed man" };
    template <size_t N> constexpr int count(const char* const (&)[N]) { return (int)N; }

    inline glm::u8vec3 hex(const char* s) {
        unsigned v = 0;
        if (s && *s == '#') std::sscanf(s + 1, "%x", &v);
        return { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    }
}

// ── Palettes ──────────────────────────────────────────────
// The creator's colour swatches, from data/characters/
// palettes.toml (or the active resource pack's copy)
struct CharacterPalettes {
    std::vector<glm::u8vec3> skin, eyes, hair, cloth, makeup;

    CharacterPalettes() { setDefaults(); }

    void setDefaults() {
        auto fill = [](std::vector<glm::u8vec3>& v, std::initializer_list<const char*> l) {
            v.clear(); for (const char* s : l) v.push_back(look::hex(s));
        };
        fill(skin,  { "#f2dccb", "#e3c2a8", "#cfa585", "#b0866a", "#8c6852", "#654a3c", "#c8cfdc", "#c9d6c4" });
        fill(eyes,  { "#6f8fb0", "#7d6c9e", "#a86a78", "#6f9a80", "#b08d57", "#6e5443", "#9aa0a8" });
        fill(makeup,{ "#e48aa6", "#b48ade", "#8ab4e8", "#7fd0c0", "#e8c070", "#d0605c", "#5a3a58", "#c8c4d0" });
        fill(hair,  { "#d9a3b5", "#d8c08a", "#3a3140", "#9fb6c6", "#a7b88f", "#d9d4dc", "#b8735a", "#7f6fa6", "#5a4033" });
        fill(cloth, { "#b85c5c", "#e9e4da", "#3b3a4a", "#6f8db0", "#d1b06b", "#7f9a74", "#8f7aa8", "#c58a5a", "#9a9fa8",
                      "#a8607a", "#ddd2bb", "#7a5a44", "#6c7350", "#9c5a3c", "#4d5f78" });
    }

    bool load(const std::filesystem::path& path) {
        if (!std::filesystem::exists(path)) return false;
        try {
            auto t = toml::parse_file(path.string());
            auto read = [&](const char* key, std::vector<glm::u8vec3>& out) {
                auto* arr = t[key].as_array();
                if (!arr || arr->empty()) return;
                out.clear();
                for (auto& e : *arr) if (auto s = e.value<std::string>()) out.push_back(look::hex(s->c_str()));
            };
            read("skin", skin); read("eyes", eyes); read("hair", hair); read("cloth", cloth); read("makeup", makeup);
            return true;
        } catch (...) { return false; }
    }
};
inline CharacterPalettes gPalettes;

struct Appearance {
    // ── Body ──────────────────────────────────────────────
    int   build        = 1;       // look::BUILDS
    int   heightVoxels = 17;      // 16, 17 or 18 (5'4" / 5'8" / 6'0")
    float shoulders = 0.0f;       // -1 .. 1
    float chest     = 0.0f;       //  0 .. 1
    float hips      = 0.0f;       // -1 .. 1
    float limbs     = 0.0f;       // -1 .. 1 (thickness)
    float head      = 0.0f;       // -1 .. 1 (size)
    int   face      = 0;          // look::FACES

    // ── Face ──────────────────────────────────────────────
    int eyeStyle   = 14;          // look::EYES
    int expression = 0;           // look::EXPRESSIONS (resting face)
    int eyeHeight  = 0;           // where the eyes (and brows) sit on the face, in face pixels: - up, + down
    static constexpr int EYE_SHIFT = 8;   // eyeHeight goes -EYE_SHIFT … +EYE_SHIFT

    // ── Hair and extras ───────────────────────────────────
    int hairStyle = 0;            // look::HAIRSTYLES
    int extra     = 0;            // look::EXTRAS

    // ── Outfit ────────────────────────────────────────────
    int top = 0, bottom = 2, shoes = 0;
    // A skeleton: bones instead of a body (thin limbs, ribs with gaps,
    // a skull), in the skin colour; no clothes (look_bones=1)
    bool skeleton = false;
    // How big against an ordinary person (a giant: 1.6; look_scale).
    // The whole body, drawn and hit, grows by it; NPCs only
    float scale = 1.0f;

    // ── Colours ───────────────────────────────────────────
    glm::u8vec3 skin       = look::hex("#e3c2a8");
    glm::u8vec3 eyes       = look::hex("#6f8fb0");
    // Lids, blush, hearts, stars … of the eye styles that have them
    // (FaceComposer: face_makeup.png); makeupOn false: none drawn
    glm::u8vec3 makeup     = look::hex("#e48aa6");
    bool        makeupOn   = true;
    glm::u8vec3 hair       = look::hex("#5a4033");
    glm::u8vec3 topColor   = look::hex("#6f8db0");
    glm::u8vec3 bottomColor= look::hex("#3b3a4a");

    // ── Avatar (character/Avatar.h) ─────────────────────
    // One of the base models instead of the built body: -1 the built
    // body (the sliders above shape it), else look::AVATARS. What it
    // wears and how its face looks are its own choices below (indices
    // into the lists data/avatars has; out of range: the first). The
    // colours above still apply: skin, eyes, hair, makeup (the lower
    // lashes), top colour (underwear), bottom colour (the jeans).
    int avatar = -1;
    AvatarStyle style;
    int avHair = 0;                   // hairstyle (avatars.toml hairs)
    int avEyes = 0, avBrows = 0, avMouth = 0;   // face sprites (eyes, brows, mouths)
    int avLegs = 6, avUnder = 0, avJeans = 0;   // painted on: legwear, underwear, jeans (presets; avatars.toml's order)
    int avBottom = 0, avWarmers = 0, avShoes = 3; // worn: none/shorts/skirt, none/leg warmers, Avatar.h avlook::SHOES
    int avBottomCol = 0, avWarmersCol = 0;      // their colour presets
    int avTop = 0, avTopCol = 0;                // worn on top: Avatar.h avlook::TOPS, and its colour preset
    glm::u8vec3 legColor = look::hex("#2d2a33");
    // Its proportions (-1 … 1, 0 as made; Avatar.h avatarShape). The body sliders above that
    // mean the same thing are shared: shoulders (width), hips, limbs (the arms' thickness), head.
    float avChest = 0.0f, avWaist = 0.0f, avThighs = 0.0f, avButt = 0.0f, avBust = 0.0f;   // ribcage; …; bust (the women)     // fullness; width; the legs' thickness
    float avArmLen = 0.0f, avLegLen = 0.0f, avTorsoLen = 0.0f, avNeck = 0.0f;   // lengths
    bool isAvatar() const { return avatar >= 0; }

    // ── Voice (audio/Voice.h: the creator's Voice tab) ────
    Voice voice;

    static constexpr int MIN_HEIGHT = 16, MAX_HEIGHT = 18;

    void clamp() {
        build        = std::clamp(build, 0, look::count(look::BUILDS) - 1);
        heightVoxels = std::clamp(heightVoxels, MIN_HEIGHT, MAX_HEIGHT);
        // sliders keep three decimals, so a saved look reads
        // back exactly the same
        for (float* f : { &shoulders, &chest, &hips, &limbs, &head })
            *f = std::round(*f * 1000.0f) / 1000.0f;
        shoulders = std::clamp(shoulders, -1.0f, 1.0f);
        chest     = std::clamp(chest,      0.0f, 1.0f);
        hips      = std::clamp(hips,      -1.0f, 1.0f);
        limbs     = std::clamp(limbs,     -1.0f, 1.0f);
        head      = std::clamp(head,      -1.0f, 1.0f);
        scale     = std::clamp(std::round(scale * 1000.0f) / 1000.0f, 0.5f, 3.0f);
        face       = std::clamp(face,       0, look::count(look::FACES) - 1);
        eyeStyle   = std::clamp(eyeStyle,   0, look::count(look::EYES) - 1);
        expression = std::clamp(expression, 0, look::count(look::EXPRESSIONS) - 1);
        eyeHeight  = std::clamp(eyeHeight, -EYE_SHIFT, EYE_SHIFT);
        hairStyle  = std::clamp(hairStyle,  0, look::count(look::HAIRSTYLES) - 1);
        extra      = std::clamp(extra,      0, look::count(look::EXTRAS) - 1);
        top        = std::clamp(top,        0, look::count(look::TOPS) - 1);
        bottom     = std::clamp(bottom,     0, look::count(look::BOTTOMS) - 1);
        shoes      = std::clamp(shoes,      0, look::count(look::SHOES) - 1);
        avatar     = std::clamp(avatar, -1, look::count(look::AVATARS) - 1);
        for (int* v : { &avHair, &avEyes, &avBrows, &avMouth, &avLegs, &avUnder, &avJeans, &avBottomCol, &avWarmersCol, &avTopCol })
            *v = std::clamp(*v, 0, 255);
        for (float* f : { &avChest, &avThighs, &avArmLen, &avLegLen, &avTorsoLen, &avNeck, &avButt, &avBust })
            *f = std::clamp(std::round(*f * 1000.0f) / 1000.0f, -1.0f, 1.0f);
        avWaist = std::clamp(std::round(avWaist * 1000.0f) / 1000.0f, -1.0f, 3.5f);
        avBottom = std::clamp(avBottom, 0, 2); avTop = std::clamp(avTop, 0, 3); avWarmers = std::clamp(avWarmers, 0, 1); avShoes = std::clamp(avShoes, 0, 4);
        voice.clamp();
    }

    bool operator==(const Appearance& o) const {
        return build == o.build && heightVoxels == o.heightVoxels && shoulders == o.shoulders &&
               chest == o.chest && hips == o.hips && limbs == o.limbs && head == o.head && face == o.face &&
               eyeStyle == o.eyeStyle && expression == o.expression && eyeHeight == o.eyeHeight && hairStyle == o.hairStyle &&
               extra == o.extra && top == o.top && bottom == o.bottom && shoes == o.shoes &&
               skin == o.skin && eyes == o.eyes && hair == o.hair && topColor == o.topColor &&
               makeup == o.makeup && makeupOn == o.makeupOn &&
               bottomColor == o.bottomColor && voice == o.voice &&
               style == o.style && avatar == o.avatar && avHair == o.avHair && avEyes == o.avEyes && avBrows == o.avBrows && avMouth == o.avMouth &&
               avLegs == o.avLegs && avUnder == o.avUnder && avJeans == o.avJeans && avBottom == o.avBottom &&
               avWarmers == o.avWarmers && avShoes == o.avShoes && avBottomCol == o.avBottomCol &&
               avWarmersCol == o.avWarmersCol && avTop == o.avTop && avTopCol == o.avTopCol && legColor == o.legColor &&
               avChest == o.avChest && avWaist == o.avWaist && avThighs == o.avThighs && avArmLen == o.avArmLen &&
               avLegLen == o.avLegLen && avTorsoLen == o.avTorsoLen && avNeck == o.avNeck && avButt == o.avButt && avBust == o.avBust;
    }
    bool operator!=(const Appearance& o) const { return !(*this == o); }

    // A random but sensible look — for NPCs and the creator's
    // Random button
    static Appearance random(uint32_t seed) {
        std::mt19937 rng(seed);
        auto pick = [&](int n) { return n > 0 ? (int)(rng() % (uint32_t)n) : 0; };
        auto unit = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
        auto from = [&](const std::vector<glm::u8vec3>& v) { return v.empty() ? glm::u8vec3(200) : v[(size_t)pick((int)v.size())]; };
        Appearance a;
        a.build = pick(3); a.heightVoxels = MIN_HEIGHT + pick(3);
        a.shoulders = unit(-0.8f, 0.8f); a.chest = unit(0.0f, 1.0f); a.hips = unit(-0.8f, 0.8f);
        a.limbs = unit(-0.6f, 0.6f); a.head = unit(-0.5f, 0.5f);
        a.face = pick(look::count(look::FACES));
        a.eyeStyle = pick(look::count(look::EYES));
        a.expression = pick(look::count(look::EXPRESSIONS));
        a.hairStyle = pick(look::count(look::HAIRSTYLES));
        a.extra = pick(4) == 0 ? 1 + pick(look::count(look::EXTRAS) - 1) : 0;
        a.top = pick(look::count(look::TOPS)); a.bottom = pick(look::count(look::BOTTOMS));
        a.shoes = pick(look::count(look::SHOES));
        a.clamp();
        a.skin = from(gPalettes.skin); a.eyes = from(gPalettes.eyes); a.hair = from(gPalettes.hair);
        a.makeup = from(gPalettes.makeup); a.makeupOn = pick(4) != 0;
        a.topColor = from(gPalettes.cloth);
        do { a.bottomColor = from(gPalettes.cloth); } while (gPalettes.cloth.size() > 1 && a.bottomColor == a.topColor);
        a.voice = Voice::random(rng());
        return a;
    }

    // The look a new character starts with: one of the avatars (each
    // dressed the way the builder shows it), the given one or picked
    static Appearance starter(int which = 0) {
        Appearance a;
        a.avatar = std::clamp(which, 0, look::count(look::AVATARS) - 1);
        bool man = a.avatar >= 2;
        a.avHair = man ? 6 : 0;                     // messy short / long spiked
        a.avUnder = man ? 3 : 0;                    // briefs / cups and briefs (the presets' order: data/avatars/avatars.toml)
        a.avLegs = 6; a.avJeans = 0; a.avShoes = 3; // no socks, skinny jeans, sneakers
        a.hair = look::hex(man ? "#5a4033" : "#d9a3b5");
        a.skin = look::hex("#f2dccb");
        a.topColor = look::hex("#1f1c26"); a.bottomColor = look::hex("#3d5a8c");
        return a;
    }
    // A random avatar look (the creator's Random button on an avatar)
    static Appearance randomAvatar(uint32_t seed, int which) {
        Appearance a = random(seed), s = starter(which);
        std::mt19937 rng(seed ^ 0x9e3779b9u);
        auto pick = [&](int n) { return n > 0 ? (int)(rng() % (uint32_t)n) : 0; };
        a.avatar = s.avatar;
        a.avHair = pick(19); a.avEyes = pick(26); a.avBrows = pick(13); a.avMouth = pick(3);
        a.avUnder = s.avatar >= 2 ? 3 : pick(4); a.avJeans = pick(5); a.avLegs = pick(7);
        a.avBottom = pick(3); a.avWarmers = pick(3) == 0 ? 1 : 0; a.avShoes = pick(5);
        a.avBottomCol = pick(6); a.avWarmersCol = pick(6);
        a.avTop = pick(4); a.avTopCol = pick(6);
        a.legColor = a.bottomColor;
        return a;
    }

    // ── Save / load ───────────────────────────────────────
    // "look_*" lines in player.dat, the default character file
    // and the favorites file. Older saves (the voxel bodies)
    // are read too: whatever still means something carries over.
    void write(std::ostream& out) const {
        char b[220];
        std::snprintf(b, sizeof(b), "look_v=3\nlook_body=%d %d %.3f %.3f %.3f %.3f %.3f %d\n",
                      build, heightVoxels, shoulders, chest, hips, limbs, head, face);
        out << b;
        std::snprintf(b, sizeof(b), "look_face=%d %d %d\nlook_hair=%d %d\nlook_outfit=%d %d %d\n",
                      eyeStyle, expression, eyeHeight, hairStyle, extra, top, bottom, shoes);
        out << b;
        auto col = [&](const char* k, glm::u8vec3 c) {
            std::snprintf(b, sizeof(b), "look_%s=%d %d %d\n", k, c.r, c.g, c.b);
            out << b;
        };
        col("skin", skin); col("eyes", eyes); col("hairc", hair); col("makeup", makeup);
        if (!makeupOn) out << "look_makeupoff=1\n";
        col("topc", topColor); col("bottomc", bottomColor);
        out << "look_voice=" << voice.text() << "\n";
        if (skeleton) out << "look_bones=1\n";
        if (scale != 1.0f) { std::snprintf(b, sizeof(b), "look_scale=%.3f\n", scale); out << b; }
        if (avatar >= 0) {
            std::snprintf(b, sizeof(b), "look_avatar=%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", avatar, avHair, avEyes, avBrows, avMouth,
                          avLegs, avUnder, avJeans, avBottom, avWarmers, avShoes, avBottomCol, avWarmersCol, avTop, avTopCol);
            out << b;
            col("legc", legColor);
            if (!(style == AvatarStyle{})) {
                style.write(out);
                col("aviris", style.iris);
                col("avaccent", style.accent);
                col("avsecond", style.second);
                col("avink", style.ink);
                col("avcloth", style.cloth);
                col("avtrim", style.trim);
                col("avmetal", style.metal);
                col("avcoat",style.coat);
                col("avtrousers",style.trousers);
                col("avshirt",style.shirt);
                col("avtie",style.tie);
                col("avright", style.rightLegColour);
            }
            std::snprintf(b, sizeof(b), "look_avshape=%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", avChest, avWaist, avThighs, avArmLen, avLegLen, avTorsoLen, avNeck, avButt, avBust);
            out << b;
        }
    }

    bool read(const std::string& key, const std::string& value) {
        if (key.rfind("look_", 0) != 0) return false;
        std::string k = key.substr(5);
        const char* v = value.c_str();
        if (k == "v") {
            // version marker: a look written before avatars is the built body
            avatar = -1;
            style = AvatarStyle{};
        } else if (k == "body") {
            float f[5] = {0, 0, 0, 0, 0};
            int n = std::sscanf(v, "%d %d %f %f %f %f %f %d", &build, &heightVoxels,
                                &f[0], &f[1], &f[2], &f[3], &f[4], &face);
            if (n >= 8) { shoulders = f[0]; chest = f[1]; hips = f[2]; limbs = f[3]; head = f[4]; }
            else if (n >= 6) { shoulders = f[0]; hips = f[1]; limbs = f[2]; head = f[3]; }   // old: no chest
        } else if (k == "face")   { eyeHeight = 0; std::sscanf(v, "%d %d %d", &eyeStyle, &expression, &eyeHeight);
        } else if (k == "hair") {
            // new: "style extra"; old saves: the hair colour "r g b"
            int a = 0, b = 0, c = 0;
            int n = std::sscanf(v, "%d %d %d", &a, &b, &c);
            if (n == 3) hair = glm::u8vec3((uint8_t)a, (uint8_t)b, (uint8_t)c);
            else if (n >= 1) { hairStyle = a; extra = n >= 2 ? b : 0; }
        } else if (k == "outfit") { std::sscanf(v, "%d %d %d", &top, &bottom, &shoes);
        } else if (k == "voice")  { voice.parse(value);
        } else if (k == "bones")  { skeleton = std::atoi(v) != 0;
        } else if (k == "makeupoff") { makeupOn = std::atoi(v) == 0;
        } else if (k == "scale")  { scale = (float)std::atof(v);
        // a part of a look by itself (NPCs' presets vary these: data/characters/presets.toml; a saved look has them in the lines above)
        } else if (k == "height") { heightVoxels = std::atoi(v);
        } else if (k == "frame")  {
            // how thick an avatar's body is: shoulders, ribs, waist, hips, arms, legs (-1 .. 1, 0 as made), belly depth (-2 .. 2)
            int belly = 0;
            std::sscanf(v, "%f %f %f %f %f %f %d", &shoulders, &avChest, &avWaist, &hips, &limbs, &avThighs, &belly);
            style.bellyDepth = std::clamp(belly, -2, 2);
        } else if (k == "haircut") { std::sscanf(v, "%d %d", &avHair, &style.cut);      // (its library number, and Design > Hair's cut: 0 the library's)
        } else if (k == "features") { std::sscanf(v, "%d %d %d %d", &avEyes, &avBrows, &avMouth, &style.nose);
        } else if (k == "jaw")    { std::sscanf(v, "%d %d %d", &style.jawWidth, &style.chinShape, &style.cheekFill);
        } else if (k == "beard")  { std::sscanf(v, "%d %d", &style.beard, &style.moustache);
        } else if (k == "marks")  { std::sscanf(v, "%d %d", &style.marks, &style.ears);   // (freckles, stitches …; its ears: natural, pointed, long)
        } else if (k == "back")   { style.wings = std::clamp(std::atoi(v), 0, 4);       // (0 nothing … 4 a quiver)
        } else if (k == "style") { style.read(value);
        } else if (k == "avshape") {
            std::sscanf(v, "%f %f %f %f %f %f %f %f %f", &avChest, &avWaist, &avThighs, &avArmLen, &avLegLen, &avTorsoLen, &avNeck, &avButt, &avBust);
        } else if (k == "avatar") {
            avTop = 0; avTopCol = 0;   // (a line from before the tops: 13 numbers)
            std::sscanf(v, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", &avatar, &avHair, &avEyes, &avBrows, &avMouth,
                        &avLegs, &avUnder, &avJeans, &avBottom, &avWarmers, &avShoes, &avBottomCol, &avWarmersCol, &avTop, &avTopCol);
        } else if (k == "hairstyle") {                 // old voxel-body styles
            static const int MAP[5] = { 12, 2, 4, 12, 18 };  // short, long, ponytail, buzz, bald
            int o = std::atoi(v);
            hairStyle = MAP[std::clamp(o, 0, 4)];
        } else {
            int r = 0, g = 0, bl = 0;
            if (std::sscanf(v, "%d %d %d", &r, &g, &bl) != 3) return true;
            glm::u8vec3 c((uint8_t)r, (uint8_t)g, (uint8_t)bl);
            if      (k == "skin")                  skin = c;
            else if (k == "eyes")                  eyes = c;
            else if (k == "makeup")                makeup = c;
            else if (k == "hairc")                 hair = c;
            else if (k == "topc"  || k == "shirt") topColor = c;
            else if (k == "bottomc" || k == "pants") bottomColor = c;
            else if (k == "aviris") style.iris = c;
            else if (k == "avaccent") style.accent = c;
            else if (k == "avsecond") style.second = c;
            else if (k == "avink") style.ink = c;
            else if (k == "avcloth") style.cloth = c;
            else if (k == "avtrim") style.trim = c;
            else if (k == "avright") style.rightLegColour = c;
            else if (k == "avmetal") style.metal = c;
            else if (k == "avcoat") style.coat = c;
            else if (k == "avtrousers") style.trousers = c;
            else if (k == "avshirt") style.shirt = c;
            else if (k == "avtie") style.tie = c;
            else if (k == "legc")                  legColor = c;
        }
        clamp();
        return true;
    }
};

// ── Favorite looks ────────────────────────────────────────
// Named looks saved from the character creator, shared by
// every world: saves/character_favorites.txt
//   [Name]
//   look_... lines
struct FavoriteLooks {
    std::vector<std::pair<std::string, Appearance>> list;
    std::filesystem::path path = "saves/character_favorites.txt";

    void load() {
        list.clear();
        std::ifstream f(path);
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
                list.push_back({ line.substr(1, line.size() - 2), Appearance() });
                continue;
            }
            size_t eq = line.find('=');
            if (eq != std::string::npos && !list.empty())
                list.back().second.read(line.substr(0, eq), line.substr(eq + 1));
        }
    }

    bool save() const {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream f(path);
        if (!f) return false;
        for (const auto& [name, a] : list) {
            f << "[" << name << "]\n";
            a.write(f);
            f << "\n";
        }
        return (bool)f;
    }

    // Save under a name (replaces a favorite with the same name)
    bool put(const std::string& name, const Appearance& a) {
        for (auto& e : list) if (e.first == name) {
            auto previous=e.second;
            e.second=a;
            if (save()) return true;
            e.second=previous;
            return false;
        }
        list.push_back({ name, a });
        if (save()) return true;
        list.pop_back();
        return false;
    }

    void remove(size_t i) {
        if (i < list.size()) { list.erase(list.begin() + (long)i); save(); }
    }
};
