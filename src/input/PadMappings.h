#pragma once
// ══════════════════════════════════════════════════════════
// Controller mappings from data/controls/gamecontrollerdb.txt (Claude, 2026-12-21)
// ══════════════════════════════════════════════════════════
// GLFW only takes a controller as a gamepad when its built-in list has
// that exact model and firmware version: Eddie's new Xbox controller
// (firmware 0509, GLFW 3.4 knows up to 0505) was ignored on Linux with
// nothing in the log. So at start (PadMappings.cpp, after glfwInit) the
// game hands GLFW the lines in the file, and for any controller still
// unknown it looks for the same model with another firmware version and
// gives GLFW that line under the controller's own GUID. Every controller
// it finds is logged, and an unknown one with the line to add.
//
// The text handling is here, without GLFW, so controls_test can check it.
#include <sstream>
#include <string>

namespace padmap {

// A GUID (32 hex digits) with its firmware version (digits 24-27 in SDL's
// layout: bus, vendor, product, version, each 4 digits and 4 zeros) left out
inline std::string model(const std::string& guid) {
    if (guid.size() != 32) return guid;
    return guid.substr(0, 24) + guid.substr(28);
}

// The line for another firmware of the same model (and this platform, or none
// named), under 'guid': "" when the text has none. An exact line isn't asked
// for here: GLFW has taken those already
inline std::string sameModel(const std::string& text, const std::string& guid, const std::string& platform) {
    if (guid.size() != 32) return "";
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 33 || line[32] != ',' || line.compare(0, 32, guid) == 0) continue;
        if (model(line.substr(0, 32)) != model(guid)) continue;
        const size_t p = line.find("platform:");
        if (p != std::string::npos && line.compare(p + 9, platform.size(), platform) != 0) continue;
        return guid + line.substr(32);
    }
    return "";
}

// What to paste into the file for a controller nobody knows: its GUID and name,
// with the buttons of a common Xbox-style pad to start from (check them in game)
inline std::string suggestion(const std::string& guid, const std::string& name, const std::string& platform) {
    return guid + "," + name + ",a:b0,b:b1,back:b6,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b8,"
           "leftshoulder:b4,leftstick:b9,lefttrigger:a2,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b10,"
           "righttrigger:a5,rightx:a3,righty:a4,start:b7,x:b2,y:b3,platform:" + platform + ",";
}

// The GLFW side (PadMappings.cpp): load the file, then check every controller
// connected now and each one plugged in later
void install(const char* path = "data/controls/gamecontrollerdb.txt");

} // namespace padmap
