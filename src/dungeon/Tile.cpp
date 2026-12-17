// Tile.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Tile.h"

auto dungeon::dirFromName(const std::string& s) -> int {
    if (s == "n" || s == "north") return North;
    if (s == "e" || s == "east") return East;
    if (s == "s" || s == "south") return South;
    if (s == "w" || s == "west") return West;
    if (s == "up" || s == "u") return Up;
    if (s == "down" || s == "d") return Down;
    return -1;
}

auto dungeon::TileInfo::write(std::ostream& f) const -> void {
        f << "\n[tile]   # a dungeon tile (dungeon/Tile.h)\n";
        f << "theme = \"" << theme << "\"\n";
        f << "kind = \"" << kind << "\"\n";
        f << "cells = [" << cells.x << ", " << cells.y << ", " << cells.z << "]   # half cells of 16 voxels\n";
        f << "weight = " << weight << "\n";
        if (minCount > 0) f << "min = " << minCount << "\n";
        if (maxCount >= 0) f << "max = " << maxCount << "\n";
        if (depthMin > 0) f << "depth_min = " << depthMin << "\n";
        if (depthMax < 99) f << "depth_max = " << depthMax << "\n";
        if (!rotate) f << "rotate = false\n";
        if (mirror) f << "mirror = true\n";
        f << "sockets = [\n";
        for (const Socket& s : sockets)
            f << "  { cell = [" << s.cell.x << ", " << s.cell.y << ", " << s.cell.z << "], face = \"" << dirName(s.face)
              << "\", type = \"" << s.type << "\" },\n";
        f << "]\n";
        for (const Marker& m : markers) {
            f << "\n[[tile.marker]]\nat = [" << m.at.x << ", " << m.at.y << ", " << m.at.z << "]\nkind = \"" << m.kind << "\"\n";
            for (auto& [k, v] : m.props) f << k << " = \"" << v << "\"\n";
        }
    }

auto dungeon::TileInfo::read(const toml::table& t) -> bool {
        theme = t["theme"].value_or(theme);
        kind  = t["kind"].value_or(kind);
        if (auto* a = t["cells"].as_array(); a && a->size() == 3)
            cells = glm::max(glm::ivec3((*a)[0].value_or(1), (*a)[1].value_or(1), (*a)[2].value_or(1)), glm::ivec3(1));
        weight   = (float)t["weight"].value_or(1.0);
        minCount = (int)t["min"].value_or(0);
        maxCount = (int)t["max"].value_or(-1);
        depthMin = (int)t["depth_min"].value_or(0);
        depthMax = (int)t["depth_max"].value_or(99);
        rotate   = t["rotate"].value_or(true);
        mirror   = t["mirror"].value_or(false);
        sockets.clear();
        if (auto* arr = t["sockets"].as_array())
            for (auto& n : *arr)
                if (auto* s = n.as_table()) {
                    Socket k;
                    if (auto* c = (*s)["cell"].as_array(); c && c->size() == 3)
                        k.cell = { (*c)[0].value_or(0), (*c)[1].value_or(0), (*c)[2].value_or(0) };
                    k.face = dirFromName((*s)["face"].value_or(std::string("n")));
                    k.type = (*s)["type"].value_or(std::string("door"));
                    if (k.face >= 0 && k.type != "wall") sockets.push_back(k);
                }
        markers.clear();
        if (auto* arr = t["marker"].as_array())
            for (auto& n : *arr)
                if (auto* m = n.as_table()) {
                    Marker k;
                    if (auto* a = (*m)["at"].as_array(); a && a->size() == 3)
                        k.at = { (*a)[0].value_or(0), (*a)[1].value_or(0), (*a)[2].value_or(0) };
                    k.kind = (*m)["kind"].value_or(std::string());
                    for (auto& [key, v] : *m) {
                        std::string ks(key.str());
                        if (ks == "at" || ks == "kind") continue;
                        if (auto sv = v.value<std::string>()) k.props[ks] = *sv;
                        else if (auto iv = v.value<int64_t>()) k.props[ks] = std::to_string(*iv);
                        else if (auto dv = v.value<double>()) k.props[ks] = std::to_string(*dv);
                    }
                    markers.push_back(k);
                }
        return true;
    }

auto dungeon::turnCell(glm::ivec3 c, glm::ivec3 size, int q) -> glm::ivec3 {
    switch (q & 3) {
    case 1:  return { size.z - 1 - c.z, c.y, c.x };
    case 2:  return { size.x - 1 - c.x, c.y, size.z - 1 - c.z };
    case 3:  return { c.z, c.y, size.x - 1 - c.x };
    default: return c;
    }
}

auto dungeon::makeVariant(const Tile& t, int q, bool mirror) -> TileVariant {
    TileVariant v;
    v.tile = &t; v.rot = q & 3; v.mirrored = mirror;
    glm::ivec3 cs = t.info.cells, vs = t.vol.size;
    // mirror first (along x), then turn
    VoxelVolume base = mirror ? t.vol.mirrored('x') : t.vol;
    std::vector<Socket> socks = t.info.sockets;
    std::vector<Marker> marks = t.info.markers;
    if (mirror) {
        for (Socket& s : socks) {
            s.cell.x = cs.x - 1 - s.cell.x;
            if (s.face == East) s.face = West; else if (s.face == West) s.face = East;
        }
        for (Marker& m : marks) m.at.x = vs.x - 1 - m.at.x;
    }
    v.vol = base.rotatedY(q);
    v.cells = turnedSize(cs, q);
    for (Socket& s : socks) { s.cell = turnCell(s.cell, cs, q); s.face = turnDir(s.face, q); }
    for (Marker& m : marks) m.at = turnCell(m.at, vs, q);
    v.sockets = socks;
    v.markers = marks;
    return v;
}

auto dungeon::TileSet::loadDir(const std::string& dir, const std::string& theme, std::string* report) -> int {
        tiles.clear(); variants.clear();
        themeName = theme;
        std::error_code ec;
        std::vector<std::filesystem::path> files;
        for (auto& e : std::filesystem::directory_iterator(dir, ec))
            if (e.path().extension() == ".toml") files.push_back(e.path());
        std::sort(files.begin(), files.end());
        std::ostringstream why;
        for (auto& f : files) {
            auto t = std::make_unique<Tile>();
            std::string err;
            if (!loadTile(f, *t, err)) { why << f.filename().string() << ": " << err << "\n"; continue; }
            tiles.push_back(std::move(t));
        }
        for (auto& t : tiles) {
            int turns = t->info.rotate ? 4 : 1;
            for (int m = 0; m < (t->info.mirror ? 2 : 1); m++)
                for (int q = 0; q < turns; q++) {
                    // a turn that comes out the same as one already made is skipped
                    TileVariant v = makeVariant(*t, q, m == 1);
                    bool dup = false;
                    for (auto& o : variants)
                        if (o.tile == t.get() && o.cells == v.cells && sameSockets(o, v) && o.vol.data == v.vol.data) { dup = true; break; }
                    if (!dup) variants.push_back(std::move(v));
                }
        }
        if (report) *report = why.str();
        return (int)tiles.size();
    }

auto dungeon::TileSet::loadTile(const std::filesystem::path& file, Tile& t, std::string& why) -> bool {
        try {
            toml::table tbl = toml::parse_file(file.string());
            auto* tt = tbl["tile"].as_table();
            if (!tt) { why = "no [tile] table"; return false; }
            t.name = tbl["name"].value_or(file.stem().string());
            t.info.read(*tt);
            std::string vox = tbl["voxels"].value_or(file.stem().string() + ".vxvol");
            if (!t.vol.load(file.parent_path() / vox)) { why = "can't read " + vox; return false; }
            if (t.vol.size != t.info.voxels()) {
                why = "voxels are " + std::to_string(t.vol.size.x) + "x" + std::to_string(t.vol.size.y) + "x" +
                      std::to_string(t.vol.size.z) + ", cells say " + std::to_string(t.info.voxels().x) + "x" +
                      std::to_string(t.info.voxels().y) + "x" + std::to_string(t.info.voxels().z);
                return false;
            }
            // markers: every marker block in the voxels, with its settings
            // from the file (a marker block with none listed still counts)
            std::vector<Marker> found;
            for (int y = 0; y < t.vol.size.y; y++)
            for (int z = 0; z < t.vol.size.z; z++)
            for (int x = 0; x < t.vol.size.x; x++) {
                std::string k = markerKindOf(t.vol.at(x, y, z));
                if (k.empty() || k == "secret") continue;      // a secret wall is all its blocks, not one marker
                Marker m;
                if (const Marker* listed = t.info.markerAt({ x, y, z })) m = *listed;
                m.at = { x, y, z }; m.kind = k;
                found.push_back(m);
            }
            t.info.markers = found;
            return true;
        } catch (const toml::parse_error& e) {
            why = std::string(e.description());
            return false;
        }
    }

auto dungeon::TileSet::saveTile(const Tile& t, const std::string& dir, std::string& why) -> bool {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        std::filesystem::path base = std::filesystem::path(dir) / t.name;
        if (!t.vol.save(base.string() + ".vxvol")) { why = "can't write the voxels"; return false; }
        std::ofstream f(base.string() + ".toml");
        if (!f) { why = "can't write the file"; return false; }
        f << "# A dungeon tile (dungeon/Tile.h, docs/world/dungeons.md): a blueprint whose\n"
             "# voxels are in the .vxvol beside it. Edit it in game: tile edit " << t.name << "\n\n";
        f << "name = \"" << t.name << "\"\n";
        f << "display = \"" << t.name << "\"\n";
        f << "tags = [\"dungeon\", \"" << t.info.theme << "\", \"" << t.info.kind << "\"]\n";
        f << "size = [" << t.vol.size.x << ", " << t.vol.size.y << ", " << t.vol.size.z << "]\n";
        f << "voxels = \"" << t.name << ".vxvol\"\n";
        t.info.write(f);
        return (bool)f;
    }
