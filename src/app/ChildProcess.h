#pragma once
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// ChildProcess — another program of ours, run from this one
// ══════════════════════════════════════════════════════════
// The game runs its server this way when a world is opened to LAN (server/LanHost.h). No window of its own, nothing it
// prints is kept (it has its own log). Lines go to its input; and since this program holds the only other end of that
// input, the server sees it close when the game goes, however it goes, and saves and stops by itself. Windows and POSIX
// calls stay in the .cpp. (Claude, 2026-12-23)
class ChildProcess {
public:
    ChildProcess() = default;
    ~ChildProcess() { closeInput(); forget(); }
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    bool start(const std::string& exe, const std::vector<std::string>& args);
    bool send(const std::string& line);       // a line to its input
    void closeInput();                        // (it reads the end of it)
    bool running();
    bool wait(float seconds);                 // true once it's gone
    void kill();

    // The folder this program is in, and one of ours beside it ("VoxelRPG-Server": .exe added on Windows; "" not there)
    static std::string beside(const std::string& program);

private:
    void forget();
#ifdef _WIN32
    void* process = nullptr;
    void* input = nullptr;
#else
    int pid = -1, input = -1;
#endif
};
