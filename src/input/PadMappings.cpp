// The GLFW side of input/PadMappings.h: the mapping file handed to GLFW, and
// every controller found written to the log (logs/game.txt).
#include "PadMappings.h"
#include <GLFW/glfw3.h>
#include <fstream>
#include <iostream>
#include <iterator>

namespace padmap {
namespace {

std::string fileText;

const char* platformName() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "Mac OS X";
#else
    return "Linux";
#endif
}

// One controller: known as a gamepad, made known from another firmware's line, or logged with the line to add
void check(int jid) {
    if (!glfwJoystickPresent(jid)) return;
    const char* n = glfwGetJoystickName(jid);
    const char* g = glfwGetJoystickGUID(jid);
    const std::string name = n ? n : "?", guid = g ? g : "";
    if (glfwJoystickIsGamepad(jid)) {
        const char* as = glfwGetGamepadName(jid);
        std::cout << "controller " << jid << ": " << name << " (" << guid << "), a gamepad as " << (as ? as : "?") << "\n";
        return;
    }
    const std::string line = sameModel(fileText, guid, platformName());
    if (!line.empty() && glfwUpdateGamepadMappings(line.c_str()) && glfwJoystickIsGamepad(jid)) {
        std::cout << "controller " << jid << ": " << name << " (" << guid << "), a gamepad from another firmware's mapping\n";
        return;
    }
    std::cout << "controller " << jid << ": " << name << " (" << guid << ") isn't known as a gamepad, so the game ignores it.\n"
              << "  To use it, add a line for it to data/controls/gamecontrollerdb.txt, for example (check the buttons):\n  "
              << suggestion(guid, name, platformName()) << "\n";
}

void onJoystick(int jid, int event) {
    if (event == GLFW_CONNECTED) check(jid);
    else std::cout << "controller " << jid << " unplugged\n";
}

} // namespace

void install(const char* path) {
    std::ifstream f(path, std::ios::binary);
    fileText.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (!f) std::cout << "controllers: no " << path << " (GLFW's own list only)\n";
    else if (!glfwUpdateGamepadMappings(fileText.c_str())) std::cerr << "controllers: " << path << " has a line GLFW can't read\n";
    glfwSetJoystickCallback(onJoystick);
    for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_LAST; j++) check(j);
}

} // namespace padmap
