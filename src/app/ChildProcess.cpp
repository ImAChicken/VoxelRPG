// app/ChildProcess.h: starting and minding another program, on Windows and on POSIX. (Claude, 2026-12-23)
#include "ChildProcess.h"
#include <chrono>
#include <filesystem>
#include <thread>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

bool ChildProcess::wait(float seconds) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<float>(seconds);
    while (running()) {
        if (std::chrono::steady_clock::now() >= until) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

#ifdef _WIN32
// One argument as Windows' own splitting reads it back
static std::wstring quoted(const std::string& a) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, a.c_str(), (int)a.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, a.c_str(), (int)a.size(), &w[0], n);
    std::wstring o = L"\"";
    size_t slashes = 0;
    for (wchar_t c : w) {
        if (c == L'\\') { slashes++; continue; }
        o.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\'); slashes = 0;
        o += c;
    }
    o.append(slashes * 2, L'\\');
    return o + L"\"";
}

bool ChildProcess::start(const std::string& exe, const std::vector<std::string>& args) {
    closeInput(); forget();
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE in = nullptr, out = nullptr;
    if (!CreatePipe(&in, &out, &sa, 0)) return false;
    SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);          // (ours alone: it must see the end of its input when we go)
    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    std::wstring line = quoted(exe);
    for (const std::string& a : args) line += L" " + quoted(a);
    // only these two handles go to it, nothing else this program happens to have open
    HANDLE pass[2] = { in, nul };
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<char> room(bytes);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = in; si.StartupInfo.hStdOutput = nul; si.StartupInfo.hStdError = nul;
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
    PROCESS_INFORMATION pi{};
    bool ok = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes) &&
              UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, pass, sizeof(pass), nullptr, nullptr);
    if (ok) {
        ok = CreateProcessW(nullptr, &line[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi) != 0;
        DeleteProcThreadAttributeList(si.lpAttributeList);
    }
    CloseHandle(in);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(out); return false; }
    CloseHandle(pi.hThread);
    process = pi.hProcess; input = out;
    return true;
}
bool ChildProcess::send(const std::string& line) {
    if (!input) return false;
    const std::string l = line + "\n";
    DWORD n = 0;
    return WriteFile(input, l.data(), (DWORD)l.size(), &n, nullptr) && n == l.size();
}
void ChildProcess::closeInput() { if (input) { CloseHandle(input); input = nullptr; } }
bool ChildProcess::running() { return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT; }
void ChildProcess::kill() { if (process) TerminateProcess(process, 1); }
void ChildProcess::forget() { if (process) { CloseHandle(process); process = nullptr; } }
std::string ChildProcess::beside(const std::string& program) {
    wchar_t me[2048];
    const DWORD n = GetModuleFileNameW(nullptr, me, 2048);
    if (n == 0 || n >= 2048) return "";
    const std::filesystem::path p = std::filesystem::path(me).parent_path() / (program + ".exe");
    std::error_code ec;
    return std::filesystem::exists(p, ec) ? p.u8string() : std::string();
}
#else
bool ChildProcess::start(const std::string& exe, const std::vector<std::string>& args) {
    closeInput(); forget();
    int fd[2];
    if (pipe(fd) != 0) return false;
    fcntl(fd[1], F_SETFD, FD_CLOEXEC);                          // (ours alone: it must see the end of its input when we go)
    std::vector<char*> argv{ const_cast<char*>(exe.c_str()) };
    for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    std::signal(SIGPIPE, SIG_IGN);                              // (a line to one that's gone is only a failed write)
    const pid_t c = fork();
    if (c < 0) { close(fd[0]); close(fd[1]); return false; }
    if (c == 0) {
        dup2(fd[0], 0);
        const int nul = open("/dev/null", O_WRONLY);
        if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
        for (int k = 3; k < 256; k++) close(k);
        execv(exe.c_str(), argv.data());
        _exit(127);
    }
    close(fd[0]);
    pid = (int)c; input = fd[1];
    return true;
}
bool ChildProcess::send(const std::string& line) {
    if (input < 0) return false;
    const std::string l = line + "\n";
    return write(input, l.data(), l.size()) == (ssize_t)l.size();
}
void ChildProcess::closeInput() { if (input >= 0) { close(input); input = -1; } }
bool ChildProcess::running() {
    if (pid <= 0) return false;
    int status = 0;
    const pid_t r = waitpid((pid_t)pid, &status, WNOHANG);
    if (r == 0) return true;
    pid = -1;
    return false;
}
void ChildProcess::kill() { if (pid > 0) ::kill((pid_t)pid, SIGKILL); }
void ChildProcess::forget() { if (pid > 0) running(); pid = -1; }
std::string ChildProcess::beside(const std::string& program) {
    std::error_code ec;
    const std::filesystem::path me = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec) return "";
    const std::filesystem::path p = me.parent_path() / program;
    return std::filesystem::exists(p, ec) ? p.string() : std::string();
}
#endif
