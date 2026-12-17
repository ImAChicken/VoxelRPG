#pragma once
#include "Cooking.h"
#include "Roasting.h"
#include "WorldActions.h"
#include "../world/StructureManager.h"
#include <string>

// ══════════════════════════════════════════════════════════
// Making things from what you carry, as one request (WorldRequest::Op::Craft)
// ══════════════════════════════════════════════════════════
// The cooking pot (recipes.toml station "pot"), field crafting at a fire
// (station "field") and roasting at a fire (items.toml roasts_to) all turn
// some of your items into others. In your own world the menus do it at
// once; on a server the inventory is the server's (a client's changes to
// it are refused: proto::applyLoadout), so the menu sends this request and
// the server makes it, then sends the inventory back (Msg::PlayerState) and
// what was made (Msg::Notice). (Claude, 2026-12-17)
//
//   name   "pot:<recipe id>", "field:<recipe id>" or "roast"
//   item   what to roast (roast only)
//   mode   how many (1..99)
namespace craftreq {

inline constexpr float STATION_REACH = 14.0f;   // voxels from the pot or fire (the rest's, ServerHost::rest)

inline WorldRequest make(const std::string& station, const std::string& recipe, uint16_t item, int n) {
    WorldRequest q;
    q.op = WorldRequest::Op::Craft;
    q.name = station == "roast" ? std::string("roast") : station + ":" + recipe;
    q.item = item;
    q.mode = std::clamp(n, 1, 99);
    return q;
}

// The station a request needs ("pot", "field" or "roast"), "" if garbled
inline std::string stationOf(const WorldRequest& q) {
    if (q.name == "roast") return "roast";
    const size_t c = q.name.find(':');
    return c == std::string::npos ? std::string() : q.name.substr(0, c);
}

// Is the station there? A pot is a structure with station "pot"; field
// crafting and roasting need a fire you can rest at (tags "rest").
inline bool nearStation(const StructureManager& structs, const std::string& station, glm::vec3 at) {
    bool found = false;
    structs.forEachInstance([&](const StructureInstance& si) {
        if (found || glm::length(glm::vec3(si.origin) - at) > STATION_REACH) return;
        const StructureType* t = gStructures.get(si.type);
        if (!t) return;
        if (station == "pot") found = t->station == "pot";
        else found = t->hasTag("rest");
    });
    return found;
}

// Make it in this inventory: what to tell the player
inline std::string run(Inventory& inv, const WorldRequest& q) {
    const std::string station = stationOf(q);
    const int n = std::clamp(q.mode, 1, 99);
    std::string note;
    if (station == "roast") {
        if (gItems.get(q.item).roastsTo.empty()) return "that doesn't roast";
        roasting::roast(inv, q.item, n, &note);
        return note.empty() ? "nothing to roast" : note;
    }
    const std::string id = q.name.substr(station.size() + 1);
    for (const cooking::Recipe* r : cooking::gRecipes.at(station))
        if (r->id == id) { cooking::cook(inv, *r, n, &note); return note; }
    return "no recipe " + id;
}

} // namespace craftreq
