#pragma once
#include <cmath>

// ══════════════════════════════════════════════════════════
// DayClock — the world's time of day (no graphics: the server
// keeps it; render/Sky.h turns it into a sky)
// ══════════════════════════════════════════════════════════
struct DayClock {
    float time = 0.35f;              // 0..1 through the day; starts mid-morning
    float dayLengthSeconds = 1200.0f; // 20 minutes
    bool  frozen = false;
    // which day it is (0 the world's first): crops count days by it
    // (game/Farms.h); a new one starts at midnight
    int   day = 0;
    bool outdoorLights() const { return time >= 0.75f || time < 0.25f; }
    void update(float dt) {
        if (frozen || dayLengthSeconds <= 0) return;
        float t = time + dt / dayLengthSeconds;
        while (t >= 1.0f) { t -= 1.0f; day++; }
        time = t;
    }
    // set the time of day; going back past midnight is the next day
    void set(float t) {
        t = std::fmod(std::fabs(t), 1.0f);
        if (t < time) day++;
        time = t;
    }
};

// Every world keeps its own (Simulation::day); there's no global one
