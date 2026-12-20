// Woodcutting.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Woodcutting.h"

auto Woodcutting::fellTree(std::vector<VoxelPiece> wood, const std::vector<VoxelPiece>& foliage,
                  glm::vec3 push, glm::vec3 pivot, const TreeInfo& info) -> void {
        for (size_t i = 0; i < foliage.size(); i++) {
            if (foliage.size() > MAX_LEAVES && (rng() % foliage.size()) >= MAX_LEAVES) continue;
            const VoxelPiece& f = foliage[i];
            Particle pt;
            pt.p = glm::vec3(f.p) + 0.5f;
            pt.v = glm::vec3(frand(-3, 3), frand(-2, 2), frand(-3, 3)) + glm::vec3(push.x, 0, push.z) * 2.0f;
            pt.block = f.id;
            pt.maxLife = pt.life = frand(1.4f, 3.2f);
            pt.size = frand(0.5f, 0.9f);
            pt.drag = 2.5f;
            pt.spin = frand(-6, 6);
            particles.push_back(pt);
        }
        if (wood.empty()) return;
        auto lg = std::make_unique<Log>();
        lg->id = nextId++;
        lg->name = "Fallen " + info.name;
        lg->block = mainBlock(wood);
        lg->maxHealth = lg->health = std::max(10.0f, info.health * LOG_HEALTH);
        lg->dropItem = info.dropItem;
        lg->totalWood = lg->woodLeft = info.dropCount;
        lg->body.build(wood, push, pivot);
        logs.push_back(std::move(lg));
    }

auto Woodcutting::tick(float dt, const SolidFn& worldSolid,
              const std::vector<Human*>& bodies, const std::vector<Player*>& pickers) -> void {
        for (auto& lg : logs) {
            if (lg->body.settled()) continue;
            const RigidVoxelBody* self = &lg->body;
            lg->body.step(dt, [&](int x, int y, int z) { return worldSolid(x, y, z) || solidAt(x, y, z, self); });
            lg->moved++;
            for (Human* b : bodies) if (b) hurt(*lg, *b, dt);
        }
        SolidFn all = [&](int x, int y, int z) { return worldSolid(x, y, z) || solidAt(x, y, z); };
        tickDrops(dt, all, pickers);
        tickParticles(dt, all);
    }

auto Woodcutting::logAt(glm::vec3 p) -> Log* {
        for (auto& lg : logs)
            if (lg->body.occupies(p) || lg->body.occupies(p + glm::vec3(0, 0.5f, 0)) ||
                lg->body.occupies(p - glm::vec3(0, 0.5f, 0)))
                return lg.get();
        return nullptr;
    }

auto Woodcutting::hitLog(Log& log, float dmg, glm::vec3 point, glm::vec3 dir, bool instant) -> LogHit {
        LogHit r;
        if (instant) dmg = log.health + 1.0f;
        float before = log.health;
        log.health = std::max(0.0f, log.health - dmg);
        chips(point, log.block, 8, -dir);
        int give;
        if (log.health <= 0.0f) {
            give = log.woodLeft;
        } else {
            // each hit earns its share of all the log's wood
            log.owed += (before - log.health) / log.maxHealth * (float)log.totalWood;
            give = std::min((int)std::floor(log.owed), log.woodLeft);
            log.owed -= (float)give;
        }
        if (give > 0 && log.dropItem) {
            drop(log.dropItem, give, point - dir * 1.5f + glm::vec3(0, 1, 0), -dir);
            log.woodLeft -= give;
            r.dropped = give;
        }
        if (log.health <= 0.0f) {
            // breaks up: a burst of chips along it
            glm::mat4 T = log.body.transform();
            const auto& vox = log.body.voxels();
            for (size_t i = 0; i < vox.size(); i += 6)
                chips(glm::vec3(T * glm::vec4(glm::vec3(vox[i].p) + 0.5f, 1.0f)), vox[i].id, 1, glm::vec3(0, 1, 0));
            uint32_t id = log.id;
            logs.erase(std::remove_if(logs.begin(), logs.end(), [&](const std::unique_ptr<Log>& l) { return l->id == id; }),
                       logs.end());
            for (auto& l : logs) l->body.wake();       // anything lying on it settles again
            r.broken = true;
        }
        return r;
    }

auto Woodcutting::chips(glm::vec3 at, uint16_t block, int n, glm::vec3 away) -> void {
        for (int i = 0; i < n; i++) {
            Particle pt;
            pt.p = at;
            pt.v = away * frand(6, 14) + glm::vec3(frand(-6, 6), frand(4, 12), frand(-6, 6));
            pt.block = block;
            pt.maxLife = pt.life = frand(0.5f, 1.1f);
            pt.size = frand(0.25f, 0.45f);
            pt.spin = frand(-12, 12);
            particles.push_back(pt);
        }
    }

auto Woodcutting::drop(uint16_t item, int count, glm::vec3 at, glm::vec3 away, const std::string& kind) -> void {
        const ItemDef& d = gItems.get(item);
        const uint8_t kd = ::drops::gDropKinds.find(kind.empty() ? d.dropAs : kind);
        const bool falls = ::drops::gDropKinds.at(kd).falls;
        int cap = std::max<int>(1, d.maxStack);
        int pieces = falls ? std::clamp(count, 1, 4) : (count + cap - 1) / cap;   // a few pieces look better than one
        for (int k = 0; k < pieces && count > 0; k++) {
            int n = std::min(cap, (count + (pieces - k) - 1) / (pieces - k));
            ItemDrop dr;
            dr.item = item;
            dr.count = n;
            dr.kind = kd;
            dr.id = nextDrop++;
            if (falls) {
                dr.pos = at + glm::vec3(frand(-0.5f, 0.5f), frand(0, 0.5f), frand(-0.5f, 0.5f));
                dr.vel = away * frand(4, 9) + glm::vec3(frand(-4, 4), frand(10, 16), frand(-4, 4));
            } else {
                dr.pos = at + (pieces > 1 ? glm::vec3(frand(-4, 4), 0.0f, frand(-4, 4)) : glm::vec3(0.0f));
                dr.vel = away * 14.0f;
            }
            drops.push_back(dr);
            count -= n;
        }
    }

auto Woodcutting::mirrorDrops(const std::vector<ItemDrop>& now) -> void {
        std::vector<ItemDrop> next;
        for (const ItemDrop& n : now) {
            ItemDrop d = n;
            d.target = n.pos;
            for (const ItemDrop& o : drops) if (o.id == n.id) { d.pos = o.pos; d.age = o.age; break; }
            next.push_back(d);
        }
        drops = std::move(next);
    }

// One that hangs: it slows, and settles 'hover' voxels over what's under it (over nothing it stays where it is)
auto Woodcutting::hang(ItemDrop& d, const ::drops::Kind& k, float dt, const SolidFn& solid) -> void {
        d.probe -= dt;
        if (d.probe <= 0.0f && solid) {
            d.probe = 0.25f;
            d.target = d.pos;
            const int x = (int)std::floor(d.pos.x), z = (int)std::floor(d.pos.z), y0 = (int)std::floor(d.pos.y);
            if (solid(x, y0, z)) d.target.y = d.pos.y + 2.0f;                      // (in something: up out of it)
            else for (int y = y0 - 1; y > y0 - 64; y--)
                if (solid(x, y, z)) { d.target.y = (float)(y + 1) + k.hover; break; }
        }
        d.vel *= std::exp(-3.0f * dt);
        glm::vec3 next = d.pos + d.vel * dt;
        next.y += std::clamp(d.target.y - d.pos.y, -14.0f * dt, 14.0f * dt);
        if (solid && solid((int)std::floor(next.x), (int)std::floor(next.y), (int)std::floor(next.z)) &&
            !solid((int)std::floor(d.pos.x), (int)std::floor(d.pos.y), (int)std::floor(d.pos.z))) { d.vel = glm::vec3(0.0f); next.x = d.pos.x; next.z = d.pos.z; }
        d.pos = next;
        d.resting = std::fabs(d.target.y - d.pos.y) < 0.02f && glm::length(d.vel) < 0.1f;
    }

auto Woodcutting::save(const std::string& folder) const -> bool {
        std::ofstream f(folder + "/logs.dat");
        if (!f) return false;
        f << "logs 2\n";
        for (const auto& lg : logs) {
            glm::vec3 c = lg->body.centre();
            glm::quat q = lg->body.rotation();
            f << "log " << lg->id << " " << lg->health << " " << lg->maxHealth << " "
              << (lg->dropItem ? gItems.get(lg->dropItem).name : std::string("-")) << " "
              << lg->woodLeft << " " << lg->totalWood << " "
              << c.x << " " << c.y << " " << c.z << " " << q.w << " " << q.x << " " << q.y << " " << q.z << " "
              << lg->body.voxels().size();
            for (const VoxelPiece& v : lg->body.voxels())
                f << " " << v.p.x << " " << v.p.y << " " << v.p.z << " " << gRegistry.get(v.id).name;
            f << " | " << lg->name << "\n";
        }
        std::ofstream d(folder + "/drops.dat");
        d << "drops 1\n";
        for (const ItemDrop& dr : drops)
            d << "drop " << gItems.get(dr.item).name << " " << dr.count << " "
              << dr.pos.x << " " << dr.pos.y << " " << dr.pos.z << " " << dr.age << " " << ::drops::gDropKinds.at(dr.kind).id << "\n";
        return (bool)f;
    }

auto Woodcutting::load(const std::string& folder) -> void {
        logs.clear(); drops.clear(); particles.clear();
        std::ifstream f(folder + "/logs.dat");
        std::string line;
        std::getline(f, line);
        bool v2 = line.rfind("logs 2", 0) == 0;          // version 1 logs were voxels in the world
        while (v2 && std::getline(f, line)) {
            std::istringstream in(line);
            std::string tag; in >> tag;
            if (tag != "log") continue;
            auto lg = std::make_unique<Log>();
            std::string item; size_t n = 0;
            glm::vec3 c; glm::quat q;
            in >> lg->id >> lg->health >> lg->maxHealth >> item >> lg->woodLeft >> lg->totalWood
               >> c.x >> c.y >> c.z >> q.w >> q.x >> q.y >> q.z >> n;
            if (!in) continue;
            lg->dropItem = item == "-" ? 0 : gItems.find(item);
            std::vector<VoxelPiece> vox;
            for (size_t i = 0; i < n; i++) {
                VoxelPiece v; std::string b;
                in >> v.p.x >> v.p.y >> v.p.z >> b;
                v.id = gRegistry.getIDByName(b);
                if (v.id) vox.push_back(v);
            }
            std::string bar; in >> bar;
            std::getline(in, lg->name);
            if (!lg->name.empty() && lg->name[0] == ' ') lg->name.erase(0, 1);
            if (vox.empty()) continue;
            lg->block = mainBlock(vox);
            lg->body.build(vox, glm::vec3(1, 0, 0), glm::vec3(0));
            lg->body.setPose(c, q);
            nextId = std::max(nextId, lg->id + 1);
            logs.push_back(std::move(lg));
        }
        std::ifstream d(folder + "/drops.dat");
        while (std::getline(d, line)) {
            std::istringstream in(line);
            std::string tag, name; in >> tag;
            if (tag != "drop") continue;
            ItemDrop dr;
            in >> name >> dr.count >> dr.pos.x >> dr.pos.y >> dr.pos.z >> dr.age;
            dr.item = gItems.find(name);
            if (!in || !dr.item || dr.count <= 0) continue;
            std::string kind;                            // (not in older ones: the ground)
            if (in >> kind) dr.kind = ::drops::gDropKinds.find(kind);
            dr.id = nextDrop++;
            drops.push_back(dr);
        }
    }

auto Woodcutting::mainBlock(const std::vector<VoxelPiece>& v) -> uint16_t {
        std::vector<std::pair<uint16_t, int>> n;
        for (const VoxelPiece& p : v) {
            auto it = std::find_if(n.begin(), n.end(), [&](auto& e) { return e.first == p.id; });
            if (it == n.end()) n.push_back({ p.id, 1 }); else it->second++;
        }
        return n.empty() ? 0 : std::max_element(n.begin(), n.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
    }

auto Woodcutting::hurt(Log& t, Human& player, float dt) -> void {
        t.hurtCooldown = std::max(0.0f, t.hurtCooldown - dt);
        if (t.hurtCooldown > 0.0f) return;
        const float r = t.body.pointRadius();
        for (size_t i = 0; i < t.body.pointCount(); i++) {
            glm::vec3 p = t.body.point(i);
            if (p.y + r < player.position.y || p.y - r > player.position.y + player.height) continue;
            glm::vec2 d(p.x - player.position.x, p.z - player.position.z);
            if (glm::length(d) > Human::RADIUS + r) continue;
            glm::vec3 v = t.body.pointVelocity(i, dt);
            float speed = glm::length(v);
            if (speed < HURT_SPEED) continue;
            // the part of the log that lands on you: up to 400 kg
            // of it, at most HURT_MAX
            float J = std::min(HURT_MAX, speed * std::min(t.body.massKg(), 400.0f) * 0.6f);
            glm::vec3 dir = glm::normalize(v + glm::vec3(0, 0.2f * speed, 0));
            player.hit(p, dir * J);
            t.hurtCooldown = 1.0f;
            return;
        }
    }

auto Woodcutting::tickDrops(float dt, const SolidFn& solid, const std::vector<Player*>& pickers) -> void {
        auto canTake = [](const Player* p) { return p && p->rules().hasBody && !p->ragdoll.controlsLocked() && !p->dead(); };
        auto bodyPointNear = [](const Player* p, glm::vec3 at) {   // closest point on the body's feet-to-head line
            float y = std::clamp(at.y, p->position.y, p->position.y + p->height);
            return glm::vec3(p->position.x, y, p->position.z);
        };
        if (mirrored) {                                            // (the server's: they follow its word, nobody takes one here)
            for (ItemDrop& d : drops) { d.age += dt; d.pos += (d.target - d.pos) * std::min(1.0f, 12.0f * dt); }
            lastPickupAge += dt;
            return;
        }
        for (size_t i = 0; i < drops.size();) {
            ItemDrop& d = drops[i];
            const ::drops::Kind& kind = ::drops::gDropKinds.at(d.kind);
            d.age += dt;
            if (kind.life > 0.0f && d.age > kind.life) { drops.erase(drops.begin() + i); continue; }
            Player* player = nullptr;
            float best = 1e9f;
            if (d.age > 0.6f)
                for (Player* p : pickers) {
                    if (!canTake(p)) continue;
                    float dist = glm::length(bodyPointNear(p, d.pos) - d.pos);
                    if (dist < best) { best = dist; player = p; }
                }
            if (player) {
                glm::vec3 to = bodyPointNear(player, d.pos) - d.pos;
                float dist = glm::length(to);
                if (dist < kind.reach) {
                    int before = d.count;
                    d.count = player->activeInventory().add(d.item, d.count);
                    if (d.count < before) {
                        lastPickup = "+" + std::to_string(before - d.count) + " " + gItems.get(d.item).displayName;
                        lastPickupAge = 0.0f;
                        pickups.push_back({ player->uuid, d.item, before - d.count });
                    }
                    if (d.count <= 0) { drops.erase(drops.begin() + i); continue; }
                } else if (dist < kind.magnet) {
                    // slide toward you along the ground (and up a little)
                    glm::vec3 pull(to.x, std::max(to.y, 0.0f) + 2.0f, to.z);
                    d.vel += glm::normalize(pull) * 90.0f * dt;
                    d.resting = false;
                }
            }
            if (!kind.falls) hang(d, kind, dt, solid);
            else if (!d.resting) {
                d.vel.y -= DROP_GRAVITY * dt;
                d.pos += d.vel * dt;
                glm::vec3 n;
                if (collideBall(d.pos, DROP_RADIUS, solid, n)) {
                    float vn = glm::dot(d.vel, n);
                    if (vn < 0.0f) d.vel -= vn * n;
                    d.vel *= 0.85f;
                    if (glm::length(d.vel) < 0.8f && n.y > 0.5f) { d.vel = glm::vec3(0); d.resting = true; }
                }
            } else if (solid && !solid((int)std::floor(d.pos.x), (int)std::floor(d.pos.y - DROP_RADIUS - 0.05f),
                                       (int)std::floor(d.pos.z))) {
                d.resting = false;                                 // ground taken away
            }
            i++;
        }
        lastPickupAge += dt;
    }

auto Woodcutting::tickParticles(float dt, const SolidFn& solid) -> void {
        for (size_t i = 0; i < particles.size();) {
            Particle& p = particles[i];
            p.life -= dt;
            if (p.life <= 0.0f) { particles[i] = particles.back(); particles.pop_back(); continue; }
            p.v.y -= (p.drag > 0.0f ? 18.0f : 60.0f) * dt;
            p.v *= std::exp(-p.drag * dt);
            if (p.drag > 0.0f)                                     // leaves flutter
                p.v.x += std::sin(p.life * 7.0f + p.spin) * 6.0f * dt;
            glm::vec3 next = p.p + p.v * dt;
            if (solid && solid((int)std::floor(next.x), (int)std::floor(next.y), (int)std::floor(next.z))) {
                p.v = glm::vec3(0);                                // landed
            } else p.p = next;
            i++;
        }
    }
