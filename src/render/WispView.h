#pragma once
#include "../npc/Npc.h"
#include "../npc/NpcTypes.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// WispView: how the will-o'-wisps look this frame (npc/Wisp.h)
// ══════════════════════════════════════════════════════════
// Only from what every body says of itself, so a server's look the same: whether it's in a fight (its colour turns), gone
// out (it fades), going into a swing (it flares), and how much health it can have (an echo's a smaller light). main.cpp
// draws the core as two small crossed boxes, puts its light on the ground (Settings > Rune glow) and feeds its flame
// (particles.toml wisp_calm, wisp_angry; a burst of wisp_out as one lights up in a fight or goes for good). With both of
// those off, the core's still there. GL-free. (Claude, 2026-12-22)
struct WispView {
    static constexpr float SEEN = 220.0f;             // vox: as far as bodies are drawn (docs/rendering/lod.md)
    struct Look {
        glm::vec3 at{ 0.0f }, color{ 1.0f };          // its middle
        float lit = 0.0f, angry = 0.0f, flare = 0.0f, size = 1.0f, feed = 0.0f;
        bool seen = false;
    };
    std::unordered_map<uint64_t, Look> looks;
    using Burst = std::function<void(const char* id, glm::vec3 at)>;

    void update(const std::vector<std::unique_ptr<Npc>>& npcs, glm::vec3 eye, float dt, const Burst& burst) {
        for (auto& l : looks) l.second.seen = false;
        for (const auto& np : npcs) {
            const Npc& n = *np;
            if (!n.type || !n.type->wisp.on || n.dead()) continue;
            const glm::vec3 at = n.position + glm::vec3(0.0f, n.standHeight * 0.5f, 0.0f);
            if (glm::length(at - eye) > SEEN) continue;
            const bool fights = n.stateName == "combat" || n.shownFight;
            auto [it, fresh] = looks.try_emplace(n.uuid);
            Look& l = it->second;
            if (fresh) { l.angry = fights ? 1.0f : 0.0f; if (fights) burst("wisp_out", at); }
            l.seen = true; l.at = at;
            auto ease = [&](float& v, float to, float rate) { v += (to - v) * (1.0f - std::exp(-dt * rate)); };
            ease(l.lit, n.crouching ? 0.0f : 1.0f, 9.0f);
            ease(l.angry, fights ? 1.0f : 0.0f, 3.5f);
            ease(l.flare, n.swing >= 0 ? 1.0f : 0.0f, n.swing >= 0 ? 6.0f : 10.0f);
            l.size = 0.55f + 0.45f * std::clamp(n.maxHealth / std::max(1.0f, n.type->health), 0.0f, 1.0f);
            l.color = glm::mix(n.type->color, n.type->lights, l.angry);
            l.feed += dt * 24.0f * (0.6f + l.flare);
            for (; l.feed >= 1.0f; l.feed -= 1.0f) if (l.lit > 0.35f) burst(l.angry > 0.5f ? "wisp_angry" : "wisp_calm", at);
        }
        for (auto it = looks.begin(); it != looks.end();) {
            if (it->second.seen) { ++it; continue; }
            if (it->second.lit > 0.3f && glm::length(it->second.at - eye) < SEEN - 10.0f) burst("wisp_out", it->second.at);
            it = looks.erase(it);
        }
    }
};
