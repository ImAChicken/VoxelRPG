// GroundItems.h's function bodies: dropping, the tick (falling, hanging, picking up), saving.
#include "GroundItems.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <sstream>

auto GroundItems::drop(uint16_t item, int count, glm::vec3 at, glm::vec3 away, const std::string& kind, uint64_t by) -> void {
        if (!item || count <= 0) return;
        const ItemDef& d = gItems.get(item);
        const uint8_t kd = ::drops::gDropKinds.find(kind.empty() ? d.dropAs : kind);
        const bool falls = ::drops::gDropKinds.at(kd).falls;
        int cap = std::max<int>(1, d.maxStack);
        // a few pieces look better than one (but what a player drops lands as one)
        int pieces = by ? (count + cap - 1) / cap : falls ? std::clamp(count, 1, 4) : (count + cap - 1) / cap;
        for (int k = 0; k < pieces && count > 0; k++) {
            int n = std::min(cap, (count + (pieces - k) - 1) / (pieces - k));
            Item dr;
            dr.item = item;
            dr.count = n;
            dr.kind = kd;
            dr.id = nextId++;
            dr.by = by;
            if (falls) {
                dr.pos = at + glm::vec3(frand(-0.5f, 0.5f), frand(0, 0.5f), frand(-0.5f, 0.5f));
                dr.vel = by ? away * frand(7, 9) + glm::vec3(frand(-0.5f, 0.5f), frand(6, 8), frand(-0.5f, 0.5f))   // tossed a little ahead
                            : away * frand(4, 9) + glm::vec3(frand(-4, 4), frand(10, 16), frand(-4, 4));
            } else {
                dr.pos = at + (pieces > 1 ? glm::vec3(frand(-4, 4), 0.0f, frand(-4, 4)) : glm::vec3(0.0f));
                dr.vel = away * 14.0f;
            }
            items.push_back(dr);
            count -= n;
        }
    }

auto GroundItems::put(const Item& it, glm::vec3 at, glm::vec3 away) -> void {
        if (!it.item || it.count <= 0) return;
        Item d = it;
        d.id = nextId++;
        d.by = 0;
        d.age = 0.0f;
        d.resting = false;
        d.probe = 0.0f;
        d.pos = at;
        d.vel = glm::length(away) > 0.01f ? away * frand(5, 8) + glm::vec3(frand(-1.5f, 1.5f), frand(5, 8), frand(-1.5f, 1.5f))
                                          : glm::vec3(0.0f);
        d.target = at;
        items.push_back(d);
    }

auto GroundItems::mirror(const std::vector<Item>& now) -> void {
        std::vector<Item> next;
        for (const Item& n : now) {
            Item d = n;
            d.target = n.pos;
            for (const Item& o : items) if (o.id == n.id) { d.pos = o.pos; d.age = o.age; break; }
            next.push_back(d);
        }
        items = std::move(next);
    }

// One that hangs: it slows, and settles 'hover' voxels over what's under it (over nothing it stays where it is)
auto GroundItems::hang(Item& d, const ::drops::Kind& k, float dt, const SolidFn& solid) -> void {
        d.probe -= dt;
        if (d.probe <= 0.0f && solid) {
            d.probe = 0.25f;
            d.target = d.pos;
            const int x = (int)std::floor(d.pos.x), z = (int)std::floor(d.pos.z), y0 = (int)std::floor(d.pos.y);
            const auto wet = [&](int y) { return water && water(x, y, z); };
            int top = INT_MIN;                                                     // the water's top it's in, or first over
            if (wet(y0)) { top = y0 + 1; while (top < y0 + 200 && wet(top)) top++; }
            else for (int y = y0 - 1; y > y0 - 64 && !solid(x, y, z); y--) if (wet(y)) { top = y + 1; break; }
            if (solid(x, y0, z)) d.target.y = d.pos.y + 2.0f;                      // (in something: up out of it)
            else for (int y = y0 - 1; y > y0 - 64; y--)
                if (solid(x, y, z)) { d.target.y = (float)(y + 1) + k.hover; break; }
            // over water: just off its top, where a swimmer can reach it (from the bottom it comes up to there)
            if (top != INT_MIN && !solid(x, y0, z)) {
                const float up = d.target.y = (float)top + OVER_WATER;
                for (int y = top - 1; y > top - 12; y--) if (solid(x, y, z)) { d.target.y = std::max(up, (float)(y + 1) + k.hover); break; }   // (shallow: as over the ground)
            }
        }
        d.vel *= std::exp(-3.0f * dt);
        glm::vec3 next = d.pos + d.vel * dt;
        next.y += std::clamp(d.target.y - d.pos.y, -14.0f * dt, 14.0f * dt);
        if (solid && solid((int)std::floor(next.x), (int)std::floor(next.y), (int)std::floor(next.z)) &&
            !solid((int)std::floor(d.pos.x), (int)std::floor(d.pos.y), (int)std::floor(d.pos.z))) { d.vel = glm::vec3(0.0f); next.x = d.pos.x; next.z = d.pos.z; }
        d.pos = next;
        d.resting = std::fabs(d.target.y - d.pos.y) < 0.02f && glm::length(d.vel) < 0.1f;
    }

auto GroundItems::tick(float dt, const SolidFn& solid, const std::vector<Player*>& pickers) -> void {
        auto canTake = [](const Player* p) { return p && p->rules().hasBody && !p->ragdoll.controlsLocked() && !p->dead(); };
        auto bodyPointNear = [](const Player* p, glm::vec3 at) {   // closest point on the body's feet-to-head line
            float y = std::clamp(at.y, p->position.y, p->position.y + p->height);
            return glm::vec3(p->position.x, y, p->position.z);
        };
        lastPickupAge += dt;
        if (mirrored) {                                            // (the server's: they follow its word, nobody takes one here)
            for (Item& d : items) { d.age += dt; d.pos += (d.target - d.pos) * std::min(1.0f, 12.0f * dt); }
            return;
        }
        for (size_t i = 0; i < items.size();) {
            Item& d = items[i];
            const ::drops::Kind& kind = ::drops::gDropKinds.at(d.kind);
            d.age += dt;
            if (kind.life > 0.0f && d.age > kind.life) { items.erase(items.begin() + i); continue; }
            Player* player = nullptr;
            float best = 1e9f;
            if (d.age > 0.6f)
                for (Player* p : pickers) {
                    if (!canTake(p)) continue;
                    float dist = glm::length(bodyPointNear(p, d.pos) - d.pos);
                    if (p->uuid == d.by) {                         // its dropper: once it lies still and they've stepped away, theirs again
                        if (d.resting && dist > std::max(kind.reach, kind.magnet) + 1.0f) d.by = 0;
                        continue;
                    }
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
                    if (d.count <= 0) { items.erase(items.begin() + i); continue; }
                } else if (dist < kind.magnet) {
                    // slide toward you along the ground (and up a little)
                    glm::vec3 pull(to.x, std::max(to.y, 0.0f) + 2.0f, to.z);
                    d.vel += glm::normalize(pull) * 90.0f * dt;
                    d.resting = false;
                }
            }
            if (loaded && !loaded((int)std::floor(d.pos.x), (int)std::floor(d.pos.z))) { i++; continue; }   // (its ground isn't here yet: it waits)
            if (!kind.falls) hang(d, kind, dt, solid);
            else if (!d.resting) {
                d.vel.y -= GRAVITY * dt;
                d.pos += d.vel * dt;
                glm::vec3 n;
                if (collideBall(d.pos, RADIUS, solid, n)) {
                    float vn = glm::dot(d.vel, n);
                    if (vn < 0.0f) d.vel -= vn * n;
                    d.vel *= 0.85f;
                    if (glm::length(d.vel) < 0.8f && n.y > 0.5f) { d.vel = glm::vec3(0); d.resting = true; }
                }
            } else if (solid && !solid((int)std::floor(d.pos.x), (int)std::floor(d.pos.y - RADIUS - 0.05f),
                                       (int)std::floor(d.pos.z))) {
                d.resting = false;                                 // ground taken away
            }
            i++;
        }
    }

auto GroundItems::save(const std::string& folder) const -> bool {
        std::ofstream d(folder + "/drops.dat");
        if (!d) return false;
        d << "drops 1\n";
        for (const Item& dr : items)
            d << "drop " << gItems.get(dr.item).name << " " << dr.count << " "
              << dr.pos.x << " " << dr.pos.y << " " << dr.pos.z << " " << dr.age << " " << ::drops::gDropKinds.at(dr.kind).id << "\n";
        return (bool)d;
    }

auto GroundItems::load(const std::string& folder) -> void {
        items.clear(); pickups.clear();
        std::ifstream d(folder + "/drops.dat");
        std::string line;
        while (std::getline(d, line)) {
            std::istringstream in(line);
            std::string tag, name; in >> tag;
            if (tag != "drop") continue;
            Item dr;
            in >> name >> dr.count >> dr.pos.x >> dr.pos.y >> dr.pos.z >> dr.age;
            dr.item = gItems.find(name);
            if (!in || !dr.item || dr.count <= 0) continue;
            std::string kind;                            // (not in older ones: the ground)
            if (in >> kind) dr.kind = ::drops::gDropKinds.find(kind);
            dr.id = nextId++;
            items.push_back(dr);
        }
    }
