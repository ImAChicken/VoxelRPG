// DevTools.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "DevTools.h"

auto DevTools::nudgePaste(const RaycastResult& hit, glm::ivec3 step,
                    glm::ivec3 fallback) -> void {
        if (!clipboard) { log("clipboard is empty - copy something first"); return; }
        if (!pasteLocked) {
            pasteSpot   = hit.hit ? hit.blockPos + glm::ivec3(hit.normal)
                                  : fallback;
            pasteLocked = true;
            log("paste locked - arrows / Page Up / Page Down move it, Backspace releases");
        }
        pasteSpot += step;
    }

auto DevTools::setPos(int which, glm::ivec3 p) -> void {
        if (which == 1) { pos1 = p; hasPos1 = true; }
        else            { pos2 = p; hasPos2 = true; }
        std::string msg = "corner " + std::to_string(which) + " = " +
                          str(p);
        if (hasSelection()) msg += "  (" + sizeStr(selSize()) + ")";
        log(msg);
    }

auto DevTools::fillSelection(uint16_t id, EditSource src) -> void {
        if (!needSelection()) return;
        EditBatch b = WorldEditor::box(pos1, pos2, id, src,
            id == BLOCK_AIR ? "clear" : "fill");
        report(b, id == BLOCK_AIR ? "cleared" : "filled");
        editor->submit(std::move(b));
    }

auto DevTools::replaceSelection(uint16_t from, uint16_t to, EditSource src) -> void {
        if (!needSelection()) return;
        EditBatch b = WorldEditor::box(pos1, pos2, to, src, "replace");
        b.onlyReplace = from;
        report(b, "replaced " + blockName(from) + " ->");
        editor->submit(std::move(b));
    }

auto DevTools::explode(glm::vec3 centre, float radius, EditSource src,
                 Player* player) -> void {
        if (!editor) return;
        editor->submit(WorldEditor::explosion(editorWorld(), centre,
                                              radius, src));
        if (player && player->rules().hasBody) {
            glm::vec3 mid = player->position +
                glm::vec3(0.0f, player->height * 0.5f, 0.0f);
            glm::vec3 d = mid - centre;
            float dist = glm::length(d);
            float reach = radius * 2.0f;
            if (dist < reach) {
                glm::vec3 dir = dist > 0.01f ? d / dist
                                             : glm::vec3(0, 1, 0);
                dir.y = std::max(dir.y, 0.35f);   // always some lift
                // an impulse: EXPLOSION_PUSH is the speed it gives
                // an average 70 kg body; physics divides by the
                // real mass and passes it to the ragdoll, which
                // knocks the body down when it is strong enough
                player->hit(centre + d * 0.8f, glm::normalize(dir) *
                    EXPLOSION_PUSH * Human::REFERENCE_MASS * (1.0f - dist / reach));
            }
        }
    }

auto DevTools::copySelection() -> void {
        if (!needSelection()) return;
        clipboard = std::make_shared<VoxelVolume>(
            editor->copy(pos1, pos2));
        log("copied " + sizeStr(clipboard->size) +
            " - paste places its bottom centre on the target");
    }

auto DevTools::pasteAt(glm::ivec3 target, EditSource src, bool withAir) -> void {
        if (!editor) return;
        if (!clipboard || clipboard->empty()) {
            log("clipboard is empty - copy something first");
            return;
        }
        EditBatch b = WorldEditor::paste(*clipboard, target, !withAir, src);
        report(b, "pasted");
        editor->submit(std::move(b));
    }

auto DevTools::rotateClipboard(int quarterTurns) -> void {
        if (!clipboard) { log("clipboard is empty"); return; }
        clipboard = std::make_shared<VoxelVolume>(
            clipboard->rotatedY(quarterTurns));
        log("clipboard turned " + std::to_string(quarterTurns * 90 % 360) +
            "deg -> " + sizeStr(clipboard->size));
    }

auto DevTools::undo(int times) -> void {
        if (!editor) return;
        for (int i = 0; i < times; i++) {
            std::string what = editor->undo();
            if (what.empty()) { log("nothing to undo"); return; }
            log("undid " + what);
        }
    }

auto DevTools::redo(int times) -> void {
        if (!editor) return;
        for (int i = 0; i < times; i++) {
            std::string what = editor->redo();
            if (what.empty()) { log("nothing to redo"); return; }
            log("redid " + what);
        }
    }

auto DevTools::saveStructure(const std::string& name) -> bool {
        if (!clipboard) { log("clipboard is empty"); return false; }
        if (!safeName(name)) { log("bad name: " + name); return false; }
        auto path = structurePath(name);
        if (!clipboard->save(path)) {
            log("could not write " + path.string());
            return false;
        }
        log("saved " + path.string());
        return true;
    }

auto DevTools::loadCatalogEntry(const StructureEntry& e) -> bool {
        if (!e.builtIn) return loadStructure(e.file);
        ChunkPtr chunk = e.make();
        auto vol = std::make_shared<VoxelVolume>(volumeFromStructureChunk(*chunk));
        if (vol->empty()) { log(e.name + " is empty"); return false; }
        clipboard   = vol;
        pasteLocked = false;
        log("loaded " + e.name + " (" + sizeStr(vol->size) + ")");
        return true;
    }

auto DevTools::loadStructure(const std::string& name) -> bool {
        for (const StructureEntry& e : structureCatalog()) {
            if (!e.builtIn) continue;
            std::string key = e.name;
            for (char& c : key) c = (c == ' ') ? '_' : (char)std::tolower((unsigned char)c);
            if (key == name) return loadCatalogEntry(e);
        }
        if (!safeName(name)) { log("bad name: " + name); return false; }
        auto vol = std::make_shared<VoxelVolume>();
        if (!vol->load(structurePath(name))) {
            log("no structure called " + name);
            return false;
        }
        clipboard   = vol;
        pasteLocked = false;
        log("loaded " + name + " into the clipboard (" +
            sizeStr(vol->size) + ")");
        return true;
    }

auto DevTools::listStructures() -> std::vector<std::string> {
        std::vector<std::string> out;
        std::error_code ec;
        for (auto& e : std::filesystem::directory_iterator(STRUCTURE_DIR, ec))
            if (e.path().extension() == ".vxvol")
                out.push_back(e.path().stem().string());
        std::sort(out.begin(), out.end());
        return out;
    }

auto DevTools::useTool(DevToolKind kind, bool primary,
                 const RaycastResult& hit, Player& player) -> void {
        if (!editor) return;
        const EditSource src = EditSource::Dev;
        glm::ivec3 block   = hit.blockPos;
        glm::ivec3 against = hit.blockPos + glm::ivec3(hit.normal);

        switch (kind) {
        case DevToolKind::Wand:
            if (!hit.hit) return;
            setPos(primary ? 1 : 2, block);
            break;
        case DevToolKind::Fill:
            fillSelection(primary ? material : BLOCK_AIR, src);
            break;
        case DevToolKind::Replace:
            if (!hit.hit) return;
            // left: the clicked block type → material
            // right: material → air (clears just that block type)
            if (primary) replaceSelection((uint16_t)hit.blockID, material, src);
            else         replaceSelection(material, BLOCK_AIR, src);
            break;
        case DevToolKind::Brush:
            if (!hit.hit) return;
            sphere(glm::vec3(primary ? against : block) + 0.5f,
                   brushRadius, primary ? material : BLOCK_AIR, src);
            break;
        case DevToolKind::Copy:
            // left: pick a point, then answer 1 or 2
            // right: copy the selection
            if (primary) {
                if (!hit.hit) return;
                copyPoint   = block;
                copyPending = true;
            } else {
                copySelection();
            }
            break;
        case DevToolKind::Paste:
            if (primary) {
                if (pasteHasTarget(hit)) pasteAt(pasteTarget(hit), src);
            } else {
                rotateClipboard(1);
            }
            break;
        case DevToolKind::Explode:
            if (!hit.hit) return;
            explode(glm::vec3(block) + 0.5f,
                    primary ? brushRadius : brushRadius * 2.0f,
                    EditSource::Explosion, &player);
            break;
        case DevToolKind::Cube: {
            // left: fill the cube's empty voxels with material
            // right: clear the cube
            if (!hit.hit) return;
            CubeBox c = cubeTarget(hit, primary);
            EditBatch b = WorldEditor::box(c.lo, c.hi, primary ? material : BLOCK_AIR, src,
                                           primary ? "cube" : "break cube");
            if (primary) b.onlyReplace = BLOCK_AIR;
            editor->submit(std::move(b));
            break;
        }
        case DevToolKind::Breaker:
            if (!hit.hit) return;
            if (primary)
                editor->apply(WorldEditor::box(block, block, BLOCK_AIR,
                                               src, "break"));
            else
                editor->apply(WorldEditor::box(block - glm::ivec3(1),
                    block + glm::ivec3(1), BLOCK_AIR, src, "break 3x3"));
            break;
        default:
            break;
        }
    }

auto DevTools::toolHint(DevToolKind kind) -> const char* {
        switch (kind) {
        case DevToolKind::Wand:    return "{use_left}: corner 1   {use_right}: corner 2";
        case DevToolKind::Fill:    return "{use_left}: fill selection   {use_right}: clear selection";
        case DevToolKind::Replace: return "{use_left}: clicked type -> material   {use_right}: material -> air";
        case DevToolKind::Brush:   return "{use_left}: sphere   {use_right}: carve   {nudge_forward} {nudge_back}: size";
        case DevToolKind::Copy:    return "{use_left}: pick a point   {use_right}: copy selection";
        case DevToolKind::Paste:   return "{use_left}: paste   {use_right}: turn 90   {nudge} {nudge_up} {nudge_down}: move   {tool_cancel}: release";
        case DevToolKind::Explode: return "{use_left}: blast   {use_right}: double blast   {nudge_forward} {nudge_back}: size";
        case DevToolKind::Breaker: return "{use_left}: break   {use_right}: break 3x3x3";
        case DevToolKind::Cube:    return "{use_left}: place cube   {use_right}: break cube   {nudge_forward} {nudge_back}: size   {sprint}: off grid";
        default:                   return "";
        }
    }

auto DevTools::write(std::ostream& out) const -> void {
        out << "devtools.material=" << blockName(material) << "\n";
        out << "devtools.brush=" << brushRadius << "\n";
        out << "devtools.cube=" << cubeSize << "\n";
        if (hasPos1) out << "devtools.pos1=" << pos1.x << " " << pos1.y
                         << " " << pos1.z << "\n";
        if (hasPos2) out << "devtools.pos2=" << pos2.x << " " << pos2.y
                         << " " << pos2.z << "\n";
    }

auto DevTools::read(const std::string& key, const std::string& value) -> bool {
        if (key == "devtools.material") {
            uint16_t id = gRegistry.getIDByName(value);
            if (id) material = id;
        } else if (key == "devtools.brush") {
            setBrush((float)std::atof(value.c_str()));
        } else if (key == "devtools.cube") {
            setCube(std::atoi(value.c_str()));
        } else if (key == "devtools.pos1" || key == "devtools.pos2") {
            glm::ivec3 p;
            if (std::sscanf(value.c_str(), "%d %d %d",
                            &p.x, &p.y, &p.z) == 3) {
                if (key.back() == '1') { pos1 = p; hasPos1 = true; }
                else                   { pos2 = p; hasPos2 = true; }
            }
        } else {
            return false;
        }
        return true;
    }

auto DevTools::resetForNewWorld() -> void {
        copyPending = pasteLocked = false;
        hasPos1 = hasPos2 = false;
        material    = BLOCK_STONE;
        brushRadius = 6.0f;
        cubeSize = 8;
        clipboard.reset();
    }

auto DevTools::needSelection() -> bool {
        if (!editor) return false;
        if (!hasSelection()) {
            log("no selection - set both corners with the wand or /pos1 /pos2");
            return false;
        }
        return true;
    }

auto DevTools::report(EditBatch& b, const std::string& verb) -> void {
        auto logFn = log;
        b.onDone = [logFn, verb](const EditResult& r) {
            std::string msg = verb + " " + std::to_string(r.changed) +
                              " voxels";
            if (r.skippedUnloaded)
                msg += "  (" + std::to_string(r.skippedUnloaded) +
                       " skipped: chunk not loaded)";
            logFn(msg);
        };
    }

auto DevTools::safeName(const std::string& n) -> bool {
        if (n.empty() || n.size() > 64) return false;
        for (char c : n)
            if (!(std::isalnum((unsigned char)c) || c == '_' || c == '-'))
                return false;
        return true;
    }
