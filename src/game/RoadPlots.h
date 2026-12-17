#pragma once
// Plots between a road village's main roads (game/RoadVillage.h), cut by
// recursive splitting: the same as the Village Road Lab's "Recursive split"
// (Eddie picked it, 2026-11-28). Headless: it reads only the Layout.
//
//   raster   every pixel is RES voxels. For each, the distance to the
//            nearest painted road, which road that is and how far along
//            it (its arc length): lots are cut in those coordinates, so a
//            cut across a winding road stays across it
//   land     past the road's half width and its verge, within lotDepth of
//            a road (or anywhere a block is closed in by roads, with
//            fillBlocks), not water, not the square or a landmark's cell
//   split    each piece in two until it's about one lot: a piece by two
//            roads first goes to each road's side; then across its road
//            (lots side by side, each with frontage) when it's long beside
//            it, along it (a back lot) when it's deep; `diagonal` of the
//            cuts across are tilted 30-45 degrees (wedge lots)
//   plots    each with its frontage (the pixels on the verge), the road's
//            direction there and the way in from the road; no frontage
//            inside a closed block is a back lot (wants an alley), out at
//            the edge it's spare ground (a garden, a field)
#include "RoadVillage.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <functional>
#include <map>

namespace roadvillage {

struct PlotOptions {
    int   roadWidth = 13, verge = 4;
    int   lot = 90;              // about this square, voxels (30 ft)
    int   depth = 100;           // how far back from a road lots go
    int   minFront = 54;         // no lot narrower on its road than this (the narrowest home is 36-45)
    float diagonal = 0.0f;       // share of cuts tilted (0..1)
    bool  fillBlocks = false;    // also the land roads close in on every side
    uint32_t seed = 1;
};

struct Plot {
    std::vector<int> pix;        // raster indices
    std::vector<int> front;      // its pixels on the road's verge
    float area = 0, frontLen = 0;   // voxels², voxels
    glm::vec2 frontMid{ 0 };     // world x/z: the middle of its frontage
    glm::vec2 along{ 1, 0 };     // the road's direction there
    glm::vec2 in{ 0, 1 };        // from the road into the plot
    glm::vec2 mid{ 0 };          // its middle
    bool back = false, spare = false;
};

struct Plots {
    static constexpr int RES = 4;
    int P = 0;                   // pixels a side
    glm::ivec2 origin{ 0 };      // world x/z of pixel (0, 0)'s corner
    std::vector<int> id;         // P * P: the plot each pixel is in, -1 none
    std::vector<Plot> plots;
    int cuts = 0, diagonalCuts = 0, backCuts = 0, blocks = 0;
    int plotAt(int wx, int wz) const {
        int px = (int)std::floor((wx - origin.x) / (float)RES), pz = (int)std::floor((wz - origin.y) / (float)RES);
        return px < 0 || pz < 0 || px >= P || pz >= P ? -1 : id[(size_t)(pz * P + px)];
    }
    glm::vec2 world(int i) const { return glm::vec2(origin.x + (i % P + 0.5f) * RES, origin.y + (i / P + 0.5f) * RES); }
};

Plots makePlots(const Layout& L, const PlotOptions& po);

} // namespace roadvillage
