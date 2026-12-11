#include "processing/TextProcessor.h"
#include "UnicodeData.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace findex {
namespace {
struct Scalar { std::uint32_t code; std::size_t length; };
Scalar decode(std::string_view text, std::size_t offset)
{
    const auto first = static_cast<unsigned char>(text[offset]);
    if (first < 0x80) return {first, 1};
    unsigned count = 0;
    std::uint32_t code = 0, minimum = 0;
    if (first >= 0xC2 && first <= 0xDF) { count = 2; code = first & 31; minimum = 0x80; }
    else if (first >= 0xE0 && first <= 0xEF) { count = 3; code = first & 15; minimum = 0x800; }
    else if (first >= 0xF0 && first <= 0xF4) { count = 4; code = first & 7; minimum = 0x10000; }
    auto invalid = [offset]() { return std::invalid_argument("Invalid UTF-8 at byte " + std::to_string(offset)); };
    if (count == 0 || text.size() - offset < count) throw invalid();
    for (unsigned i = 1; i < count; ++i) {
        const auto next = static_cast<unsigned char>(text[offset + i]);
        if ((next & 0xC0) != 0x80) throw invalid();
        code = (code << 6) | (next & 63);
    }
    if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) throw invalid();
    return {code, count};
}
template<std::size_t N>
bool contains(const unicode::Range (&ranges)[N], std::uint32_t code)
{
    const auto it = std::lower_bound(std::begin(ranges), std::end(ranges), code,
        [](const unicode::Range& range, std::uint32_t value) { return range.last < value; });
    return it != std::end(ranges) && it->first <= code;
}
bool word(std::uint32_t code) { return contains(unicode::wordRanges, code); }
bool mark(std::uint32_t code) { return contains(unicode::markRanges, code); }
void appendLowercase(std::string& term, std::string_view original, std::uint32_t code)
{
    const auto it = std::lower_bound(std::begin(unicode::lowercase), std::end(unicode::lowercase), code,
        [](const unicode::Lowercase& entry, std::uint32_t value) { return entry.code < value; });
    if (it != std::end(unicode::lowercase) && it->code == code) term += it->utf8;
    else term.append(original.data(), original.size());
}
std::vector<Token> tokenize(std::string_view text)
{
    std::vector<Token> tokens;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const auto first = decode(text, offset);
        if (!word(first.code)) { offset += first.length; continue; }
        const auto start = offset;
        std::string term;
        while (offset < text.size()) {
            const auto current = decode(text, offset);
            if (word(current.code) || mark(current.code)) {
                appendLowercase(term, text.substr(offset, current.length), current.code);
                offset += current.length;
                continue;
            }
            // Keep only internal apostrophes; unify typographic and ASCII forms.
            const auto next = offset + current.length;
            if ((current.code == '\'' || current.code == 0x2019) && next < text.size() && word(decode(text, next).code)) {
                term += '\'';
                offset = next;
                continue;
            }
            // Preserve terminal C++/C#/F# style names, but split arithmetic x+y.
            std::size_t suffix = 0;
            if (current.code == '#') suffix = 1;
            else if (current.code == '+' && next < text.size() && text[next] == '+') suffix = 2;
            const auto after = offset + suffix;
            if (suffix && (after == text.size() || (!word(decode(text, after).code) && !mark(decode(text, after).code))) &&
                (after == text.size() || (text[after] != '+' && text[after] != '#'))) {
                term.append(text.data() + offset, suffix);
                offset = after;
            }
            break;
        }
        tokens.push_back({std::move(term), tokens.size(), start, offset - start});
    }
    return tokens;
}
}
TextProcessor::TextProcessor(TextProcessingOptions options) : removeStopWords_(options.removeStopWords)
{
    for (const auto& entry : options.stopWords) {
        const auto tokens = tokenize(entry);
        if (tokens.size() != 1 || tokens[0].byteOffset != 0 || tokens[0].byteLength != entry.size())
            throw std::invalid_argument("Each stop word must be exactly one token: " + entry);
        stopWords_.insert(tokens[0].term);
    }
}
ProcessedText TextProcessor::process(std::string_view text) const
{
    ProcessedText result;
    result.tokens = tokenize(text);
    result.searchableTokenIndices.reserve(result.tokens.size());
    for (std::size_t i = 0; i < result.tokens.size(); ++i)
        if (!removeStopWords_ || stopWords_.find(result.tokens[i].term) == stopWords_.end())
            result.searchableTokenIndices.push_back(i);
    return result;
}
} // namespace findex
