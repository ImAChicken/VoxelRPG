#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

// Shared by the vertical slices and Caribbean mountain. World coordinates,
// Chaikin bends, smoothed heights, 1:4 grade cap and spatial buckets.
class GradedRoads {
    struct Seg { glm::vec2 a,b; float ya,yb,half,along; };
    std::vector<Seg> segs;
    std::unordered_map<uint64_t,std::vector<int>> buckets;
    static constexpr float BUCKET=64.f;
    static uint64_t key(int x,int z) { return (uint64_t(uint32_t(x))<<32)|uint32_t(z); }
public:
    static constexpr float BANK=22.f;
    static constexpr float TRAIL_HALF=9.f;

    // Where a point is on its road: voxels along it from its start, voxels off its middle (signed)
    struct Where { float along=0, side=0; };

    template<class Height>
    void add(std::vector<glm::vec2> p, float half, Height bedAt, float ascent=0.f, float approach=0.f) {
        add(std::move(p),half,bedAt,[](float,float){return -1e9f;},ascent,approach);
    }
    // leastAt(x,z): the lowest the road may be there (over a river's water: its bridge), -1e9 anywhere else. The road
    // climbs to it at the same 1 in 4
    template<class Height,class Least>
    void add(std::vector<glm::vec2> p, float half, Height bedAt, Least leastAt, float ascent, float approach) {
        if(p.size()<2) return;
        for (int it = 0; it < 2; it++) {
            std::vector<glm::vec2> s{ p.front() };
            for (size_t i = 0; i + 1 < p.size(); i++) { s.push_back(p[i] * 0.75f + p[i + 1] * 0.25f); s.push_back(p[i] * 0.25f + p[i + 1] * 0.75f); }
            s.push_back(p.back());
            p.swap(s);
        }
        // its height: the ground along it, averaged over about 120 voxels, then no steeper than 1 in 4
        std::vector<float> y(p.size()), m(p.size());
        for (size_t i = 0; i < p.size(); i++) y[i] = bedAt(p[i].x, p[i].y);
        for (size_t i = 0; i < p.size(); i++) {
            float s = 0, w = 0, along = 0;
            for (size_t j = i; j > 0 && along < 60.0f; j--) { along += glm::length(p[j] - p[j - 1]); s += y[j - 1]; w += 1; }
            along = 0;
            for (size_t j = i; j + 1 < p.size() && along < 60.0f; j++) { along += glm::length(p[j + 1] - p[j]); s += y[j + 1]; w += 1; }
            m[i] = (s + y[i]) / (w + 1);
        }
        // On a switchback climb the two ends are fixed. Distribute the rise
        // along the curved route instead of following every ravine and ridge.
        if(ascent>0.f) {
            float length=0.f;
            for(size_t i=1;i<p.size();++i) length+=glm::length(p[i]-p[i-1]);
            float along=0.f;
            for(size_t i=0;i<p.size();++i) {
                if(i) along+=glm::length(p[i]-p[i-1]);
                m[i]=y.front()+ascent*std::max(0.f,along-approach)/std::max(1.f,length-approach);
            }
        }
        for (int pass = 0; pass < 2; pass++) {
            for (size_t i = 1; i < p.size(); i++) m[i] = std::clamp(m[i], m[i - 1] - glm::length(p[i] - p[i - 1]) * 0.25f, m[i - 1] + glm::length(p[i] - p[i - 1]) * 0.25f);
            for (size_t i = p.size() - 1; i > 0; i--) m[i - 1] = std::clamp(m[i - 1], m[i] - glm::length(p[i] - p[i - 1]) * 0.25f, m[i] + glm::length(p[i] - p[i - 1]) * 0.25f);
        }
        std::vector<float> least(p.size());
        for (size_t i = 0; i < p.size(); i++) least[i] = leastAt(p[i].x, p[i].y);
        for (size_t i = 1; i < p.size(); i++) least[i] = std::max(least[i], least[i - 1] - glm::length(p[i] - p[i - 1]) * 0.25f);
        for (size_t i = p.size() - 1; i > 0; i--) least[i - 1] = std::max(least[i - 1], least[i] - glm::length(p[i] - p[i - 1]) * 0.25f);
        for (size_t i = 0; i < p.size(); i++) m[i] = std::max(m[i], least[i]);
        float along = 0;
        for (size_t i = 0; i + 1 < p.size(); i++) {
            const int id = (int)segs.size();
            segs.push_back({ p[i], p[i + 1], m[i], m[i + 1], half, along });
            along += glm::length(p[i + 1] - p[i]);
            const float reach = half + BANK + 2.0f;
            const int x0 = (int)std::floor((std::min(p[i].x, p[i + 1].x) - reach) / BUCKET), x1 = (int)std::floor((std::max(p[i].x, p[i + 1].x) + reach) / BUCKET);
            const int z0 = (int)std::floor((std::min(p[i].y, p[i + 1].y) - reach) / BUCKET), z1 = (int)std::floor((std::max(p[i].y, p[i + 1].y) + reach) / BUCKET);
            for (int bx = x0; bx <= x1; bx++) for (int bz = z0; bz <= z1; bz++) buckets[key(bx, bz)].push_back(id);
        }
    }
    float at(float wx,float wz,float& y,float* half=nullptr,Where* where=nullptr) const {
        auto it = buckets.find(key((int)std::floor(wx / BUCKET), (int)std::floor(wz / BUCKET)));
        if (it == buckets.end()) return 1e9f;
        float best = 1e9f;
        const glm::vec2 q(wx, wz);
        for (int id : it->second) {
            const Seg& s = segs[(size_t)id];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            const float t = L2 > 0 ? std::clamp(glm::dot(q - s.a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(q - (s.a + ab * t));
            if (d < best) { best = d; y = s.ya + (s.yb - s.ya) * t; if (half) *half = s.half;
                if (where) { const float L=std::sqrt(L2); where->along=s.along+L*t; where->side=L>0?((q.x-s.a.x)*-ab.y+(q.y-s.a.y)*ab.x)/L:0.f; } }
        }
        return best;
    }
};
