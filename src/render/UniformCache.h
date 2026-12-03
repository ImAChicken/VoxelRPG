#pragma once
#include <glad/glad.h>
#include <cstdint>
#include <unordered_map>

// ══════════════════════════════════════════════════════════
// Uniform locations, looked up once (Claude, 2026-12-02)
// ══════════════════════════════════════════════════════════
// The world's programs set some fifty uniforms by name every frame (and
// again for each shadow map); asking the driver for each name every time
// costs CPU. uniformLoc remembers each program's answer. Only for programs
// that live as long as the game (the world's, made once at start): a
// program deleted and made again could come back with the same id.
inline GLint uniformLoc(GLuint prog, const char* name) {
    static std::unordered_map<uint64_t, GLint> cache;
    uint64_t h = 1469598103934665603ull;                     // (FNV-1a of the name)
    for (const char* c = name; *c; c++) { h ^= (uint8_t)*c; h *= 1099511628211ull; }
    const uint64_t key = h ^ ((uint64_t)prog * 0x9E3779B97F4A7C15ull);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    const GLint loc = glGetUniformLocation(prog, name);
    cache.emplace(key, loc);
    return loc;
}
