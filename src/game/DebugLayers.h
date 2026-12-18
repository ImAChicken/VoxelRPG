#pragma once
// ══════════════════════════════════════════════════════════
// DebugLayers — which layers of the debug overlay (F3) are on
// ══════════════════════════════════════════════════════════
// Only the switches (console: debug <layer> [on|off]); what each layer draws is game/DebugView.h. Kept apart
// from it, GL-free, so the console's commands (game/Commands.cpp) build into voxelrpg_core and a server can
// run them.
#include <string>

struct DebugLayers {
    bool on = false;
    bool bodies = true, ragdoll = true, combat = true, labels = true,
         props = true, sight = true, world = true, ai = true, steering = true, pad = true, spawns = true, fight = true, tiles = true,
         dungeonMap = true;

    bool* find(const std::string& n) {
        if (n == "bodies") return &bodies;
        if (n == "ragdoll") return &ragdoll;
        if (n == "combat") return &combat;
        if (n == "labels") return &labels;
        if (n == "props") return &props;
        if (n == "sight") return &sight;
        if (n == "world") return &world;
        if (n == "ai") return &ai;
        if (n == "steering") return &steering;
        if (n == "pad") return &pad;
        if (n == "spawns") return &spawns;
        if (n == "fight") return &fight;
        if (n == "tiles") return &tiles;
        if (n == "dungeon") return &dungeonMap;
        return nullptr;
    }
    std::string list() const {
        auto f = [](const char* n, bool b) { return std::string(n) + (b ? " on" : " off"); };
        return f("bodies", bodies) + ", " + f("ragdoll", ragdoll) + ", " + f("combat", combat) + ", " +
               f("labels", labels) + ", " + f("props", props) + ", " + f("sight", sight) + ", " + f("world", world) + ", " +
               f("ai", ai) + ", " + f("steering", steering) + ", " + f("pad", pad) + ", " + f("spawns", spawns) + ", " + f("fight", fight) + ", " + f("tiles", tiles) + ", " + f("dungeon", dungeonMap);
    }
};
inline DebugLayers gDebug;
