#pragma once
// ══════════════════════════════════════════════════════════
// Trail spawns — enemies placed along the Vertical Slices' trails
// ══════════════════════════════════════════════════════════
// Each road and trail of a slice has a name, from the places it joins
// ("lake1-big": from Lake 1 to the big lake; "big-ring": the road round it).
// data/registry/trail_spawns.toml says who stands where along each: so
// far along, so far off to a side, who and how many. GameSession::tickTrails
// puts a group there as a player comes near, once, and again some time
// after it's beaten. Changing a spawn (the file, then F6 or `trail reload`;
// or the `trail add` / `trail remove` commands where you stand) changes it
// in a world already begun: the old group goes, the new one comes.
// Nothing here knows about wolves: any npcs.toml type does.
// (Claude, 2026-12-20; Eddie: "Instead of roaming enemies, I want to place
// spawns along the trail. We should be able to tweak spawns per trail as we
// go forward.") Test: trail_test. docs/world/trail-spawns.md
#include "../worldgen/SliceChart.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace trails {

// A road or trail, in world voxels, from its end nearer the start
struct Trail {
    std::string id;
    std::vector<glm::vec2> pts;
    std::vector<float> dist;                        // to each point, along it
    float length = 0.0f;
    glm::vec2 at(float share, glm::vec2* way = nullptr) const;   // share 0..1 of the way along; way: which way it runs there
    // the nearest place on it to p: how far off (voxels), its share along, which side (+: to the right, going along)
    float nearest(glm::vec2 p, float& share, float& side) const;
};
std::vector<Trail> of(const slice::Chart& c);

// One group
struct Spawn {
    std::vector<std::string> worlds;                // worldTypeKey ("slice", "slice2"); empty: any
    std::string trail;                              // a trail's id, or "*": every trail with no [[spawn]] of its own
    float at = 0.5f;                                // share of the way along
    float side = 0.0f;                              // voxels off its middle (+: to the right, going out from the start)
    std::vector<std::pair<std::string, int>> npcs;  // npcs.toml type, how many. None: a trail kept quiet
    float spread = 9.0f;                            // how far apart they stand
    float respawn = 600.0f;                         // s after the last falls before they're back, out of sight (0: never)
    bool night = false;                             // when = "night": out from dusk to dawn only (roaming.toml's hours)
    int line = 0, lines = 0;                        // where it is in the file (remove)
};

class Table {
public:
    static constexpr const char* PATH = "data/registry/trail_spawns.toml";
    std::vector<Spawn> spawns;
    int revision = 0;                               // up by one each time anything changes: worlds look again
    int resets = 0;                                 // `trail reset`: every group back now
    bool loaded = false;
    bool load(const std::string& path = PATH);
    // Into the file and the table (comments in it stay). False: couldn't write it
    bool add(const Spawn& s, const std::string& path = PATH);
    bool remove(size_t i, const std::string& path = PATH);
};
inline Table gTable;

// What the table asks of a world: each group with its place
struct Placed {
    const Spawn* spawn = nullptr;
    std::string key;                                // its name in a save ("lake1-big@350")
    uint32_t made = 0;                              // a number from all it says: another, and it has been changed
    glm::vec2 pos{ 0.0f }, way{ 0.0f, 1.0f };
};
std::vector<Placed> resolve(const Table& t, const std::vector<Trail>& list, const std::string& worldKey);

// A group in a world (GameSession; kept in sky.dat)
struct Live { std::string key; uint32_t made = 0; std::vector<uint64_t> ids; bool down = false; float wait = 0.0f; };

} // namespace trails
