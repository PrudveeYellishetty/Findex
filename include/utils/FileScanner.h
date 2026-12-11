#pragma once
#include "core/Document.h"
#include <vector>

namespace findex {
struct ScanResult {
    std::vector<DocumentInfo> files;
    std::vector<FileIssue> issues;
};
class FileScanner {
public:
    ScanResult scan(const std::filesystem::path& directory) const;
    static bool isSupported(const std::filesystem::path& path);
    // Throws on inaccessible, unsupported, or non-regular files.
    static DocumentInfo inspect(const std::filesystem::path& path);
};
} // namespace findex
