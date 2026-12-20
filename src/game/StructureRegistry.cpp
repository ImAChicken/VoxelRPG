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

// Coastal kit. Model origins are the low corner except for the palm's root.
VoxelVolume coastalModel(const std::string& name) {
    auto id=[](const char* block){ return gRegistry.getIDByName(block); };
    const auto wood=id("timber_beam"), deck=id("oak_boards"), trim=id("white_plaster"),
               aqua=id("lagoon_paint"), pink=id("hibiscus_paint"), gold=id("mango_paint"),
               glow=id("lamp_white"), glass=id("glass"), straw=id("straw_thatch");
    const std::string key=name.substr(6);
    const bool inn=key=="inn", bar=key=="bar";
    const int W=inn?48:bar?44:40, D=bar?38:34;
    VoxelVolume v;
    auto box=[&](int x,int y,int z,int w,int h,int d,uint16_t mat){
        for(int j=y;j<y+h;j++) for(int k=z;k<z+d;k++) for(int i=x;i<x+w;i++)
            v.set(i,j,k,mat);
    };
    if(key=="pavilion") {
        // Open centre keeps the arch, footing and both arrival lanes independent of build order.
        v.resize({65,55,65});
        for(int i=0;i<12;i++){
            float a=(i+.5f)*.52359878f;
            int x=32+int(std::round(27*std::cos(a))), z=32+int(std::round(27*std::sin(a)));
            box(x-1,0,z-1,3,36,3,wood);
            box(x-2,0,z-2,5,3,5,deck);
            box(x-2,28,z-2,5,2,5,aqua);
            box(x-1,26,z-1,3,2,3,id("lamp_amber"));
        }
        for(int x=-32;x<=32;x++) for(int z=-32;z<=32;z++){
            int r=int(std::ceil(std::hypot(float(x),float(z))));
            if(r>32) continue;
            if(r>=25 && r<=28) box(x+32,30,z+32,1,4,1,wood);
            int h=50-r/2;
            box(x+32,h,z+32,1,3,1,r%8==0?deck:straw);
        }
        box(30,51,30,5,4,5,wood);
        v.anchor={0,0,0};
        return v;
    }
    if(key=="hotel" || key=="apartment") {
        const bool hotel=key=="hotel";
        v.resize({122,68,58});
        for(int floor=0;floor<2;floor++){
            int y=1+28*floor;
            box(0,y-1,0,122,1,45,deck);
            for(int n=0;n<5;n++){
                int x=n*24;
                auto paint=hotel?(n%2?aqua:trim):(n%2?gold:pink);
                box(x,y,0,2,27,31,trim);
                box(x+2,y,0,22,27,2,paint);
                box(x+6,y+8,0,12,10,2,glass);
                box(x+2,y,29,22,27,2,paint);
                box(x+12,y,29,12,27,2,BLOCK_AIR); // standard doorway_4 with a 27-voxel wall
                box(x+3,y+8,29,9,10,2,glass);
                box(x+2,y+7,31,11,1,2,trim);
                box(x+10,y+26,14,3,1,3,id("lamp_amber"));
                box(x,y,42,2,27,2,trim);
                for(int z=0;z<6;z++) box(x+2,y+23-z/2,31+z,11,2,1,(z+n)%2?trim:paint);
            }
            box(120,y,0,2,27,31,trim);
            box(120,y,42,2,27,2,trim);
        }
        for(int x=0;x<122;x++) if(x<72 || x>=86) {
            if(x%3==0) box(x,29,43,1,8,1,trim);
            box(x,36,43,1,1,1,wood);
        }
        // Outside stair rises eastward into a wide gap in the balcony rail.
        for(int i=0;i<28;i++) {
            box(44+i,0,45,1,i+1,12,deck);
            box(44+i,i+1,45,1,1,12,trim);
            box(44+i,i+2,56,1,7,1,wood);
        }
        box(72,0,45,14,29,12,deck);
        box(72,29,56,14,7,1,wood);
        box(0,56,0,122,2,45,trim);
        if (hotel) {
            for(int i=0;i<10;i++) box(i,58+i,i,122-2*i,1,45-2*i,straw);
        } else {
            for(int z : {0,43}) box(0,58,z,122,3,2,pink);
            for(int x : {0,120}) box(x,58,0,2,3,45,pink);
        }
        v.anchor={0,0,0};
        return v;
    }
    if(key=="palm") {
        v.resize({31,49,31});
        v.anchor={15,0,15};
        for(int y=0;y<42;y++){
            int x=15+y*y/540;
            if(y<3) v.set(x,y,15,BLOCK_LOG_Y);
            else box(x-1,y,14,3,1,3,BLOCK_LOG_Y);
        }
        for(int i=0;i<10;i++) for(int r=0;r<=12;r++){
            float a=i*.62831853f;
            int x=18+int(std::cos(a)*r), z=15+int(std::sin(a)*r);
            int y=40+int(1.55f*r-.16f*r*r)+(i%3);
            int b=r<11?1:0;
            box(x-b,y,z-b,2*b+1,r>8?3:2,2*b+1,id(i%2?"leaves":"willow_leaves"));
        }
        return v;
    }
    v.anchor={0,0,0};
    if(key=="shade" || key=="table") {
        bool shade=key=="shade";
        int r=shade?9:6;
        v.resize({2*r+1,shade?27:10,2*r+1});
        box(r-1,0,r-1,2,shade?25:9,2,wood);
        for(int x=-r;x<=r;x++) for(int z=-r;z<=r;z++){
            int m=std::max(abs(x),abs(z));
            if(abs(x)+abs(z)>r+r/2) continue;
            int y=shade?25-m/2:8;
            box(x+r,y,z+r,1,2,1,shade?(abs(x)>abs(z)?pink:trim):deck);
        }
    } else if(key=="lounger"){
        v.resize({7,11,16});
        for(int x:{0,6}) for(int z:{3,13}) box(x,0,z,1,4,1,wood);
        for(int z=0;z<16;z++) {
            int y=3+std::max(0,6-z);
            box(0,y,z,7,2,1,deck);
            box(1,y+1,z,5,1,1,aqua);
        }
    } else {
        const int roof=inn?58:30;
        v.resize({W,roof+(bar?21:3),D});
        auto paint=inn||key=="fish"||key=="repairs"?aqua:key=="cafe"?gold:pink;
        // Open centre aisle, glazed sides, counter windows and a shaded veranda.
        box(2,0,2,W-4,1,D-2,deck);
        for(int level=0;level<(inn?2:1);level++){
            int y=level*28+1;
            box(2,y,2,W-4,28,2,paint);
            for(int x:{2,W-4}){
                box(x,y,4,2,28,D-13,paint);
                for(int z:{7,17}) box(x,y+8,z,2,10,7,glass);
                box(x,y,D-4,2,28,2,trim);
            }
            box(2,y,D-9,W-4,28,2,paint);
            for(int x:{5,W-14}) {
                box(x,y+8,D-9,9,10,2,level||inn?glass:BLOCK_AIR);
                box(x-1,y+7,D-7,11,1,3,trim);
            }
            box(W/2-5,y,D-9,10,21,2,level?glass:BLOCK_AIR);
            box(1,y+27,1,W-2,1,D-3,trim);
            box(W/2-1,y+26,10,2,1,2,id("lamp_amber"));
            if(level) {
                // Stair along the inside back wall, with a landing at the west end.
                box(7,28,5,24,2,8,BLOCK_AIR);
                for(int i=0;i<28;i++) box(34-i,1+i,5,1,1,8,deck);
            }
            if(level) for(int x=3;x<W-3;x+=3) box(x,y,D-3,1,7,1,trim);
            if(level) box(2,y+7,D-3,W-4,1,1,trim);
        }
        for(int z=0;z<7;z++) for(int x=2;x<W-2;x++)
            box(x,23-z/2,D-7+z,1,2,1,(x/3)%2?trim:(paint==pink?pink:aqua));
        box(0,roof-1,0,W,3,D,bar?straw:deck);
        if(bar) for(int i=1;i<=17;i++)
            box(i,roof+i+1,i,W-2*i,2,D-2*i,straw);
        // Backlit 3 by 5 lettering on the fascia above the veranda.
        const std::string label=inn?"OCEAN VIEW":bar?"HULA BAR":key=="ice"?"ICE":key=="fish"?"FISH":
                                key=="repairs"?"REPAIRS":key=="store"?"STORE":"CAFE";
        const char* letters="ABCEFHILNOPRSTUVW";
        const int glyph[]={0x2bed,0x6bae,0x7927,0x79e7,0x79e4,0x5bed,0x7497,0x4927,0x5ffd,
                            0x7b6f,0x7be4,0x6bad,0x79cf,0x7492,0x5b6f,0x5b6a,0x5bfd};
        int start=(W-int(label.size())*4)/2;
        box(start-1,roof-7,D-2,int(label.size())*4+1,7,1,id("dark_planks"));
        for(char ch:label){
            if(auto p=std::strchr(letters,ch)) for(int j=0;j<15;j++)
                if(glyph[p-letters] & (1<<(14-j))) v.set(start+j%3,roof-2-j/3,D-1,glow);
            start+=4;
        }
    }
    v.anchor={0,0,0};
    return v;
}
