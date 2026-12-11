#include "utils/Process.h"
#include <stdexcept>
#include <string>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace findex {
namespace {
bool tooLarge(const std::filesystem::path& path, std::uintmax_t limit)
{
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    return !ec && size > limit;
}
#ifdef _WIN32
std::wstring quote(const std::wstring& value)
{
    std::wstring result = L"\"";
    std::size_t slashes = 0;
    for (wchar_t c : value) {
        if (c == L'\\') { ++slashes; continue; }
        result.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        result += c;
        slashes = 0;
    }
    result.append(slashes * 2, L'\\');
    return result + L'"';
}
struct Handle {
    HANDLE value;
    ~Handle() { if (value) CloseHandle(value); }
};
#endif
}
int runProcess(const std::filesystem::path& executable,
               const std::vector<std::filesystem::path>& arguments,
               std::chrono::milliseconds timeout,
               const std::filesystem::path& output, std::uintmax_t maxOutputBytes)
{
    if (timeout.count() <= 0) throw std::runtime_error("PDF timeout must be positive");
    const auto deadline = std::chrono::steady_clock::now() + timeout;
#ifdef _WIN32
    std::wstring command = quote(executable.wstring());
    for (const auto& arg : arguments) command += L" " + quote(arg.wstring());
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
        throw std::runtime_error("Cannot start pdftotext; Windows error " + std::to_string(GetLastError()));
    Handle processHandle{process.hProcess}, threadHandle{process.hThread};
    while (true) {
        const auto wait = WaitForSingleObject(process.hProcess, 20);
        if (wait == WAIT_OBJECT_0) break;
        if (wait == WAIT_FAILED || std::chrono::steady_clock::now() >= deadline || tooLarge(output, maxOutputBytes)) {
            TerminateProcess(process.hProcess, 1);
            WaitForSingleObject(process.hProcess, INFINITE);
            throw std::runtime_error("PDF extraction stopped: timeout, output limit, or process wait failure");
        }
    }
    DWORD code = 0;
    if (!GetExitCodeProcess(process.hProcess, &code)) throw std::runtime_error("Cannot read PDF process exit status");
    return static_cast<int>(code);
#else
    std::vector<std::string> values{executable.string()};
    for (const auto& arg : arguments) values.push_back(arg.string());
    std::vector<char*> argv;
    for (auto& value : values) argv.push_back(value.data());
    argv.push_back(nullptr);
    const auto pid = fork();
    if (pid < 0) throw std::runtime_error("Cannot fork PDF extraction process");
    if (pid == 0) { execv(executable.c_str(), argv.data()); _exit(127); }
    int status = 0;
    while (true) {
        const auto waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid) break;
        if (waited < 0 && errno != EINTR) throw std::runtime_error("Cannot wait for PDF extraction process");
        if (std::chrono::steady_clock::now() >= deadline || tooLarge(output, maxOutputBytes)) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            throw std::runtime_error("PDF extraction stopped: timeout or output limit");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
#endif
}
} // namespace findex
