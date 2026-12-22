#pragma once
#include <unordered_map>
#include <functional>
#if defined(_MSC_VER)
#include <intrin.h>     // (_BitScanForward64: Mesher lowBit; not windows.h)
#endif
#include <cstdint>
#include <glm/glm.hpp>
#include <cstring>
#include <memory>
#include <vector>
#include "chunk/Chunk.h"
#include "voxel/VoxelRegistry.h"
#include "game/DetailedBlocks.h"
#include "render/ResourcePack.h"
#include "render/SmoothMesher.h"
#include "render/LeafCards.h"
#include "render/CrownMesher.h"
#include "render/TubeMesher.h"
#include "world/TreeSkeleton.h"

// ══════════════════════════════════════════════════════════
// Greedy chunk mesher — CPU only
// ══════════════════════════════════════════════════════════
// Turns voxel data into a triangle list. Nothing in this file
// touches OpenGL, so it runs on worker threads (and would run
// on a headless server). The GPU side lives in ChunkMesh.h.
//
// Greedy meshing merges neighbouring faces of the same block
// into one big rectangle. A flat 128 × 128 grass surface is
// 16,384 separate faces drawn naively — here it is 1 quad.

// ── Face directions ───────────────────────────────────────
// Stored in every vertex. The shader uses it to pick the
// face shade and how the texture is laid across the face.
enum Face : uint8_t {
    FACE_TOP    = 0,   // +Y
    FACE_BOTTOM = 1,   // -Y
    FACE_NORTH  = 2,   // +Z
    FACE_SOUTH  = 3,   // -Z
    FACE_WEST   = 4,   // -X
    FACE_EAST   = 5,   // +X
};

// ── Vertex — 8 bytes ──────────────────────────────────────
// Position is in voxels relative to the chunk corner (0..128),
// so it fits in a byte. No UVs are stored: the shader works
// them out from the position, which is what lets one large
// quad repeat its texture every few voxels.
struct ChunkVertex {
    uint8_t x, y, z;
    uint8_t face;          // Face enum
    uint8_t tileX, tileY;  // which tile in the atlas grid
    uint8_t pad0, pad1;
};

// ── Mesh data produced by the mesher ──────────────────────
// One vertex array holding two ranges:
//   [0, opaqueCount)             solid blocks — drawn with
//                                back-face culling
//   [opaqueCount, size())        cut-out blocks (leaves) —
//                                drawn two-sided so you see
//                                the far side through the gaps
struct ChunkMeshData {
    std::vector<ChunkVertex> vertices;   // solid, then cut-out, then panes
    SmoothMesh smooth;                   // the smooth ground (render/SmoothMesher.h), drawn with its own shader
    std::vector<leafcards::Vertex> cards;   // leaf cards over the crowns (render/LeafCards.h), their own shader
    uint32_t cardStart[leafcards::GROUPS + 1] = {};   // the cards by which way they face (LeafCards.h groupOf)
    crown::Mesh crown;                   // the crowns' soft middles under the cards (render/CrownMesher.h)
    uint32_t opaqueCount = 0;
    uint32_t paneCount = 0;              // after the cut-outs: see-through sheets (window glass)
    uint32_t waterCount = 0;             // the last ones: the water's top with waves (drawn after the solid world)
    uint32_t plantCount = 0;             // the cut-outs' middle ones: plants (crossed pictures; they cast no shadow)
    uint32_t cardLeafCount = 0;          // the cut-outs' last ones: leaf cubes under cards (skipped near: the crowns and
                                         // cards stand in for them; ChunkMesh::drawCutout)
    // the solid range by face direction (Face order): faceStart[f] to
    // faceStart[f + 1]; a camera wholly on the back side of a section's
    // faces of one direction skips them (ChunkMesh::drawOpaque)
    uint32_t faceStart[7] = { 0, 0, 0, 0, 0, 0, 0 };
    // where water falls over an edge two or more voxels (a waterfall): every
    // other voxel along the lip, the foot of the fall (x, z the column it
    // lands in, y where it lands; section-local) and w its drop. For the
    // spray (Settings > Waterfalls; main.cpp) (Claude, 2026-12-03)
    std::vector<glm::vec4> falls;

    uint32_t quadCount() const {
        return (uint32_t)vertices.size() / 6;
    }
};

// ── Per-block render info ─────────────────────────────────
// A snapshot of what the mesher needs from the block registry
// and the active resource pack, indexed by block ID. Built on
// the main thread, then shared read-only with the workers.
struct BlockRenderInfo {
    uint8_t tileX[6] = {0,0,0,0,0,0};   // atlas tile per Face
    uint8_t tileY[6] = {0,0,0,0,0,0};
    bool    opaque   = false;   // completely hides what is behind it
    bool    cutout   = false;   // has see-through pixels (leaves)
    bool    canopyCloth = false;
    bool    scheduled = false;
    bool    neon     = false;
    bool    glow     = false;   // gives off light: drawn at full brightness
    bool    sprite   = false;   // crossed flat pictures (flowers, reeds), not a cube
    bool    floats   = false;   // a water plant's: rides the waves (ChunkMesher::floatCell; with Water: Waves)
    bool    pane     = false;   // one see-through sheet through the voxel (window glass)
    bool    smooth   = false;   // ground drawn as the smooth skin (render/SmoothMesher.h; only when Ground: Smooth)
    int8_t  card     = -1;      // leaves drawn as cards of this cluster (render/LeafCards.h; only when Leaves: Cards)
    bool    tube     = false;   // a log drawn as a round trunk (render/TubeMesher.h; only when Trunks: Round): no cube faces, not opaque to the mesher
    uint16_t cubeTwin = 0;      // a tube's stand-in drawn as the plain cube (a built log: no leaves on it), past the registry's ids
    uint8_t spriteW  = 1;       // voxels wide
    uint8_t spanW    = 1, spanH = 1;   // atlas tiles the picture covers
    int8_t  detail   = -1;      // its detailed picture's layer (game/DetailedBlocks.h; Settings > Building textures), -1 its tiles
};

struct BlockRenderTable {
    std::vector<BlockRenderInfo> blocks;
    // the smooth ground's tables (render/SmoothMesher.h), by block id
    bool anySmooth = false;
    // Settings > Water: Waves: the water's top cut into a grid of 2-voxel
    // cells that the shader can move (ChunkMesher::emitWaterTop)
    bool waterWaves = false;
    // Settings > Leaves: Cards: leaf blocks with a card get cards (render/LeafCards.h)
    bool leafCards = false;
    int crownStep = 1;          // the crowns' blobs on a grid of this many voxels (Settings > Crown blobs: 1 fine, 2 coarse)
    // Settings > Trunks: Round: logs with tube set (render/TubeMesher.h)
    bool anyTube = false;
    // leave out the leaf cubes under cards (cardLeafCount 0) where a section has its cards and
    // its crowns' blob: when no setting would draw them (main.cpp dropCardLeaves). They were 83%
    // of a forest column's meshes (25 of 31 MB: tests/stream_bench.cpp), built and uploaded unseen
    bool dropCardLeaves = false;
    size_t registrySize = 0;    // the registry's ids; past them, the round logs' cube twins
    std::vector<uint8_t> solidById, smoothById;
    std::vector<std::array<uint8_t, 4>> groundTiles;
    smooth::Tables smoothTables() const { smooth::Tables t; t.solid = &solidById; t.smooth = &smoothById; t.tiles = &groundTiles; return t; }

    const BlockRenderInfo& get(uint16_t id) const {
        return blocks[id < blocks.size() ? id : 0];
    }

    //   panes   false: glass drawn as plain cubes (Settings → Glass: Plain)
    //   smooth  true: ground blocks as one smooth skin (Settings → Ground: Smooth)
    static std::shared_ptr<const BlockRenderTable> build(
            const VoxelRegistry&       registry,
            const ResourcePackManager& packs,
            bool                       panes = true,
            bool                       smoothGround = false,
            bool                       waterWaves = false,
            bool                       leafCards = false,
            int                        crownStep = 1,
            bool                       roundTrunks = false,
            bool                       dropCardLeaves = false,
            bool                       detailed = true) {      // Settings > Building textures: the detailed blocks' own pictures
        auto table = std::make_shared<BlockRenderTable>();
        table->dropCardLeaves = dropCardLeaves;
        table->crownStep = crownStep == 2 ? 2 : 1;
        table->blocks.resize(std::max<size_t>(registry.size(), 1));
        table->waterWaves = waterWaves;

        for (size_t id = 1; id < registry.size(); id++) {
            const VoxelTypeDef& def = registry.get((uint16_t)id);
            FaceUV uv = packs.getFaceUV(def.name);

            BlockRenderInfo& info = table->blocks[id];
            info.opaque = (def.opacity == VoxelOpacity::Full);
            info.cutout = (def.opacity == VoxelOpacity::Partial);
            info.glow   = def.glows();
            info.floats = def.floats && waterWaves;
            info.canopyCloth = def.name.rfind("canopy_",0)==0;
            info.scheduled = def.name=="downlight_amber" || def.name=="pier_amber";
            info.neon = def.name.rfind("neon_", 0) == 0 && info.glow;
            info.sprite  = def.sprite;
            info.spriteW = def.spriteWidth;
            info.pane    = def.pane && panes;
            if (info.pane) info.opaque = info.cutout = false;
            info.spanW   = (uint8_t)uv.spanW;
            info.spanH   = (uint8_t)uv.spanH;
            if (info.sprite) info.opaque = info.cutout = false;

            info.tileX[FACE_TOP]    = (uint8_t)uv.topX;
            info.tileY[FACE_TOP]    = (uint8_t)uv.topY;
            info.tileX[FACE_BOTTOM] = (uint8_t)uv.botX;
            info.tileY[FACE_BOTTOM] = (uint8_t)uv.botY;
            for (int f = FACE_NORTH; f <= FACE_EAST; f++) {
                info.tileX[f] = (uint8_t)uv.sideX;
                info.tileY[f] = (uint8_t)uv.sideY;
            }
            info.smooth = smoothGround && def.smooth && info.opaque;
            if (detailed && info.opaque && !info.sprite) info.detail = (int8_t)gDetailed.drawn(def.name);
            info.card = leafCards && info.cutout ? def.leafCard : (int8_t)-1;
            if (info.card >= 0) table->leafCards = true;
            // a log (log_y, log_x, log_z, dark_log, ...): drawn round, its neighbours'
            // faces and the smooth ground's skin drawn as if it were open
            const bool isLog = def.name == "log_y" || def.name == "log_x" || def.name == "log_z" ||
                               (def.name.size() > 4 && def.name.compare(def.name.size() - 4, 4, "_log") == 0);
            if (roundTrunks && isLog && info.opaque && !info.smooth) { info.tube = true; info.opaque = false; table->anyTube = true; }
        }
        // each round log's cube twin (the ids after the registry's): the logs of
        // something built stay cubes (ChunkMesher::treeTrunks swaps them in)
        table->registrySize = table->blocks.size();
        if (table->anyTube) {
            const size_t reg = table->blocks.size();
            for (size_t id = 1; id < reg; id++) {
                if (!table->blocks[id].tube) continue;
                BlockRenderInfo twin = table->blocks[id];
                twin.tube = false; twin.opaque = true;
                table->blocks[id].cubeTwin = (uint16_t)table->blocks.size();
                table->blocks.push_back(twin);
            }
        }
        const size_t n = table->blocks.size();
        table->solidById.assign(n, 0); table->smoothById.assign(n, 0); table->groundTiles.assign(n, { 0, 0, 0, 0 });
        for (size_t id = 1; id < n; id++) {
            const BlockRenderInfo& b = table->blocks[id];
            table->solidById[id] = b.opaque ? 1 : 0;
            table->smoothById[id] = b.smooth ? 1 : 0;
            table->groundTiles[id] = { b.tileX[FACE_TOP], b.tileY[FACE_TOP], b.tileX[FACE_BOTTOM], b.tileY[FACE_BOTTOM] };
            table->anySmooth |= b.smooth;
        }
        return table;
    }
};

// ── Everything one mesh job needs ─────────────────────────
// One 128³ section plus its six neighbours, so faces on the
// border are hidden when the neighbour covers them. A null
// side neighbour (edge of the world) or a null section above
// (top of the world) reads as air; below the bottom section
// is treated as solid, since nobody can look up from there.
// A box of world voxels drawn as air (the build camera's cutaway:
// the walls of a building cut down to see into it). Inclusive
struct MeshCut { glm::ivec3 lo{ 0 }, hi{ -1 }; };

struct MeshInput {
    glm::ivec3 origin{ 0 };                 // the section's first voxel, world (for cuts)
    std::shared_ptr<const std::vector<MeshCut>> cuts;
    std::shared_ptr<const RleData> center;
    std::shared_ptr<const RleData> west;    // column at cx - 1
    std::shared_ptr<const RleData> east;    // column at cx + 1
    std::shared_ptr<const RleData> south;   // column at cz - 1
    std::shared_ptr<const RleData> north;   // column at cz + 1
    std::shared_ptr<const RleData> above;   // section sy + 1
    std::shared_ptr<const RleData> below;   // section sy - 1
    bool bottomOfWorld = false;
    std::shared_ptr<const BlockRenderTable> table;
    // the 27 sections round this one, for the smooth ground (null: not wanted)
    std::shared_ptr<const smooth::Around> around;
    // the trees the generator grew near here (round trunks: world/TreeSkeleton.h; null: none known)
    std::shared_ptr<const trees::Places> trees;
};

class ChunkMesher {
public:
    // Build the mesh for one chunk. Thread-safe: uses only
    // its inputs and per-thread scratch memory.
    // (tests turn it off to compare: the same mesh either way)
    static inline bool skipBuried = true;
    static inline bool plainSweep = false;      // (every voxel tested in the sweeps, as before)

    // Every voxel of the section opaque, and every voxel within reach round it
    static bool buried(const MeshInput& in) {
        const BlockRenderTable& T = *in.table;
        auto allOpaque = [&](const RleData& r) { for (uint16_t t : r.types) if (!T.get(t).opaque || T.get(t).card >= 0) return false; return true; };   // (leaf cards and crowns draw inside leaves)
        if (!allOpaque(*in.center)) return false;
        const int Dm = DIM;
        // the band of a neighbour (dx, dy, dz) within h of this section, all opaque
        auto band = [&](const RleData* r, int dx, int dy, int dz, int h) {
            if (allOpaque(*r)) return true;
            auto span = [&](int d, int& lo, int& hi) { lo = d < 0 ? Dm - h : 0; hi = d > 0 ? h - 1 : Dm - 1; if (d == 0) { lo = 0; hi = Dm - 1; } };
            int x0, x1, y0, y1, z0, z1;
            span(dx, x0, x1); span(dy, y0, y1); span(dz, z0, z1);
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) for (int z = z0; z <= z1; z++)
                { const BlockRenderInfo& b = T.get(r->at((uint32_t)Chunk::index(x, y, z))); if (!b.opaque || b.card >= 0) return false; }
            return true;
        };
        if (in.around) {
            const int h = smooth::HALO;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++) {
                if (!dx && !dy && !dz) continue;
                const RleData* r = (*in.around)[(size_t)((dy + 1) * 9 + (dx + 1) * 3 + (dz + 1))].get();
                if (!r) { if (dy == -1 && in.bottomOfWorld) continue; return false; }   // (open air; under the world: solid)
                if (!band(r, dx, dy, dz, h)) return false;
            }
            return true;
        }
        const RleData* nb[6] = { in.west.get(), in.east.get(), in.below.get(), in.above.get(), in.south.get(), in.north.get() };
        const int off[6][3] = { {-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1} };
        for (int i = 0; i < 6; i++) {
            if (!nb[i]) { if (i == 2 && in.bottomOfWorld) continue; return false; }
            if (!band(nb[i], off[i][0], off[i][1], off[i][2], 1)) return false;
        }
        return true;
    }

    static void build(const MeshInput& in, ChunkMeshData& out) {
        out.vertices.clear();
        out.smooth.clear();
        out.cards.clear();
        out.crown.clear();
        for (auto& c : out.cardStart) c = 0;
        out.opaqueCount = 0;
        out.paneCount = 0;
        out.waterCount = 0;
        for (uint32_t& f : out.faceStart) f = 0;
        if (!in.center || !in.table) return;

        // A chunk that is one single run is all one block.
        // All air (very common high up) has nothing to draw.
        if (in.center->types.size() == 1 &&
            in.center->types[0] == BLOCK_AIR)
            return;

        // Solid rock with solid rock on every side shows no
        // face at all — very common deep under a mountain
        auto solid = [&](const std::shared_ptr<const RleData>& r) {
            return r && r->types.size() == 1 &&
                   in.table->get(r->types[0]).opaque;
        };
        if (solid(in.center) && solid(in.west) && solid(in.east) &&
            solid(in.south) && solid(in.north) && solid(in.above) &&
            (in.bottomOfWorld || solid(in.below)))
            return;

        // Buried: every voxel opaque, and so is every voxel round it that the
        // cubes (1 voxel) or the smooth ground (its halo) would look at. No face
        // shows and the ground's skin is nowhere near: nothing to build. Deep
        // rock under the ground costs as much as the surface to mesh otherwise
        // (2026-12-04: 33-46 ms a section for nothing)
        if (skipBuried && !in.cuts && buried(in)) return;

        Scratch& s = scratch();
        fillVolume(in, s);
        if (in.cuts) applyCuts(in, s);
        // round trunks: which logs are a tree's (round) and which something built's (their cube twins)
        // round trunks: the trees' whole rods drawn as tubes, every other log as cubes (treeTrunks)
        s.trunks.clear();
        if (in.table->anyTube) treeTrunks(in, *in.table, s, &s.trunks);
        // (rowBits: after the leaf cards, below)

        const BlockRenderTable& table = *in.table;
        s.cutout.clear();
        s.cardLeaves.clear();
        s.plants.clear();
        s.water.clear();

        // any water here or just over the edge (the shore's overlap: emitShore)
        s.anyWater = false;
        if (table.waterWaves)
            for (uint16_t v : s.vol) if (v == BLOCK_WATER) { s.anyWater = true; break; }
        // The smooth ground: its density first (ground blocks inside it
        // show no cube faces), its skin after the cubes
        const uint8_t* hide = nullptr;
        bool smoothHere = false;
        if (table.anySmooth && in.around)
            for (uint16_t t : in.center->types) if (table.get(t).smooth) { smoothHere = true; break; }
        if (smoothHere) {
            s.smooth.density(s.vol.data(), pidx, *in.around, in.bottomOfWorld, table.smoothTables());
            hide = s.smooth.dens.data();
        }

        // leaf cards over the crowns (Settings > Leaves: Cards), before the cubes: they read only
        // the voxels, and with them made, the leaf cubes under them can be left out of the sweep
        // when nothing would draw them (BlockRenderTable::dropCardLeaves)
        if (table.leafCards) {
            bool any = false;
            for (uint16_t t : in.center->types) if (table.get(t).card >= 0) { any = true; break; }
            if (any)
                leafcards::build(DIM, in.origin.x, in.origin.y, in.origin.z,
                    [&](int x, int y, int z) { return (int)table.get(s.vol[(size_t)pidx(x, y, z)]).card; },
                    [&](int x, int y, int z, uint8_t& tx, uint8_t& ty) { const BlockRenderInfo& b = table.get(s.vol[(size_t)pidx(x, y, z)]); tx = b.tileX[FACE_TOP]; ty = b.tileY[FACE_TOP]; },
                    [&](int x, int y, int z) { return s.vol[(size_t)pidx(x, y, z)] == BLOCK_AIR; },
                    out.cards, out.cardStart);
            // the crowns' soft middles (reading up to 4 voxels into the sections round: crown::HALO)
            if (any) {
                auto blockAt = [&](int x, int y, int z) -> uint16_t {
                    if (x >= -1 && y >= -1 && z >= -1 && x <= DIM && y <= DIM && z <= DIM) return s.vol[(size_t)pidx(x, y, z)];
                    if (!in.around) return BLOCK_AIR;
                    const int sx = x < 0 ? 0 : x >= DIM ? 2 : 1, sy = y < 0 ? 0 : y >= DIM ? 2 : 1, sz = z < 0 ? 0 : z >= DIM ? 2 : 1;
                    const RleData* r = (*in.around)[(size_t)(sy * 9 + sx * 3 + sz)].get();
                    if (!r) return BLOCK_AIR;
                    return r->at((uint32_t)Chunk::index(x - (sx - 1) * DIM, y - (sy - 1) * DIM, z - (sz - 1) * DIM));
                };
                crown::build(DIM,
                    [&](int x, int y, int z) { return table.get(blockAt(x, y, z)).card >= 0; },
                    [&](int x, int y, int z, uint8_t& tx, uint8_t& ty) { const BlockRenderInfo& b = table.get(blockAt(x, y, z)); tx = b.tileX[FACE_TOP]; ty = b.tileY[FACE_TOP]; },
                    out.crown, table.crownStep);
            }
        }

        s.skipCardLeaves = table.dropCardLeaves && !out.cards.empty() && !out.crown.verts.empty();
        rowBits(s, table, s.skipCardLeaves);

        // (in Face order, each direction's start kept: faceStart)
        //            normal  u  v   sign  face
        out.faceStart[FACE_TOP] = (uint32_t)out.vertices.size();
        sweep(s, table, 1,    2, 0,  +1,   FACE_TOP,    out.vertices, hide);
        out.faceStart[FACE_BOTTOM] = (uint32_t)out.vertices.size();
        sweep(s, table, 1,    2, 0,  -1,   FACE_BOTTOM, out.vertices, hide);
        out.faceStart[FACE_NORTH] = (uint32_t)out.vertices.size();
        sweep(s, table, 2,    0, 1,  +1,   FACE_NORTH,  out.vertices, hide);
        out.faceStart[FACE_SOUTH] = (uint32_t)out.vertices.size();
        sweep(s, table, 2,    0, 1,  -1,   FACE_SOUTH,  out.vertices, hide);
        out.faceStart[FACE_WEST] = (uint32_t)out.vertices.size();
        sweep(s, table, 0,    1, 2,  -1,   FACE_WEST,   out.vertices, hide);
        out.faceStart[FACE_EAST] = (uint32_t)out.vertices.size();
        sweep(s, table, 0,    1, 2,  +1,   FACE_EAST,   out.vertices, hide);
        out.faceStart[6] = (uint32_t)out.vertices.size();

        if (smoothHere) s.smooth.skin(s.vol.data(), pidx, table.smoothTables(), out.smooth);
        // (the round trunks after it: the skin starts the smooth mesh afresh)
        if (!s.trunks.idx.empty()) {
            const uint32_t base = (uint32_t)out.smooth.verts.size();
            out.smooth.verts.insert(out.smooth.verts.end(), s.trunks.verts.begin(), s.trunks.verts.end());
            for (uint32_t i : s.trunks.idx) out.smooth.idx.push_back(base + i);
        }
        // round trunks (Settings > Trunks: Round): the logs here and round about traced into tubes
        sprites(in, s, table, smoothHere ? &s.smooth : nullptr);
        s.panes.clear();
        panes(in, s, table);

        // Solid quads first, cut-out quads after, see-through panes last
        out.opaqueCount = (uint32_t)out.vertices.size();
        out.vertices.insert(out.vertices.end(),
                            s.cutout.begin(), s.cutout.end());
        out.plantCount = (uint32_t)s.plants.size();
        out.vertices.insert(out.vertices.end(), s.plants.begin(), s.plants.end());
        out.cardLeafCount = (uint32_t)s.cardLeaves.size();
        out.vertices.insert(out.vertices.end(), s.cardLeaves.begin(), s.cardLeaves.end());
        out.paneCount = (uint32_t)s.panes.size();
        out.vertices.insert(out.vertices.end(), s.panes.begin(), s.panes.end());
        if (!s.water.empty()) shoreDistances(in, s);
        findFalls(s, out.falls);
        out.waterCount = (uint32_t)s.water.size();
        out.vertices.insert(out.vertices.end(), s.water.begin(), s.water.end());
    }

    // Round trunks, for tests: how many of this section's logs a tube stands
    // in for and how many are drawn as cubes (treeTrunks' choice)
    static std::pair<int, int> trunkChoice(const MeshInput& in) {
        Scratch& s = scratch();
        fillVolume(in, s);
        int round = 0, cubes = 0;
        if (in.table->anyTube) treeTrunks(in, *in.table, s, nullptr, &round, &cubes);
        return { round, cubes };
    }

private:
    // The chunk is copied into a volume padded by one voxel on
    // every side. The padding holds the neighbours' border
    // voxels, so the mesher never needs a bounds check.
    static constexpr int DIM = VOXEL_DIM;      // chunk size
    static constexpr int PAD = VOXEL_DIM + 2;  // padded size

    // Distance between neighbouring voxels along X, Y, Z in
    // the padded array (Y-major, same as Chunk)
    static constexpr int STRIDE[3] = { PAD, PAD * PAD, 1 };

    static int pidx(int x, int y, int z) {
        return ((y + 1) * PAD + (x + 1)) * PAD + (z + 1);
    }

    struct Scratch {
        std::vector<uint16_t>    flat;     // chunk expanded from RLE
        std::vector<uint16_t>    vol;      // padded volume
        std::vector<uint16_t>    mask;     // one slice of faces
        std::vector<ChunkVertex> cutout;   // two-sided quads
        std::vector<ChunkVertex> cardLeaves;   // leaf cubes under cards (after the other cut-outs: a range of their own)
        bool skipCardLeaves = false;           // (this section: leave them out, its cards and blob made: build)
        std::vector<ChunkVertex> plants;       // the plants' pictures (between the two: the sun's maps skip them)
        std::vector<ChunkVertex> panes;    // see-through sheets
        std::vector<ChunkVertex> water;    // the water's top with waves
        bool anyWater = false;             // any water in the padded volume (the shore's overlap: emitShore)
        smooth::Mesher smooth;             // the smooth ground's working memory
        // The padded volume as bits, a row of z (130 voxels: bit z + 1) per (y, x)
        // (rowBits; read by sweep). draw: a block whose cube faces can show; opq:
        // opaque; smo: smooth ground; cube: an opaque cube block that isn't ground
        struct Bits { uint64_t w[3]; };
        std::vector<Bits> draw, opq, smo, cube;
        std::vector<uint8_t> idFlags;      // per block id: the four, as bits 0-3
        SmoothMesh trunks;                 // this section's round trunks (treeTrunks), added after the skin
    };
    static int rowOf(int x, int y) { return (y + 1) * PAD + (x + 1); }
    // The lowest set bit's place (c not 0)
    static int lowBit(uint64_t c) {
#if defined(_MSC_VER)
        unsigned long i; _BitScanForward64(&i, c); return (int)i;
#else
        return __builtin_ctzll(c);
#endif
    }
    // The volume's rows as bits (after fillVolume and the cuts)
    // (skipCarded: the leaf cubes under cards show no faces at all: Scratch::skipCardLeaves)
    static void rowBits(Scratch& s, const BlockRenderTable& table, bool skipCarded = false) {
        const size_t nid = table.blocks.size();
        s.idFlags.assign(nid, 0);
        for (size_t id = 1; id < nid; id++) {
            const BlockRenderInfo& b = table.blocks[id];
            const bool hidden = skipCarded && b.cutout && b.card >= 0;
            s.idFlags[id] = (uint8_t)((!b.sprite && !b.pane && !b.tube && !hidden ? 1 : 0) | (b.opaque ? 2 : 0) | (b.smooth ? 4 : 0) |
                                      (b.opaque && !b.smooth && !b.sprite && !b.pane ? 8 : 0));
        }
        if (nid) s.idFlags[0] = (uint8_t)(table.blocks[0].opaque ? 2 : 0);   // (air: never drawn; opaque only if the table says)
        const size_t rows = (size_t)PAD * PAD;
        s.draw.resize(rows); s.opq.resize(rows); s.smo.resize(rows); s.cube.resize(rows);
        const uint16_t* vol = s.vol.data();
        for (size_t r = 0; r < rows; r++) {
            Scratch::Bits d{}, o{}, m{}, c{};
            const uint16_t* row = vol + r * PAD;
            for (int b = 0; b < PAD; b++) {
                const uint16_t id = row[b];
                const uint8_t f = id < nid ? s.idFlags[id] : s.idFlags.empty() ? 0 : s.idFlags[0];
                if (!f) continue;
                const uint64_t bit = 1ull << (b & 63);
                const int w = b >> 6;
                if (f & 1) d.w[w] |= bit;
                if (f & 2) o.w[w] |= bit;
                if (f & 4) m.w[w] |= bit;
                if (f & 8) c.w[w] |= bit;
            }
            s.draw[r] = d; s.opq[r] = o; s.smo[r] = m; s.cube[r] = c;
        }
    }

    // Round trunks (world/TreeSkeleton.h, render/TubeMesher.h). The trees the
    // generator grew near this section (MeshInput::trees) are drawn from
    // their recipes' rods. A rod is whole when none of its voxels is air (a
    // chop takes them out; a voxel under the ground was never wood and
    // doesn't count): a whole rod's voxels are hidden (its tube stands in
    // their place), and every other log here (a broken rod's, something
    // built, a tree the generator didn't grow) is swapped in the padded
    // volume for its cube twin (BlockRenderTable::cubeTwin). Then this
    // section's pieces of the whole rods go into its smooth mesh. false: no
    // logs near, nothing done
    static bool treeTrunks(const MeshInput& in, const BlockRenderTable& table, Scratch& s, SmoothMesh* out, int* tubeLogs = nullptr, int* cubeLogs = nullptr) {
        auto sectionAt = [&](int dx, int dy, int dz) -> const RleData* {
            if (in.around) return (*in.around)[(size_t)((dy + 1) * 9 + (dx + 1) * 3 + (dz + 1))].get();
            if (!dx && !dy && !dz) return in.center.get();     // (no neighbours given: the faces' ones)
            if (dy == 0 && dz == 0) return dx < 0 ? in.west.get() : in.east.get();
            if (dx == 0 && dz == 0) return dy < 0 ? in.below.get() : in.above.get();
            if (dx == 0 && dy == 0) return dz < 0 ? in.south.get() : in.north.get();
            return nullptr;
        };
        auto hasTube = [&](const RleData* r) { if (r) for (uint16_t t : r->types) if (table.get(t).tube) return true; return false; };
        // (the padded volume reaches the section and its faces' neighbours)
        const int o6[6][3] = { {-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1} };
        bool logsNear = hasTube(in.center.get());
        for (int f = 0; f < 6 && !logsNear; f++) logsNear = hasTube(sectionAt(o6[f][0], o6[f][1], o6[f][2]));
        if (!logsNear) return false;
        // a world voxel (section-local) as the 27 sections have it; -1: out of reach
        auto blockAt = [&](glm::ivec3 p) -> int {
            if (p.x < -DIM || p.y < -DIM || p.z < -DIM || p.x >= 2 * DIM || p.y >= 2 * DIM || p.z >= 2 * DIM) return -1;
            const int sx = p.x < 0 ? -1 : p.x >= DIM ? 1 : 0, sy = p.y < 0 ? -1 : p.y >= DIM ? 1 : 0, sz = p.z < 0 ? -1 : p.z >= DIM ? 1 : 0;
            const RleData* r = sectionAt(sx, sy, sz);
            if (!r) return -1;
            return r->at((uint32_t)Chunk::index(p.x - sx * DIM, p.y - sy * DIM, p.z - sz * DIM));
        };
        // the padded volume's voxels covered by a whole rod
        std::unordered_map<int, int> covered;     // pidx -> 1
        std::vector<uint8_t> whole;
        auto barkOf = [&](uint16_t id) -> int {
            const BlockRenderInfo& b = table.get(id);
            return (int)b.tileX[FACE_NORTH] | (((int)b.tileY[FACE_NORTH] + 1) << 8);
        };
        if (in.trees) {
            const glm::ivec3 o = in.origin;
            for (const trees::Place& tp : *in.trees) {
                if (!tp.sk) continue;
                const trees::Skeleton& sk = *tp.sk;
                const glm::ivec3 b = tp.base - o;          // the base, section-local
                // (near this section at all: its padded volume, or a piece starting in it)
                if (b.x + sk.hi.x < -2 || b.y + sk.hi.y < -2 || b.z + sk.hi.z < -2 ||
                    b.x + sk.lo.x > DIM + 1 || b.y + sk.lo.y > DIM + 1 || b.z + sk.lo.z > DIM + 1) continue;
                whole.assign(sk.limbs.size(), 1);
                for (size_t li = 0; li < sk.limbs.size(); li++) {
                    if (!table.get(sk.limbs[li].id).tube) { whole[li] = 0; continue; }     // (a wood that isn't a log block: cubes)
                    for (const decor::Vox& v : sk.limbs[li].vox)
                        if (blockAt(b + glm::ivec3(v.dx, v.dy, v.dz)) == (int)BLOCK_AIR) { whole[li] = 0; break; }
                }
                for (size_t li = 0; li < sk.limbs.size(); li++) {
                    if (!whole[li]) continue;
                    for (const decor::Vox& v : sk.limbs[li].vox) {
                        const glm::ivec3 p = b + glm::ivec3(v.dx, v.dy, v.dz);
                        if (p.x >= -1 && p.y >= -1 && p.z >= -1 && p.x <= DIM && p.y <= DIM && p.z <= DIM) covered[pidx(p.x, p.y, p.z)] = 1;
                    }
                }
                if (out) tubes::draw(sk, glm::vec3(b), DIM, whole, barkOf, *out);
            }
        }
        // every other log in the padded volume: its cube twin
        int tubeN = 0, cubeN = 0;
        auto visit = [&](int dx, int dy, int dz) {
            const RleData* r = sectionAt(dx, dy, dz);
            if (!hasTube(r)) return;
            uint32_t start = 0;
            for (size_t k = 0; k < r->ends.size(); start = r->ends[k], k++) {
                if (!table.get(r->types[k]).tube) continue;
                for (uint32_t i = start; i < r->ends[k]; i++) {
                    const int z = (int)(i % DIM), x = (int)((i / DIM) % DIM), y = (int)(i / (DIM * DIM));
                    const glm::ivec3 p(x + dx * DIM, y + dy * DIM, z + dz * DIM);
                    if (p.x < -1 || p.y < -1 || p.z < -1 || p.x > DIM || p.y > DIM || p.z > DIM) continue;
                    const int pi = pidx(p.x, p.y, p.z);
                    const bool inSection = !dx && !dy && !dz;
                    if (covered.count(pi)) { tubeN += inSection; continue; }
                    uint16_t& v = s.vol[(size_t)pi];
                    if (v == r->types[k]) v = table.get(v).cubeTwin;       // (not cut away)
                    cubeN += inSection;
                }
            }
        };
        visit(0, 0, 0);
        for (int f = 0; f < 6; f++) visit(o6[f][0], o6[f][1], o6[f][2]);
        if (tubeLogs) *tubeLogs = tubeN;
        if (cubeLogs) *cubeLogs = cubeN;
        return true;
    }

    // One set of buffers per thread, reused for every chunk
    static Scratch& scratch() {
        static thread_local Scratch s;
        if (s.vol.empty()) {
            s.flat.resize((size_t)VOXEL_COUNT);
            s.vol.resize((size_t)PAD * PAD * PAD);
            s.mask.resize((size_t)DIM * DIM);
        }
        return s;
    }

    static void applyCuts(const MeshInput& in, Scratch& s) {
        for (const MeshCut& c : *in.cuts) {
            glm::ivec3 lo = glm::max(c.lo - in.origin, glm::ivec3(-1)), hi = glm::min(c.hi - in.origin, glm::ivec3(DIM));
            if (lo.x > hi.x || lo.y > hi.y || lo.z > hi.z) continue;
            for (int y = lo.y; y <= hi.y; y++)
                for (int x = lo.x; x <= hi.x; x++)
                    std::memset(&s.vol[(size_t)pidx(x, y, lo.z)], 0, (size_t)(hi.z - lo.z + 1) * sizeof(uint16_t));
        }
    }

    static void fillVolume(const MeshInput& in, Scratch& s) {
        std::memset(s.vol.data(), 0,
                    s.vol.size() * sizeof(uint16_t));

        // Centre chunk — copy row by row into the padded volume
        in.center->expand(s.flat.data());
        for (int y = 0; y < DIM; y++)
        for (int x = 0; x < DIM; x++) {
            std::memcpy(&s.vol[(size_t)pidx(x, y, 0)],
                        &s.flat[(size_t)Chunk::index(x, y, 0)],
                        DIM * sizeof(uint16_t));
        }

        // Neighbour borders — just the one layer that touches us
        for (int y = 0; y < DIM; y++)
        for (int i = 0; i < DIM; i++) {
            if (in.west)
                s.vol[(size_t)pidx(-1, y, i)] = in.west->at(
                    (uint32_t)Chunk::index(DIM - 1, y, i));
            if (in.east)
                s.vol[(size_t)pidx(DIM, y, i)] = in.east->at(
                    (uint32_t)Chunk::index(0, y, i));
            if (in.south)
                s.vol[(size_t)pidx(i, y, -1)] = in.south->at(
                    (uint32_t)Chunk::index(i, y, DIM - 1));
            if (in.north)
                s.vol[(size_t)pidx(i, y, DIM)] = in.north->at(
                    (uint32_t)Chunk::index(i, y, 0));
        }
        // The layers above and below
        for (int x = 0; x < DIM; x++)
        for (int z = 0; z < DIM; z++) {
            if (in.above)
                s.vol[(size_t)pidx(x, DIM, z)] = in.above->at(
                    (uint32_t)Chunk::index(x, 0, z));
            if (in.below)
                s.vol[(size_t)pidx(x, -1, z)] = in.below->at(
                    (uint32_t)Chunk::index(x, DIM - 1, z));
            else if (in.bottomOfWorld)
                s.vol[(size_t)pidx(x, -1, z)] = BLOCK_STONE;
        }
    }

    // Mesh every face pointing one way.
    //   n      axis the faces point along (0 = X, 1 = Y, 2 = Z)
    //   u, v   the two axes spanning the face — always chosen
    //          so that u × v = +n (a right-handed set)
    //   sign   +1 or -1: which way along n the faces point
    static void sweep(Scratch& s,
                      const BlockRenderTable& table,
                      int n, int u, int v,
                      int sign, uint8_t face,
                      std::vector<ChunkVertex>& opaqueOut,
                      const uint8_t* hide = nullptr) {
        const uint16_t* vol  = s.vol.data();
        uint16_t*       mask = s.mask.data();
        const int sn = STRIDE[n], su = STRIDE[u], sv = STRIDE[v];
        const int origin   = pidx(0, 0, 0);
        const int toNeighbour = sign * sn;

        // Whether a voxel's face shows: id is its block, other the one beside it
        auto showAt = [&](int idx) -> bool {
            uint16_t id    = vol[idx];
            uint16_t other = vol[idx + toNeighbour];
            bool show = false;
            if (id != BLOCK_AIR && id != other) {
                // Visible if the neighbour is air, or
                // is something you can see through.
                // Sprites draw no cube faces, and water
                // doesn't wall off a reed standing in it.
                const BlockRenderInfo& oi = table.get(other);
                show = ((other == BLOCK_AIR) || !oi.opaque) &&
                       !table.get(id).sprite && !table.get(id).pane && !table.get(id).tube &&
                       !(id == BLOCK_WATER && oi.sprite);
                // with waves, a river stepping down a level: the two tops meet in
                // a slope (waterCorner), which covers the step's side
                if (show && table.waterWaves && id == BLOCK_WATER && n != 1 && other == BLOCK_AIR &&
                    vol[idx + toNeighbour - STRIDE[1]] == BLOCK_WATER)
                    show = false;
                // ... and a shore a level under the water: its edge slopes down to it
                // (waterCorner, DRY_LOW) instead of standing as a wall
                if (show && table.waterWaves && id == BLOCK_WATER && n != 1 && (other == BLOCK_AIR || oi.sprite) &&
                    vol[idx + toNeighbour - STRIDE[1]] != BLOCK_AIR && vol[idx + toNeighbour - STRIDE[1]] != BLOCK_WATER &&
                    table.get(vol[idx + toNeighbour - STRIDE[1]]).opaque && vol[idx + STRIDE[1]] != BLOCK_WATER)
                    show = false;
                // smooth ground: the skin draws it (all of it is inside)
                if (show && hide && table.get(id).smooth) show = false;
                // a cube block against smooth ground: the skin can dip under
                // its edge (a trunk on a slope), so that face shows, unless
                // the ground there is buried deep (the density's index is the
                // padded volume's)
                if (!show && hide && other != BLOCK_AIR && oi.smooth && !table.get(id).smooth &&
                    !table.get(id).sprite && !table.get(id).pane && table.get(id).opaque && hide[idx + toNeighbour] < 118)
                    show = true;
            }
            return show;
        };
        // Which voxels could show a face, 64 at a time (Scratch::Bits): a block
        // whose faces can show beside one that isn't opaque, or a cube beside
        // smooth ground. Every face showAt would show is among them, so only those
        // are looked at (2026-12-04: the six sweeps had tested every voxel)
        auto candidates = [&](const Scratch::Bits& d, const Scratch::Bits& c, const Scratch::Bits& o, const Scratch::Bits& m, int w) {
            return d.w[w] & ~o.w[w] | (hide ? c.w[w] & m.w[w] : 0ull);
        };
        static constexpr uint64_t KEEP[3] = { ~1ull, ~0ull, 1ull };   // (bits 1..128: z 0..127)
        // a row's bits moved one voxel along z (+1: bit b holds bit b + 1)
        auto shifted = [](const Scratch::Bits& a, int by) {
            Scratch::Bits o{};
            if (by > 0) { o.w[0] = (a.w[0] >> 1) | (a.w[1] << 63); o.w[1] = (a.w[1] >> 1) | (a.w[2] << 63); o.w[2] = a.w[2] >> 1; }
            else        { o.w[0] = a.w[0] << 1; o.w[1] = (a.w[1] << 1) | (a.w[0] >> 63); o.w[2] = (a.w[2] << 1) | (a.w[1] >> 63); }
            return o;
        };

        for (int slice = 0; slice < DIM; slice++) {
            // ── Which voxels in this slice show a face? ───
            bool any = false;
            std::memset(mask, 0, (size_t)DIM * DIM * sizeof(uint16_t));
            auto test = [&](int x, int y, int z, int i, int j) {
                const int idx = pidx(x, y, z);
                if (showAt(idx)) { mask[j * DIM + i] = vol[idx]; any = true; }
            };
            if (plainSweep) {                   // (every voxel, as before: smooth_test compares)
                for (int j = 0; j < DIM; j++) for (int i = 0; i < DIM; i++) {
                    const int idx = origin + slice * sn + j * sv + i * su;
                    if (showAt(idx)) { mask[j * DIM + i] = vol[idx]; any = true; }
                }
            } else if (n == 1) {                // top / bottom: y = slice; i along z, j along x
                for (int x = 0; x < DIM; x++) {
                    const int r = rowOf(x, slice), nr = rowOf(x, slice + sign);
                    for (int w = 0; w < 3; w++) {
                        uint64_t c = candidates(s.draw[r], s.cube[r], s.opq[nr], s.smo[nr], w) & KEEP[w];
                        while (c) { const int b = w * 64 + lowBit(c); c &= c - 1; test(x, slice, b - 1, b - 1, x); }
                    }
                }
            } else if (n == 0) {                // west / east: x = slice; i along y, j along z
                for (int y = 0; y < DIM; y++) {
                    const int r = rowOf(slice, y), nr = rowOf(slice + sign, y);
                    for (int w = 0; w < 3; w++) {
                        uint64_t c = candidates(s.draw[r], s.cube[r], s.opq[nr], s.smo[nr], w) & KEEP[w];
                        while (c) { const int b = w * 64 + lowBit(c); c &= c - 1; test(slice, y, b - 1, y, b - 1); }
                    }
                }
            } else {                            // north / south: z = slice; i along x, j along y
                const int b = slice + 1, w = b >> 6;
                const uint64_t bit = 1ull << (b & 63);
                for (int y = 0; y < DIM; y++)
                    for (int x = 0; x < DIM; x++) {
                        const int r = rowOf(x, y);
                        if (!(s.draw[r].w[w] & bit) && !(s.cube[r].w[w] & bit)) continue;
                        const Scratch::Bits o = shifted(s.opq[r], sign), m = shifted(s.smo[r], sign);
                        if (candidates(s.draw[r], s.cube[r], o, m, w) & bit) test(x, y, slice, x, y);
                    }
            }
            if (!any) continue;
            bool waterHere = false;                 // (a water top in this slice)

            // ── Merge faces into the largest rectangles ───
            for (int j = 0; j < DIM; j++)
            for (int i = 0; i < DIM; ) {
                uint16_t id = mask[j * DIM + i];
                if (id == 0) { i++; continue; }

                // Neon needs a connection mask per visible cell. Its four
                // neighbors come from the padded volume, including across sections.
                const BlockRenderInfo& cell = table.get(id);
                if (cell.neon) {
                    int p[3]; p[n]=slice; p[u]=i; p[v]=j;
                    const int right = n == 0 ? 2 : 0, down = n == 1 ? 2 : 1;
                    auto joins = [&](int axis, int step) {
                        p[axis] += step;
                        bool match = s.vol[(size_t)pidx(p[0],p[1],p[2])] == id;
                        p[axis] -= step;
                        return match;
                    };
                    const int dx = face == 3 || face == 5 ? -1 : 1;
                    const int dy = n == 1 ? 1 : -1;
                    const int links = int(joins(right,-dx)) | (joins(right,dx)<<1) |
                                      (joins(down,-dy)<<2) | (joins(down,dy)<<3);
                    emitQuad(opaqueOut,n,u,v,sign,face,slice,i,j,1,1,
                             cell.tileX[face],cell.tileY[face],uint8_t(3 | (links<<2)));
                    mask[j * DIM + i++] = 0;
                    continue;
                }
                // A water plant: voxel by voxel, so every corner is shared and it bends with the water without a crack
                if (cell.floats) {
                    int p[3]; p[n]=slice; p[u]=i; p[v]=j;
                    const size_t from = opaqueOut.size();
                    emitQuad(opaqueOut,n,u,v,sign,face,slice,i,j,1,1,cell.tileX[face],cell.tileY[face],uint8_t(cell.glow ? 1 : 0));
                    floatCell(s, table, opaqueOut, from, p[0], p[1], p[2]);
                    mask[j * DIM + i++] = 0;
                    continue;
                }
                // Grow along u
                int w = 1;
                while (i + w < DIM &&
                       mask[j * DIM + i + w] == id) w++;

                // Grow along v while the whole row matches
                int h = 1;
                while (j + h < DIM) {
                    const uint16_t* row = mask + (j + h) * DIM + i;
                    int k = 0;
                    while (k < w && row[k] == id) k++;
                    if (k < w) break;
                    h++;
                }

                const BlockRenderInfo& info = table.get(id);
                if (table.waterWaves && face == FACE_TOP && id == BLOCK_WATER) {
                    emitWaterTop(s, table, s.water, slice, i, j, w, h, info.tileX[face], info.tileY[face]);
                    waterHere = true;
                    for (int jj = j; jj < j + h; jj++) std::memset(mask + jj * DIM + i, 0, (size_t)w * sizeof(uint16_t));
                    i += w;
                    continue;
                }
                uint8_t ftx = info.tileX[face], fty = info.tileY[face];
                if (info.detail >= 0) detailTile(info.detail, ftx, fty);      // (its own picture: chunk.frag's detailed path)
                if (!(s.skipCardLeaves && info.cutout && info.card >= 0))     // (the cards and blob stand in for them: dropCardLeaves)
                emitQuad(info.cutout ? (info.card >= 0 ? s.cardLeaves : s.cutout) : opaqueOut,
                         n, u, v, sign, face,
                         slice, i, j, w, h,
                         ftx, fty,
                         (uint8_t)((info.canopyCloth ? 16 : info.scheduled ? 33 : info.glow ? 1 : 0) | (info.cutout ? 128 : 0) | (info.card >= 0 ? 64 : 0)));   // (bit 7: leaves, bit 6: under cards: Settings > Leaves)

                // Mark the merged area as done
                for (int jj = j; jj < j + h; jj++)
                    std::memset(mask + jj * DIM + i, 0,
                                (size_t)w * sizeof(uint16_t));
                i += w;
            }
            // (the shore's overlap on this section's land, even when the water is
            // all in the next section: its own mesher doesn't reach this side)
            if (face == FACE_TOP && table.waterWaves && s.anyWater)
                emitShore(s, table, s.water, slice, table.get(BLOCK_WATER).tileX[FACE_TOP], table.get(BLOCK_WATER).tileY[FACE_TOP]);
        }
    }

    // ── Panes ─────────────────────────────────────────────
    // Window glass: one flat sheet through the middle of each pane
    // voxel instead of a cube, turned along the wall it's set in (the
    // way with more solid or pane neighbours either side). Runs along
    // a row are one quad. face 8: the sheet spans x and y, at z + 0.5
    // (the shader adds the half); face 9: spans z and y, at x + 0.5.
    // Drawn after everything solid, two-sided, see-through
    // (shaders/chunk.frag)
    static void panes(const MeshInput& in, Scratch& s, const BlockRenderTable& table) {
        const RleData& r = *in.center;
        bool any = false;
        for (uint16_t t : r.types) if (table.get(t).pane) { any = true; break; }
        if (!any) return;
        auto solidish = [&](uint16_t id) { return id != BLOCK_AIR && (table.get(id).opaque || table.get(id).pane); };
        auto alongX = [&](int x, int y, int z) {
            int nx = solidish(s.vol[(size_t)pidx(x - 1, y, z)]) + solidish(s.vol[(size_t)pidx(x + 1, y, z)]);
            int nz = solidish(s.vol[(size_t)pidx(x, y, z - 1)]) + solidish(s.vol[(size_t)pidx(x, y, z + 1)]);
            return nx >= nz;
        };
        auto quad = [&](uint8_t face, int x0, int y0, int z0, int x1, int y1, int z1, const BlockRenderInfo& info) {
            auto v = [&](int x, int y, int z) {
                return ChunkVertex{ (uint8_t)x, (uint8_t)y, (uint8_t)z, face, info.tileX[FACE_NORTH], info.tileY[FACE_NORTH],
                                    (uint8_t)(info.glow ? 1 : 0), 0 };
            };
            ChunkVertex a = v(x0, y0, z0), b = v(x1, y0, z1), c = v(x1, y1, z1), d = v(x0, y1, z0);
            s.panes.insert(s.panes.end(), { a, b, c, a, c, d });
        };
        for (int y = 0; y < DIM; y++) {
            // sheets along x: runs along x in each z row
            for (int z = 0; z < DIM; z++)
                for (int x = 0; x < DIM;) {
                    uint16_t id = s.vol[(size_t)pidx(x, y, z)];
                    if (!table.get(id).pane || !alongX(x, y, z)) { x++; continue; }
                    int x1 = x + 1;
                    while (x1 < DIM && s.vol[(size_t)pidx(x1, y, z)] == id && alongX(x1, y, z)) x1++;
                    quad(8, x, y, z, x1, y + 1, z, table.get(id));
                    x = x1;
                }
            // sheets along z
            for (int x = 0; x < DIM; x++)
                for (int z = 0; z < DIM;) {
                    uint16_t id = s.vol[(size_t)pidx(x, y, z)];
                    if (!table.get(id).pane || alongX(x, y, z)) { z++; continue; }
                    int z1 = z + 1;
                    while (z1 < DIM && s.vol[(size_t)pidx(x, y, z1)] == id && !alongX(x, y, z1)) z1++;
                    quad(9, x, y, z, x, y + 1, z1, table.get(id));
                    z = z1;
                }
        }
    }

    // ── Sprites ───────────────────────────────────────────
    // A stack of one sprite block is one picture: two quads
    // crossing on the diagonals of its footprint, as tall as the
    // stack, drawn two-sided with the cut-outs. Vertex layout:
    //   x, z   position + 8 (a 3-wide footprint pokes out of the
    //          chunk by one voxel)
    //   face   6 or 7 (which diagonal)
    //   pad0   bit 0 glow, bit 1 mirror the picture, bits 2-3 half
    //          the footprint's width (so the shader can find the
    //          plant's middle: its off-grid nudge and wind), bits 4-7
    //          this corner's height above the plant's root (voxels,
    //          0-15: counting other sprite blocks under the stack, so
    //          a flower head on a stem bends with the stem's top)
    //   pad1   bit 0 corner u, bit 1 corner v (top),
    //          bits 2-3 tiles wide - 1, bits 4-6 tiles tall - 1
    //   face   bits 0-3: 6 or 7; bits 4-7: with the smooth ground, how far
    //          the plant is lifted onto the skin ((n - 8) / 8 voxels; 0 none)
    //   lifted onto the skin, the first corner (bottom, u 0; the one each
    //   triangle ends on, so GL's flat values come from it) carries the
    //   skin's normal there instead of its height above the root (0 anyway):
    //   pad0 bits 4-7 and pad1 bit 7, smooth::groundCode (lit like the slope)
    static void sprites(const MeshInput& in, Scratch& s, const BlockRenderTable& table, const smooth::Mesher* sm = nullptr) {
        const RleData& r = *in.center;
        bool any = false;
        for (uint16_t t : r.types) if (table.get(t).sprite) { any = true; break; }
        if (!any) return;
        uint32_t start = 0;
        for (size_t k = 0; k < r.ends.size(); k++) {
            uint32_t end = r.ends[k];
            uint16_t id = r.types[k];
            const BlockRenderInfo& info = table.get(id);
            if (info.sprite)
                for (uint32_t i = start; i < end; i++) {
                    int z = (int)(i % DIM), x = (int)((i / DIM) % DIM), y = (int)(i / (DIM * DIM));
                    if (s.vol[(size_t)pidx(x, y, z)] != id) continue;          // cut away (MeshCut)
                    if (s.vol[(size_t)pidx(x, y - 1, z)] == id) continue;      // not the bottom of a stack
                    int h = 1;
                    while (y + h <= DIM && s.vol[(size_t)pidx(x, y + h, z)] == id) h++;
                    int k2 = info.spriteW / 2;
                    int x0 = x - k2 + 8, x1 = x + 1 + k2 + 8, z0 = z - k2 + 8, z1 = z + 1 + k2 + 8;
                    uint32_t hsh = (uint32_t)(x * 73856093) ^ (uint32_t)(z * 19349663) ^ (uint32_t)(y * 83492791);
                    uint8_t p0 = (uint8_t)((info.glow ? 1 : 0) | ((hsh >> 7) & 1 ? 2 : 0) | ((k2 & 3) << 2));
                    // how far the stack stands above the plant's root (sprite blocks of any kind below it)
                    int rootDepth = 0;
                    while (rootDepth < 15 && y - 1 - rootDepth >= -1 && table.get(s.vol[(size_t)pidx(x, y - 1 - rootDepth, z)]).sprite) rootDepth++;
                    uint8_t span = (uint8_t)(((info.spanW - 1) & 3) << 2 | ((info.spanH - 1) & 7) << 4);
                    // standing on smooth ground: onto the skin, where it crosses this column
                    uint8_t lift = 0;
                    int ground = 0;                              // (smooth::groundCode of the skin under it)
                    if (sm && table.get(s.vol[(size_t)pidx(x, y - 1, z)]).smooth) {
                        for (int k = std::max(-1, y - 3); k <= std::min(DIM - 1, y + 1); k++) {
                            const float d0 = sm->density(x, k, z), d1 = sm->density(x, k + 1, z);
                            if (d0 > smooth::ISO && d1 <= smooth::ISO) {
                                float h = (float)k + 0.5f + (d0 - smooth::ISO) / (d0 - d1);
                                sm->skinHeight(x, k, z, h);              // (the drawn skin's height, where it was made)
                                const int code = (int)std::lround(std::clamp(h - (float)y, -0.875f, 0.875f) * 8.0f) + 8;
                                lift = (uint8_t)(std::clamp(code, 1, 15) << 4);
                                glm::vec3 gn;
                                if (sm->skinNormal(x, k, z, gn)) ground = smooth::groundCode(gn);
                                break;
                            }
                        }
                    }
                    auto quad = [&](uint8_t face, int ax, int az, int bx, int bz) {
                        auto v = [&](int cu, int cv) {
                            return ChunkVertex{ (uint8_t)(cu ? bx : ax), (uint8_t)(y + (cv ? h : 0)), (uint8_t)(cu ? bz : az),
                                                (uint8_t)(face | lift), info.tileX[FACE_NORTH], info.tileY[FACE_NORTH],
                                                (uint8_t)(p0 | (std::min(15, rootDepth + (cv ? h : 0)) << 4)),
                                                (uint8_t)(span | (cu ? 1 : 0) | (cv ? 2 : 0)) };
                        };
                        ChunkVertex a = v(0, 0), b = v(1, 0), c = v(1, 1), d = v(0, 1);
                        if (lift) {                              // (the skin's normal on the first corner)
                            a.pad0 = (uint8_t)((a.pad0 & 0x0F) | ((ground & 15) << 4));
                            a.pad1 = (uint8_t)(a.pad1 | ((ground >> 4) << 7));
                        }
                        s.plants.insert(s.plants.end(), { b, c, a, c, d, a });   // (each ends on a: flat values from it)
                    };
                    quad(6, x0, z0, x1, z1);
                    quad(7, x0, z1, x1, z0);
                }
            start = end;
        }
    }

    // ── The water's top, for waves (Settings > Water: Waves) ──
    // A merged rectangle of water top (y = slice, z from i, x from j) cut
    // into cells on the even voxels (world-aligned, so sections meet) that
    // the shader moves (shaders/chunk.vert). Each corner carries, in pad0:
    //   bit 1      a wave surface corner
    //   bits 2-3   how deep the water under it is (0: 1 voxel, 1: 2-3,
    //              2: 4-7, 3: 8 or more)
    //   bits 4-5   how many of the 4 columns round the corner aren't water
    //              (0: open; the waves die toward the shore)
    // and in pad1 (not the edge nudge other faces have there):
    //   bit 0      over land: none of the 4 columns is water (the shore's
    //              overlap, emitShore: faded out)
    //   bits 1-5   the corner's height off the slice's top, in twelfths + 12:
    //              the average top of the water columns round it, so where a
    //              river steps down a level the two meet in a slope (rapids)
    // (from voxels next to the corner only, which both sections at a seam
    // can see: the surface never cracks there)
    static constexpr int DRY_LOW = -2;
    static int waterLevel(const BlockRenderTable& table, const uint16_t* vol, int x, int y, int z) {
        // the top of the water in this column near slice y, off y: 1 (its top
        // is y + 1), 2 (a level up), 0 (a level down), -1 (no water there),
        // DRY_LOW: no water, but its ground a level down (open at y, solid
        // under): a shore lower than the water (the water's edge slopes down
        // to it rather than standing as a wall)
        auto at = [&](int yy) { return yy >= -1 && yy <= DIM ? vol[(size_t)pidx(x, yy, z)] : (uint16_t)BLOCK_AIR; };
        const uint16_t a = at(y), up = at(y + 1);
        if (a == BLOCK_WATER) {
            if (up != BLOCK_WATER) return 1;
            if (y + 2 <= DIM && at(y + 2) != BLOCK_WATER) return 2;
            return -1;                                  // (deep under the top: not a surface here)
        }
        const uint16_t below = at(y - 1);
        if (a == BLOCK_AIR && below == BLOCK_WATER) return 0;
        if ((a == BLOCK_AIR || table.get(a).sprite) && below != BLOCK_AIR && below != BLOCK_WATER && table.get(below).opaque) return DRY_LOW;
        return -1;
    }
    static ChunkVertex waterCorner(const Scratch& s, const BlockRenderTable& table, int x, int y, int z, uint8_t tx, uint8_t ty) {
        const uint16_t* vol = s.vol.data();
        int land = 0, deep = 0, sum = 0, n = 0, wet = 0;
        for (int dx = -1; dx <= 0; dx++) for (int dz = -1; dz <= 0; dz++) {
            const int cx = std::clamp(x + dx, -1, DIM), cz = std::clamp(z + dz, -1, DIM);
            const int lv = waterLevel(table, vol, cx, y, cz);
            if (lv == DRY_LOW) { land++; n++; continue; }     // (pulls the corner down a level: sum + 0)
            if (lv < 0) { land++; continue; }
            wet++;
            sum += lv; n++;
            const int top = y + lv - 1;                 // (the column's top water voxel)
            int d = 0;
            while (d < 9 && top - d >= -1 && vol[(size_t)pidx(cx, top - d, cz)] == BLOCK_WATER) d++;
            deep = std::max(deep, d);
        }
        const int dc = deep <= 1 ? 0 : deep <= 3 ? 1 : deep <= 7 ? 2 : 3;
        const uint8_t p0 = (uint8_t)(2 | (dc << 2) | (std::min(land, 3) << 4));
        int off = 12;                                   // (twelfths + 12: 0 when all are this level)
        if (n > 0) off = (int)std::lround((float)(sum - n) * 12.0f / (float)n) + 12;
        if (wet == 0) off = 12;                         // (over land: the overlap stays level)
        const uint8_t p1 = (uint8_t)((wet == 0 ? 1 : 0) | (std::clamp(off, 0, 24) << 1));
        return ChunkVertex{ (uint8_t)x, (uint8_t)(y + 1), (uint8_t)z, FACE_TOP, tx, ty, p0, p1 };
    }
    // A water plant's voxel (blocks.toml floats = true) at x, y, z, its face just emitted from 'from' on: each corner takes
    // the water's own numbers under it, so the shader moves it exactly as it does the water there (Eddie, 2026-12-21:
    // "Water plant voxels need their own tag so they can float with the same noise as the water"). Not over water (within
    // FLOAT_OVER voxels under it): left as it is, an ordinary block's
    //   pad1 bit 6   it floats
    //   pad0 bits 2-5   as waterCorner's (depth, shore)
    static constexpr int FLOAT_OVER = 3;
    static void floatCell(const Scratch& s, const BlockRenderTable& table, std::vector<ChunkVertex>& out, size_t from, int x, int y, int z) {
        int top = y - 1;
        while (top >= -1 && y - top <= FLOAT_OVER && s.vol[(size_t)pidx(x, top, z)] != BLOCK_WATER) top--;
        if (top < -1 || y - top > FLOAT_OVER) return;
        for (size_t k = from; k < out.size(); k++) {
            ChunkVertex& c = out[k];
            c.pad0 = (uint8_t)((c.pad0 & ~0x3C) | (waterCorner(s, table, c.x, top, c.z, 0, 0).pad0 & 0x3C));
            c.pad1 = (uint8_t)((c.pad1 & 0x3F) | 0x40);
        }
    }
    static void emitWaterTop(Scratch& s, const BlockRenderTable& table, std::vector<ChunkVertex>& out, int y, int i0, int j0, int w, int h,
                             uint8_t tx, uint8_t ty) {
        // (u = z from i0, v = x from j0; the top face winds c0 c1 c2, c0 c2 c3 with
        // corners (z, x) (i, j) (i+w, j) (i+w, j+h) (i, j+h))
        // (near a shore or a step, where the corners' heights don't run straight
        // across a 2-voxel cell, its 1-voxel cells instead: no cracks against
        // the shore's 1-voxel overlap)
        auto plain = [&](const ChunkVertex& c) { return ((c.pad0 >> 4) & 3) == 0 && ((c.pad1 >> 1) & 31) == 12; };
        auto cell = [&](int xa, int za, int xb, int zb) {
            const ChunkVertex c0 = waterCorner(s, table, xa, y, za, tx, ty), c1 = waterCorner(s, table, xa, y, zb, tx, ty),
                              c2 = waterCorner(s, table, xb, y, zb, tx, ty), c3 = waterCorner(s, table, xb, y, za, tx, ty);
            out.insert(out.end(), { c0, c1, c2, c0, c2, c3 });
        };
        for (int x0 = j0; x0 < j0 + h; ) {
            const int x1 = std::min(j0 + h, (x0 / 2 + 1) * 2);
            for (int z0 = i0; z0 < i0 + w; ) {
                const int z1 = std::min(i0 + w, (z0 / 2 + 1) * 2);
                const int bx = x0 & ~1, bz = z0 & ~1;      // (the whole 2 x 2 block, so both sides of a seam decide alike)
                bool open = true;
                for (int a = 0; a <= 2 && open; a++) for (int b = 0; b <= 2 && open; b++)
                    open = plain(waterCorner(s, table, bx + a, y, bz + b, tx, ty));
                if (open) cell(x0, z0, x1, z1);
                else for (int xa = x0; xa < x1; xa++) for (int za = z0; za < z1; za++) cell(xa, za, xa + 1, za + 1);
                z0 = z1;
            }
            x0 = x1;
        }
    }
    // ── How far each corner of the water's top is from land ──
    // (Settings > Water look: Toon: the shore's foam and rings are drawn by
    // this distance, the same from any camera; Eddie, 2026-12-02: "the
    // shoreline still looks off"). The distance from the corner to the nearest
    // land column (its square), in half voxels, 0 .. 7 (3.5 voxels or more):
    //   pad0 bit 6 (bit 0 of it), pad1 bits 6-7 (bits 1-2)
    // Land at the water's level: neither water, nor open air over water (a
    // river's step down). Read up to 8 voxels into the sections round (the
    // same answer from both sides of a seam). (pad0 bit 7 stays clear: a face
    // with it is a leaf)
    // ── Waterfalls' feet (ChunkMeshData::falls) ──
    // A water voxel with open air over it (its top) beside a column open
    // two voxels down: the water falls there; down that column to where
    // it lands (the padded volume's bottom at most: a fall crossing a
    // section lands in the next one's)
    static void findFalls(const Scratch& s, std::vector<glm::vec4>& out) {
        out.clear();
        const uint16_t* vol = s.vol.data();
        const int dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int y = 0; y < DIM; y++)
        for (int x = 0; x < DIM; x++)
        for (int z = 0; z < DIM; z++) {
            if (vol[(size_t)pidx(x, y, z)] != BLOCK_WATER || vol[(size_t)pidx(x, y + 1, z)] == BLOCK_WATER) continue;
            if (((x + z) & 1) != 0) continue;           // (every other voxel along the lip)
            for (auto& d : dirs) {
                const int nx = x + d[0], nz = z + d[1];
                if (vol[(size_t)pidx(nx, y, nz)] != BLOCK_AIR || y < 1 || vol[(size_t)pidx(nx, y - 1, nz)] != BLOCK_AIR) continue;
                int fy = y - 1;
                while (fy > -1 && vol[(size_t)pidx(nx, fy, nz)] == BLOCK_AIR) fy--;
                const float drop = (float)(y + 1 - (fy + 1));
                if (drop < 2.0f) continue;
                out.push_back(glm::vec4((float)nx + 0.5f - d[0] * 0.35f, (float)(fy + 1), (float)nz + 0.5f - d[1] * 0.35f, drop));
            }
        }
    }

    static constexpr int SHORE_REACH = 8;
    static void shoreDistances(const MeshInput& in, Scratch& s) {
        auto blockAt = [&](int x, int y, int z) -> uint16_t {
            if (x >= -1 && y >= -1 && z >= -1 && x <= DIM && y <= DIM && z <= DIM) return s.vol[(size_t)pidx(x, y, z)];
            if (!in.around) return BLOCK_AIR;
            const int sx = x < 0 ? 0 : x >= DIM ? 2 : 1, sy = y < 0 ? 0 : y >= DIM ? 2 : 1, sz = z < 0 ? 0 : z >= DIM ? 2 : 1;
            const RleData* r = (*in.around)[(size_t)(sy * 9 + sx * 3 + sz)].get();
            if (!r) return BLOCK_AIR;
            return r->at((uint32_t)Chunk::index(x - (sx - 1) * DIM, y - (sy - 1) * DIM, z - (sz - 1) * DIM));
        };
        const int R = SHORE_REACH, N = DIM + 2 * R;
        int gridY = -9999;
        std::vector<uint8_t> land((size_t)N * N);
        auto buildGrid = [&](int y) {
            gridY = y;
            for (int x = -R; x < DIM + R; x++) for (int z = -R; z < DIM + R; z++) {
                const uint16_t a = blockAt(x, y, z);
                const bool wet = a == BLOCK_WATER || (a == BLOCK_AIR && blockAt(x, y - 1, z) == BLOCK_WATER);
                land[(size_t)(x + R) * N + (size_t)(z + R)] = wet ? 0 : 1;
            }
        };
        std::unordered_map<uint32_t, uint8_t> done;    // (corner -> distance code)
        for (ChunkVertex& v : s.water) {
            if ((v.pad0 & 2) == 0) continue;           // (a wave corner only)
            const int y = (int)v.y - 1, x = v.x, z = v.z;
            const uint32_t key = ((uint32_t)y << 16) | ((uint32_t)x << 8) | (uint32_t)z;
            uint8_t code;
            auto it = done.find(key);
            if (it != done.end()) code = it->second;
            else {
                if (y != gridY) buildGrid(y);
                float best = 1e9f;
                if ((v.pad1 & 1) != 0) best = 0.0f;    // (the overlap onto the land)
                for (int cx = x - R; cx < x + R && best > 0.0f; cx++)
                    for (int cz = z - R; cz < z + R; cz++) {
                        if (!land[(size_t)(cx + R) * N + (size_t)(cz + R)]) continue;
                        const float dx = (float)std::max({ cx - x, 0, x - (cx + 1) }), dz = (float)std::max({ cz - z, 0, z - (cz + 1) });
                        best = std::min(best, dx * dx + dz * dz);
                    }
                code = (uint8_t)std::min(7, (int)std::lround(std::sqrt(best) * 2.0f));
                done.emplace(key, code);
            }
            v.pad0 = (uint8_t)((v.pad0 & ~64) | ((code & 1) << 6));
            v.pad1 = (uint8_t)((v.pad1 & 0x3F) | ((code >> 1) << 6));
        }
    }

    // The shore's overlap: the water's top carried one voxel onto the land
    // round it (columns whose block at the water's height is solid, with
    // open air over it), so it laps up the beach: where the smooth ground
    // dips under it the water shows, where it rises the ground hides it (the
    // shoreline's curve); faded out toward its outer edge (pad1 bit 0). Over
    // a cube block it sits under the block's top (hidden)
    static void emitShore(Scratch& s, const BlockRenderTable& table, std::vector<ChunkVertex>& out, int y, uint8_t tx, uint8_t ty) {
        const uint16_t* vol = s.vol.data();
        for (int x = 0; x < DIM; x++)
        for (int z = 0; z < DIM; z++) {
            const uint16_t id = vol[(size_t)pidx(x, y, z)], up = vol[(size_t)pidx(x, y + 1, z)];
            const bool low = waterLevel(table, vol, x, y, z) == DRY_LOW;     // (a shore a level under the water)
            if (!low) {
                if (id == BLOCK_WATER || id == BLOCK_AIR || !table.get(id).opaque) continue;
                if (up == BLOCK_WATER || table.get(up).opaque) continue;
            }
            bool by = false;
            for (int dx = -1; dx <= 1 && !by; dx++) for (int dz = -1; dz <= 1 && !by; dz++)
                by = waterLevel(table, vol, x + dx, y, z + dz) == 1;
            if (!by) continue;
            const ChunkVertex c0 = waterCorner(s, table, x, y, z, tx, ty), c1 = waterCorner(s, table, x, y, z + 1, tx, ty),
                              c2 = waterCorner(s, table, x + 1, y, z + 1, tx, ty), c3 = waterCorner(s, table, x + 1, y, z, tx, ty);
            out.insert(out.end(), { c0, c1, c2, c0, c2, c3 });
        }
    }

    // Two triangles for one merged rectangle.
    //
    // Winding: OpenGL treats counter-clockwise triangles as
    // front faces. Because u × v = +n, walking the corners
    //   (i, j) → (i+w, j) → (i+w, j+h) → (i, j+h)
    // is counter-clockwise when seen from the +n side. Faces
    // pointing toward -n walk the corners the other way round.
    static void emitQuad(std::vector<ChunkVertex>& out,
                         int n, int u, int v,
                         int sign, uint8_t face,
                         int slice, int i, int j,
                         int w, int h,
                         uint8_t tileX, uint8_t tileY, uint8_t glow = 0) {
        // The face sits on the far side of the voxel for +n
        int plane = slice + (sign > 0 ? 1 : 0);

        // pad1: which way this corner sits on the quad's edges, per
        // world axis (bit 2a: on an edge along axis a, bit 2a+1: the
        // high side). The shader nudges every corner a hair outward,
        // so merged quads that meet at a T-junction leave no pinhole
        // gaps (the sky showing through a wall in specks)
        auto corner = [&](int cu, int cv) {
            uint8_t p[3];
            p[n] = (uint8_t)plane;
            p[u] = (uint8_t)cu;
            p[v] = (uint8_t)cv;
            uint8_t out = (uint8_t)((1u << (2 * u)) | ((cu > i ? 1u : 0u) << (2 * u + 1)) |
                                    (1u << (2 * v)) | ((cv > j ? 1u : 0u) << (2 * v + 1)));
            return ChunkVertex{ p[0], p[1], p[2], face,
                                tileX, tileY, glow, out };
        };

        ChunkVertex c0 = corner(i,     j);
        ChunkVertex c1 = corner(i + w, j);
        ChunkVertex c2 = corner(i + w, j + h);
        ChunkVertex c3 = corner(i,     j + h);

        if (sign > 0) {
            out.push_back(c0); out.push_back(c1); out.push_back(c2);
            out.push_back(c0); out.push_back(c2); out.push_back(c3);
        } else {
            out.push_back(c0); out.push_back(c3); out.push_back(c2);
            out.push_back(c0); out.push_back(c2); out.push_back(c1);
        }
    }
};
