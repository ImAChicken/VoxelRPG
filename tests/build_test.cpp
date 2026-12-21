// Headless checks for building with the Builder's Hammer: the 8 x 8 x 4 ft
// stone foundation, and foundations lining up with each other
// (StructureManager::foundationFit / alignFoundation). Run from the
// repo root.
#include <fstream>
#include <filesystem>
#include "TestWorld.h"
#include "world/StructureManager.h"
#include "world/WorldEditor.h"
#include <cstdio>

using namespace testworld;

int main() {
    if (!loadData() || !gStructures.load("data/registry/structures.toml")) {
        std::printf("run from the repo root (needs data/registry)\n");
        return 1;
    }
    const uint16_t F = gStructures.find("stone_foundation");
    const StructureType* t = gStructures.get(F);
    std::printf("the foundation\n");
    check(t && t->foundation && t->inBuildMenu, "a stone foundation, in the build menu");
    if (!t) return 1;
    check(t->shape(0, 0).size == glm::ivec3(24, 12, 24), "8 x 8 ft, 4 ft tall (24 x 12 x 24 voxels)");
    const StructureType* old = gStructures.get(gStructures.find("foundation"));
    check(old && !old->inBuildMenu, "the old 4 ft foundation still loads, out of the menu");

    World w;
    WorldEditor ed(w.chunks);
    TerrainGenerator gen(1);
    StructureManager sm(w.chunks, ed, gen);
    const glm::ivec3 A(100, GROUND, 100);
    auto place = [&](glm::ivec3 at) {
        StructureInstance* s = sm.checkPlace(F, at, 0, true).empty() ? sm.place(F, at, 0, EditSource::Command, 0) : nullptr;
        ed.flush();
        return s;
    };

    std::printf("anywhere on its own\n");
    check(sm.checkPlace(F, A, 0, true).empty(), "the first one goes anywhere");
    check(place(A) != nullptr, "placed");
    check(sm.checkPlace(F, A + glm::ivec3(60, 0, 3), 0, true).empty(), "and so does one well away from it (20 ft, off its grid)");

    std::printf("near one: lined up\n");
    check(sm.checkPlace(F, A + glm::ivec3(24, 0, 0), 0, true).empty(), "side by side, edges flush: fine");
    check(sm.checkPlace(F, A + glm::ivec3(0, 0, -24), 0, true).empty(), "on any side");
    check(sm.checkPlace(F, A + glm::ivec3(24, 0, 24), 0, true).empty(), "corner to corner");
    check(sm.checkPlace(F, A + glm::ivec3(0, 12, 0), 0, true).empty(), "stacked on top");
    check(!sm.checkPlace(F, A + glm::ivec3(27, 0, 0), 0, true).empty(), "a 1 ft gap: refused");
    check(sm.checkPlace(F, A + glm::ivec3(24, 0, 6), 0, true).empty(), "shifted 2 ft along: fine, on the 2 ft module");
    check(!sm.checkPlace(F, A + glm::ivec3(24, 0, 4), 0, true).empty(), "shifted 16 in along: refused");
    check(!sm.checkPlace(F, A + glm::ivec3(24, 3, 0), 0, true).empty(), "a foot higher: refused");
    check(!sm.checkPlace(F, A + glm::ivec3(10, 0, 0), 0, true).empty(), "overlapping: refused");
    check(sm.checkPlace(F, A + glm::ivec3(24 + 13, 0, 5), 0, true).empty(), "more than 4 ft away: free again");

    std::printf("the hammer snaps\n");
    const glm::ivec3 up(0, 1, 0), east(1, 0, 0);
    glm::ivec3 spot = A + glm::ivec3(30, 0, 4);                        // aimed at the ground near it, east
    check(sm.alignFoundation(F, 0, spot - up, up, spot) && spot == A + glm::ivec3(24, 0, 0), "aimed at the ground beside it: the slot beside it");
    spot = A + glm::ivec3(-20, 0, 21);
    check(sm.alignFoundation(F, 0, spot - up, up, spot) && spot == A + glm::ivec3(-24, 0, 24), "or diagonally");
    spot = A + glm::ivec3(24, 5, 9);                                   // aimed at its east face
    check(sm.alignFoundation(F, 0, A + glm::ivec3(23, 5, 9), east, spot) && spot == A + glm::ivec3(24, 0, 0), "aimed at its east face: the slot east");
    spot = A + glm::ivec3(7, 12, 7);                                   // aimed at its top
    check(sm.alignFoundation(F, 0, A + glm::ivec3(7, 11, 7), up, spot) && spot == A + glm::ivec3(0, 12, 0), "aimed at its top: stacked");
    spot = A + glm::ivec3(90, 0, 90);
    glm::ivec3 before = spot;
    check(!sm.alignFoundation(F, 0, spot - up, up, spot) && spot == before, "far from any: left where aimed");

    std::printf("a row\n");
    for (int i = 1; i < 4; i++) {
        glm::ivec3 s = A + glm::ivec3(24 * i + 5, 0, 2);
        sm.alignFoundation(F, 0, s - up, up, s);
        check(place(s) != nullptr, "foundation " + std::to_string(i + 1) + " snaps on and goes down");
    }
    int n = 0;
    sm.forEachInstance([&](const StructureInstance& si) { n += si.type == F && (si.origin.x - A.x) % 24 == 0 && si.origin.z == A.z; });
    check(n == 4, "four in a row, edges flush");

    // ── The detailed blocks (game/DetailedBlocks.h, data/registry/detailed.toml) ──
    std::printf("the detailed blocks (hand-painted, in the hammer)\n");
    {
        gDetailed.ensureLoaded();
        check(gDetailed.list.size() == 27, "27 listed (" + std::to_string(gDetailed.list.size()) + ")");
        {   // the pack found however it was unzipped (detailPackDir): as BUILDING.txt says, inside an extra
            // folder (Windows' Extract All), without its top folder; and not at all
            namespace fs = std::filesystem;
            const std::string probe = gDetailed.list.empty() ? std::string("x.png") : gDetailed.list.front().image;
            const fs::path t = fs::temp_directory_path() / "voxelrpg_packdir_test";
            std::error_code ec;
            fs::remove_all(t, ec);
            auto lay = [&](const fs::path& at) { fs::create_directories((at / probe).parent_path()); std::ofstream(at / probe) << "x"; };
            lay(t / "a" / "SeamlessPack1");
            lay(t / "b" / "SeamlessPack1" / "SeamlessPack1");
            lay(t / "c");
            fs::create_directories(t / "d" / "SeamlessPack1");
            auto ends = [](const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; };
            check(ends(detailPackDir((t / "a").generic_string()), "a/SeamlessPack1"), "the pack found where BUILDING.txt says");
            check(ends(detailPackDir((t / "b").generic_string()), "b/SeamlessPack1/SeamlessPack1"), "the pack found inside an extra folder (Windows' Extract All)");
            check(detailPackDir((t / "c").generic_string()) == (t / "c").generic_string(), "the pack found without its top folder");
            check(detailPackDir((t / "d").generic_string()).empty(), "no pack: none found");
            fs::remove_all(t, ec);
        }
        bool blocks = true, items = true, likes = true, names = true;
        for (const DetailedBlock& d : gDetailed.list) {
            const uint16_t id = gRegistry.getIDByName(d.block);
            if (!id) { blocks = false; std::printf("    no block %s\n", d.block.c_str()); continue; }
            const ItemDef& it = gItems.get(gItems.itemForBlock(id));
            items &= it.is(IC_BLOCK) && it.is(IC_DETAILED);
            likes &= gRegistry.getIDByName(d.like) != 0 && (gDetailed.find(d.like) < 0 ||
                (d.like == d.block && d.image.empty() && d.pattern == "limewash"));
            names &= gDetailed.find(d.block) >= 0;
        }
        check(blocks, "each is a block");
        check(items, "each block's item: placeable, in the Detailed Blocks tab (IC_DETAILED)");
        check(likes, "each uses a plain fallback or its own untextured limewash color");
        int plainBlocks = 0;
        for (uint16_t i : gItems.inCategory(IC_BLOCK)) plainBlocks += !gItems.get(i).is(IC_DETAILED);
        check(plainBlocks > 100, "the old blocks are still in Blocks (" + std::to_string(plainBlocks) + ")");
        // in the hammer: every family has its detailed materials, each built of its own block
        auto type = [&](const char* n) -> const StructureType* { const uint16_t t = gStructures.find(n); return t ? gStructures.get(t) : nullptr; };
        const StructureType* w = type("grey_ashlar_wall_8");
        check(w && w->inBuildMenu && w->displayName.find("Grey Ashlar") == 0, "a Grey Ashlar wall, in the build menu (" + (w ? w->displayName : std::string("none")) + ")");
        check(type("red_shingles_roof_8x8") && type("straw_thatch_roof_8x8"), "shingle and thatch roofs");
        check(type("herringbone_floor_floor_8") && type("grey_pavers_floor_8"), "herringbone and paver floors");
        check(type("river_stone_foundation") && type("cream_plaster_timber_wall_8") && type("oak_boards_plinth_wall_8"), "foundations, timber and plinth walls");
        check(type("planks_wall_8") == nullptr && type("plank_wall_8") != nullptr, "the old materials keep their names");
        // built of its own block
        if (w) {
            const uint16_t ash = gRegistry.getIDByName("grey_ashlar");
            int own = 0;
            for (uint16_t b : w->shape(0, 0).data) own += b == ash;
            check(own > 100, "a Grey Ashlar wall is built of grey_ashlar (" + std::to_string(own) + " voxels)");
        }
        // drawn: a code past the atlas's columns, its layer back out of it
        for (int layer : { 0, 7, 23, 239, 240, 300 }) {
            uint8_t tx = 0, ty = 0;
            detailTile(layer, tx, ty);
            check(tx >= 16 && ty * 240 + tx - 16 == layer, "layer " + std::to_string(layer) + " in a vertex's tile and back");
        }
    }

    {
        auto id=gStructures.find("coast_sign");
        auto* placed=sm.place(id,A+glm::ivec3(0,30,0),1,EditSource::Command,0,
                              "out=sea_view;in=neon_pink;h=2;w=3");
        ed.flush();
        const std::string spec=placed?placed->spec:"";
        std::stringstream saved;
        sm.write(saved);
        sm.read(saved);
        bool restored=false;
        sm.forEachInstance([&](const StructureInstance& piece){
            if(piece.type!=id) return;
            auto& shape=gStructures.shape(id,piece.spec,0,piece.rot);
            restored=!spec.empty() && piece.spec==spec && shape.size==glm::ivec3(2,12,96)
                && std::count(shape.data.begin(),shape.data.end(),gRegistry.getIDByName("mango_paint"))==96*12;
        });
        check(restored,"a rotated custom neon sign survives structure save and reload");
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
