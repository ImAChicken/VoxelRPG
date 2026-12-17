// Blueprint.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Blueprint.h"

auto Blueprint::cost(const BlueprintStyle* style) const -> std::map<uint16_t, int> {
        std::map<uint16_t, int> out;
        for (const BlueprintPart& p : parts) {
            uint16_t id = styled(p, style);
            if (const StructureType* t = gStructures.get(id))
                for (auto& [item, n] : gStructures.costOf(*t, specFor(p, *t, style))) out[item] += n;
        }
        return out;
    }

auto Blueprint::specFor(const BlueprintPart& p, const StructureType& t, const BlueprintStyle* style) const -> std::string {
        if (!t.sizable()) return "";
        PieceSpec s = PieceSpec::parse(p.spec);
        if (p.palette >= 0 && p.palette < (int)palettes.size()) {
            PieceSpec pal = palettes[p.palette];
            // restyled into another material (stone walls for plank): the
            // roles that were just the old type's own take the new type's
            const StructureType* was = gStructures.get(gStructures.find(p.type));
            if (was && was->id != t.id)
                for (auto it = pal.blocks.begin(); it != pal.blocks.end();)
                    it = was->defaults.block(it->first) == it->second ? pal.blocks.erase(it) : std::next(it);
            s = gStructures.applyPalette(t, s, pal);
        }
        if (style && !style->palette.empty()) s = gStructures.applyPalette(t, s, style->palette);
        return gStructures.normalize(t, s);
    }

auto Blueprint::agree(const PieceSpec& a, const PieceSpec& b) -> bool {
        for (auto& [role, block] : a.blocks) {
            auto it = b.blocks.find(role);
            if (it != b.blocks.end() && it->second != block) return false;
        }
        if (!a.outside.empty() && !b.outside.empty() && a.outside != b.outside) return false;
        if (!a.inside.empty() && !b.inside.empty() && a.inside != b.inside) return false;
        return true;
    }

auto Blueprint::mergePlan(std::vector<PieceSpec>* merged) const -> std::vector<int> {
        std::vector<int> to(palettes.size(), -1);
        std::vector<PieceSpec> groups;
        for (size_t i = 0; i < palettes.size(); i++) {
            for (size_t g = 0; g < groups.size() && to[i] < 0; g++)
                if (agree(groups[g], palettes[i])) { groups[g] = PieceSpec::over(groups[g], palettes[i]); to[i] = (int)g; }
            if (to[i] < 0) { to[i] = (int)groups.size(); groups.push_back(palettes[i]); }
        }
        if (merged) *merged = groups;
        return to;
    }

auto Blueprint::mergePalettes() -> int {
        std::vector<PieceSpec> g;
        std::vector<int> to = mergePlan(&g);
        int saved = (int)palettes.size() - (int)g.size();
        for (BlueprintPart& p : parts) if (p.palette >= 0 && p.palette < (int)to.size()) p.palette = to[p.palette];
        palettes = g;
        return saved;
    }

auto Blueprint::styled(const BlueprintPart& p, const BlueprintStyle* style) -> uint16_t {
        uint16_t id = gStructures.find(p.type);
        if (!id || !style) return id;
        const StructureType* t = gStructures.get(id);
        std::string m = style->materialFor(t->group);
        if (m.empty() || m == t->material) return id;
        uint16_t sw = gStructures.swap(id, m);
        return sw ? sw : id;
    }

auto Blueprint::plan(glm::ivec3 at, int q, const BlueprintStyle* style,
                                         std::vector<std::string>* missing) const -> std::vector<BlueprintPlacement> {
        q &= 3;
        std::vector<BlueprintPlacement> out;
        auto turn = [&](int x, int z) -> glm::ivec2 {
            switch (q) {
            case 1:  return { size.z - 1 - z, x };
            case 2:  return { size.x - 1 - x, size.z - 1 - z };
            case 3:  return { z, size.x - 1 - x };
            default: return { x, z };
            }
        };
        for (size_t i = 0; i < parts.size(); i++) {
            const BlueprintPart& p = parts[i];
            uint16_t id = styled(p, style);
            const StructureType* t = gStructures.get(id);
            if (!t) { if (missing) missing->push_back(p.type); continue; }
            const std::string spec = specFor(p, *t, style);
            glm::ivec3 s = gStructures.shape(id, spec, 0, p.rot).size;
            glm::ivec2 a = turn(p.at.x, p.at.z), b = turn(p.at.x + s.x - 1, p.at.z + s.z - 1);
            glm::ivec3 lo(std::min(a.x, b.x), p.at.y, std::min(a.y, b.y));
            int r = (p.rot + q) & 3;
            // a wall with an outside: turned so it faces away from the
            // building's middle (a half-turn keeps its box)
            if (gStructures.faced(*t, spec)) {
                glm::ivec2 mid(sizeTurned(q).x, sizeTurned(q).z);
                glm::ivec3 sz = gStructures.shape(id, spec, 0, r).size;
                glm::ivec2 c2 = glm::ivec2(lo.x, lo.z) * 2 + glm::ivec2(sz.x, sz.z) - mid;   // from the middle, doubled
                glm::ivec2 out = StructureManager::outsideDir(r);
                if (out.x * c2.x + out.y * c2.y < 0) r = (r + 2) & 3;
            }
            const VoxelVolume& v = gStructures.shape(id, spec, 0, r);
            BlueprintPlacement pl;
            pl.type = id; pl.rot = r; pl.part = i; pl.spec = spec;
            pl.lo = at + lo;
            pl.hi = pl.lo + v.size - 1;
            pl.origin = pl.lo + v.anchor;
            out.push_back(pl);
        }
        return out;
    }

auto Blueprint::check(const StructureManager& sm, const std::vector<BlueprintPlacement>& plan,
                             bool sitePrep) -> std::string {
        if (plan.empty()) return "the blueprint is empty";
        // other buildings near it (by their boxes first: cheap)
        glm::ivec3 elo, ehi;
        extent(plan, elo, ehi);
        auto overlap = [](glm::ivec3 alo, glm::ivec3 ahi, glm::ivec3 blo, glm::ivec3 bhi) {
            return glm::all(glm::lessThanEqual(alo, bhi)) && glm::all(glm::lessThanEqual(blo, ahi));
        };
        struct Near { const StructureInstance* s; glm::ivec3 lo, hi; };
        std::vector<Near> near;
        if (sitePrep)
            sm.forEachInstance([&](const StructureInstance& s) {
                if (s.natural) return;
                Near n{ &s, {}, {} };
                sm.bounds(s, n.lo, n.hi);
                if (overlap(n.lo, n.hi, elo, ehi)) near.push_back(n);
            });
        for (const BlueprintPlacement& p : plan) {
            const StructureType* t = gStructures.get(p.type);
            if (!sitePrep) {
                std::string why = sm.checkPlace(p.type, p.origin, p.rot, false, nullptr, p.spec);
                if (!why.empty()) return t->displayName + ": " + why;
                continue;
            }
            if (p.lo.y < 0 || p.hi.y >= WORLD_HEIGHT) return "out of the world's height";
            const VoxelVolume& v = gStructures.shape(p.type, p.spec, 0, p.rot);
            for (const Near& n : near) {
                if (!overlap(n.lo, n.hi, p.lo, p.hi)) continue;
                glm::ivec3 a = glm::max(n.lo, p.lo), b = glm::min(n.hi, p.hi);
                for (int y = a.y; y <= b.y; y++)
                for (int z = a.z; z <= b.z; z++)
                for (int x = a.x; x <= b.x; x++) {
                    glm::ivec3 q = glm::ivec3(x, y, z) - p.lo;
                    if (v.at(q.x, q.y, q.z) != BLOCK_AIR && sm.owns(*n.s, { x, y, z }))
                        return t->displayName + ": another building is in the way";
                }
            }
        }
        return "";
    }

auto Blueprint::sitePrep(const StructureManager& sm, const ChunkManager& world,
                              const std::vector<BlueprintPlacement>& plan, EditSource src, int feather,
                              int sink) -> EditBatch {
        glm::ivec3 lo, hi;
        extent(plan, lo, hi);
        terrain::FlattenOptions o;
        o.clearAbove = hi.y - lo.y + 8;
        o.maxFill    = 24;
        o.feather    = feather;
        o.keep = [&sm](glm::ivec3 p) { const StructureInstance* s = sm.instanceAt(p); return s && !s->natural; };
        int top = floorOf(plan);
        if (top <= lo.y) return terrain::flatten(world, { lo.x, lo.z }, { hi.x, hi.z }, lo.y + sink, o, src, "level for a building");
        return terrain::seat(world, { lo.x, lo.z }, { hi.x, hi.z }, lo.y, top, o, src, "seat a building");
    }

auto Blueprint::floorOf(const std::vector<BlueprintPlacement>& plan) -> int {
        glm::ivec3 lo, hi;
        extent(plan, lo, hi);
        int top = -1;
        for (const BlueprintPlacement& p : plan) {
            const StructureType* t = gStructures.get(p.type);
            if (t && t->foundation && p.lo.y == lo.y) top = top < 0 ? p.hi.y + 1 : std::min(top, p.hi.y + 1);
        }
        return top < 0 ? lo.y : top;
    }

auto Blueprint::foundationHeight() const -> int {
        int h = 0;
        for (const BlueprintPart& p : parts) {
            uint16_t id = gStructures.find(p.type);
            const StructureType* t = gStructures.get(id);
            if (!t || !t->foundation || p.at.y != 0) continue;
            int ph = gStructures.shape(id, specFor(p, *t, nullptr), 0, p.rot).size.y;
            h = h ? std::min(h, ph) : ph;
        }
        return h;
    }

auto Blueprint::paste(StructureManager& sm, WorldEditor& editor, ChestStore* chests,
                                const std::vector<BlueprintPlacement>& plan, EditSource src,
                                const BlueprintStyle* style, std::string* why) const -> std::vector<uint32_t> {
        std::vector<uint32_t> made;
        if (style ? style->sitePrep : true) {
            editor.submit(sitePrep(sm, editor.worldRef(), plan, src, 4, style ? style->sink : 0));
            editor.flush();
        }
        int failed = 0;
        for (const BlueprintPlacement& p : plan) {
            uint32_t sup = 0;
            std::string w = sm.checkPlace(p.type, p.origin, p.rot, false, &sup, p.spec);
            if (!w.empty()) {
                if (why && why->empty()) *why = gStructures.get(p.type)->displayName + ": " + w;
                failed++;
                continue;
            }
            StructureInstance* s = sm.place(p.type, p.origin, p.rot, src, sup, p.spec);
            if (!s) continue;
            made.push_back(s->id);
            const BlueprintPart& part = parts[p.part];
            const StructureType* t = gStructures.get(p.type);
            if (chests && ChestStore::holds(t)) {
                Container& c = chests->get(s->id, *t);
                if (!part.label.empty()) c.label = part.label;
                if (style && style->rollLoot && !part.loot.empty()) c.reset(part.loot, chests->seedFor(s->id));
                else if (!part.items.empty()) {
                    c.makeEmpty();
                    for (auto& [name, n] : part.items)
                        if (uint16_t item = gItems.find(name)) c.read().add(item, n);
                } else if (!part.loot.empty()) c.reset(part.loot, chests->seedFor(s->id));
            }
        }
        editor.flush();
        if (why && failed && why->find("pieces") == std::string::npos)
            *why = std::to_string(failed) + " pieces did not fit (" + *why + ")";
        return made;
    }

auto Blueprint::capture(const StructureManager& sm, uint32_t seed, const ChestStore* chests,
                        Blueprint& out, std::string& why, size_t limit,
                        glm::ivec3* worldLo) -> bool {
        struct Box { uint32_t id; glm::ivec3 lo, hi; };
        const StructureInstance* s0 = sm.get(seed);
        if (!s0) { why = "aim at a building piece"; return false; }
        auto boxOf = [&](const StructureInstance& s, Box& b) {
            const StructureType* t = sm.typeOf(s);
            if (!t || s.natural || t->kind == StructureKind::Tree) return false;
            const VoxelVolume& v = StructureManager::shapeOf(s, 0);
            b.id = s.id;
            b.lo = s.origin - v.anchor;
            b.hi = b.lo + v.size - 1;
            return true;
        };
        Box first;
        if (!boxOf(*s0, first)) { why = "that is not a building piece"; return false; }
        // candidates: built pieces within reach of the first
        std::vector<Box> near;
        sm.forEachInstance([&](const StructureInstance& s) {
            Box b;
            if (!boxOf(s, b)) return;
            if (glm::any(glm::greaterThan(glm::abs(b.lo - first.lo), glm::ivec3(256)))) return;
            near.push_back(b);
        });
        auto touch = [](const Box& a, const Box& b) {
            for (int k = 0; k < 3; k++)
                if (a.hi[k] + 1 < b.lo[k] || b.hi[k] + 1 < a.lo[k]) return false;
            return true;
        };
        std::vector<Box> got;
        std::set<uint32_t> seen{ first.id };
        std::queue<Box> todo;
        todo.push(first);
        while (!todo.empty() && got.size() < limit) {
            Box b = todo.front(); todo.pop();
            got.push_back(b);
            for (const Box& n : near)
                if (!seen.count(n.id) && touch(b, n)) { seen.insert(n.id); todo.push(n); }
        }
        glm::ivec3 lo(1 << 30), hi(-(1 << 30));
        for (const Box& b : got) { lo = glm::min(lo, b.lo); hi = glm::max(hi, b.hi); }

        out.parts.clear();
        out.palettes.clear();
        out.size = hi - lo + 1;
        if (worldLo) *worldLo = lo;
        for (const Box& b : got) {
            const StructureInstance* s = sm.get(b.id);
            const StructureType* t = sm.typeOf(*s);
            BlueprintPart p;
            p.type = t->name;
            p.at   = b.lo - lo;
            p.rot  = s->rot;
            // its palette (the same look as another piece: the same one),
            // and its own sizes
            if (t->sizable()) {
                PieceSpec look = gStructures.paletteOf(*t, s->spec);
                auto it = std::find(out.palettes.begin(), out.palettes.end(), look);
                p.palette = (int)(it - out.palettes.begin());
                if (it == out.palettes.end()) out.palettes.push_back(look);
                p.spec = gStructures.shapeOnly(*t, s->spec).text();
            }
            if (chests && ChestStore::holds(t))
                if (const Container* c = const_cast<ChestStore*>(chests)->find(s->id)) {
                    p.label = c->label;
                    if (const Inventory* inv = c->peek()) {
                        for (const ItemStack& st : inv->slots)
                            if (!st.empty()) p.items.push_back({ gItems.get(st.itemID).name, st.count });
                    } else p.loot = c->loot;
                }
            out.parts.push_back(p);
        }
        sortParts(out);
        out.front = guessFront(out);
        return true;
    }

auto Blueprint::sortParts(Blueprint& bp) -> void {
        auto rank = [](const BlueprintPart& p) {
            const StructureType* t = gStructures.get(gStructures.find(p.type));
            if (!t) return 3;
            if (t->foundation) return 0;
            if (t->kind == StructureKind::Door || t->kind == StructureKind::Chest) return 2;
            return 1;
        };
        std::stable_sort(bp.parts.begin(), bp.parts.end(), [&](const BlueprintPart& a, const BlueprintPart& b) {
            int ra = rank(a), rb = rank(b);
            if ((ra == 0) != (rb == 0)) return ra == 0;
            if (a.at.y != b.at.y) return a.at.y < b.at.y;
            return ra < rb;
        });
    }

auto Blueprint::guessFront(const Blueprint& bp) -> int {
        for (int pass = 0; pass < 2; pass++)
            for (const BlueprintPart& p : bp.parts) {
                const StructureType* t = gStructures.get(gStructures.find(p.type));
                if (!t) continue;
                bool hit = pass == 0 ? t->kind == StructureKind::Door : t->part == "wall_door";
                if (!hit) continue;
                glm::ivec3 s = gStructures.shape(t->id, p.spec, 0, p.rot).size;
                int c[4] = { p.at.z, bp.size.x - (p.at.x + s.x), bp.size.z - (p.at.z + s.z), p.at.x };
                return int(std::min_element(c, c + 4) - c);
            }
        return 2;
    }

auto Blueprint::save(const std::string& path) const -> bool {
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        std::ofstream f(path);
        if (!f) return false;
        write(f);
        return (bool)f;
    }

auto Blueprint::write(std::ostream& f) const -> void {
        f << "# Blueprint: a building made of build pieces (game/Blueprint.h).\n"
             "# Saved by the hammer's Copy tab; placed from its Blueprints tab and\n"
             "# by the village generator. Each part: its structure type, the low\n"
             "# corner of its box from the blueprint's low corner, its turn; a made\n"
             "# piece (wall, post, door) its own sizes and blocks (spec); chests\n"
             "# also keep items, or a loot table rolled when placed.\n"
             "#   front: the side the door faces, 0 north, 1 east, 2 south, 3 west\n\n";
        f << "name = \"" << name << "\"\n";
        f << "display = \"" << (display.empty() ? name : display) << "\"\n";
        f << "tags = [";
        for (size_t i = 0; i < tags.size(); i++) f << (i ? ", " : "") << "\"" << tags[i] << "\"";
        f << "]\n";
        f << "size = [" << size.x << ", " << size.y << ", " << size.z << "]\n";
        f << "front = " << front << "\n";
        if (!voxels.empty()) f << "voxels = \"" << voxels << "\"\n";
        if (isTile) tile.write(f);
        for (size_t i = 0; i < palettes.size(); i++)
            f << "\n[[palette]]   # " << i << "\nspec = \"" << palettes[i].text() << "\"\n";
        for (const BlueprintPart& p : parts) {
            f << "\n[[part]]\ntype = \"" << p.type << "\"\nat = [" << p.at.x << ", " << p.at.y << ", " << p.at.z
              << "]\nrot = " << p.rot << "\n";
            if (!p.spec.empty()) f << "spec = \"" << p.spec << "\"\n";
            if (p.palette >= 0) f << "palette = " << p.palette << "\n";
            if (!p.items.empty()) {
                f << "items = [";
                for (size_t i = 0; i < p.items.size(); i++)
                    f << (i ? ", " : "") << "[\"" << p.items[i].first << "\", " << p.items[i].second << "]";
                f << "]\n";
            }
            if (!p.loot.empty())  f << "loot = \"" << p.loot << "\"\n";
            if (!p.label.empty()) f << "label = \"" << p.label << "\"\n";
        }
    }

auto Blueprint::load(const std::string& path, std::string& why) -> bool {
        try {
            readTable(toml::parse_file(path), std::filesystem::path(path).stem().string(), why);
            return true;
        } catch (const toml::parse_error& e) {
            why = std::string(e.description());
            return false;
        }
    }

auto Blueprint::readTable(const toml::table& tbl, const std::string& stem, std::string& why) -> void {
        (void)why;
        {
            name    = tbl["name"].value_or(stem);
            display = tbl["display"].value_or(name);
            tags.clear();
            if (auto* a = tbl["tags"].as_array())
                for (auto& n : *a) if (auto s = n.value<std::string>()) tags.push_back(*s);
            if (auto* a = tbl["size"].as_array(); a && a->size() == 3)
                size = { (*a)[0].value_or(0), (*a)[1].value_or(0), (*a)[2].value_or(0) };
            front = tbl["front"].value_or(2) & 3;
            voxels = tbl["voxels"].value_or(std::string());
            isTile = false;
            if (auto* tt = tbl["tile"].as_table()) { isTile = true; tile = dungeon::TileInfo(); tile.read(*tt); }
            parts.clear();
            palettes.clear();
            if (auto* arr = tbl["palette"].as_array())
                for (auto& node : *arr)
                    if (auto* t = node.as_table()) palettes.push_back(PieceSpec::parse((*t)["spec"].value_or(std::string())));
            if (auto* arr = tbl["part"].as_array())
                for (auto& node : *arr) {
                    auto* t = node.as_table();
                    if (!t) continue;
                    BlueprintPart p;
                    p.type = (*t)["type"].value_or(std::string());
                    if (auto* a = (*t)["at"].as_array(); a && a->size() == 3)
                        p.at = { (*a)[0].value_or(0), (*a)[1].value_or(0), (*a)[2].value_or(0) };
                    p.rot   = (*t)["rot"].value_or(0) & 3;
                    p.loot  = (*t)["loot"].value_or(std::string());
                    p.label = (*t)["label"].value_or(std::string());
                    p.spec  = (*t)["spec"].value_or(std::string());
                    p.palette = (*t)["palette"].value_or(-1);
                    if (auto* items = (*t)["items"].as_array())
                        for (auto& it : *items)
                            if (auto* pr = it.as_array(); pr && pr->size() == 2)
                                p.items.push_back({ (*pr)[0].value_or(std::string()), (*pr)[1].value_or(1) });
                    if (!p.type.empty()) parts.push_back(p);
                }
            // a hand-written file may leave the size out
            if (size == glm::ivec3(0)) {
                for (const BlueprintPart& p : parts)
                    if (const StructureType* t = gStructures.get(gStructures.find(p.type)))
                        size = glm::max(size, p.at + gStructures.shape(t->id, p.spec, 0, p.rot).size);
            }
        }
    }

auto BlueprintLibrary::load(const std::string& dir) -> int {
        all.clear();
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec)) return 0;
        std::vector<std::filesystem::path> files;
        for (auto& e : std::filesystem::directory_iterator(dir, ec))
            if (e.path().extension() == ".toml") files.push_back(e.path());
        std::sort(files.begin(), files.end());
        for (auto& f : files) {
            Blueprint bp;
            std::string why;
            if (bp.load(f.string(), why)) all.push_back(std::move(bp));
            else std::cerr << "blueprint " << f.string() << ": " << why << "\n";
        }
        std::cout << "Blueprints: " << all.size() << " from " << dir << "\n";
        return (int)all.size();
    }
