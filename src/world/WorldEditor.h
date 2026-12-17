#pragma once
#include "../chunk/ChunkManager.h"
#include "../voxel/Voxel.h"
#include "../voxel/VoxelRegistry.h"
#include "VoxelVolume.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// WorldEditor — the ONE way anything changes the world
// ══════════════════════════════════════════════════════════
// The player breaking a block, a dev tool filling a box, a
// typed command, an explosion, and later scripts and the
// server all go through here. Nothing else writes to chunks.
//
// Why one door:
//   - Batching. An edit is collected first, then applied one
//     chunk at a time: decompress once, write, recompress
//     once, remesh once. Writing voxel by voxel would remesh
//     the same chunk hundreds of times.
//   - Source tags. Every batch says who made it, so the same
//     edit can have different results (a Survival break drops
//     an item; a dev break does not) and, later, permissions
//     and multiplayer sync key off it.
//   - Undo. A batch knows every voxel's old value, so keeping
//     those gives undo/redo for free.
//   - Big edits never freeze the game: queued batches are
//     applied a few chunks per frame by update().
//
// Main thread only — chunks belong to the main thread.

// Who made an edit
enum class EditSource : uint8_t {
    Player,      // survival hands and tools
    Dev,         // dev tools held in Test Play
    Command,     // typed console commands
    Explosion,   // explosions (any cause)
    Script,      // future: scripted events
    Server,      // future: multiplayer authority
};

const char* editSourceName(EditSource s);

// One voxel that actually changed
struct VoxelChange {
    glm::ivec3 pos;
    uint16_t   oldID;
    uint16_t   newID;
};

// What happened when a batch was applied
struct EditResult {
    size_t changed          = 0;  // voxels that took a new value
    size_t skippedUnloaded  = 0;  // target chunk not in memory
    size_t skippedProtected = 0;  // indestructible, or not the
                                  // block being replaced
    // Filled only when the batch asks for it (wantChanges)
    std::vector<VoxelChange> changes;
};

// ── EditBatch ─────────────────────────────────────────────
// A list of "set this voxel to that block", grouped by chunk.
// Build it with set(), then hand it to WorldEditor.
struct EditBatch {
    EditSource  source = EditSource::Dev;
    std::string label  = "edit";   // shown by undo: "undid fill"

    bool undoable    = true;   // keep old values for undo
    bool wantChanges = false;  // return every change (item drops)

    // Leave blocks without the "destructible" flag alone
    bool respectIndestructible = false;

    // Only overwrite voxels that are currently this block
    // (-1 = overwrite anything). Used by replace.
    int onlyReplace = -1;

    // Called when the batch has been fully applied
    std::function<void(const EditResult&)> onDone;

    // Add one voxel. Outside the world's height is ignored.
    void set(int wx, int wy, int wz, uint16_t id);

    size_t size()  const { return count; }
    bool   empty() const { return count == 0; }

    struct ChunkEdits {
        int cx = 0, cz = 0;
        std::vector<uint32_t> idx;
        std::vector<uint16_t> ids;
    };
    std::vector<ChunkEdits> chunks;

private:
    std::unordered_map<int64_t, size_t> lookup;
    size_t count = 0;

    ChunkEdits& chunkFor(int cx, int cz);
};

// ── WorldEditor ───────────────────────────────────────────
class WorldEditor {
public:
    // Undo keeps at most this many batches, and drops the
    // oldest once their voxels add up to more than the cap
    static constexpr size_t UNDO_MAX_BATCHES = 64;
    static constexpr size_t UNDO_MAX_VOXELS  = 32u * 1024u * 1024u;

    // Batches bigger than this are queued and spread across
    // frames instead of applied on the spot
    static constexpr size_t IMMEDIATE_LIMIT = 200000;

    explicit WorldEditor(ChunkManager& w) : world(w) {}

    // Told about every voxel that changes (world position, new
    // block): the server sends them on to clients (server/ServerHost.h)
    std::function<void(glm::ivec3, uint16_t)> onVoxel;
    // … and with the batch's label ("plan": a building's own: world/PlanManager.h
    // keeps every other edit inside a plan)
    std::function<void(glm::ivec3, uint16_t, const std::string&)> onEdit;

    // ── Applying ──────────────────────────────────────────
    // Apply now, whatever the size. Use for small edits
    // that must finish before the caller continues (the
    // player breaking one block).
    EditResult apply(EditBatch batch) {
        Job job = makeJob(std::move(batch));
        while (job.next < job.batch.chunks.size())
            applyChunk(job, job.batch.chunks[job.next++]);
        return finish(job);
    }

    // Apply now if small, otherwise queue it. The batch's
    // onDone tells you when it has finished.
    void submit(EditBatch batch);

    // Work through queued batches for up to budgetMs. Call
    // once per frame.
    void update(float budgetMs = 4.0f);

    // Finish every queued batch right now (before saving,
    // before undo)
    void flush() {
        while (!queue.empty()) update(1e9f);
    }

    bool   busy()        const { return !queue.empty(); }
    size_t queuedJobs()  const { return queue.size(); }

    // ── Undo / redo ───────────────────────────────────────
    // Undoes the most recent undoable batch, whoever made it.
    // Returns its label ("fill") or "" if there is nothing.
    std::string undo();

    std::string redo();

    size_t undoCount() const { return undoStack.size(); }
    size_t redoCount() const { return redoStack.size(); }

    // ── Shapes ────────────────────────────────────────────
    // These only BUILD batches; pass the result to apply() or
    // submit(). Coordinates are world voxels.

    // Every voxel in the box between two corners (inclusive,
    // either order)
    static EditBatch box(glm::ivec3 a, glm::ivec3 b, uint16_t id,
                         EditSource src, const std::string& label);

    // Every voxel whose centre is within radius of centre
    static EditBatch sphere(glm::vec3 centre, float radius,
                            uint16_t id, EditSource src,
                            const std::string& label);

    // An explosion crater: the inner 70 % becomes air, the
    // outer shell becomes each block's "broken" form
    // (on_destroy in blocks.toml: stone → cracked stone),
    // and indestructible blocks are left alone.
    static EditBatch explosion(const ChunkManager& w,
                               glm::vec3 centre, float radius,
                               EditSource src);

    // Place a volume so its anchor lands on 'target'.
    //   skipAir — air in the volume leaves the world alone,
    //             so a pasted tree does not carve a box out
    static EditBatch paste(const VoxelVolume& vol, glm::ivec3 target,
                           bool skipAir, EditSource src);

    // Copy the box between two corners out of the world.
    // Unloaded chunks read as air.
    VoxelVolume copy(glm::ivec3 a, glm::ivec3 b) const;

    const ChunkManager& worldRef() const { return world; }

    uint16_t typeAt(glm::ivec3 p) const {
        return world.typeAtVoxel(p.x, p.y, p.z);
    }

private:
    using Clock = std::chrono::steady_clock;

    ChunkManager& world;

    // Old and new value of every voxel a batch changed, per
    // chunk, in the order they were written
    struct ChunkUndo {
        int cx = 0, cz = 0;
        std::vector<uint32_t> idx;
        std::vector<uint16_t> oldIDs, newIDs;
    };
    struct UndoEntry {
        EditSource  source;
        std::string label;
        std::vector<ChunkUndo> chunks;
        size_t      voxels = 0;
    };

    struct Job {
        EditBatch  batch;
        size_t     next = 0;
        EditResult result;
        UndoEntry  undo;
    };

    std::deque<Job>        queue;
    std::vector<UndoEntry> undoStack, redoStack;
    size_t                 undoVoxels = 0;

    static EditBatch start(EditSource src, const std::string& label) {
        EditBatch b;
        b.source = src;
        b.label  = label;
        return b;
    }

    static float elapsedMs(Clock::time_point t) {
        return std::chrono::duration<float, std::milli>(
            Clock::now() - t).count();
    }

    // Calls fn(x, y, z, distance) for every voxel in a sphere
    template <typename Fn>
    static void forSphere(glm::vec3 c, float r, Fn&& fn) {
        int x0 = (int)std::floor(c.x - r), x1 = (int)std::ceil(c.x + r);
        int y0 = std::max(0, (int)std::floor(c.y - r));
        int y1 = std::min(WORLD_HEIGHT - 1, (int)std::ceil(c.y + r));
        int z0 = (int)std::floor(c.z - r), z1 = (int)std::ceil(c.z + r);
        for (int y = y0; y <= y1; y++)
        for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
            glm::vec3 d = glm::vec3(x + 0.5f, y + 0.5f, z + 0.5f) - c;
            float dist = glm::length(d);
            if (dist <= r) fn(x, y, z, dist);
        }
    }

    Job makeJob(EditBatch batch) {
        Job job;
        job.undo.source = batch.source;
        job.undo.label  = batch.label;
        job.batch       = std::move(batch);
        return job;
    }

    // Write one chunk's share of a batch
    static constexpr size_t SMALL_EDIT = 20000;   // voxels in one chunk: spliced (Chunk::patchIndices)
    void applyChunk(Job& job, EditBatch::ChunkEdits& ce);

    EditResult finish(Job& job) {
        if (job.batch.undoable && job.undo.voxels > 0)
            pushUndo(std::move(job.undo), /*clearRedo=*/true);
        if (job.batch.onDone) job.batch.onDone(job.result);
        return std::move(job.result);
    }

    void pushUndo(UndoEntry e, bool clearRedo);

    // Put an undo entry's old values back (forward = false)
    // or its new values again (forward = true). Old values
    // are written in reverse order so a voxel written twice
    // in one batch ends up with its original value.
    void replay(const UndoEntry& e, bool forward);

    // Chunk + index in chunk → world voxel
    static glm::ivec3 worldPos(int cx, int cz, uint32_t idx) {
        int z = (int)(idx % VOXEL_DIM);
        int x = (int)((idx / VOXEL_DIM) % VOXEL_DIM);
        int y = (int)(idx / (VOXEL_DIM * VOXEL_DIM));
        return { cx * VOXEL_DIM + x, y, cz * VOXEL_DIM + z };
    }
};
