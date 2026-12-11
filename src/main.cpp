#include "extraction/DocumentExtractor.h"
#include "utils/FileScanner.h"
#include "processing/TextProcessor.h"
#include <iostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
int run(int argc, char* argv[])
{
    if (argc == 1 || (argc == 2 && std::string(argv[1]) == "--help")) {
        std::cout << "Findex 0.3.0 - local document search engine\n"
                  << "Usage: findex scan <directory>\n"
                  << "       findex extract <directory>\n"
                  << "       findex process <directory>\n"
                  << "Phase 3: extraction and text preprocessing. Search is not implemented yet.\n";
        return 0;
    }
    if (argc != 3 || (std::string(argv[1]) != "scan" && std::string(argv[1]) != "extract" && std::string(argv[1]) != "process")) {
        std::cerr << "Invalid arguments. Use findex --help.\n";
        return 2;
    }
    const bool process = std::string(argv[1]) == "process";
    const bool extract = process || std::string(argv[1]) == "extract";
    const auto scan = findex::FileScanner{}.scan(std::filesystem::u8path(argv[2]));
    for (const auto& issue : scan.issues)
        std::cerr << "Scan error: " << issue.path.u8string() << ": " << issue.message << '\n';
    findex::DocumentExtractor extractor;
    findex::TextProcessor processor;
    std::size_t succeeded = 0, failed = 0;
    for (const auto& file : scan.files) {
        std::cout << file.path.u8string() << " [" << file.extension << ", " << file.sizeBytes << " bytes]\n";
        if (!extract) continue;
        const auto result = extractor.extract(file.path);
        if (!result) {
            ++failed;
            std::cerr << "Extraction error: " << file.path.u8string() << ": " << result.error << '\n';
            continue;
        }
        for (const auto& warning : result.warnings) std::cerr << "Warning: " << warning << '\n';
        try {
            if (process) {
                const auto text = processor.process(result.document->text);
                std::cout << "Tokens: " << text.tokens.size() << "; searchable: " << text.searchableTokenIndices.size() << '\n';
                for (const auto index : text.searchableTokenIndices)
                    std::cout << text.tokens[index].position << '\t' << text.tokens[index].term << '\n';
            } else std::cout << result.document->text << "\n\n";
            ++succeeded;
        } catch (const std::exception& ex) {
            ++failed;
            std::cerr << "Processing error: " << file.path.u8string() << ": " << ex.what() << '\n';
        }
    }
    std::cout << "Discovered: " << scan.files.size() << "; scan errors: " << scan.issues.size() << '\n';
    if (extract) std::cout << (process ? "Processed: " : "Extracted: ") << succeeded << "; failed: " << failed << '\n';
    return scan.issues.empty() && failed == 0 ? 0 : 1;
}
}
#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
#else
int main(int argc, char* argv[])
#endif
{
    try {
#ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        // Convert the wide Windows command line to our UTF-8 interface.
        std::vector<std::string> utf8;
        std::vector<char*> pointers;
        for (int i = 0; i < argc; ++i) {
            const auto path = std::filesystem::path(argv[i]);
            utf8.push_back(path.u8string());
        }
        for (auto& value : utf8) pointers.push_back(value.data());
        return run(argc, pointers.data());
#else
        return run(argc, argv);
#endif
    } catch (const std::exception& ex) {
        std::cerr << "Findex error: " << ex.what() << '\n';
        return 1;
    }
}
