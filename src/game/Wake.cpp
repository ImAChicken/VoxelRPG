// game/Wake.h: where a character is when the game opens on them. (Claude, 2026-12-23)
#include "Wake.h"
#include "../server/GameSession.h"
#include "../world/Realm.h"
#include "../worldgen/CaribbeanGenerator.h"
#include "../worldgen/SliceGenerator.h"
#include "../worldgen/StarterGenerator.h"
#include "../worldgen/ValleyGenerator.h"
#include <cmath>

namespace wake {

bool hasFires(WorldType t) {
    return t == WorldType::Starter || t == WorldType::Caribbean || t == WorldType::Valley || t == WorldType::Slice || t == WorldType::Sky || isSlice2(t);
}

std::string worldFor(const realm::Realm& r, const respawn::Points& p, bool away) {
    std::string id = away ? r.here : std::string();
    for (int guard = 0; !id.empty() && guard < 16; guard++) {
        const realm::Instance* in = nullptr;
        for (const realm::Instance& i : r.instances) if (i.id == id) in = &i;
        if (!in || in->left <= 0.0f || in->closing) return "";
        const realm::DungeonKind* k = r.kindOf(*in);
        if (k && k->type != WorldType::Pocket && (hasFires(k->type) || p.fireIn(r.worldName(*in)))) return id;
        id = in->parent;                                   // (no bonfire in it: the world it was opened from)
    }
    return "";
}

bool firstFire(const GameSession& s, glm::vec3& fire) {
    const TerrainGenerator* g = s.gen.get();
    auto on = [&](int x, int z) { fire = glm::vec3((float)x + 0.5f, (float)g->getSurfaceY(x, z), (float)z + 0.5f); return true; };
    if (!g) return false;
    if (const auto* st = dynamic_cast<const StarterGenerator*>(g)) { if (!st->places().ok) return false; fire = glm::vec3(st->bonfireAt()) + glm::vec3(0.5f, 0.0f, 0.5f); return true; }
    if (const auto* c = dynamic_cast<const CaribbeanGenerator*>(g)) { glm::ivec3 at; if (!c->bonfireAt(at)) return false; fire = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f); return true; }
    if (const auto* sl = dynamic_cast<const SliceGenerator*>(g)) {
        for (const SliceGenerator::Site& a : sl->placeSites()) if (a.kind == SliceGenerator::Site::Bonfire && a.index == 0) return on(a.at.x, a.at.z);
        return false;
    }
    if (const auto* v = dynamic_cast<const ValleyGenerator*>(g)) {
        // the one nearest the start: the foot of the climb
        const glm::ivec3 sp = g->spawnPoint(0, 0);
        float best = 1e18f; bool any = false; glm::ivec3 at(0);
        for (const ValleyGenerator::Site& a : v->sites()) if (a.kind == ValleyGenerator::Site::Bonfire) {
            const float d = glm::length(glm::vec2((float)(a.at.x - sp.x), (float)(a.at.z - sp.z)));
            if (d < best) { best = d; at = glm::ivec3(a.at.x, 0, a.at.z); any = true; }
        }
        return any && on(at.x, at.z);
    }
    if (const auto* k = dynamic_cast<const SkyGenerator*>(g)) { if (!k->bowlSites().ok) return false; fire = k->bowlSites().bonfire; return true; }
    return false;
}

bool fireNear(const GameSession& s, glm::vec3 at, float within, glm::vec3& fire) {
    if (!s.structs) return false;
    float best = within; bool any = false;
    s.structs->forEachInstance([&](const StructureInstance& si) {
        const StructureType* t = gStructures.get(si.type);
        if (!t || !t->hasTag("rest") || !t->hasTag("light")) return;
        const glm::vec3 p = glm::vec3(si.origin) + glm::vec3(0.5f, 0.0f, 0.5f);
        const float d = glm::length(glm::vec2(p.x - at.x, p.z - at.z));
        if (d < best && std::fabs(p.y - at.y) < 60.0f) { best = d; fire = p; any = true; }
    });
    return any;
}

bool loadedRound(const GameSession& s, glm::vec3 p, int r) {
    if (!s.world) return false;
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (!s.world->isColumnLoaded((int)std::floor(p.x) + dx * r, (int)std::floor(p.z) + dz * r)) return false;
    return true;
}

bool seat(const GameSession& s, glm::vec3 fire, glm::vec3 towards, glm::vec3& out) {
    if (!loadedRound(s, fire, 14)) return false;
    auto solid = [&](int x, int y, int z) { return gRegistry.get(s.world->typeAtVoxel(x, y, z)).isSolid(); };
    const glm::vec2 way(towards.x - fire.x, towards.z - fire.z);
    const float first = glm::length(way) > 0.5f ? std::atan2(way.y, way.x) : 0.0f;
    for (float r : { 9.0f, 10.5f, 8.0f, 12.0f })
        for (int k = 0; k < 16; k++) {
            const float a = first + (k % 2 ? -1.0f : 1.0f) * (float)((k + 1) / 2) * 0.3927f;
            const int x = (int)std::floor(fire.x + std::cos(a) * r), z = (int)std::floor(fire.z + std::sin(a) * r), y0 = (int)std::floor(fire.y);
            for (int y = y0 + 4; y >= y0 - 5; y--) {
                if (!solid(x, y - 1, z)) continue;
                bool clear = true;
                for (int h = 0; h < 18 && clear; h += 2) for (int dz = -2; dz <= 2 && clear; dz += 2) for (int dx = -2; dx <= 2 && clear; dx += 2) clear = !solid(x + dx, y + h + (dx || dz ? 2 : 0), z + dz);
                const uint16_t at = s.world->typeAtVoxel(x, y, z);
                if (clear && at != BLOCK_WATER && at != BLOCK_LAVA) { out = glm::vec3((float)x + 0.5f, (float)y, (float)z + 0.5f); return true; }
                break;
            }
        }
    return false;
}

} // namespace wake
