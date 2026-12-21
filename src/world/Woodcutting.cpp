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

auto Woodcutting::tick(float dt, const SolidFn& worldSolid, const std::vector<Human*>& bodies) -> void {
        for (auto& lg : logs) {
            if (lg->body.settled()) continue;
            const RigidVoxelBody* self = &lg->body;
            lg->body.step(dt, [&](int x, int y, int z) { return worldSolid(x, y, z) || solidAt(x, y, z, self); });
            lg->moved++;
            for (Human* b : bodies) if (b) hurt(*lg, *b, dt);
        }
        SolidFn all = [&](int x, int y, int z) { return worldSolid(x, y, z) || solidAt(x, y, z); };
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
            if (ground) ground->drop(log.dropItem, give, point - dir * 1.5f + glm::vec3(0, 1, 0), -dir);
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
        return (bool)f;
    }

auto Woodcutting::load(const std::string& folder) -> void {
        logs.clear(); particles.clear();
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
