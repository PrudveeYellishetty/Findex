#pragma once
#include "core/Document.h"
#include <chrono>
#include <optional>
#include <vector>

namespace findex {
struct ExtractionOptions {
    std::uintmax_t maxFileBytes = 64 * 1024 * 1024;
    std::size_t maxTextBytes = 32 * 1024 * 1024;
    std::chrono::milliseconds pdfTimeout{30000};
    std::filesystem::path pdftotext; // Empty uses the executable found by CMake.
};
struct ExtractionResult {
    std::optional<Document> document;
    std::string error;
    std::vector<std::string> warnings;
    explicit operator bool() const { return document.has_value(); }
};
class DocumentExtractor {
public:
    explicit DocumentExtractor(ExtractionOptions options = {});
    ExtractionResult extract(const std::filesystem::path& path) const;
private:
    ExtractionOptions options_;
};
} // namespace findex
