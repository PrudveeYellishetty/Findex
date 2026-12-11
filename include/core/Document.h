#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

namespace findex {
struct DocumentInfo {
    std::filesystem::path path;
    std::string filename;
    std::string extension;
    std::uintmax_t sizeBytes = 0;
    std::filesystem::file_time_type modified;
};
struct Document {
    DocumentInfo info;
    std::string text; // UTF-8; no tokenization or normalization yet.
};
struct FileIssue {
    std::filesystem::path path;
    std::string message;
};
} // namespace findex
