#pragma once
#include "../world/WorldEditor.h"
#include "../world/VoxelVolume.h"
#include "../world/StructureCatalog.h"
#include "../physics/IPhysics.h"
#include "../entity/Player.h"
#include "ItemRegistry.h"
#include "CubeTool.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <ostream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// DevTools — building operations shared by tools and commands
// ══════════════════════════════════════════════════════════
// Every operation here exists ONCE and is called from two
// places: the dev tool items (left/right click in Test Play)
// and the typed console commands (/set, /copy, /paste …).
// Scripts and the server will call the same functions later.
//
// All world changes go through WorldEditor, tagged with the
// source that asked for them.
//
// State kept here (and saved with the player):
//   selection  two corners, set by the wand or /pos1 /pos2
//   material   the block fill / brush / replace place
//   brush      radius for the brush and explosion tools
//   clipboard  what copy captured (not saved — use /save)
class DevTools {
public:
    // Explosion push on a body inside the blast, in voxels/s
    // at the centre, fading to nothing at the edge
    static constexpr float EXPLOSION_PUSH = 60.0f;
    static constexpr float BRUSH_MIN = 1.0f, BRUSH_MAX = 48.0f;
    static constexpr int   CUBE_MIN = 1, CUBE_MAX = 64;

    // Where structure files live
    static constexpr const char* STRUCTURE_DIR = "data/structures";

    // ── State ─────────────────────────────────────────────
    bool       hasPos1 = false, hasPos2 = false;
    glm::ivec3 pos1 = {0, 0, 0}, pos2 = {0, 0, 0};
    uint16_t   material    = BLOCK_STONE;
    float      brushRadius = 6.0f;
    int        cubeSize    = 8;        // Cube Tool width, voxels
    bool       cubeFree    = false;    // Shift held: off the grid
    std::shared_ptr<VoxelVolume> clipboard;

    // Copy tool: a clicked point waiting for "corner 1 or 2?"
    bool       copyPending = false;
    glm::ivec3 copyPoint   = {0, 0, 0};

    // Paste tool: once nudged, the paste position is locked
    // here and no longer follows the crosshair
    bool       pasteLocked = false;
    glm::ivec3 pasteSpot   = {0, 0, 0};

    // Paste lands here: the locked spot, else the target
    glm::ivec3 pasteTarget(const RaycastResult& hit) const {
        if (pasteLocked) return pasteSpot;
        return hit.blockPos + glm::ivec3(hit.normal);
    }
    bool pasteHasTarget(const RaycastResult& hit) const {
        return pasteLocked || hit.hit;
    }

    // Move the locked paste (locks it first if needed).
    //   fallback — where to lock when the crosshair is not on
    //              any block (a spot in front of the player)
    void nudgePaste(const RaycastResult& hit, glm::ivec3 step,
                    glm::ivec3 fallback);

    void releasePaste() {
        if (pasteLocked) log("paste released - it follows the crosshair again");
        pasteLocked = false;
    }

    // The copy prompt: assign the clicked point
    void answerCopyPrompt(int which) {
        if (!copyPending) return;
        copyPending = false;
        setPos(which, copyPoint);
    }
    void cancelCopyPrompt() {
        if (copyPending) log("point not used");
        copyPending = false;
    }

    // Messages for the player (console log + HUD)
    std::function<void(const std::string&)> log =
        [](const std::string&) {};

    // Point at the open world's editor (nullptr = no world)
    void attach(WorldEditor* ed) { editor = ed; }
    bool ready() const { return editor != nullptr; }
    WorldEditor* worldEditor() const { return editor; }   // for commands that build (blueprints, villages)

    // ── Selection ─────────────────────────────────────────
    bool hasSelection() const { return hasPos1 && hasPos2; }
    glm::ivec3 selMin()  const { return glm::min(pos1, pos2); }
    glm::ivec3 selMax()  const { return glm::max(pos1, pos2); }
    glm::ivec3 selSize() const { return selMax() - selMin() + glm::ivec3(1); }
    size_t     selVoxels() const {
        glm::ivec3 s = selSize();
        return (size_t)s.x * s.y * s.z;
    }

    void setPos(int which, glm::ivec3 p);

    void clearSelection() {
        hasPos1 = hasPos2 = false;
        log("selection cleared");
    }

    // ── Operations ────────────────────────────────────────
    // Each returns quietly if no world is open. Big jobs are
    // queued by the editor and report when finished.

    void fillSelection(uint16_t id, EditSource src);

    void replaceSelection(uint16_t from, uint16_t to, EditSource src);

    void sphere(glm::vec3 centre, float radius, uint16_t id,
                EditSource src) {
        if (!editor) return;
        EditBatch b = WorldEditor::sphere(centre, radius, id, src,
            id == BLOCK_AIR ? "carve" : "sphere");
        put(std::move(b));
    }

    // Crater plus a push on the player if they are close.
    // (Other bodies get pushed once entities exist.)
    void explode(glm::vec3 centre, float radius, EditSource src,
                 Player* player);

    void copySelection();

    //   withAir — also paste the clipboard's air (carves)
    void pasteAt(glm::ivec3 target, EditSource src, bool withAir = false);

    void rotateClipboard(int quarterTurns);

    void flipClipboard(char axis) {
        if (!clipboard) { log("clipboard is empty"); return; }
        clipboard = std::make_shared<VoxelVolume>(
            clipboard->mirrored(axis));
        log(std::string("clipboard mirrored along ") + axis);
    }

    void undo(int times = 1);

    void redo(int times = 1);

    // Structures: the clipboard to / from data/structures
    bool saveStructure(const std::string& name);

    // Put a catalog structure (a tree, or a saved file) in
    // the clipboard, ready for the Paste tool
    bool loadCatalogEntry(const StructureEntry& e);

    //   name — a saved structure, or a built-in one written
    //          with underscores ("oak_tree", "ancient_oak")
    bool loadStructure(const std::string& name);

    static std::vector<std::string> listStructures();

    void setMaterial(uint16_t id) {
        material = id;
        log("material: " + blockName(id));
    }

    void setBrush(float r) {
        brushRadius = std::clamp(r, BRUSH_MIN, BRUSH_MAX);
    }
    void setCube(int n) {
        cubeSize = std::clamp(n, CUBE_MIN, CUBE_MAX);
    }

    // The Cube Tool's cube for a hit ('placing' = left button)
    CubeBox cubeTarget(const RaycastResult& hit, bool placing) const {
        return cubeFor(hit.blockPos, glm::ivec3(hit.normal), cubeSize, !cubeFree, placing);
    }

    // ── Dev tool items ────────────────────────────────────
    // What a held dev tool does on a click. 'primary' is the
    // left button. 'hit' is the block under the crosshair.
    void useTool(DevToolKind kind, bool primary,
                 const RaycastResult& hit, Player& player);

    // One-line help for the HUD while a dev tool is held
    static const char* toolHint(DevToolKind kind);

    // ── Save / load (lines in player.dat) ─────────────────
    void write(std::ostream& out) const;

    bool read(const std::string& key, const std::string& value);

    void resetForNewWorld();

    // ── Helpers (also used by commands) ───────────────────
    static std::string blockName(uint16_t id) {
        return id == BLOCK_AIR ? "air" : gRegistry.get(id).name;
    }
    static std::string str(glm::ivec3 p) {
        char b[64];
        std::snprintf(b, sizeof(b), "%d %d %d", p.x, p.y, p.z);
        return b;
    }
    static std::string sizeStr(glm::ivec3 s) {
        char b[96];
        std::snprintf(b, sizeof(b), "%d x %d x %d = %lld voxels",
                      s.x, s.y, s.z, (long long)s.x * s.y * s.z);
        return b;
    }

public:
    // On a server (Msg::DevEdit): every edit goes to it instead of this world's
    // editor (ClientWorld::devEdit; an admin's, in Test Play: ServerHost::devEdit)
    std::function<void(EditBatch&&)> send;
private:
    WorldEditor* editor = nullptr;
    void put(EditBatch b) { if (send) send(std::move(b)); else if (editor) editor->submit(std::move(b)); }

    const ChunkManager& editorWorld() const { return editor->worldRef(); }

    bool needSelection();

    // Report the outcome when a batch finishes (it may be
    // queued and finish a few frames later)
    void report(EditBatch& b, const std::string& verb);

    static bool safeName(const std::string& n);

    static std::filesystem::path structurePath(const std::string& name) {
        return std::filesystem::path(STRUCTURE_DIR) / (name + ".vxvol");
    }
};
