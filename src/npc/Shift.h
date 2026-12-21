#pragma once
#include <toml++/toml.hpp>
#include <map>
#include <string>
#include <cstdio>

namespace shifts {
struct Shift {
    int wake, start, finish, sleep;
    std::string before, after, title, activity;
    static bool during(float hour, int a, int b) {
        if(a==b) return false;
        return a < b ? hour >= a && hour < b : hour >= a || hour < b;
    }
    bool working(float h) const { return during(h,start,finish); }
    bool sleeping(float h) const { return during(h,sleep,wake); }
    int outing(float h) const { return during(h,wake,start) ? 0 : 1; }
    bool valid() const {
        auto offset=[&](int h){return (h-wake+24)%24;};
        for(int h:{wake,start,finish,sleep}) if(h<0 || h>=24) return false;
        return offset(start)<offset(finish) && offset(finish)<offset(sleep);
    }
};

// The [[shift]] rows of villagers.toml by NPC type. Read on first use; load() again on F6 (main.cpp)
inline std::map<std::string,Shift> profiles;
inline bool loaded=false;

inline void load() {
        std::map<std::string,Shift> out;
        try {
            auto doc=toml::parse_file("data/registry/villagers.toml");
            if(auto rows=doc["shift"].as_array()) for(auto& node:*rows) {
                if(!node.is_table()) continue;
                auto& row=*node.as_table();
                auto id=row["type"].value_or(std::string{});
                Shift s{row["wake"].value_or(-1),row["start"].value_or(-1),
                        row["finish"].value_or(-1),row["sleep"].value_or(-1),
                        row["before"].value_or(std::string{}),row["after"].value_or(std::string{}),
                        row["title"].value_or(std::string{}),row["activity"].value_or(std::string{})};
                if(id.empty() || !s.valid() || !out.emplace(id,s).second)
                    std::fprintf(stderr,"Invalid or duplicate shift for %s\n",id.c_str());
            }
        } catch(const toml::parse_error& e) { std::fprintf(stderr,"%s\n",e.what()); }
        profiles=std::move(out);
        loaded=true;
}

inline const Shift* find(const std::string& type) {
    if(!loaded) load();
    auto it=profiles.find(type);
    return it==profiles.end()?nullptr:&it->second;
}
}
