#include "StructureRegistry.h"

// The one global structure registry (see StructureRegistry.h)
StructureRegistry gStructures;

auto StructureType::feet() const -> std::string {
        auto f = [](int v) {
            char b[16];
            if (v % 3 == 0) std::snprintf(b, sizeof(b), "%d", v / 3);
            else            std::snprintf(b, sizeof(b), "%.1f", v / 3.0f);
            return std::string(b);
        };
        return f(size.x) + " x " + f(size.y) + " x " + f(size.z) + " ft";
    }

auto StructureType::costText(bool charged) const -> std::string {
        if (cost.empty() || !charged) return "free";
        std::string t;
        for (auto& [item, n] : cost) {
            if (!t.empty()) t += ", ";
            t += std::to_string(n) + " " + gItems.get(item).displayName;
        }
        return t;
    }

auto StructureRegistry::paletteBlock(uint16_t id) -> bool {
        if (!id || id >= gRegistry.size()) return false;
        const VoxelTypeDef& d = gRegistry.get(id);
        if (!d.isSolid() || d.isPlant() || d.sprite || d.material == "fluid") return false;
        if (d.name.rfind("chest", 0) == 0 || d.name == "workbench_top") return false;
        return true;
    }

auto StructureRegistry::resolve(const StructureType& t, const PieceSpec& over) const -> PieceSpec {
        PieceSpec p = PieceSpec::over(t.defaults, over);
        for (auto it = p.blocks.begin(); it != p.blocks.end();) {
            bool ok = it->second == "none" ? it->first == "glass" : paletteBlock(gRegistry.getIDByName(it->second));
            if (!ok) {
                auto d = t.defaults.blocks.find(it->first);
                if (d != t.defaults.blocks.end()) { it->second = d->second; ++it; }
                else it = p.blocks.erase(it);
            } else ++it;
        }
        auto known = [](const std::vector<std::string>& l, const std::string& v) { return std::find(l.begin(), l.end(), v) != l.end(); };
        if (t.model == "wall") {
            if (p.outside.empty() || !known(wallOutsides(), p.outside)) p.outside = t.outside;
            if (p.inside.empty() || !known(wallInsides(), p.inside)) p.inside = t.inside;
        } else p.outside.clear(), p.inside.clear();
        auto feet = [](int v) { return (v + 1) / 3 * 3; };      // the nearest foot
        auto up = [](int v) { return (v + 2) / 3 * 3; };        // the next whole foot
        if (t.model == "wall") {
            p.w = std::clamp(feet(p.w), 3, WALL_MAX_W);
            p.h = std::clamp(feet(p.h), 9, WALL_MAX_H);
            if (t.opening == "door") {
                p.openH = std::clamp(p.openH, DOOR_MIN_H, std::max(DOOR_MIN_H, WALL_MAX_H - 3));
                p.h = std::max(p.h, up(p.openH + 3));
                p.openW = std::max(p.openW, DOOR_MIN_W);
                p.w = std::max(p.w, up(p.openW + 2));
                p.w = std::min(p.w, WALL_MAX_W);
                p.openW = std::min(p.openW, p.w - 2);
                p.openH = std::min(p.openH, p.h - 3);
            } else if (t.opening == "window") {
                p.w = std::max(p.w, 6);
                p.openW = std::clamp(p.openW, 3, p.w - 2);
                p.openH = std::clamp(p.openH, 3, p.h - 6);
                p.sill = std::clamp(p.sill < 0 ? 12 : p.sill, 3, p.h - 2 - p.openH);
            } else { p.openW = p.openH = 0; p.sill = -1; }
            // the hole the same distance in from both ends, so a wall turned
            // end for end (its outside out: Blueprint::plan) keeps its hole
            // where the door in it is
            if (p.openW > 0 && (p.w - p.openW) % 2) {
                if (p.openW + 1 <= p.w - 2) p.openW++;
                else p.openW--;
            }
        } else if (t.model == "door") {
            p.w = std::clamp(p.w, DOOR_MIN_W, 24);
            p.h = std::clamp(p.h, DOOR_MIN_H, 45);
            p.openW = p.openH = 0; p.sill = -1;
        } else if (t.model == "foundation") {
            // any size in whole feet (Eddie): 1 to 20 ft square, 1 to 8 ft deep
            p.w = std::clamp(feet(p.w), 3, 60);
            p.d = std::clamp(feet(p.d), 3, 60);
            p.h = std::clamp(feet(p.h), 3, 24);
            p.openW = p.openH = 0; p.sill = -1;
        } else if (t.model == "pillar") {
            p.w = std::clamp(p.w, 2, 6);
            p.h = std::clamp(p.h, 3, PILLAR_MAX_H);
            p.openW = p.openH = 0; p.sill = -1;
        } else if (t.model == "floor") {
            // any whole feet across, 1 to 40 ft (one piece covers a hall);
            // its thickness is the type's
            p.w = std::clamp(feet(p.w), 3, FLOOR_MAX);
            p.d = std::clamp(feet(p.d), 3, FLOOR_MAX);
            p.h = t.size.y;
            p.openW = p.openH = 0; p.sill = -1;
        } else if (t.model == "slope") {
            // as long along the eave as you like (whole feet, to 40 ft);
            // the rise and run are the type's (the pitch and span)
            p.w = std::clamp(feet(p.w), 3, FLOOR_MAX);
            p.h = t.size.y; p.d = t.size.z;
            p.openW = p.openH = 0; p.sill = -1;
        } else if (t.model == "gable") {
            // the size is the type's (it matches a roof's span); only the block changes
            p.w = t.size.x; p.h = t.size.y; p.d = t.size.z;
            p.openW = p.openH = 0; p.sill = -1;
        }
        return p;
    }

auto StructureRegistry::normalize(const StructureType& t, const PieceSpec& over) const -> std::string {
        if (t.model.empty() || over.empty()) return "";
        PieceSpec full = resolve(t, over), def = resolve(t, PieceSpec());
        PieceSpec d;
        if (full.w != def.w) d.w = full.w;
        if (full.h != def.h) d.h = full.h;
        if (full.d != def.d) d.d = full.d;
        if (full.openW != def.openW) d.openW = full.openW;
        if (full.openH != def.openH) d.openH = full.openH;
        if (full.sill != def.sill) d.sill = full.sill;
        if (full.outside != def.outside) d.outside = full.outside;
        if (full.inside != def.inside) d.inside = full.inside;
        for (auto& [k, v] : full.blocks) {
            auto it = def.blocks.find(k);
            if (it == def.blocks.end() || it->second != v) d.blocks[k] = v;
        }
        return d.text();
    }

auto StructureRegistry::shape(uint16_t type, const std::string& spec, int state, int rot) const -> const VoxelVolume& {
        const StructureType& t = types[type < types.size() ? type : 0];
        if (spec.empty() || t.model.empty() || !t.shapes[0][0]) return t.shape(state, rot);
        std::lock_guard<std::mutex> g(cacheLock);
        std::string key = std::to_string(type) + "|" + spec;
        auto it = madeShapes.find(key);
        if (it == madeShapes.end()) {
            Shapes sh;
            std::vector<VoxelVolume> base = make(t, resolve(t, PieceSpec::parse(spec)));
            sh.states = (int)base.size();
            for (int st = 0; st < sh.states; st++)
                for (int r = 0; r < 4; r++) sh.v[st][r] = std::make_shared<const VoxelVolume>(base[st].rotatedY(r));
            if (madeShapes.size() > 4096) madeShapes.clear();   // (never in a real world: a guard)
            it = madeShapes.emplace(key, std::move(sh)).first;
        }
        return *it->second.v[state % it->second.states][rot & 3];
    }

auto StructureRegistry::costOf(const StructureType& t, const std::string& spec) const -> std::vector<std::pair<uint16_t, int>> {
        if (spec.empty() || t.model.empty()) return t.cost;
        PieceSpec def = resolve(t, PieceSpec()), p = resolve(t, PieceSpec::parse(spec));
        auto size = [](const PieceSpec& s) { return (double)std::max(1, s.w) * std::max(1, s.h) * std::max(1, s.d); };
        double k = size(p) / size(def);
        std::vector<std::pair<uint16_t, int>> out = t.cost;
        for (auto& [item, n] : out) n = std::max(1, (int)std::ceil(n * k - 1e-6));
        return out;
    }

auto StructureRegistry::usesRole(const StructureType& t, const std::string& role) -> bool {
        char m = t.model == "wall" ? 'w' : t.model == "pillar" ? 'p' : t.model == "door" ? 'd'
               : t.model == "slope" ? 'r' : t.model == "gable" ? 'g' : t.model == "floor" ? 'f' : 0;
        if (!m) return false;
        for (const PieceRole& r : pieceRoles()) if (role == r.id) return std::strchr(r.models, m) != nullptr;
        return false;
    }

auto StructureRegistry::applyPalette(const StructureType& t, PieceSpec own, const PieceSpec& pal) const -> PieceSpec {
        if (!t.sizable()) return own;
        for (auto& [role, block] : pal.blocks)
            if (usesRole(t, role)) own.blocks[role] = block;
        if (takesFinish(t)) {
            if (!pal.outside.empty()) own.outside = pal.outside;
            if (!pal.inside.empty()) own.inside = pal.inside;
        }
        return own;
    }

auto StructureRegistry::paletteOf(const StructureType& t, const std::string& spec) const -> PieceSpec {
        PieceSpec out;
        if (!t.sizable()) return out;
        PieceSpec full = resolve(t, PieceSpec::parse(spec));
        for (auto& [role, block] : full.blocks) if (usesRole(t, role)) out.blocks[role] = block;
        if (takesFinish(t)) { out.outside = full.outside; out.inside = full.inside; }
        return out;
    }

auto StructureRegistry::make(const StructureType& t, const PieceSpec& p) -> std::vector<VoxelVolume> {
        auto id = [&](const std::string& role, uint16_t def) {
            std::string n = p.block(role);
            if (n == "none") return (uint16_t)BLOCK_AIR;
            uint16_t b = n.empty() ? 0 : gRegistry.getIDByName(n);
            return b ? b : def;
        };
        std::vector<VoxelVolume> out;
        if (t.model == "wall") {
            VoxelVolume v = wallModel(p.outside.empty() ? t.outside : p.outside, p.inside.empty() ? t.inside : p.inside,
                                      t.opening, p, t.size.z, id, t.arch, t.glazing);
            v.anchor = { 0, 0, 0 };
            out.push_back(std::move(v));
        } else if (t.model == "pillar") {
            out.push_back(pillarModel(t.style, p, id));
        } else if (t.model == "foundation" || t.model == "floor") {
            VoxelVolume v({ std::max(1, p.w), std::max(1, p.h), std::max(1, p.d) });
            std::fill(v.data.begin(), v.data.end(), id(t.model == "floor" ? "floor" : "fill", BLOCK_STONE));
            v.anchor = { 0, 0, 0 };
            out.push_back(std::move(v));
        } else if (t.model == "slope") {
            out.push_back(slopeModel({ std::max(1, p.w), t.size.y, t.size.z }, t.slopeThick, id("roof", BLOCK_STONE)));
        } else if (t.model == "gable") {
            out.push_back(gableModel(t.size, t.inset, id("fill", BLOCK_STONE)));
        } else if (t.model == "door") {
            VoxelVolume closed = doorModel(t.style, p, id);
            VoxelVolume open({ 1, closed.size.y, closed.size.x });
            for (int y = 0; y < closed.size.y; y++)
                for (int x = 0; x < closed.size.x; x++) open.set(0, y, x, closed.at(x, y, 0));
            closed.anchor = open.anchor = { 0, 0, 0 };
            out.push_back(std::move(closed));
            out.push_back(std::move(open));
        }
        return out;
    }

auto StructureRegistry::slopeModel(glm::ivec3 size, int th, uint16_t block) -> VoxelVolume {
        VoxelVolume v(size);
        for (int z = 0; z < size.z; z++)
        for (int x = 0; x < size.x; x++)
        for (int y = 0; y < size.y; y++) {
            float top = (z + 1) * (float)size.y / size.z;   // surface over this row
            if (y < top && y >= top - th - 0.001f) v.set(x, y, z, block);
        }
        v.anchor = { 0, 0, 0 };
        return v;
    }

auto StructureRegistry::gableModel(glm::ivec3 size, int inset, uint16_t block) -> VoxelVolume {
        VoxelVolume v(size);
        float half = size.x * 0.5f;
        for (int z = 0; z < size.z; z++)
        for (int x = 0; x < size.x; x++) {
            float in_ = std::min(x + 1.0f, (float)size.x - x);   // in from the nearer end
            float h = in_ * (float)size.y / half;               // the roof plane over it
            for (int y = 0; y < size.y; y++) if (y < h - inset) v.set(x, y, z, block);
        }
        v.anchor = { 0, 0, 0 };
        return v;
    }

auto StructureRegistry::fillMaterial(std::string s, const std::string& m, bool display) -> std::string {
        std::string mm = m;
        if (display && !mm.empty()) {
            // "grey_ashlar" → "Grey Ashlar" (each word capitalised)
            for (size_t i = 0; i < mm.size(); i++) {
                if (mm[i] == '_') mm[i] = ' ';
                if (i == 0 || mm[i - 1] == ' ') mm[i] = (char)std::toupper((unsigned char)mm[i]);
            }
        }
        for (const char* key : { "{m}", "{M}" }) {
            size_t at;
            while ((at = s.find(key)) != std::string::npos) {
                std::string rep = (std::string(key) == "{M}" && !mm.empty()) ? mm : (display ? mm : m);
                s.replace(at, 3, rep);
            }
        }
        // clean up a doubled or dangling separator when m is empty
        while (s.find("__") != std::string::npos) s.replace(s.find("__"), 2, "_");
        while (!s.empty() && (s.front() == '_' || s.front() == ' ')) s.erase(s.begin());
        return s;
    }

auto StructureRegistry::readModel(StructureType& s, const toml::table& t) -> void {
        std::string shp = t["shape"].value_or(std::string());
        const bool drawn = t["layers"].as_array() || t["hole"].as_array();
        if (s.kind == StructureKind::Door) s.model = "door";
        else if (shp == "wall" || shp == "pillar") s.model = shp;
        else if (s.foundation && shp.empty() && !drawn) s.model = "foundation";
        else if (shp == "slope" || shp == "gable") s.model = shp;
        else if (s.group == "floor" && shp.empty() && !drawn && s.kind == StructureKind::Build) s.model = "floor";
        else return;
        PieceSpec& d = s.defaults;
        d.w = s.size.x; d.h = s.size.y;
        s.style = t["style"].value_or(std::string(s.model == "door" ? "plain" : "plain"));
        const std::string self = gRegistry.get(s.block).name;
        auto role = [&](const char* key, const std::string& def) {
            std::string n = t[key].value_or(def);
            if (!n.empty()) d.blocks[key] = n;
        };
        if (s.model == "wall") {
            s.outside = t["outside"].value_or(t["style"].value_or(std::string("plain")));
            s.inside  = t["inside"].value_or(std::string("plain"));
            s.opening = t["opening"].value_or(std::string());
            s.arch    = t["arch"].value_or(false);
            s.glazing = t["glazing"].value_or(std::string());
            s.faced   = s.outside != s.inside || s.outside != "plain";
            d.blocks["fill"] = self;
            role("post", "timber_post"); role("beam", "timber_beam"); role("base", "stone_bricks");
            role("panel", "wainscot"); role("paint", "plaster"); role("inlay", "bricks");
            d.blocks["glass"] = t["glass"].value_or(std::string("none"));
            if (s.opening == "door") { d.openW = 10; d.openH = 24; }
            if (s.opening == "window") { d.openW = std::max(2, s.size.x / 2); d.openH = 9; d.sill = 12; }
            if (auto v = t["open_w"].value<int64_t>()) d.openW = (int)*v;
            if (auto v = t["open_h"].value<int64_t>()) d.openH = (int)*v;
            if (auto v = t["sill"].value<int64_t>()) d.sill = (int)*v;
        } else if (s.model == "foundation") {
            d.d = s.size.z;
            d.blocks["fill"] = self;
        } else if (s.model == "floor") {
            d.d = s.size.z;
            d.blocks["floor"] = self;
        } else if (s.model == "slope") {
            s.slope = true;
            s.slopeThick = std::max(1, (int)t["thickness"].value_or((int64_t)2));
            d.d = s.size.z;
            d.blocks["roof"] = self;
        } else if (s.model == "gable") {
            s.inset = (int)t["inset"].value_or((int64_t)2);
            d.d = s.size.z;
            d.blocks["fill"] = self;
        } else if (s.model == "pillar") {
            d.w = s.size.x;
            d.blocks["post"] = self;
            role("base", self); role("beam", self);
        } else {
            d.blocks["door"] = self;
            role("beam", s.style == "plain" ? self : std::string("timber_beam"));
        }
    }
