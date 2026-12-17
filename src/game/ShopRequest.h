#pragma once
#include "Market.h"
#include "Trade.h"
#include "WorldActions.h"
#include "../entity/Player.h"
#include "../world/StructureManager.h"
#include <sstream>
#include <string>

// ══════════════════════════════════════════════════════════
// Selling, the bank and traders, as one request (WorldRequest::Op::Shop)
// ══════════════════════════════════════════════════════════
// The fish market, a bank chest and a trade chest (structures.toml
// station "market" / "bank" / "trade") all move items and coins between
// your pack, the world and your bank. In your own world their menus do it
// at once; on a server the pack and the bank are the server's, so the
// menu sends this request and the server does it at a station that's
// really there, then sends both back (Msg::PlayerState) with what
// happened (Msg::Notice). (Claude, 2026-12-17)
//
//   name   "<where> <what> <item or offer> <how many>", where is
//          "market", "bank" or "trade:<trader id>":
//            market sell <item> <n>      market catch      (sell the whole catch)
//            bank in <item> <n>          bank out <item> <n>
//            bank catch                  bank coins
//            trade:<id> buy <offer> <n>  trade:<id> sell <item> <n>    trade:<id> catch
//          items by name (items.toml), so both sides agree whatever their numbers
namespace shopreq {

inline constexpr float STATION_REACH = 14.0f;     // voxels from the market, bank or trade chest

inline WorldRequest make(const std::string& where, const std::string& what, const std::string& arg = "-", long long n = 0) {
    WorldRequest q;
    q.op = WorldRequest::Op::Shop;
    q.name = where + " " + what + " " + (arg.empty() ? std::string("-") : arg) + " " + std::to_string(std::max(0LL, n));
    return q;
}
inline WorldRequest make(const std::string& where, const std::string& what, uint16_t item, long long n) {
    return make(where, what, gItems.get(item).name, n);
}

// The first word: the station it needs
inline std::string whereOf(const WorldRequest& q) { return q.name.substr(0, q.name.find(' ')); }

// Is that station there? A trade chest has to be the named trader's
// (a trade station with no trader is the "fishing" one, as main.cpp opens it)
inline bool nearStation(const StructureManager& structs, const std::string& where, glm::vec3 at) {
    const bool isTrade = where.rfind("trade:", 0) == 0;
    const std::string trader = isTrade ? where.substr(6) : std::string();
    bool found = false;
    structs.forEachInstance([&](const StructureInstance& si) {
        if (found || glm::length(glm::vec3(si.origin) - at) > STATION_REACH) return;
        const StructureType* t = gStructures.get(si.type);
        if (!t) return;
        if (isTrade) found = t->station == "trade" && (t->trader.empty() ? std::string("fishing") : t->trader) == trader;
        else found = t->station == where && (where == "market" || where == "bank");
    });
    return found;
}

// Do it with this player's pack and bank: what to tell them
inline std::string run(Player& p, const WorldRequest& q) {
    std::istringstream s(q.name);
    std::string where, what, arg;
    long long n = 0;
    s >> where >> what >> arg >> n;
    n = std::clamp<long long>(n, 0, 1LL << 40);
    Inventory& inv = p.activeInventory();
    const uint16_t item = arg == "-" ? 0 : gItems.find(arg);
    std::string note;
    if (where == "market") {
        if (what == "sell" && item) { market::sell(inv, item, (int)std::min<long long>(n, 1 << 20), &note); return note; }
        if (what == "catch") {
            int sold = 0, got = 0;
            for (uint16_t id : market::sellable(inv)) if (market::isCatch(id)) {
                const int k = market::sell(inv, id, inv.countFree(id)); sold += k; got += k * gItems.get(id).value;
            }
            return sold ? "sold the catch (" + std::to_string(sold) + ") for " + std::to_string(got) + " coins" : "no catch to sell";
        }
    } else if (where == "bank") {
        const uint16_t coin = market::coinId();
        if (what == "in" && item) { const long long m = p.bank.deposit(inv, item, n); return m ? "banked " + std::to_string(m) + " " + gItems.get(item).displayName : ""; }
        if (what == "out" && item) { const long long m = p.bank.withdraw(inv, item, n); return m ? "took out " + std::to_string(m) + " " + gItems.get(item).displayName : "no room in your pack"; }
        if (what == "catch") {
            long long m = 0;
            for (const ItemDef& d : gItems.all()) if (d.id && market::isCatch(d.id) && inv.countFree(d.id) > 0) m += p.bank.deposit(inv, d.id, inv.countFree(d.id));
            return "banked the catch (" + std::to_string(m) + ")";
        }
        if (what == "coins" && coin) return "banked " + std::to_string(p.bank.deposit(inv, coin, inv.countFree(coin))) + " coins";
    } else if (where.rfind("trade:", 0) == 0) {
        const trade::Trader* t = trade::gTraders.find(where.substr(6));
        if (!t) return "no trader " + where.substr(6);
        if (what == "buy") {
            const int k = std::atoi(arg.c_str());
            if (k < 0 || k >= (int)t->stock.size() || arg == "-") return "they don't sell that";
            trade::buy(inv, t->stock[(size_t)k], (int)std::min<long long>(n, 999), &note);
            return note;
        }
        if (what == "sell" && item) { trade::sell(inv, *t, item, (int)std::min<long long>(n, 1 << 20), &note); return note; }
        if (what == "catch") {
            int sold = 0, got = 0;
            for (uint16_t id : t->sellable(inv)) if (market::isCatch(id)) {
                const int k = trade::sell(inv, *t, id, inv.countFree(id)); sold += k; got += k * t->payFor(gItems.get(id));
            }
            return sold ? "sold the catch (" + std::to_string(sold) + ") for " + std::to_string(got) + " coins" : "no catch to sell";
        }
    }
    return "you can't do that here";
}

} // namespace shopreq
