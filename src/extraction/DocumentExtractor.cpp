#include "extraction/DocumentExtractor.h"
#include "utils/FileScanner.h"
#include "utils/Process.h"
#include "Config.h"
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <pugixml.hpp>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string_view>

namespace findex {
namespace fs = std::filesystem;
namespace {
std::string readFile(const fs::path& path, std::uintmax_t limit)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open file for reading");
    std::string data;
    char buffer[8192];
    while (stream.read(buffer, sizeof(buffer)) || stream.gcount()) {
        const auto count = static_cast<std::size_t>(stream.gcount());
        if (data.size() > limit || count > limit - data.size())
            throw std::runtime_error("File or extracted text exceeds configured size limit");
        data.append(buffer, count);
    }
    if (!stream.eof()) throw std::runtime_error("Failed while reading file");
    return data;
}
void appendUtf8(std::string& out, unsigned code)
{
    if (code < 0x80) out += static_cast<char>(code);
    else if (code < 0x800) {
        out += static_cast<char>(0xC0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 63));
    } else if (code < 0x10000) {
        out += static_cast<char>(0xE0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 63));
        out += static_cast<char>(0x80 | (code & 63));
    } else {
        out += static_cast<char>(0xF0 | (code >> 18));
        out += static_cast<char>(0x80 | ((code >> 12) & 63));
        out += static_cast<char>(0x80 | ((code >> 6) & 63));
        out += static_cast<char>(0x80 | (code & 63));
    }
}
void validateUtf8(const std::string& text)
{
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i++]);
        if (first == 0) throw std::runtime_error("Text contains NUL bytes; unsupported encoding or binary content");
        if (first < 0x80) continue;
        unsigned code = 0, count = 0, minimum = 0;
        if (first >= 0xC2 && first <= 0xDF) { code = first & 31; count = 1; minimum = 0x80; }
        else if (first >= 0xE0 && first <= 0xEF) { code = first & 15; count = 2; minimum = 0x800; }
        else if (first >= 0xF0 && first <= 0xF4) { code = first & 7; count = 3; minimum = 0x10000; }
        else throw std::runtime_error("Invalid UTF-8; use UTF-8 or BOM-marked UTF-16 TXT files");
        for (unsigned j = 0; j < count; ++j) {
            if (i == text.size()) throw std::runtime_error("Truncated UTF-8 sequence");
            const auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xC0) != 0x80) throw std::runtime_error("Invalid UTF-8 continuation byte");
            code = (code << 6) | (next & 63);
        }
        if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
            throw std::runtime_error("Invalid UTF-8 code point");
    }
}
std::string decodeText(std::string bytes, std::size_t limit)
{
    if (bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.erase(0, 3);
    else if (bytes.size() >= 2 &&
             (bytes.compare(0, 2, "\xFF\xFE") == 0 || bytes.compare(0, 2, "\xFE\xFF") == 0)) {
        const bool little = static_cast<unsigned char>(bytes[0]) == 0xFF;
        if (bytes.size() % 2 != 0) throw std::runtime_error("Truncated UTF-16 input");
        auto unit = [&](std::size_t pos) -> unsigned {
            const auto a = static_cast<unsigned char>(bytes[pos]);
            const auto b = static_cast<unsigned char>(bytes[pos + 1]);
            return little ? a | (b << 8) : (a << 8) | b;
        };
        std::string decoded;
        for (std::size_t i = 2; i < bytes.size(); i += 2) {
            unsigned code = unit(i);
            if (code >= 0xD800 && code <= 0xDBFF) {
                if (i + 3 >= bytes.size()) throw std::runtime_error("Truncated UTF-16 surrogate pair");
                const unsigned low = unit(i + 2);
                if (low < 0xDC00 || low > 0xDFFF) throw std::runtime_error("Invalid UTF-16 surrogate pair");
                code = 0x10000 + ((code - 0xD800) << 10) + low - 0xDC00;
                i += 2;
            } else if (code >= 0xDC00 && code <= 0xDFFF) throw std::runtime_error("Unpaired UTF-16 surrogate");
            appendUtf8(decoded, code);
            if (decoded.size() > limit) throw std::runtime_error("Decoded text exceeds configured limit");
        }
        bytes = std::move(decoded);
    }
    if (bytes.size() > limit) throw std::runtime_error("Text exceeds configured limit");
    validateUtf8(bytes);
    return bytes;
}
class ZipReader {
public:
    explicit ZipReader(const std::string& data) {
        if (!mz_zip_reader_init_mem(&archive_, data.data(), data.size(), 0))
            throw std::runtime_error("DOCX is not a readable ZIP archive");
    }
    ~ZipReader() { mz_zip_reader_end(&archive_); }
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
    std::string readXml(std::size_t limit) {
        const int index = mz_zip_reader_locate_file(&archive_, "word/document.xml", nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE);
        if (index < 0) throw std::runtime_error("DOCX has no word/document.xml");
        mz_zip_archive_file_stat info{};
        if (!mz_zip_reader_file_stat(&archive_, index, &info) || info.m_is_encrypted || info.m_uncomp_size > limit)
            throw std::runtime_error("DOCX XML is encrypted, unreadable, or exceeds the configured limit");
        std::string xml(static_cast<std::size_t>(info.m_uncomp_size), '\0');
        if (!mz_zip_reader_extract_to_mem(&archive_, index, xml.data(), xml.size(), 0))
            throw std::runtime_error("Cannot decompress DOCX XML (corrupt or unsupported ZIP entry)");
        return xml;
    }
private:
    mz_zip_archive archive_{};
};
bool wordNode(pugi::xml_node node, std::string_view localName)
{
    const std::string name = node.name();
    const auto colon = name.find(':');
    if (name.substr(colon == std::string::npos ? 0 : colon + 1) != localName) return false;
    const auto attrName = colon == std::string::npos ? "xmlns" : "xmlns:" + name.substr(0, colon);
    for (auto parent = node; parent; parent = parent.parent()) {
        if (auto attr = parent.attribute(attrName.c_str())) {
            const std::string_view ns = attr.value();
            return ns == "http://schemas.openxmlformats.org/wordprocessingml/2006/main" ||
                   ns == "http://purl.oclc.org/ooxml/wordprocessingml/main";
        }
    }
    return false;
}
void collectText(pugi::xml_node node, std::string& out, std::size_t limit, unsigned depth = 0)
{
    if (depth > 256) throw std::runtime_error("DOCX XML nesting limit exceeded");
    if (wordNode(node, "del")) return; // Exclude tracked deletions and field instructions.
    if (wordNode(node, "t")) out += node.child_value();
    else if (wordNode(node, "tab")) out += '\t';
    else if (wordNode(node, "br") || wordNode(node, "cr")) out += '\n';
    else for (auto child : node.children()) collectText(child, out, limit, depth + 1);
    if (wordNode(node, "p") || wordNode(node, "tr")) out += '\n';
    else if (wordNode(node, "tc")) out += '\t';
    if (out.size() > limit) throw std::runtime_error("DOCX text exceeds configured limit");
}
std::string extractDocx(const fs::path& path, const ExtractionOptions& options)
{
    const auto data = readFile(path, options.maxFileBytes);
    ZipReader archive(data);
    const auto xml = archive.readXml(options.maxTextBytes);
    pugi::xml_document document;
    auto parsed = document.load_buffer(xml.data(), xml.size(),
        pugi::parse_default | pugi::parse_ws_pcdata | pugi::parse_doctype);
    if (!parsed) throw std::runtime_error(std::string("Malformed DOCX XML: ") + parsed.description());
    for (auto child : document.children())
        if (child.type() == pugi::node_doctype) throw std::runtime_error("DOCX XML must not contain a DTD");
    const auto root = document.document_element();
    if (!wordNode(root, "document")) throw std::runtime_error("Invalid DOCX document root or namespace");
    pugi::xml_node body;
    for (auto child : root.children()) if (wordNode(child, "body")) { body = child; break; }
    if (!body) throw std::runtime_error("DOCX document has no body");
    std::string text;
    collectText(body, text, options.maxTextBytes);
    validateUtf8(text);
    return text;
}
class TemporaryDirectory {
public:
    TemporaryDirectory() {
        std::random_device random;
        for (int attempt = 0; attempt < 20; ++attempt) {
            path = fs::temp_directory_path() / ("findex-" + std::to_string(random()) + "-" + std::to_string(random()));
            if (fs::create_directory(path)) return;
        }
        throw std::runtime_error("Cannot create temporary extraction directory");
    }
    ~TemporaryDirectory() { std::error_code ignored; fs::remove_all(path, ignored); }
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;
    fs::path path;
};
std::string extractPdf(const fs::path& path, const ExtractionOptions& options)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open PDF for reading");
    TemporaryDirectory temporary;
    const auto output = temporary.path / "text.txt";
    const int code = runProcess(options.pdftotext,
        {"-enc", "UTF-8", "-eol", "unix", "-nopgbrk", "-q", path, output},
        options.pdfTimeout, output, options.maxTextBytes);
    if (code != 0) throw std::runtime_error("Poppler could not extract PDF (exit " + std::to_string(code) +
        "); file may be corrupt, encrypted, unreadable, or restrict extraction");
    return decodeText(readFile(output, options.maxTextBytes), options.maxTextBytes);
}
}
DocumentExtractor::DocumentExtractor(ExtractionOptions options) : options_(std::move(options))
{
    if (options_.pdftotext.empty()) options_.pdftotext = fs::u8path(FINDEX_DEFAULT_PDFTOTEXT);
}
ExtractionResult DocumentExtractor::extract(const fs::path& path) const
{
    ExtractionResult result;
    try {
        auto info = FileScanner::inspect(path);
        if (info.sizeBytes > options_.maxFileBytes) throw std::runtime_error("Input exceeds configured file size limit");
        std::string text;
        if (info.extension == ".txt") text = decodeText(readFile(info.path, options_.maxFileBytes), options_.maxTextBytes);
        else if (info.extension == ".docx") text = extractDocx(info.path, options_);
        else text = extractPdf(info.path, options_);
        if (text.find_first_not_of(" \t\r\n\f") == std::string::npos)
            result.warnings.push_back(info.extension == ".pdf" ? "No extractable text; scanned PDFs need OCR (not supported)" : "Document contains no readable text");
        result.document = Document{std::move(info), std::move(text)};
    } catch (const std::exception& ex) { result.error = ex.what(); }
    return result;
}
} // namespace findex
