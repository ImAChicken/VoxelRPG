// ══════════════════════════════════════════════════════════
// tree_impostors — bake the trees' far pictures (a tool, not a test)
// ══════════════════════════════════════════════════════════
// Every tree kind the generator grows (the built-in four, then each variant of
// each decorations.toml [[tree]]), drawn from the dome of views by
// render/ImpostorBake.h: a trunk picture and a leaf picture a view.
//
//   tree_impostors                 bake into data/textures/
//   tree_impostors --pack <name>   bake with that resource pack's own bark.png /
//                                  leaf_cards.png (data/resourcepacks/<name>/
//                                  textures/, else the shared ones) into its
//                                  textures/ folder: the game takes a pack's
//                                  pictures over the shared ones
//   tree_impostors --only <kind>   bake one kind and write <kind>.png previews
//
// Run it from the repo root after changing a tree recipe, a tree in
// decorations.toml, the bark patterns or leaf clusters, or how the tubes or
// leaf cards are made. impostor_test fails when the pictures are out of date.
// Writes tree_impostors_leaves.png, tree_impostors_trunks.png (a kind's views
// a square, the kinds stacked down) and tree_impostors.toml (which kind is
// which layer, its middle and reach, its leaf blocks). (Claude, 2026-12-07)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../src/vendor/stb_image_write.h"
#include "ImpostorBakeRun.h"

int main(int argc, char** argv) {
    std::string pack, only;
    for (int i = 1; i + 1 < argc; i++) {
        if (std::string(argv[i]) == "--pack") pack = argv[i + 1];
        if (std::string(argv[i]) == "--only") only = argv[i + 1];
    }
    if (!testworld::loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    impostor::Run run;
    if (!run.load(pack)) return 1;
    const std::string dir = pack.empty() ? "data/textures/" : "data/resourcepacks/" + pack + "/textures/";
    if (!pack.empty()) std::filesystem::create_directories(dir);
    auto t0 = std::chrono::steady_clock::now();
    const auto all = run.bakeAll(only);
    if (all.empty()) { std::printf("no kinds baked\n"); return 1; }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!only.empty()) {
        // previews: the views in their grid, trunk and leaves side by side
        for (const auto& [name, b] : all) {
            const int LW = impostor::VIEWS * impostor::LEAF_PX, TW = impostor::VIEWS * impostor::TRUNK_PX;
            std::vector<uint8_t> img((size_t)(LW + TW) * LW * 4, 0);
            for (int y = 0; y < LW; y++) for (int x = 0; x < LW; x++) std::memcpy(&img[((size_t)y * (LW + TW) + x) * 4], &b.leaves[((size_t)y * LW + x) * 4], 4);
            for (int y = 0; y < TW; y++) for (int x = 0; x < TW; x++) std::memcpy(&img[((size_t)y * (LW + TW) + LW + x) * 4], &b.trunk[((size_t)y * TW + x) * 4], 4);
            for (size_t i = 0; i < img.size(); i += 4) img[i + 3] = img[i] ? 255 : 0;     // (seen as a picture: drawn or not)
            stbi_write_png((name + ".png").c_str(), LW + TW, LW, 4, img.data(), (LW + TW) * 4);
            std::printf("%s.png written\n", name.c_str());
        }
        return 0;
    }
    if (!run.write(all, dir)) return 1;
    std::printf("%zu tree kinds baked in %.1f s into %s\n", all.size(), secs, dir.c_str());
    return 0;
}
