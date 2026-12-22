#pragma once
#include "../chunk/TerrainGenerator.h"
#include "IslandGenerator.h"
#include "FlatGenerator.h"
#include "DungeonGenerator.h"
#include "SkyGenerator.h"
#include "StarterGenerator.h"
#include "ValleyGenerator.h"
#include "SliceGenerator.h"
#include "PocketGenerator.h"
#include "CaribbeanGenerator.h"
#include <memory>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// World types
// ══════════════════════════════════════════════════════════
// Chosen on the New World screen and saved in world.vxrp.
// Adding a type: an entry in the enum and the three tables
// below, and a generator class (derive from TerrainGenerator
// and override column / getSurfaceY / treeInCell / spawn).
//
//   Classic — endless-style rolling hills and forest
//   Island  — one designed island: a mountain quarter, plains,
//             a volcanic coast and a forest with a swamp,
//             joined by a river and a road (worldgen/BiomeCollapse.h)
//   Single biome — one biome all over, at the Classic size, with
//             the features that belong to it. For trying out a
//             biome's ground, blocks and decorations
//   Flat    — a level field at the Classic size, no structures;
//             trees, plants and decor each on or off, any ground
//             block (worldgen/FlatGenerator.h). For test worlds
//   Dungeon — solid rock with a dungeon grown from tiles through it
//             (worldgen/DungeonGenerator.h, docs/world/dungeons.md): you
//             arrive in its portal room. For walking one before the
//             portals that lead to them exist
//   Mushroom Islands — islands floating over a void, laid out by
//             data/worlds/mushroom_islands.toml (worldgen/SkyGenerator.h,
//             ROADMAP "Mushroom Islands"): you start on a small island
//             by its portal. Falling into the void kills
//   Valley  — Headwater Valley: a valley ringed by mountains, one river
//             winding up from the gate to a high lake, biome cells
//             (worldgen/ValleyChart.h, ValleyGenerator.h). You start by
//             the river inside the gate
//   Vertical Slice — a test map to lay all our features out on: lakes
//             joined by wide roads in maple country ringed by mountains,
//             the Hollow round the mystery lake (worldgen/SliceChart.h,
//             SliceGenerator.h). The large island's size. You start by
//             the starter lake
//   Vertical Slice 2 — an island in the sea: the spawn on a wide beach in one
//             corner, the land climbing to the big lake's cliff-top plateau in the
//             opposite one, lakes, mountains, rivers, roads; biomes by height
//             (worldgen/SliceChart2.h, SliceGenerator version 2). The first
//             slice's places carry over. Its Glimmer portal start
//             (Slice2Glimmer): the first seed up from the one given whose world
//             has a Glimmer meadow, the gate home in its middle, you arriving
//             by it (Eddie, 2026-12-13: an unlock, later)
enum class WorldType : uint8_t { Classic = 0, Island = 1, SingleBiome = 2, Flat = 3, Dungeon = 4, Sky = 5, Starter = 6, Valley = 7, Slice = 8,
                                 Slice2 = 9, Slice2Glimmer = 10, Pocket = 11, Caribbean = 12, Slice3 = 13, COUNT };   // (Pocket: a corrupted pocket world, worldgen/PocketGenerator.h)
// Slice 2 and what's made by its rules (Slice 3: a smaller island, its size and its trails' windiness chosen, little beach)
inline bool isSlice2(WorldType t) { return t == WorldType::Slice2 || t == WorldType::Slice2Glimmer || t == WorldType::Slice3; }

inline const char* worldTypeKey(WorldType t) {
    return t == WorldType::Slice3 ? "slice3" : t == WorldType::Caribbean ? "caribbean" : t == WorldType::Island ? "island" : t == WorldType::SingleBiome ? "single" : t == WorldType::Flat ? "flat" :
           t == WorldType::Dungeon ? "dungeon" : t == WorldType::Sky ? "sky" : t == WorldType::Starter ? "starter" :
           t == WorldType::Valley ? "valley" : t == WorldType::Slice ? "slice" : t == WorldType::Slice2 ? "slice2" :
           t == WorldType::Slice2Glimmer ? "slice2_glimmer" : t == WorldType::Pocket ? "pocket" : "classic";
}
inline const char* worldTypeName(WorldType t) {
    return t == WorldType::Slice3 ? "Vertical Slice 3" : t == WorldType::Caribbean ? "Caribbean Village" : t == WorldType::Island ? "Island" : t == WorldType::SingleBiome ? "One biome" : t == WorldType::Flat ? "Flat" :
           t == WorldType::Dungeon ? "Dungeon" : t == WorldType::Sky ? "Mushroom Islands" : t == WorldType::Starter ? "Starter Island" :
           t == WorldType::Valley ? "Valley" : t == WorldType::Slice ? "Vertical Slice" : t == WorldType::Slice2 ? "Vertical Slice 2" :
           t == WorldType::Slice2Glimmer ? "Vertical Slice 2 (Glimmer portal)" : t == WorldType::Pocket ? "Corrupted pocket world" : "Classic";
}
inline WorldType worldTypeFromKey(const std::string& k) {
    return k == "slice3" ? WorldType::Slice3 : k == "caribbean" ? WorldType::Caribbean : k == "island" ? WorldType::Island : k == "single" ? WorldType::SingleBiome : k == "flat" ? WorldType::Flat :
           k == "dungeon" ? WorldType::Dungeon : k == "sky" ? WorldType::Sky : k == "starter" ? WorldType::Starter :
           k == "valley" ? WorldType::Valley : k == "slice" ? WorldType::Slice : k == "slice2" ? WorldType::Slice2 :
           k == "slice2_glimmer" ? WorldType::Slice2Glimmer : k == "pocket" ? WorldType::Pocket : WorldType::Classic;
}
// What a world type is, in a line (New World screen)
inline const char* worldTypeBlurb(WorldType t) {
    switch (t) {
    case WorldType::Caribbean: return "Palm-lined resort with shops, a pier, 30 apartment rooms and 20 hotel rooms.";
    case WorldType::Island:      return "One designed island: mountains, plains, coast, forest and swamp.";
    case WorldType::SingleBiome: return "One biome all over, with its own features.";
    case WorldType::Flat:        return "A level field with no structures. A base for testing.";
    case WorldType::Dungeon:     return "An undead crypt grown from tiles, boxed in by rock. You start in its portal room.";
    case WorldType::Sky:         return "Floating mushroom islands over a void. You start by a portal on a small island.";
    case WorldType::Starter:     return "A small floating island to start from: a lake, a home, a portal. The seed changes its shape, the trees and the lake.";
    case WorldType::Valley:      return "A valley ringed by mountains. Follow the river up from the gate to the high lake.";
    case WorldType::Slice:       return "The test map: six lakes joined by wide roads through maple country, ringed by mountains.";
    case WorldType::Slice3:      return "Slice 2's places on a smaller island, with little beach.";
    case WorldType::Slice2:
    case WorldType::Slice2Glimmer: return "An island in the sea: from a wide beach the land climbs past lakes, rivers and mountains to the big lake's plateau.";
    default:                     return "Rolling hills and forest.";
    }
}
// Does a world type shape its ground with erosion and the
// World Settings sliders (Island, One biome)
inline bool worldTypeShaped(WorldType t) { return t == WorldType::Island || t == WorldType::SingleBiome; }

// The biomes a single-biome world can be (every land biome)
inline std::vector<int> singleBiomeChoices() {
    std::vector<int> out;
    for (const auto& t : island::tiles())
        if (!island::isSeaBiome(t.biome)) out.push_back(t.biome);
    return out;
}

// A Glimmer portal world's seed: the first from `seed` up (as Slice 2 reads it) whose
// world has a Glimmer meadow; `seed` itself if none in 200 does (slice2::glimmerSeed)
inline uint64_t slice2GlimmerSeed(uint64_t seed) {
    int s = (int)(seed % 1000000007ull);
    if (!s) s = (int)slice2::DEFAULT_SEED;
    const int g = slice2::glimmerSeed(s);
    return g >= 0 ? (uint64_t)g : seed;
}

// World size in chunks on each side
constexpr int CLASSIC_WORLD_SIZE = 32;
constexpr int ISLAND_SIZES[3]    = { 72, 96, 128 };   // small, medium, large
inline const char* islandSizeName(int s) {
    return s <= 72 ? "Small" : s <= 96 ? "Medium" : "Large";
}

inline int worldSizeFor(WorldType t, int requested) {
    if (t == WorldType::Caribbean) return 32;
    if (t == WorldType::Dungeon) return DungeonGenerator::SIZE_CHUNKS;
    if (t == WorldType::Sky) return SkyGenerator::sizeChunks();
    if (t == WorldType::Starter) return SkyGenerator::sizeChunks(StarterGenerator::LAYOUT);
    if (t == WorldType::Valley) return ValleyGenerator::SIZE_CHUNKS;
    if (t == WorldType::Slice || isSlice2(t)) return SliceGenerator::SIZE_CHUNKS;
    if (t == WorldType::Pocket) return std::max(requested, SliceGenerator::SIZE_CHUNKS);   // (the size of the world it came from)
    if (t != WorldType::Island) return CLASSIC_WORLD_SIZE;
    for (int s : ISLAND_SIZES) if (requested <= s) return s;
    return ISLAND_SIZES[2];
}

// How the ground of an Island or One biome world is shaped
// (New World screen, saved with the world)
enum class TerrainStyle : uint8_t { GuidedRivers = 0, NaturalRivers = 1, NoErosion = 2, COUNT };
inline const char* terrainStyleKey(TerrainStyle s) {
    return s == TerrainStyle::NaturalRivers ? "natural" : s == TerrainStyle::NoErosion ? "plain" : "guided";
}
inline const char* terrainStyleName(TerrainStyle s) {
    return s == TerrainStyle::NaturalRivers ? "Natural rivers" : s == TerrainStyle::NoErosion ? "No erosion" : "Guided rivers";
}
inline TerrainStyle terrainStyleFromKey(const std::string& k) {
    return k == "natural" ? TerrainStyle::NaturalRivers : k == "plain" ? TerrainStyle::NoErosion : TerrainStyle::GuidedRivers;
}

// The generator for a world
//   biome — single-biome worlds: which biome
//   bakeCache — file to keep the eroded ground in ("" = none)
//   flat — flat worlds: the field's options
//   valleyStyle — valley worlds: their style (valley::Style; WorldSaveManager getValleyStyle)
//   flushBanks — valley worlds: banks flush with their water (WorldSaveManager getFlushBanks)
inline std::unique_ptr<TerrainGenerator> makeGenerator(WorldType t, uint64_t seed, int size, int biome = -1,
                                                       TerrainStyle style = TerrainStyle::GuidedRivers,
                                                       const std::string& bakeCache = "",
                                                       const WorldGenParams& params = WorldGenParams(),
                                                       const FlatOptions& flat = FlatOptions(),
                                                       int valleyStyle = 0, bool flushBanks = true) {
    if (t == WorldType::Flat)
        return std::make_unique<FlatGenerator>((int)seed, size, flat);
    if (t == WorldType::Dungeon)
        return std::make_unique<DungeonGenerator>(seed, size, "crypt");
    if (t == WorldType::Sky)
        return std::make_unique<SkyGenerator>(seed, size);
    if (t == WorldType::Caribbean) return std::make_unique<CaribbeanGenerator>((int)(seed % 1000000), size);
    if (t == WorldType::Starter)
        return std::make_unique<StarterGenerator>(seed, size);
    if (t == WorldType::Valley)
        return std::make_unique<ValleyGenerator>(seed, size, valleyStyle, flushBanks);
    if (t == WorldType::Slice)
        return std::make_unique<SliceGenerator>(seed, size);
    if (t == WorldType::Slice3) {
        const slice2::Params P = slice2::params3((int)(seed % 1000000007ull), params.sliceSize, params.sliceTrails);
        return std::make_unique<SliceGenerator>(seed, size, 2, false, &P);
    }
    if (isSlice2(t))
        return std::make_unique<SliceGenerator>(seed, size, 2, t == WorldType::Slice2Glimmer);
    if (t == WorldType::Pocket)
        return std::make_unique<PocketGenerator>(seed, size);
    IslandOptions opt;
    opt.bakeCache    = bakeCache;
    opt.params       = params;
    opt.erosion      = style != TerrainStyle::NoErosion;
    opt.guidedRivers = style != TerrainStyle::NaturalRivers;
    if (t == WorldType::Island)
        return std::make_unique<IslandGenerator>((int)(seed % 1000000), size, -1, opt);
    if (t == WorldType::SingleBiome)
        return std::make_unique<IslandGenerator>((int)(seed % 1000000), size, biome >= 0 ? biome : island::Forest, opt);
    return std::make_unique<TerrainGenerator>((int)seed);
}
