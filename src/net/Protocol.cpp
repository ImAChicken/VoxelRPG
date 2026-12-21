// Protocol.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Protocol.h"

auto proto::kvRead(const std::string& text, const std::function<void(const std::string&, const std::string&)>& read) -> void {
    std::istringstream s(text);
    std::string line;
    while (std::getline(s, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t eq = line.find('=');
        if (eq != std::string::npos) read(line.substr(0, eq), line.substr(eq + 1));
    }
}

auto proto::localNames() -> Names {
    Names n;
    for (size_t i = 1; i < gRegistry.size(); i++) {
        const VoxelTypeDef& d = gRegistry.get((uint16_t)i);
        if (d.id == i && !d.name.empty()) n.blocks.push_back({ (uint16_t)i, d.name, d.isSolid() });
    }
    for (const ItemDef& d : gItems.all())
        if (d.valid()) n.items.push_back({ d.id, d.name });
    return n;
}

auto proto::getNames(wire::Reader& r) -> Names {
    Names n;
    uint64_t nb = r.var();
    for (uint64_t i = 0; i < nb && i < 65536 && r.ok(); i++) { Names::Block b; b.id = r.u16(); b.name = r.str(128); b.solid = r.boolean(); n.blocks.push_back(b); }
    uint64_t ni = r.var();
    for (uint64_t i = 0; i < ni && i < 65536 && r.ok(); i++) { Names::Item it; it.id = r.u16(); it.name = r.str(128); n.items.push_back(it); }
    return n;
}

auto proto::IdMap::build(const Names& server) -> void {
        *this = IdMap();
        active = true;
        uint16_t top = 0;
        for (const auto& b : server.blocks) top = std::max(top, b.id);
        blockIn.assign((size_t)top + 1, 0);
        for (const auto& b : server.blocks) {
            uint16_t ours = gRegistry.getIDByName(b.name);
            if (!ours && b.name != "air") { missingBlocks.push_back(b.name); ours = b.solid ? BLOCK_STONE : BLOCK_AIR; }
            else if (ours != b.id) renumbered++;
            blockIn[b.id] = ours;
        }
        top = 0;
        for (const auto& it : server.items) top = std::max(top, it.id);
        itemIn.assign((size_t)top + 1, 0);
        for (const auto& it : server.items) {
            uint16_t ours = gItems.find(it.name);
            if (!ours) { missingItems.push_back(it.name); continue; }
            if (ours != it.id) renumbered++;
            itemIn[it.id] = ours;
            itemOut[ours] = it.id;
        }
        for (const ItemDef& d : gItems.all())
            if (d.valid() && !itemOut.count(d.id)) extraItems.push_back(d.name);
    }

auto proto::putIntent(wire::Writer& w, const HumanIntent& in, const IdMap* ids) -> void {
    uint16_t use = ids ? ids->itemToServer(in.useItem) : in.useItem;
    uint16_t f = (in.sprint ? 1 : 0) | (in.crouch ? 2 : 0) | (in.jump ? 4 : 0) | (in.dodge ? 8 : 0) | (in.fly ? 16 : 0) |
                 (in.flyFast ? 32 : 0) | (in.attackLight ? 64 : 0) | (in.attackHeavy ? 128 : 0) | (in.guard ? 256 : 0) |
                 (use ? 512 : 0) | (in.heavyHeld ? 1024 : 0) | (in.grapple ? 2048 : 0) | (in.grappleHeld ? 4096 : 0) | (in.castHeld ? 8192 : 0);
    const bool ride = in.rideSteer != 0.0f || in.rideLean != 0.0f || in.rideGas || in.rideHop || in.rideTrick;
    if (ride) f |= 16384;                                                    // (an ATV's controls: sim/Atv.h)
    if (in.jumpHeld) f |= 32768;                                             // (swimming: afloat while held)
    w.u16(f);
    w.vec2(in.move);
    w.f32(in.speedScale);
    if (in.fly) w.vec3(in.flyMove);
    if (use) w.u16(use);
    if (in.grapple) { w.vec3(in.grappleAt); w.u64(in.grappleOn); }      // (the server checks it: Simulation::grappleOk)
    if (ride) { w.f32(in.rideSteer); w.f32(in.rideLean); w.u8((uint8_t)((in.rideGas ? 1 : 0) | (in.rideHop ? 2 : 0) | (in.rideTrick ? 4 : 0))); }
}

auto proto::getIntent(wire::Reader& r) -> HumanIntent {
    HumanIntent in;
    uint16_t f = r.u16();
    in.sprint = f & 1; in.crouch = f & 2; in.jump = f & 4; in.dodge = f & 8; in.fly = f & 16;
    in.flyFast = f & 32; in.attackLight = f & 64; in.attackHeavy = f & 128; in.guard = f & 256;
    in.heavyHeld = f & 1024;
    in.jumpHeld = f & 32768;
    in.move = r.vec2();
    if (glm::length(in.move) > 1.001f) in.move = glm::normalize(in.move);        // no faster than walking allows
    in.speedScale = std::clamp(r.f32(), 0.0f, 1.0f);
    if (in.fly) in.flyMove = r.vec3();
    if (f & 512) in.useItem = r.u16();
    in.grappleHeld = f & 4096;
    in.castHeld = f & 8192;
    if (f & 2048) { in.grapple = true; in.grappleAt = r.vec3(); in.grappleOn = r.u64(); }
    if (f & 16384) {
        in.rideSteer = std::clamp(r.f32(), -1.0f, 1.0f); in.rideLean = std::clamp(r.f32(), -1.0f, 1.0f);
        if (!std::isfinite(in.rideSteer)) in.rideSteer = 0.0f;
        if (!std::isfinite(in.rideLean)) in.rideLean = 0.0f;
        const uint8_t b = r.u8(); in.rideGas = b & 1; in.rideHop = b & 2; in.rideTrick = b & 4;
    }
    return in;
}

auto proto::readInput(wire::Reader& r) -> std::vector<InputFrame> {
    std::vector<InputFrame> out;
    int n = r.u8();
    for (int i = 0; i < n && r.ok() && i < 16; i++) {
        InputFrame f; f.tick = r.u32(); f.intent = getIntent(r); f.facing = r.vec3(); f.pitch = r.f32(); f.viewTick = r.u32();
        if (r.ok()) out.push_back(f);
    }
    return out;
}

auto proto::request(const WorldRequest& q, const IdMap* ids) -> std::vector<uint8_t> {
    wire::Writer w; w.u8((uint8_t)Msg::Request);
    w.u8((uint8_t)q.op); w.u16(ids ? ids->itemToServer(q.item) : q.item);
    w.ivec3(q.pos); w.ivec3(q.normal); w.ivec3(q.lo); w.ivec3(q.hi);
    w.u8((uint8_t)(q.rot & 3)); w.u8((uint8_t)q.mode);
    w.str(q.name);
    w.boolean(q.style.rollLoot); w.boolean(q.style.sitePrep); w.u8((uint8_t)std::clamp(q.style.sink, 0, 255));
    w.var(q.style.materials.size());
    for (auto& [k, v] : q.style.materials) { w.str(k); w.str(v); }
    w.vec3(q.point); w.vec3(q.dir); w.f32(q.speed);
    w.str(q.spec); w.str(q.style.palette.text());
    return w.buf;
}

auto proto::readRequest(wire::Reader& r, WorldRequest& q) -> bool {
    uint8_t op = r.u8();
    if (op == 0 || op >= (uint8_t)WorldRequest::Op::COUNT) return false;
    q.op = (WorldRequest::Op)op; q.item = r.u16();
    q.pos = r.ivec3(); q.normal = glm::clamp(r.ivec3(), glm::ivec3(-1), glm::ivec3(1)); q.lo = r.ivec3(); q.hi = r.ivec3();
    q.rot = r.u8() & 3; q.mode = r.u8();
    q.name = r.str(1 << 20);
    q.style.rollLoot = r.boolean(); q.style.sitePrep = r.boolean(); q.style.sink = std::min<int>(r.u8(), 24);
    uint64_t n = r.var();
    for (uint64_t i = 0; i < n && i < 64 && r.ok(); i++) { std::string k = r.str(64); q.style.materials[k] = r.str(64); }
    q.point = r.vec3(); q.dir = r.vec3(); q.speed = r.f32();
    q.spec = r.str(1024); q.style.palette = PieceSpec::parse(r.str(1024));
    if (!std::isfinite(q.speed) || !std::isfinite(q.point.x + q.point.y + q.point.z) || !std::isfinite(q.dir.x + q.dir.y + q.dir.z)) return false;
    q.speed = std::clamp(q.speed, 0.0f, 400.0f);
    return r.ok();
}

auto proto::chunkData(int cx, int cz, Chunk& ch) -> std::vector<uint8_t> {
    wire::Writer w; w.u8((uint8_t)Msg::ChunkData); w.u32((uint32_t)cx); w.u32((uint32_t)cz);
    w.u8((uint8_t)SECTIONS);
    for (int sct = 0; sct < SECTIONS; sct++) {
        auto rle = ch.snapshot(sct);
        w.var(rle->ends.size());
        for (size_t i = 0; i < rle->ends.size(); i++) { w.var(rle->ends[i]); w.u16(rle->types[i]); }
    }
    return w.buf;
}

auto proto::readChunkData(wire::Reader& r, int& cx, int& cz, Chunk& out, const IdMap* ids) -> bool {
    cx = (int)r.u32(); cz = (int)r.u32();
    if (r.u8() != (uint8_t)SECTIONS) return false;
    for (int sct = 0; sct < SECTIONS; sct++) {
        auto rle = std::make_shared<RleData>();
        uint64_t n = r.var();
        if (!r.ok() || n > (uint64_t)VOXEL_COUNT) return false;
        rle->ends.resize((size_t)n); rle->types.resize((size_t)n);
        uint32_t last = 0;
        for (size_t i = 0; i < n; i++) {
            rle->ends[i] = (uint32_t)r.var(); rle->types[i] = r.u16();
            if (i > 0 && rle->ends[i] <= last) return false;      // runs only go forward
            rle->types[i] = ids ? ids->block(rle->types[i])                        // the server's number → ours
                          : rle->types[i] < gRegistry.size() ? rle->types[i] : (uint16_t)BLOCK_AIR;
            last = rle->ends[i];
        }
        if (!r.ok() || last > (uint32_t)VOXEL_COUNT) return false;
        rle->indexRuns();
        out.section(sct).setRle(rle);
    }
    return true;
}

auto proto::readEdits(wire::Reader& r, const IdMap* ids) -> std::vector<VoxelEdit> {
    std::vector<VoxelEdit> out;
    uint64_t n = r.var();
    if (n > (1u << 22)) return out;
    for (uint64_t i = 0; i < n && r.ok(); i++) { VoxelEdit v; v.p = r.ivec3(); v.block = r.u16(); if (ids) v.block = ids->block(v.block); out.push_back(v); }
    return out;
}

auto proto::putBody(wire::Writer& w, const BodyState& b) -> void {
    w.u64(b.id); w.vec3(b.pos); w.vec3(b.vel); w.vec3(b.facing);
    w.f32(b.health); w.f32(b.maxHealth); w.f32(b.stamina);
    w.u16(b.flags); w.u8(b.move); w.f32(b.moveTimer);
    w.str(b.held); w.str(b.attack); w.str(b.off);
    if (!b.attack.empty()) { w.f32(b.attackT); w.vec3(b.attackDir); w.u8(b.attackFocus); }
    if (b.flags & BodyState::F_SWING) w.f32(b.swingT);
    if (b.flags & BodyState::F_MON_SWING) { w.u8(b.monSwing); w.f32(b.monSwingT); }
    w.f32(b.focus); w.f32(b.mana);
}

auto proto::getBody(wire::Reader& r) -> BodyState {
    BodyState b; b.id = r.u64(); b.pos = r.vec3(); b.vel = r.vec3(); b.facing = r.vec3();
    b.health = r.f32(); b.maxHealth = r.f32(); b.stamina = r.f32();
    b.flags = r.u16(); b.move = r.u8(); b.moveTimer = r.f32();
    b.held = r.str(64); b.attack = r.str(64); b.off = r.str(64);
    if (!b.attack.empty()) { b.attackT = r.f32(); b.attackDir = r.vec3(); b.attackFocus = r.u8(); }
    if (b.flags & BodyState::F_SWING) b.swingT = r.f32();
    if (b.flags & BodyState::F_MON_SWING) { b.monSwing = r.u8(); b.monSwingT = r.f32(); }
    b.focus = r.f32(); b.mana = r.f32();
    return b;
}

auto proto::snapshot(const Snapshot& s) -> std::vector<uint8_t> {
    wire::Writer w; w.u8((uint8_t)Msg::Snapshot); w.u32(s.serverTick); w.u32(s.ackTick); w.f32(s.clock);
    putBody(w, s.you);
    w.var(s.bodies.size());
    for (const BodyState& b : s.bodies) putBody(w, b);
    return w.buf;
}

auto proto::loadout(const Inventory& inv, bool combatStance, const IdMap* ids,
                                    const CombatKit* kit) -> std::vector<uint8_t> {
    wire::Writer w; w.u8((uint8_t)Msg::Loadout);
    for (const ItemStack& s : inv.slots) { w.u16(ids ? ids->itemToServer(s.itemID) : s.itemID); w.u16(s.count); }
    for (int e : inv.equip) w.u8((uint8_t)(int8_t)e);
    w.u8((uint8_t)inv.selected); w.u8((uint8_t)(int8_t)inv.offhand); w.u8((uint8_t)inv.activeWeapon); w.boolean(combatStance);
    for (int i = 0; i < CombatKit::SETS; i++) {
        uint16_t off = kit ? kit->sets[(size_t)i].off : 0;
        w.u16(ids ? ids->itemToServer(off) : off);
    }
    return w.buf;
}

auto proto::readLoadout(wire::Reader& r) -> LoadoutMsg {
    LoadoutMsg m;
    for (ItemStack& s : m.slots) { s.itemID = r.u16(); s.count = r.u16(); }
    for (int& e : m.equip) e = (int8_t)r.u8();
    m.selected = r.u8(); m.offhand = (int8_t)r.u8(); m.activeWeapon = r.u8() ? 1 : 0; m.combatStance = r.boolean();
    for (uint16_t& o : m.kitOff) o = r.u16();
    return m;
}

auto proto::applyLoadout(Inventory& have, const LoadoutMsg& m) -> bool {
    std::map<uint16_t, int> a, b;
    for (const ItemStack& s : have.slots) if (!s.empty()) a[s.itemID] += s.count;
    for (const ItemStack& s : m.slots) {
        if (s.count == 0 || s.itemID == 0) continue;
        const ItemDef& d = gItems.get(s.itemID);
        if (!d.valid() || s.count > std::max<int>(1, d.maxStack)) return false;
        b[s.itemID] += s.count;
    }
    if (a != b) return false;
    for (int i = 0; i < Inventory::SLOTS; i++) have.slots[i] = (m.slots[i].count && m.slots[i].itemID) ? m.slots[i] : ItemStack();
    for (int e = 0; e < EQUIP_SLOTS; e++) {
        int s = m.equip[e];
        have.equip[e] = (Inventory::valid(s) && !have.slots[s].empty() && Inventory::fits(have.slots[s].itemID, (EquipSlot)e)) ? s : -1;
    }
    have.select(m.selected);
    have.offhand = (m.offhand >= 0 && m.offhand < Inventory::OFFHAND && !have.slots[m.offhand].empty()) ? m.offhand : -1;
    have.activeWeapon = m.activeWeapon;
    return true;
}
