#pragma once
#include <chrono>
#include <filesystem>
#include <vector>

namespace findex {
// Launches a program directly (no shell). Throws on startup, timeout or output limit.
int runProcess(const std::filesystem::path& executable,
               const std::vector<std::filesystem::path>& arguments,
               std::chrono::milliseconds timeout,
               const std::filesystem::path& output, std::uintmax_t maxOutputBytes);
} // namespace findex
