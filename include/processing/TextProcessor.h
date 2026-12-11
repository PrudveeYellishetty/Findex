#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace findex {
struct Token {
    std::string term;
    std::size_t position;   // Zero-based ordinal BEFORE stop-word filtering.
    std::size_t byteOffset; // Span in the original UTF-8 input, not normalized text.
    std::size_t byteLength;
};
struct ProcessedText {
    std::vector<Token> tokens; // Complete normalized stream, including stop words.
    std::vector<std::size_t> searchableTokenIndices; // Entries selected for indexing.
};
struct TextProcessingOptions {
    bool removeStopWords = true;
    // An empty custom set disables stop-word exclusion. Entries are normalized.
    std::unordered_set<std::string> stopWords = {
        "a", "an", "and", "are", "as", "at", "be", "been", "being", "but", "by",
        "for", "from", "had", "has", "have", "he", "her", "hers", "him", "his",
        "i", "if", "in", "into", "is", "it", "its", "me", "my", "of", "on", "or",
        "our", "ours", "she", "so", "that", "the", "their", "theirs", "them",
        "there", "these", "they", "this", "those", "to", "us", "was", "we",
        "were", "with", "you", "your", "yours"
    };
};
class TextProcessor {
public:
    explicit TextProcessor(TextProcessingOptions options = {});
    // Throws invalid_argument for malformed UTF-8. Same policy for documents/queries.
    ProcessedText process(std::string_view text) const;
private:
    bool removeStopWords_;
    std::unordered_set<std::string> stopWords_;
};
} // namespace findex
