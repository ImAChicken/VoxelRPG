#pragma once
// ══════════════════════════════════════════════════════════
// ValleyPlan — turning a valley's planned sites on, the same everywhere
// ══════════════════════════════════════════════════════════
// A valley world whose world.vxrp says plan=on (WorldSaveManager::
// getPlannedSites) has its sites and trails made with its land
// (ValleyGenerator::plan). The server's generator and every client's
// (they make unmodified chunks from the seed themselves: ClientWorld)
// must plan alike, or the land wouldn't match: both call this, with the
// sites' shapes from structures.toml. (Claude, 2026-12-02)
#include "../worldgen/ValleyGenerator.h"
#include "../game/StructureRegistry.h"

inline void planValley(TerrainGenerator* gen, bool planned) {
    auto* vg = dynamic_cast<ValleyGenerator*>(gen);
    if (!vg || !planned) return;
    vg->plan([](const ValleyGenerator::Site& st) -> std::pair<uint16_t, const VoxelVolume*> {
        const uint16_t t = gStructures.find(ValleyGenerator::siteStructure(st));
        return { t, t ? &gStructures.shape(t, "", 0, 0) : nullptr };
    });
}
