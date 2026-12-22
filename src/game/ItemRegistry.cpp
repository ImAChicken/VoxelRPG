#include "ItemRegistry.h"

// The one global item registry (see ItemRegistry.h)
ItemRegistry gItems;

auto ItemRegistry::addDecor(const decor::Set& set) -> void {
        for (size_t i = 0; i < set.defs.size(); i++) {
            const decor::Def& dd = set.defs[i];
            if (dd.layer == decor::Layer::Ground) continue;     // patches are not things to hold
            ItemDef d;
            d.id          = (uint16_t)(FIRST_DECOR_ITEM + i);
            d.name        = dd.name;
            if (find(d.name)) d.name += "_decor";               // never shadow a block item
            d.displayName = dd.display;
            d.categories  = IC_DECOR;
            d.description = dd.layer == decor::Layer::Plant ? "A plant. Place it from the hotbar." : "Place it from the hotbar.";
            d.maxStack    = dd.layer == decor::Layer::Plant ? 99 : 1;
            d.decor       = (int)i;
            for (int k = 0; k < 3; k++) d.color[k] = dd.color[k];
            add(d);
        }
    }

auto ItemRegistry::prettify(const std::string& s) -> std::string {
        std::string out;
        bool up = true;
        for (char c : s) {
            if (c == '_') { out += ' '; up = true; continue; }
            out += up ? (char)std::toupper((unsigned char)c) : c;
            up = false;
        }
        return out;
    }

auto ItemRegistry::buildBlockItems(const VoxelRegistry& blocks) -> void {
        for (size_t id = 1; id < blocks.size() &&
                            id < FIRST_NON_BLOCK_ITEM; id++) {
            const VoxelTypeDef& b = blocks.get((uint16_t)id);
            if (b.id == 0) continue;           // gap in blocks.toml
            if (b.isPlant()) continue;         // plant parts: the plant is the item (decorations.toml)
            ItemDef d;
            d.id          = (uint16_t)id;
            d.name        = b.name;
            // "log_y" → "Log": the axis suffix only says which way
            // the grain runs when placed
            std::string shown = b.name;
            if (shown.size() > 2 && shown[shown.size() - 2] == '_' &&
                (shown.back() == 'x' || shown.back() == 'y' || shown.back() == 'z'))
                shown.resize(shown.size() - 2);
            d.displayName = prettify(shown);
            d.categories  = IC_BLOCK;
            d.description = "A building block. Place it from the hotbar.";
            gDetailed.ensureLoaded();
            if (gDetailed.find(b.name) >= 0) {
                d.categories |= IC_DETAILED;
                d.description = "A detailed building block (a hand-painted picture, with depth). Place it from the hotbar, or build with it from the hammer.";
            }
            d.maxStack    = 999;
            d.blockID     = (uint16_t)id;
            for (int k = 0; k < 3; k++) d.color[k] = b.color[k];
            add(d);
        }
    }

auto ItemRegistry::loadFile(const char* path) -> bool {
        try {
            auto tbl = toml::parse_file(path);
            auto* arr = tbl["item"].as_array();
            const int defaultValue = (int)tbl["default_value"].value_or((int64_t)1);
            if (!arr) return true;   // nothing extra is fine
            for (auto& entry : *arr) {
                auto* t = entry.as_table();
                if (!t) continue;
                ItemDef d;
                d.id = (uint16_t)(*t)["id"].value_or(0);
                if (d.id < FIRST_NON_BLOCK_ITEM) {
                    std::cerr << "items.toml: id " << d.id
                              << " is below " << FIRST_NON_BLOCK_ITEM
                              << " (reserved for blocks) - skipped\n";
                    continue;
                }
                d.name        = (*t)["name"].value_or(std::string("item"));
                d.displayName = (*t)["display"].value_or(prettify(d.name));
                d.description = (*t)["description"].value_or(std::string());
                d.maxStack    = (uint16_t)(*t)["max_stack"].value_or(1);

                if (auto* cats = (*t)["categories"].as_array())
                    for (auto& c : *cats) {
                        std::string s = c.value_or("");
                        if      (s == "block")  d.categories |= IC_BLOCK;
                        else if (s == "tool")   d.categories |= IC_TOOL;
                        else if (s == "spellbook" || s == "spell") d.categories |= IC_SPELLBOOK;
                        else if (s == "charm")  d.categories |= IC_CHARM;
                        else if (s == "shield") d.categories |= IC_SHIELD;
                        else if (s == "weapon") d.categories |= IC_WEAPON;
                        else if (s == "dev")    d.categories |= IC_DEV;
                        else if (s == "worn")   d.categories |= IC_WORN;
                    }

                std::string tool = (*t)["tool"].value_or("");
                if      (tool == "pickaxe") d.tool = ToolKind::Pickaxe;
                else if (tool == "shovel")  d.tool = ToolKind::Shovel;
                else if (tool == "axe")     d.tool = ToolKind::Axe;
                else if (tool == "hoe")     d.tool = ToolKind::Hoe;
                else if (tool == "hammer")  d.tool = ToolKind::Hammer;
                else if (tool == "fishing_rod") d.tool = ToolKind::FishingRod;
                else if (tool == "mp3_player") d.tool = ToolKind::MusicPlayer;
                else if (tool == "blast")   d.tool = ToolKind::Blast;
                d.toolPower = (float)(*t)["tool_power"].value_or(1.0);
                d.cast    = (*t)["cast"].value_or(std::string());
                d.spell   = (*t)["spell"].value_or(std::string());
                if (!d.spell.empty()) d.categories |= IC_SPELLBOOK;
                d.special = (*t)["special"].value_or(std::string());
                d.twoHanded = (*t)["two_handed"].value_or(false);
                d.shield  = (*t)["shield"].value_or(false);
                if (d.is(IC_SHIELD)) d.shield = true;
                if (d.shield) d.categories |= IC_SHIELD;
                if (auto* sh = (*t)["shield"].as_table()) {
                    d.shield = true;
                    d.categories |= IC_SHIELD;
                    d.shieldBlock = (float)(*sh)["block"].value_or(1.0);
                    d.shieldCost  = (float)(*sh)["cost"].value_or(0.6);
                    d.shieldArc   = (float)(*sh)["arc"].value_or(100.0);
                    d.shieldParry = (float)(*sh)["parry"].value_or(0.22);
                }
                d.cubeSize  = (int)(*t)["cube"].value_or((int64_t)0);
                if (auto* ba = (*t)["bait"].as_table()) {             // bait (Player::bait)
                    d.isBait = true;
                    d.baitScale[1] = std::max(0.0f, (float)(*ba)["uncommon"].value_or(1.0));
                    d.baitScale[2] = std::max(0.0f, (float)(*ba)["rare"].value_or(1.0));
                    d.baitScale[3] = std::max(0.0f, (float)(*ba)["legendary"].value_or(1.0));
                }
                if (auto* tg = (*t)["tags"].as_array())
                    for (auto& n : *tg) if (auto v = n.value<std::string>()) d.tags.push_back(*v);
                if (auto* lu = (*t)["lure"].as_table()) {             // a lure (Player::fitLure)
                    d.lureBites = std::max(1, (int)(*lu)["bites"].value_or((int64_t)20));
                    d.lureWait = std::clamp((float)(*lu)["wait"].value_or(0.5), 0.05f, 1.0f);
                }
                if (auto* fd = (*t)["food"].as_table()) {             // food (game/Farms.h eat)
                    d.foodHeal = (float)(*fd)["heal"].value_or(0.0);
                    d.foodTime = std::max(0.5f, (float)(*fd)["time"].value_or(4.0));
                    d.foodBuff = (*fd)["buff"].value_or(std::string());
                    d.foodBuffAmount = (float)(*fd)["amount"].value_or(0.0);
                    d.foodBuffTime = (float)(*fd)["buff_time"].value_or(0.0);
                    d.foodHealth = (float)(*fd)["health"].value_or(0.0);
                    d.foodStamina = (float)(*fd)["stamina"].value_or(0.0);
                    d.foodRegen = (float)(*fd)["regen"].value_or(0.0);
                    d.foodStaminaRegen = std::max(0.0f, (float)(*fd)["stamina_regen"].value_or(0.0));
                    d.foodDuration = (float)(*fd)["duration"].value_or(0.0);
                }
                d.roastsTo = (*t)["roasts_to"].value_or(std::string());
                d.dropAs = (*t)["drop_as"].value_or(std::string());
                d.rarity = (*t)["rarity"].value_or(std::string());
                d.cookAs = (*t)["cook_as"].value_or(std::string());
                d.leaves = (*t)["leaves"].value_or(std::string());
                if (auto* dk = (*t)["drink"].as_table()) {
                    d.drinkHealth = (float)(*dk)["health"].value_or(0.0);
                    d.drinkStamina = (float)(*dk)["stamina"].value_or(0.0);
                    d.drinkMana = (float)(*dk)["mana"].value_or(0.0);
                }
                d.value = std::max(0, (int)(*t)["value"].value_or((int64_t)defaultValue));
                d.waterCan = (int)(*t)["water_can"].value_or((int64_t)0);
                if (auto* g = (*t)["grapple"].as_table()) {           // a grapple (game/Grapple.h)
                    d.grappleRange = (float)(*g)["range"].value_or(120.0);
                    d.grappleSpeed = (float)(*g)["speed"].value_or(90.0);
                }

                d.weaponClass = (*t)["weapon_class"].value_or(std::string());
                d.damage      = (float)(*t)["damage"].value_or(0.0);
                d.moveset     = (*t)["moveset"].value_or(std::string());
                d.damageType  = (*t)["damage_type"].value_or(std::string());
                d.poiseDamage = (float)(*t)["poise_damage"].value_or(0.0);
                if (auto* b = (*t)["burn"].as_table()) {
                    d.burnDps  = (float)(*b)["dps"].value_or(3.0);
                    d.burnTime = (float)(*b)["time"].value_or(3.0);
                }
                d.reachHits = (*t)["hits"].value_or(std::string()) == "reach";

                d.weight = (float)(*t)["weight"].value_or(0.0);
                d.heldModel = (*t)["held_model"].value_or(std::string());
                d.accessory = (*t)["accessory"].value_or(std::string());
                if (auto* g = (*t)["gear"].as_table()) {
                    auto hex = [](const std::string& h, glm::vec3 def) {
                        if (h.size() != 7 || h[0] != '#') return def;
                        unsigned v = (unsigned)std::stoul(h.substr(1), nullptr, 16);
                        return glm::vec3((float)((v >> 16) & 255), (float)((v >> 8) & 255), (float)(v & 255));
                    };
                    d.gear.shape = (*g)["shape"].value_or(std::string());
                    d.gear.color = hex((*g)["color"].value_or(std::string()), d.gear.color);
                    d.gear.trim  = hex((*g)["trim"].value_or(std::string()), d.gear.trim);
                }
                {
                    std::string w = (*t)["worn"].value_or(std::string());
                    if (!w.empty()) {
                        d.worn = wornSlotFromKey(w.c_str());
                        if (d.worn < 0)
                            std::cerr << "items.toml: " << d.name << ": unknown worn slot '" << w << "'\n";
                        else
                            d.categories |= IC_WORN;
                    }
                }

                std::string dev = (*t)["dev_tool"].value_or("");
                if      (dev == "wand")    d.devTool = DevToolKind::Wand;
                else if (dev == "fill")    d.devTool = DevToolKind::Fill;
                else if (dev == "replace") d.devTool = DevToolKind::Replace;
                else if (dev == "brush")   d.devTool = DevToolKind::Brush;
                else if (dev == "copy")    d.devTool = DevToolKind::Copy;
                else if (dev == "paste")   d.devTool = DevToolKind::Paste;
                else if (dev == "explode") d.devTool = DevToolKind::Explode;
                else if (dev == "breaker") d.devTool = DevToolKind::Breaker;
                else if (dev == "cube")    d.devTool = DevToolKind::Cube;
                else if (dev == "portal")  d.devTool = DevToolKind::Portal;

                if (auto* col = (*t)["color"].as_array())
                    for (int k = 0; k < 3 && k < (int)col->size(); k++)
                        d.color[k] = (float)(*col)[k].value_or(0.7);
                add(d);
            }
            std::cout << "Item registry: " << count()
                      << " items (blocks + " << path << ")\n";
            return true;
        } catch (const toml::parse_error& e) {
            std::cerr << "items.toml parse error: " << e << "\n";
            return false;
        }
    }

auto toolSuits(ToolKind tool, const std::string& material) -> bool {
    switch (tool) {
    case ToolKind::Pickaxe: return material == "stone";
    case ToolKind::Shovel:  return material == "dirt";
    case ToolKind::Axe:     return material == "wood";
    case ToolKind::Hoe:     return material == "organic";
    default:                return false;
    }
}

auto breakSeconds(const VoxelTypeDef& block, const ItemDef& held) -> float {
    constexpr float SECONDS_PER_HARDNESS = 0.15f;
    float t = block.hardness * SECONDS_PER_HARDNESS;
    if (held.is(IC_TOOL) && toolSuits(held.tool, block.material))
        t /= std::max(held.toolPower, 0.1f);
    return t;
}
