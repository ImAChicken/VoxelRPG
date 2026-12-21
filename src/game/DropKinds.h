#pragma once
// ══════════════════════════════════════════════════════════
// How dropped items behave, as data (data/registry/drops.toml)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-20. Eddie: "There needs to be multiple dropped object
// behaviors. One would just be falling on the ground. Another should be a
// floating glowing and spinning to indicate an item waiting to be picked up.")
//
// A dropped item (world/Woodcutting.h ItemDrop) is of one of these kinds:
//   ground     falls, bounces, lies there; slides to you when you're near;
//              gone after a while. What anything is unless told otherwise
//   treasure   hangs over the ground turning and glowing, stays until taken,
//              and is taken by walking into it
// A new kind is an entry in drops.toml. Which one a drop is: who drops it says
// (Woodcutting::drop's 'kind'), else the item itself (items.toml drop_as),
// else ground. Drawn by render/DropRenderer.h. No GL.
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace drops {

struct Kind {
    std::string id = "ground";
    bool  falls = true;            // falls and lies on the ground; false: hangs 'hover' voxels over it
    float hover = 4.0f;
    float bob = 0.0f;              // how far it rises and sinks (voxels), drawing only
    float spin = 0.0f;             // degrees a second
    float size = 1.0f;             // × how big it's drawn
    float life = 600.0f;           // s until it's gone (0: never)
    float reach = 3.0f;            // picked up this near (voxels from the body)
    float magnet = 9.0f;           // slides toward you from here (0: doesn't)
    float glow = 0.0f;             // its edges lit (0: no)
    float light = 0.0f;            // how far it lights what's round it (voxels; 0: doesn't)
    glm::vec3 color{ 1.0f, 0.85f, 0.45f };   // the glow's
    std::string particles;         // particles.toml, 'rate' bursts a second
    float rate = 0.0f;
};

// How rare an item is (drops.toml [[rarity]], in order: common first). An item's is
// items.toml `rarity`, a fish's its fish.toml one (drops::rarityOf, game/Rarity.h).
// What drops of it look like: a treasure glows in its colour; a ground one of any
// rarity with a glow glows that much too. The item card names it in its colour.
struct Rarity {
    std::string id = "common", name = "Common";
    glm::vec3 color{ 1.0f };
    float glow = 0.0f;             // a ground drop's edges lit this much (0: no)
    float light = 0.0f;            // and it lights this far round it (voxels)
};

class Kinds {
public:
    Kinds() : list(1) {}
    bool load(const char* path = "data/registry/drops.toml");
    const Kind& at(size_t i) const { return list[i < list.size() ? i : 0]; }
    uint8_t find(const std::string& id) const;     // (0, ground, when there's no such kind)
    const std::vector<Kind>& all() const { return list; }
    const Rarity& rarity(int i) const { return rarities[i >= 0 && i < (int)rarities.size() ? i : 0]; }
    int rarityIndex(const std::string& id) const;      // (0, common, when there's no such one)
    size_t rarityCount() const { return rarities.size(); }
private:
    std::vector<Kind> list;        // [0] is always ground
    std::vector<Rarity> rarities = std::vector<Rarity>(1);
};
inline Kinds gDropKinds;

} // namespace drops
