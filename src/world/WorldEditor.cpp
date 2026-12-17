// WorldEditor.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "WorldEditor.h"

auto editSourceName(EditSource s) -> const char* {
    switch (s) {
    case EditSource::Player:    return "player";
    case EditSource::Dev:       return "dev";
    case EditSource::Command:   return "command";
    case EditSource::Explosion: return "explosion";
    case EditSource::Script:    return "script";
    case EditSource::Server:    return "server";
    }
    return "?";
}

auto EditBatch::set(int wx, int wy, int wz, uint16_t id) -> void {
        if (wy < 0 || wy >= WORLD_HEIGHT) return;
        int cx = ChunkManager::chunkCoord(wx);
        int cz = ChunkManager::chunkCoord(wz);
        int lx = wx - cx * VOXEL_DIM;
        int lz = wz - cz * VOXEL_DIM;
        ChunkEdits& c = chunkFor(cx, cz);
        c.idx.push_back((uint32_t)Chunk::index(lx, wy, lz));
        c.ids.push_back(id);
        count++;
    }

auto EditBatch::chunkFor(int cx, int cz) -> ChunkEdits& {
        int64_t key = ((int64_t)cx << 32) ^ (uint32_t)cz;
        auto it = lookup.find(key);
        if (it != lookup.end()) return chunks[it->second];
        lookup[key] = chunks.size();
        chunks.push_back(ChunkEdits{ cx, cz, {}, {} });
        return chunks.back();
    }

auto WorldEditor::submit(EditBatch batch) -> void {
        if (batch.size() <= IMMEDIATE_LIMIT && queue.empty()) {
            EditResult r = apply(std::move(batch));
            (void)r;
            return;
        }
        queue.push_back(makeJob(std::move(batch)));
    }

auto WorldEditor::update(float budgetMs) -> void {
        auto start = Clock::now();
        while (!queue.empty()) {
            Job& job = queue.front();
            while (job.next < job.batch.chunks.size()) {
                applyChunk(job, job.batch.chunks[job.next++]);
                if (elapsedMs(start) > budgetMs) return;
            }
            Job done = std::move(queue.front());
            queue.pop_front();
            finish(done);
        }
    }

auto WorldEditor::undo() -> std::string {
        flush();
        if (undoStack.empty()) return "";
        UndoEntry e = std::move(undoStack.back());
        undoStack.pop_back();
        undoVoxels -= e.voxels;
        replay(e, /*forward=*/false);
        std::string label = e.label;
        redoStack.push_back(std::move(e));
        return label;
    }

auto WorldEditor::redo() -> std::string {
        flush();
        if (redoStack.empty()) return "";
        UndoEntry e = std::move(redoStack.back());
        redoStack.pop_back();
        replay(e, /*forward=*/true);
        std::string label = e.label;
        pushUndo(std::move(e), /*clearRedo=*/false);
        return label;
    }

auto WorldEditor::box(glm::ivec3 a, glm::ivec3 b, uint16_t id,
                         EditSource src, const std::string& label) -> EditBatch {
        EditBatch batch = start(src, label);
        glm::ivec3 lo = glm::min(a, b), hi = glm::max(a, b);
        lo.y = std::max(lo.y, 0);
        hi.y = std::min(hi.y, WORLD_HEIGHT - 1);
        for (int y = lo.y; y <= hi.y; y++)
        for (int z = lo.z; z <= hi.z; z++)
        for (int x = lo.x; x <= hi.x; x++)
            batch.set(x, y, z, id);
        return batch;
    }

auto WorldEditor::sphere(glm::vec3 centre, float radius,
                            uint16_t id, EditSource src,
                            const std::string& label) -> EditBatch {
        EditBatch batch = start(src, label);
        forSphere(centre, radius, [&](int x, int y, int z, float) {
            batch.set(x, y, z, id);
        });
        return batch;
    }

auto WorldEditor::explosion(const ChunkManager& w,
                               glm::vec3 centre, float radius,
                               EditSource src) -> EditBatch {
        EditBatch batch = start(src, "explosion");
        batch.respectIndestructible = true;
        float inner = radius * 0.7f;
        forSphere(centre, radius, [&](int x, int y, int z, float d) {
            uint16_t old = w.typeAtVoxel(x, y, z);
            if (old == BLOCK_AIR) return;
            uint16_t id = BLOCK_AIR;
            if (d > inner) id = gRegistry.get(old).onDestroyID;
            batch.set(x, y, z, id);
        });
        return batch;
    }

auto WorldEditor::paste(const VoxelVolume& vol, glm::ivec3 target,
                           bool skipAir, EditSource src) -> EditBatch {
        EditBatch batch = start(src, "paste");
        glm::ivec3 origin = target - vol.anchor;
        for (int y = 0; y < vol.size.y; y++)
        for (int z = 0; z < vol.size.z; z++)
        for (int x = 0; x < vol.size.x; x++) {
            uint16_t id = vol.at(x, y, z);
            if (skipAir && id == BLOCK_AIR) continue;
            batch.set(origin.x + x, origin.y + y, origin.z + z, id);
        }
        return batch;
    }

auto WorldEditor::copy(glm::ivec3 a, glm::ivec3 b) const -> VoxelVolume {
        glm::ivec3 lo = glm::min(a, b), hi = glm::max(a, b);
        lo.y = std::max(lo.y, 0);
        hi.y = std::min(hi.y, WORLD_HEIGHT - 1);
        VoxelVolume vol(hi - lo + glm::ivec3(1));
        for (int y = lo.y; y <= hi.y; y++)
        for (int z = lo.z; z <= hi.z; z++)
        for (int x = lo.x; x <= hi.x; x++)
            vol.set(x - lo.x, y - lo.y, z - lo.z,
                    world.typeAtVoxel(x, y, z));
        return vol;
    }

auto WorldEditor::applyChunk(Job& job, EditBatch::ChunkEdits& ce) -> void {
        const EditBatch& b = job.batch;
        Chunk* chunk = world.getChunk(ce.cx, ce.cz);
        if (!chunk) {
            job.result.skippedUnloaded += ce.idx.size();
            return;
        }

        size_t    changedHere = 0;
        uint8_t   sections = 0;             // which sections changed
        glm::ivec3 boxLo(1 << 30), boxHi(-(1 << 30));   // round what changed (column-local x, z; world y)
        ChunkUndo cu;
        cu.cx = ce.cx;
        cu.cz = ce.cz;
        // a small edit (a door, a few blocks) is spliced into the
        // compressed runs at the end, not written into an expanded copy
        // that's then compressed again (milliseconds per section)
        const bool small = ce.idx.size() <= SMALL_EDIT;
        std::vector<std::pair<uint32_t, uint16_t>> spliced;

        for (size_t i = 0; i < ce.idx.size(); i++) {
            uint32_t at  = ce.idx[i];
            uint16_t old = chunk->getIndex(at);
            uint16_t id  = ce.ids[i];
            if (old == id) continue;
            if (b.onlyReplace >= 0 && old != (uint16_t)b.onlyReplace) {
                job.result.skippedProtected++;
                continue;
            }
            if (b.respectIndestructible && old != BLOCK_AIR &&
                !gRegistry.get(old).isDestructible()) {
                job.result.skippedProtected++;
                continue;
            }
            if (small) spliced.push_back({ at, id });
            else chunk->setIndex(at, id);
            if (onVoxel) onVoxel(worldPos(ce.cx, ce.cz, at), id);
            if (onEdit) onEdit(worldPos(ce.cx, ce.cz, at), id, b.label);
            sections |= (uint8_t)(1u << (at / VOXEL_COUNT));
            { const glm::ivec3 lp = worldPos(0, 0, at); boxLo = glm::min(boxLo, lp); boxHi = glm::max(boxHi, lp); }
            changedHere++;
            job.result.changed++;
            if (b.undoable) {
                cu.idx.push_back(at);
                cu.oldIDs.push_back(old);
                cu.newIDs.push_back(id);
            }
            if (b.wantChanges)
                job.result.changes.push_back(
                    { worldPos(ce.cx, ce.cz, at), old, id });
        }

        if (small) chunk->patchIndices(std::move(spliced));
        chunk->compress();                  // recompress once (sections expanded by a big edit)
        (void)sections;
        if (changedHere) world.markDirtyBox(ce.cx, ce.cz, boxLo, boxHi);  // save + remesh (round what changed)
        if (!cu.idx.empty()) {
            job.undo.voxels += cu.idx.size();
            job.undo.chunks.push_back(std::move(cu));
        }
    }

auto WorldEditor::pushUndo(UndoEntry e, bool clearRedo) -> void {
        if (clearRedo) redoStack.clear();
        undoVoxels += e.voxels;
        undoStack.push_back(std::move(e));
        // Drop the oldest until within both limits
        while (!undoStack.empty() &&
               (undoStack.size() > UNDO_MAX_BATCHES ||
                (undoVoxels > UNDO_MAX_VOXELS && undoStack.size() > 1))) {
            undoVoxels -= undoStack.front().voxels;
            undoStack.erase(undoStack.begin());
        }
    }

auto WorldEditor::replay(const UndoEntry& e, bool forward) -> void {
        for (const ChunkUndo& cu : e.chunks) {
            Chunk* chunk = world.getChunk(cu.cx, cu.cz);
            if (!chunk) continue;
            size_t n = cu.idx.size();
            uint8_t sections = 0; (void)sections;
            if (forward)
                for (size_t i = 0; i < n; i++)
                    chunk->setIndex(cu.idx[i], cu.newIDs[i]);
            else
                for (size_t i = n; i-- > 0; )
                    chunk->setIndex(cu.idx[i], cu.oldIDs[i]);
            if (onVoxel)
                for (size_t i = 0; i < n; i++) onVoxel(worldPos(cu.cx, cu.cz, cu.idx[i]), forward ? cu.newIDs[i] : chunk->getIndex(cu.idx[i]));
            if (onEdit)
                for (size_t i = 0; i < n; i++) onEdit(worldPos(cu.cx, cu.cz, cu.idx[i]), forward ? cu.newIDs[i] : chunk->getIndex(cu.idx[i]), e.label);
            glm::ivec3 lo(1 << 30), hi(-(1 << 30));
            for (size_t i = 0; i < n; i++) {
                sections |= (uint8_t)(1u << (cu.idx[i] / VOXEL_COUNT));
                const glm::ivec3 lp = worldPos(0, 0, cu.idx[i]); lo = glm::min(lo, lp); hi = glm::max(hi, lp);
            }
            chunk->compress();
            if (n) world.markDirtyBox(cu.cx, cu.cz, lo, hi);
        }
    }
