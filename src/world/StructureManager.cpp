// StructureManager.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "StructureManager.h"

auto StructureManager::bounds(const StructureInstance& s, glm::ivec3& lo, glm::ivec3& hi) const -> void {
        const StructureType* t = typeOf(s);
        if (!t) { lo = hi = s.origin; return; }
        // Union of every state's box, so a door is found
        // whether open or closed
        lo = glm::ivec3(1 << 30); hi = glm::ivec3(-(1 << 30));
        for (int st = 0; st < t->states; st++) {
            const VoxelVolume& v = shapeOf(s, st);
            glm::ivec3 o = s.origin - v.anchor;
            lo = glm::min(lo, o);
            hi = glm::max(hi, o + v.size - glm::ivec3(1));
        }
    }

auto StructureManager::owns(const StructureInstance& s, glm::ivec3 p) const -> bool {
        const StructureType* t = typeOf(s);
        if (!t) return false;
        const VoxelVolume& v = shapeOf(s, s.state);
        glm::ivec3 q = p - s.origin + v.anchor;
        return v.inside(q.x, q.y, q.z) && v.at(q.x, q.y, q.z) != BLOCK_AIR;
    }

auto StructureManager::instanceAt(glm::ivec3 p) const -> const StructureInstance* {
        auto it = byChunk.find(key(ChunkManager::chunkCoord(p.x),
                                   ChunkManager::chunkCoord(p.z)));
        if (it != byChunk.end())
            for (uint32_t id : it->second) {
                auto f = instances.find(id);
                if (f != instances.end() && owns(f->second, p)) return &f->second;
            }
        return nullptr;
    }

auto StructureManager::foundationCanReplace(glm::ivec3 p, uint16_t here) const -> bool {
        const std::string& m = gRegistry.get(here).material;
        if (m == "wood") return false;
        if (instanceAt(p)) return false;
        return m == "dirt" || m == "stone" || m == "organic" ||
               m == "none" || m == "fluid";
    }

auto StructureManager::instanceOrNaturalTree(glm::ivec3 p) -> StructureInstance* {
        if (StructureInstance* s = instanceAt(p)) return s;
        TerrainGenerator::NaturalTree nt;
        if (!gen.naturalTreeAt(p, nt)) return nullptr;
        if (feltNatural.count(cellKey(nt.cellX, nt.cellZ))) return nullptr;
        uint16_t type = gStructures.find(nt.typeName);
        const StructureType* t = gStructures.get(type);
        if (!t) return nullptr;
        StructureInstance s;
        s.type    = type;
        s.origin  = nt.base;
        s.health  = t->health;
        s.natural = true;
        s.cellX = nt.cellX; s.cellZ = nt.cellZ;
        return &add(s);
    }

auto StructureManager::rootOf(const StructureInstance& s) const -> uint32_t {
        const StructureInstance* cur = &s;
        for (int guard = 0; guard < 256; guard++) {
            if (!cur->support) {
                const StructureType* t = typeOf(*cur);
                return (t && t->foundation) ? cur->id : 0;
            }
            auto it = instances.find(cur->support);
            if (it == instances.end()) return 0;
            cur = &it->second;
        }
        return 0;
    }

auto StructureManager::foundationsNear(glm::ivec3 lo, glm::ivec3 hi, int range) const -> std::vector<const StructureInstance*> {
        std::vector<const StructureInstance*> out;
        for (const auto& [id, s] : instances) {
            const StructureType* t = typeOf(s);
            if (!t || !t->foundation) continue;
            glm::ivec3 flo, fhi;
            bounds(s, flo, fhi);
            if (gapBetween(lo, hi, flo, fhi) < range) out.push_back(&s);
        }
        return out;
    }

auto StructureManager::foundationFit(const VoxelVolume& v, glm::ivec3 o) const -> std::string {
        for (const StructureInstance* f : foundationsNear(o, o + v.size - 1, FOUNDATION_NEAR)) {
            glm::ivec3 flo, fhi;
            bounds(*f, flo, fhi);
            // on the 1 ft module (foundations come in any whole feet),
            // at the same level or stacked
            glm::ivec3 step = fhi - flo + 1, d = o - flo;
            if (d.x % MODULE || d.z % MODULE || d.y % step.y)
                return "must line up with the foundation next to it";
            // touching it (side by side, corner to corner, stacked), or well apart
            if (gapBetween(o, o + v.size - 1, flo, fhi) > 0)
                return "must touch the foundation next to it (or be 4 ft away)";
        }
        return "";
    }

auto StructureManager::alignFoundation(uint16_t type, int rot, glm::ivec3 aimed, glm::ivec3 normal, glm::ivec3& spot,
                         const std::string& spec) const -> bool {
        const StructureType* t = gStructures.get(type);
        if (!t || !t->foundation) return false;
        const VoxelVolume& v = gStructures.shape(type, spec, 0, rot);
        if (const StructureInstance* hit = instanceAt(aimed); hit && typeOf(*hit) && typeOf(*hit)->foundation) {
            glm::ivec3 flo, fhi;
            bounds(*hit, flo, fhi);
            glm::ivec3 step = fhi - flo + 1;
            spot = flo + normal * step + v.anchor;
            return true;
        }
        glm::ivec3 o = spot - v.anchor;
        glm::vec3 c = glm::vec3(o) + glm::vec3(v.size) * 0.5f;
        const StructureInstance* best = nullptr; float bestD = 1e9f;
        for (const StructureInstance* f : foundationsNear(o, o + v.size - 1, FOUNDATION_SNAP)) {
            glm::ivec3 flo, fhi;
            bounds(*f, flo, fhi);
            glm::vec3 fc = glm::vec3(flo + fhi + 1) * 0.5f;
            float d = glm::length(glm::vec2(c.x - fc.x, c.z - fc.z));
            if (d < bestD) { bestD = d; best = f; }
        }
        if (!best) return false;
        glm::ivec3 flo, fhi;
        bounds(*best, flo, fhi);
        glm::ivec3 step = fhi - flo + 1;
        glm::vec3 fc = glm::vec3(flo) + glm::vec3(step) * 0.5f;
        glm::ivec3 k((int)std::lround((c.x - fc.x) / step.x), (int)std::lround((float)(o.y - flo.y) / step.y),
                     (int)std::lround((c.z - fc.z) / step.z));
        spot = flo + k * step + v.anchor;
        return true;
    }

auto StructureManager::outsideDir(int q) -> glm::ivec2 {
        VoxelVolume m({ 1, 1, 2 });
        m.set(0, 0, 0, 1);
        VoxelVolume r = m.rotatedY(q);
        glm::ivec3 s = r.size;
        for (int z = 0; z < s.z; z++) for (int x = 0; x < s.x; x++)
            if (r.at(x, 0, z) == 1) return s.x > 1 ? glm::ivec2(x == 0 ? -1 : 1, 0) : glm::ivec2(0, z == 0 ? -1 : 1);
        return { 0, -1 };
    }

auto StructureManager::snapTo(uint16_t type, int rotPick, glm::ivec3 aimed, glm::ivec3 normal,
                glm::vec3 lookDir, glm::ivec3& spot, int& rot, std::string* spec) const -> bool {
        std::string own = spec ? *spec : std::string();
        const StructureType* t = gStructures.get(type);
        const StructureInstance* a = instanceAt(aimed);
        if (!t || !a || a->natural) return false;
        const StructureType* at = typeOf(*a);
        if (!at || at->kind == StructureKind::Tree) return false;
        glm::ivec3 alo, ahi;
        bounds(*a, alo, ahi);
        const glm::ivec3 asz = ahi - alo + 1;
        auto place = [&](int r, glm::ivec3 lo) {
            rot = r & 3;
            spot = lo + gStructures.shape(type, own, 0, rot).anchor;
            if (spec) *spec = own;
            return true;
        };
        auto sizeAt = [&](int r) { return gStructures.shape(type, own, 0, r & 3).size; };
        const bool onTop = normal.y > 0;
        const std::string& g = t->group;

        // A door into a doorway: the hole's box
        if (t->kind == StructureKind::Door && at->part == "wall_door") {
            glm::ivec3 hlo, hhi;
            if (holeOf(*a, hlo, hhi)) {
                int r = (a->rot + (rotPick & 2)) & 3;
                // sized to the hole: as wide as it is along the wall, as high
                if (t->sizable()) {
                    glm::ivec3 hs = hhi - hlo + 1;
                    PieceSpec p = PieceSpec::parse(own);
                    p.w = (r % 2 == 0) ? hs.x : hs.z;
                    p.h = hs.y;
                    own = gStructures.normalize(*t, p);
                }
                glm::ivec3 sz = sizeAt(r);
                glm::ivec3 lo = hlo;
                // centred in the hole's thickness
                if (r % 2 == 0) lo.z = hlo.z + ((hhi.z - hlo.z + 1) - sz.z) / 2;
                else            lo.x = hlo.x + ((hhi.x - hlo.x + 1) - sz.x) / 2;
                return place(r, lo);
            }
        }

        // On top of a foundation or floor: walls on the nearest
        // edge, posts in the nearest corner
        if (onTop && (at->foundation || at->group == "floor") &&
            (g == "wall" || g == "gable" || g == "pillar")) {
            int dxl = aimed.x - alo.x, dxh = ahi.x - aimed.x, dzl = aimed.z - alo.z, dzh = ahi.z - aimed.z;
            int nearest = std::min({ dxl, dxh, dzl, dzh });
            int y = ahi.y + 1;
            if (g == "pillar") {
                glm::ivec3 sz = sizeAt(0);
                int x = dxl <= dxh ? alo.x : ahi.x - sz.x + 1;
                int z = dzl <= dzh ? alo.z : ahi.z - sz.z + 1;
                return place(0, { x, y, z });
            }
            // close to an edge (within a third of the way in): on it
            if (nearest * 3 <= std::min(asz.x, asz.z)) {
                bool alongX = nearest == dzl || nearest == dzh;      // an edge running along x
                int r = alongX ? (rotPick & 2) : 1 + (rotPick & 2);
                if (gStructures.faced(*t, own)) {
                    // a decorated wall: its outside away from the floor it stands on
                    // (turn it: a quarter-turn pair picks the other side by hand)
                    glm::ivec2 want = nearest == dzl ? glm::ivec2(0, -1) : nearest == dzh ? glm::ivec2(0, 1)
                                    : nearest == dxl ? glm::ivec2(-1, 0) : glm::ivec2(1, 0);
                    int base = alongX ? 0 : 1;
                    r = outsideDir(base) == want ? base : base + 2;
                    if (rotPick & 2) r = (r + 2) & 3;
                }
                glm::ivec3 sz = sizeAt(r);
                glm::ivec3 lo;
                lo.y = y;
                if (alongX) {
                    lo.z = nearest == dzl ? alo.z : ahi.z - sz.z + 1;
                    lo.x = tile(aimed.x, alo.x, ahi.x, sz.x);
                } else {
                    lo.x = nearest == dxl ? alo.x : ahi.x - sz.x + 1;
                    lo.z = tile(aimed.z, alo.z, ahi.z, sz.z);
                }
                return place(r, lo);
            }
        }

        // A roof on a ceiling or foundation: its eave on the
        // nearest edge, rising inward
        if (onTop && g == "roof" && (at->foundation || at->group == "floor")) {
            int dxl = aimed.x - alo.x, dxh = ahi.x - aimed.x, dzl = aimed.z - alo.z, dzh = ahi.z - aimed.z;
            int nearest = std::min({ dxl, dxh, dzl, dzh });
            int r;
            if (nearest == dzl)      r = 0;                          // rises toward +z
            else if (nearest == dzh) r = 2;
            else                     r = (shapeRisesPlusX(*t, 1) == (nearest == dxl)) ? 1 : 3;
            if (rotPick & 2) r = (r + 2) & 3;
            glm::ivec3 sz = sizeAt(r);
            glm::ivec3 lo;
            lo.y = ahi.y + 1;
            if (r % 2 == 0) {
                lo.x = tile(aimed.x, alo.x, ahi.x, sz.x);
                lo.z = (r == 0) ? alo.z : ahi.z - sz.z + 1;
            } else {
                lo.z = tile(aimed.z, alo.z, ahi.z, sz.z);
                lo.x = shapeRisesPlusX(*t, r) ? alo.x : ahi.x - sz.x + 1;
            }
            return place(r, lo);
        }

        // A roof on a wall's top: its eave along the wall, rising
        // the way the player looks (T flips it)
        if (onTop && g == "roof" && (at->group == "wall" || at->group == "gable" || at->group == "beam")) {
            bool wallAlongX = asz.x >= asz.z;
            int r;
            if (wallAlongX) r = lookDir.z >= 0 ? 0 : 2;              // rot 0 rises toward +z
            else            r = (shapeRisesPlusX(*t, 1) == (lookDir.x >= 0)) ? 1 : 3;
            if (rotPick & 2) r = (r + 2) & 3;
            glm::ivec3 sz = sizeAt(r);
            glm::ivec3 lo;
            lo.y = ahi.y + 1;
            if (wallAlongX) {
                lo.x = tile(aimed.x, alo.x, ahi.x, sz.x);
                lo.z = (r == 0) ? alo.z : ahi.z - sz.z + 1;         // the low edge over the wall
            } else {
                lo.z = tile(aimed.z, alo.z, ahi.z, sz.z);
                bool risesPlusX = shapeRisesPlusX(*t, r);
                lo.x = risesPlusX ? alo.x : ahi.x - sz.x + 1;
            }
            return place(r, lo);
        }

        // Furniture, stations and lights on a floor: centred where
        // aimed, kept on the piece below
        if (onTop && (g == "station" || g == "furniture" || g == "light" || g == "chest")) {
            int r = rotPick & 3;
            glm::ivec3 sz = sizeAt(r);
            glm::ivec3 lo(aimed.x - sz.x / 2, ahi.y + 1, aimed.z - sz.z / 2);
            if (asz.x >= sz.x) lo.x = std::clamp(lo.x, alo.x, ahi.x - sz.x + 1);
            if (asz.z >= sz.z) lo.z = std::clamp(lo.z, alo.z, ahi.z - sz.z + 1);
            return place(r, lo);
        }

        // A wall light (part "light_wall": a sconce, a lantern on a
        // bracket): its back to the face aimed at, its front (unturned
        // -z) out toward you, centred where aimed
        if (t->part == "light_wall" && normal.y == 0) {
            int r = 0;
            for (int q = 0; q < 4; q++) if (outsideDir(q) == glm::ivec2(normal.x, normal.z)) r = q;
            glm::ivec3 sz = sizeAt(r);
            glm::ivec3 lo(aimed.x - sz.x / 2, aimed.y - sz.y / 2, aimed.z - sz.z / 2);
            if (normal.x > 0) lo.x = ahi.x + 1; else if (normal.x < 0) lo.x = alo.x - sz.x;
            if (normal.z > 0) lo.z = ahi.z + 1; else if (normal.z < 0) lo.z = alo.z - sz.z;
            return place(r, lo);
        }
        // A hanging light (part "light_hanging": a chandelier) under a
        // ceiling: its top against it, centred where aimed
        if (t->part == "light_hanging" && normal.y < 0) {
            int r = rotPick & 3;
            glm::ivec3 sz = sizeAt(r);
            return place(r, { aimed.x - sz.x / 2, alo.y - sz.y, aimed.z - sz.z / 2 });
        }

        // Anything else: flush against the face aimed at, lined up
        // with the aimed piece's corner, stepping by this piece's size
        int r = rotPick & 3;
        glm::ivec3 sz = sizeAt(r);
        glm::ivec3 lo;
        for (int k = 0; k < 3; k++) {
            if (normal[k] > 0)      lo[k] = ahi[k] + 1;
            else if (normal[k] < 0) lo[k] = alo[k] - sz[k];
            else                    lo[k] = tile(aimed[k], alo[k], ahi[k], sz[k]);
        }
        return place(r, lo);
    }

auto StructureManager::shapeRisesPlusX(const StructureType& t, int r) -> bool {
        const VoxelVolume& v = t.shape(0, r);
        // the tallest column is the ridge: compare the two x ends
        auto top = [&](int x) {
            for (int y = v.size.y - 1; y >= 0; y--)
                for (int z = 0; z < v.size.z; z++) if (v.at(x, y, z) != BLOCK_AIR) return y;
            return -1;
        };
        return top(v.size.x - 1) > top(0);
    }

auto StructureManager::holeOf(const StructureInstance& s, glm::ivec3& lo, glm::ivec3& hi) const -> bool {
        const StructureType* t = typeOf(s);
        if (!t) return false;
        const VoxelVolume& v = shapeOf(s, 0);
        glm::ivec3 o = s.origin - v.anchor;
        lo = glm::ivec3(1 << 30); hi = glm::ivec3(-(1 << 30));
        bool any = false;
        for (int y = 0; y < v.size.y; y++)
        for (int z = 0; z < v.size.z; z++)
        for (int x = 0; x < v.size.x; x++)
            if (v.at(x, y, z) == BLOCK_AIR) {
                lo = glm::min(lo, o + glm::ivec3(x, y, z));
                hi = glm::max(hi, o + glm::ivec3(x, y, z));
                any = true;
            }
        // an arched doorway: the box stops where the arch springs (the
        // highest row that's open all the way across), so a door fits
        auto rowOpen = [&](int wy) {
            for (int z = lo.z; z <= hi.z; z++) for (int x = lo.x; x <= hi.x; x++) {
                glm::ivec3 q = glm::ivec3(x, wy, z) - o;
                if (!v.inside(q.x, q.y, q.z) || v.at(q.x, q.y, q.z) != BLOCK_AIR) return false;
            }
            return true;
        };
        while (any && hi.y > lo.y && !rowOpen(hi.y)) hi.y--;
        return any;
    }

auto StructureManager::checkPlace(uint16_t type, glm::ivec3 origin, int rot,
                           bool strictSupport, uint32_t* supportOut,
                           const std::string& spec) const -> std::string {
        const StructureType* t = gStructures.get(type);
        if (!t) return "unknown structure";
        const VoxelVolume& v = gStructures.shape(type, spec, 0, rot);
        glm::ivec3 o = origin - v.anchor;
        if (o.y < 0 || o.y + v.size.y > WORLD_HEIGHT) return "out of the world's height";

        // Trees grow into air only; everything else needs
        // every one of its voxels to be free (plants and leaves
        // are cleared out of the way)
        if (t->kind != StructureKind::Tree) {
            for (int y = 0; y < v.size.y; y++)
            for (int z = 0; z < v.size.z; z++)
            for (int x = 0; x < v.size.x; x++) {
                if (v.at(x, y, z) == BLOCK_AIR) continue;
                glm::ivec3 p = o + glm::ivec3(x, y, z);
                uint16_t here = world.typeAtVoxel(p.x, p.y, p.z);
                if (here == BLOCK_AIR || here == BLOCK_LEAVES) continue;
                if (gRegistry.get(here).sprite) continue;     // grass and flowers make way
                // Foundations sink into the ground
                if (t->foundation && foundationCanReplace(p, here)) continue;
                // Walls meeting at a corner share it
                if (sharesCorners(t)) {
                    const StructureInstance* other = instanceAt(p);
                    if (other && sharesCorners(typeOf(*other))) continue;
                }
                return "blocked";
            }
        }
        // A foundation near another must line up with it
        if (t->foundation) {
            std::string why = foundationFit(v, o);
            if (!why.empty()) return why;
        }
        uint32_t sup = 0;
        if (!t->foundation && t->kind != StructureKind::Tree)
            sup = findSupport(v, o, 0, strictSupport);
        if (supportOut) *supportOut = sup;
        if (strictSupport && t->needsSupport && !sup)
            return "must be built onto a foundation";
        return "";
    }

auto StructureManager::place(uint16_t type, glm::ivec3 origin, int rot,
                             EditSource src, uint32_t support, const std::string& spec) -> StructureInstance* {
        const StructureType* t = gStructures.get(type);
        if (!t) return nullptr;
        StructureInstance s;
        s.type = type; s.origin = origin; s.rot = rot & 3;
        s.spec = spec.empty() ? std::string() : gStructures.normalize(*t, PieceSpec::parse(spec));
        s.health = t->health; s.support = support;
        editor.submit(writeShape(s, 0, src, t->displayName));
        StructureInstance* made = &add(s);
        if (onPlaced) onPlaced(*made, src);
        return made;
    }

auto StructureManager::adopt(uint16_t type, glm::ivec3 origin, int rot, float share, EditSource src) -> StructureInstance* {
        const StructureType* t = gStructures.get(type);
        if (!t) return nullptr;
        StructureInstance s;
        s.type = type; s.origin = origin; s.rot = rot & 3; s.health = t->health;
        const VoxelVolume& v = shapeOf(s, 0);
        const glm::ivec3 o = origin - v.anchor;
        int all = 0, there = 0;
        for (int y = 0; y < v.size.y; y++) for (int z = 0; z < v.size.z; z++) for (int x = 0; x < v.size.x; x++) {
            const uint16_t b = v.at(x, y, z);
            if (b == BLOCK_AIR) continue;
            all++;
            if (world.typeAtVoxel(o.x + x, o.y + y, o.z + z) == b) there++;
        }
        if (all == 0 || (float)there < share * (float)all) return nullptr;
        StructureInstance* made = &add(s);
        if (onPlaced) onPlaced(*made, src);
        return made;
    }

auto StructureManager::tick(float dt, EditSource src) -> int {
        std::vector<uint32_t> done;
        for (auto& [id, s] : instances) {
            const StructureType* t = typeOf(s);
            if (!t || t->lifetime <= 0.0f) continue;
            s.age += dt;
            if (s.age >= t->lifetime) done.push_back(id);
        }
        for (uint32_t id : done) remove(id, src);
        return (int)done.size();
    }

auto StructureManager::toggleDoor(StructureInstance& s, EditSource src,
                           const std::function<bool(glm::ivec3)>& bodyBlocks) -> std::string {
        const StructureType* t = typeOf(s);
        if (!t || t->kind != StructureKind::Door) return "not a door";
        int next = 1 - s.state;
        const VoxelVolume& to = shapeOf(s, next);
        glm::ivec3 o = s.origin - to.anchor;
        for (int y = 0; y < to.size.y; y++)
        for (int z = 0; z < to.size.z; z++)
        for (int x = 0; x < to.size.x; x++) {
            if (to.at(x, y, z) == BLOCK_AIR) continue;
            glm::ivec3 p = o + glm::ivec3(x, y, z);
            if (owns(s, p)) continue;                     // its own panel
            // Leaves don't stop a door (you can walk through
            // them too); the swing clears them
            uint16_t here = world.typeAtVoxel(p.x, p.y, p.z);
            if (here != BLOCK_AIR && here != BLOCK_LEAVES) {
                // Old Caribbean awnings crossed the last four voxels of the
                // hinge sweep. Only clear the matching original cloth on open.
                const auto* shell=get(s.support);
                const auto* shop=shell?typeOf(*shell):nullptr;
                if(!next || !shop || shop->fittings.empty() || shop->name.find("coast_")!=0 ||
                   shell->rot || s.rot) return "the door is blocked";
                const auto size=shapeOf(*shell,0).size;
                const auto rel=p-shell->origin;
                const int k=p.z-s.origin.z-2, stripe=rel.x-2;
                const int bottom=23-k/2;
                if(rel.x!=size.x/2-5 || k<0 || k>6 ||
                   !((rel.y>=bottom && rel.y<=bottom+1) ||
                     (k==6 && stripe%3==1 && rel.y==19))) return "the door is blocked";
                const auto original=gRegistry.getIDByName((stripe/3)%2?"canopy_white":
                    (shop->name=="coast_store" || shop->name=="coast_ice")?"canopy_rose":"canopy_cyan");
                if(here!=original) return "the door is blocked";
            }
            if (bodyBlocks && bodyBlocks(p)) return "something is in the way";
        }
        // One batch: clear the old panel, then write the new
        // one (the hinge column is in both; the write wins)
        EditBatch b = clearShape(s, src, next ? "open door" : "close door");
        for (int y = 0; y < to.size.y; y++)
        for (int z = 0; z < to.size.z; z++)
        for (int x = 0; x < to.size.x; x++)
            if (to.at(x, y, z) != BLOCK_AIR)
                b.set(o.x + x, o.y + y, o.z + z, to.at(x, y, z));
        editor.apply(std::move(b));
        s.state = next;
        return "";
    }

auto StructureManager::chop(StructureInstance& s, float damage, EditSource src) -> bool {
        s.health -= damage;
        if (s.health > 0.0f) return false;
        if (s.natural) feltNatural.insert(cellKey(s.cellX, s.cellZ));
        remove(s.id, src);
        return true;
    }

auto StructureManager::fell(StructureInstance& s, int stumpTop, EditSource src,
              std::vector<VoxelPiece>& wood, std::vector<VoxelPiece>& foliage) -> void {
        const StructureType* t = typeOf(s);
        if (!t) return;
        const VoxelVolume& v = shapeOf(s, s.state);
        glm::ivec3 o = s.origin - v.anchor;
        EditBatch b;
        b.source = src;
        b.label = "fell " + t->displayName;
        b.undoable = false;
        for (int y = 0; y < v.size.y; y++)
        for (int z = 0; z < v.size.z; z++)
        for (int x = 0; x < v.size.x; x++) {
            uint16_t id = v.at(x, y, z);
            if (id == BLOCK_AIR) continue;
            glm::ivec3 p = o + glm::ivec3(x, y, z);
            if (world.typeAtVoxel(p.x, p.y, p.z) != id) continue;     // already gone
            bool isWood = gRegistry.get(id).material == "wood";
            if (isWood && p.y < stumpTop) continue;                    // the stump
            (isWood ? wood : foliage).push_back({ p, id });
            b.set(p.x, p.y, p.z, BLOCK_AIR);
        }
        editor.apply(std::move(b));
        if (s.natural) feltNatural.insert(cellKey(s.cellX, s.cellZ));
        uint32_t id = s.id;
        unindex(s);
        instances.erase(id);
    }

auto StructureManager::index(const StructureInstance& s) -> void {
        ++rev;
        glm::ivec3 lo, hi;
        bounds(s, lo, hi);
        for (int cx = ChunkManager::chunkCoord(lo.x); cx <= ChunkManager::chunkCoord(hi.x); cx++)
        for (int cz = ChunkManager::chunkCoord(lo.z); cz <= ChunkManager::chunkCoord(hi.z); cz++)
            byChunk[key(cx, cz)].push_back(s.id);
    }

auto StructureManager::unindex(const StructureInstance& s) -> void {
        ++rev;
        glm::ivec3 lo, hi;
        bounds(s, lo, hi);
        for (int cx = ChunkManager::chunkCoord(lo.x); cx <= ChunkManager::chunkCoord(hi.x); cx++)
        for (int cz = ChunkManager::chunkCoord(lo.z); cz <= ChunkManager::chunkCoord(hi.z); cz++) {
            auto& v = byChunk[key(cx, cz)];
            v.erase(std::remove(v.begin(), v.end(), s.id), v.end());
        }
    }

auto StructureManager::writeShape(const StructureInstance& s, int st, EditSource src,
                         const std::string& label) const -> EditBatch {
        EditBatch b;
        b.source = src;
        b.label  = label.empty() ? "structure" : label;
        // Structure edits stay out of undo: undo would put
        // voxels back without the instance that owns them
        b.undoable = false;
        const StructureType* t = typeOf(s);
        const VoxelVolume& v = shapeOf(s, st);
        glm::ivec3 o = s.origin - v.anchor;
        bool tree = t->kind == StructureKind::Tree;
        for (int y = 0; y < v.size.y; y++)
        for (int z = 0; z < v.size.z; z++)
        for (int x = 0; x < v.size.x; x++) {
            uint16_t id = v.at(x, y, z);
            if (id == BLOCK_AIR) continue;
            glm::ivec3 p = o + glm::ivec3(x, y, z);
            // A tree only grows into open air
            if (tree && world.typeAtVoxel(p.x, p.y, p.z) != BLOCK_AIR) continue;
            b.set(p.x, p.y, p.z, id);
        }
        return b;
    }

auto StructureManager::clearShape(const StructureInstance& s, EditSource src,
                         const std::string& label) const -> EditBatch {
        EditBatch b;
        b.source   = src;
        b.label    = label;
        b.undoable = false;
        const StructureType* t = typeOf(s);
        const VoxelVolume& v = shapeOf(s, s.state);
        glm::ivec3 o = s.origin - v.anchor;
        for (int y = 0; y < v.size.y; y++)
        for (int z = 0; z < v.size.z; z++)
        for (int x = 0; x < v.size.x; x++) {
            uint16_t id = v.at(x, y, z);
            if (id == BLOCK_AIR) continue;
            glm::ivec3 p = o + glm::ivec3(x, y, z);
            if (world.typeAtVoxel(p.x, p.y, p.z) != id) continue;
            // A shared wall corner: hand it back to the other piece
            uint16_t keep = BLOCK_AIR;
            if (const StructureInstance* other = ownerOtherThan(p, s.id)) keep = voxelOf(*other, p);
            b.set(p.x, p.y, p.z, keep);
        }
        return b;
    }

auto StructureManager::ownerOtherThan(glm::ivec3 p, uint32_t skip) const -> const StructureInstance* {
        auto it = byChunk.find(key(ChunkManager::chunkCoord(p.x), ChunkManager::chunkCoord(p.z)));
        if (it == byChunk.end()) return nullptr;
        for (uint32_t id : it->second) {
            if (id == skip) continue;
            auto f = instances.find(id);
            if (f != instances.end() && owns(f->second, p)) return &f->second;
        }
        return nullptr;
    }

auto StructureManager::voxelOf(const StructureInstance& s, glm::ivec3 p) const -> uint16_t {
        const StructureType* t = typeOf(s);
        if (!t) return BLOCK_AIR;
        const VoxelVolume& v = shapeOf(s, s.state);
        glm::ivec3 q = p - s.origin + v.anchor;
        return v.inside(q.x, q.y, q.z) ? v.at(q.x, q.y, q.z) : BLOCK_AIR;
    }

auto StructureManager::findSupport(const VoxelVolume& v, glm::ivec3 o, uint32_t skip,
                         bool rooted) const -> uint32_t {
        auto check = [&](glm::ivec3 p) -> uint32_t {
            auto it = byChunk.find(key(ChunkManager::chunkCoord(p.x),
                                       ChunkManager::chunkCoord(p.z)));
            if (it == byChunk.end()) return 0;
            for (uint32_t id : it->second) {
                if (id == skip) continue;
                auto f = instances.find(id);
                if (f == instances.end()) continue;
                const StructureType* t = typeOf(f->second);
                if (!t || t->kind == StructureKind::Tree) continue;
                if (!owns(f->second, p)) continue;
                if (rooted && !rootOf(f->second)) continue;
                return id;
            }
            return 0;
        };
        // Below the bottom layer
        for (int z = 0; z < v.size.z; z++)
        for (int x = 0; x < v.size.x; x++)
            if (v.at(x, 0, z) != BLOCK_AIR)
                if (uint32_t id = check(o + glm::ivec3(x, -1, z))) return id;
        // Touching the sides
        for (int y = 0; y < v.size.y; y++)
        for (int z = 0; z < v.size.z; z++)
        for (int x = 0; x < v.size.x; x++) {
            if (v.at(x, y, z) == BLOCK_AIR) continue;
            static const glm::ivec3 side[4] = { {1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1} };
            for (auto d : side) {
                glm::ivec3 n(x + d.x, y, z + d.z);
                if (v.inside(n.x, n.y, n.z) && v.at(n.x, n.y, n.z) != BLOCK_AIR) continue;
                if (uint32_t id = check(o + n)) return id;
            }
        }
        return 0;
    }

auto StructureManager::removeRec(uint32_t id, EditSource src, std::vector<StructureInstance>& gone) -> void {
        auto it = instances.find(id);
        if (it == instances.end()) return;
        StructureInstance s = it->second;
        const StructureType* t = typeOf(s);
        if (t) {
            EditBatch b = clearShape(s, src, "remove " + t->displayName);
            b.undoable = false;
            editor.submit(std::move(b));
        }
        unindex(s);
        instances.erase(it);
        gone.push_back(s);
        if (onRemoved) onRemoved(s);

        // Anything it was holding up: find other support, or fall
        std::vector<uint32_t> resting;
        for (auto& [oid, o] : instances) if (o.support == id) resting.push_back(oid);
        for (uint32_t rid : resting) {
            auto r = instances.find(rid);
            if (r == instances.end()) continue;
            const StructureType* rt = typeOf(r->second);
            (void)rt;
            const VoxelVolume& v = shapeOf(r->second, r->second.state);
            // The removed piece is already gone, so anything
            // that only stood on it no longer traces back to
            // a foundation and is refused here
            uint32_t other = findSupport(v, r->second.origin - v.anchor, rid, true);
            if (other) { r->second.support = other; continue; }
            removeRec(rid, src, gone);
        }
    }
