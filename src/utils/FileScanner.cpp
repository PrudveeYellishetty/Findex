#include "utils/FileScanner.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace findex {
namespace fs = std::filesystem;
namespace {
std::string extensionOf(const fs::path& path)
{
    auto ext = path.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}
}
bool FileScanner::isSupported(const fs::path& path)
{
    const auto ext = extensionOf(path);
    return ext == ".txt" || ext == ".pdf" || ext == ".docx";
}
DocumentInfo FileScanner::inspect(const fs::path& path)
{
    if (!fs::is_regular_file(path)) throw std::runtime_error("Not a regular file");
    if (!isSupported(path)) throw std::runtime_error("Unsupported file extension");
    return {fs::absolute(path).lexically_normal(), path.filename().u8string(),
            extensionOf(path), fs::file_size(path), fs::last_write_time(path)};
}
ScanResult FileScanner::scan(const fs::path& directory) const
{
    ScanResult result;
    std::error_code ec;
    auto root = fs::absolute(directory, ec);
    if (directory.empty() || ec || !fs::is_directory(root, ec)) {
        result.issues.push_back({directory, "Directory does not exist or is inaccessible"});
        return result;
    }
    std::vector<fs::path> pending{root};
    while (!pending.empty()) {
        auto current = pending.back();
        pending.pop_back();
        fs::directory_iterator it(current, ec), end;
        if (ec) {
            result.issues.push_back({current, ec.message()});
            continue;
        }
        while (it != end) {
            auto path = it->path();
            const auto status = it->symlink_status(ec);
            if (ec) result.issues.push_back({path, ec.message()});
            else if (fs::is_symlink(status)) { /* Never follow links or link cycles. */ }
            else if (fs::is_directory(status)) pending.push_back(path);
            else if (fs::is_regular_file(status) && isSupported(path)) {
                try { result.files.push_back(inspect(path)); }
                catch (const std::exception& ex) { result.issues.push_back({path, ex.what()}); }
            }
            it.increment(ec);
            if (ec) {
                result.issues.push_back({current, ec.message()});
                break;
            }
        }
    }
    std::sort(result.files.begin(), result.files.end(),
        [](const DocumentInfo& a, const DocumentInfo& b) { return a.path < b.path; });
    return result;
}
} // namespace findex
