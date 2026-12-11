#include "extraction/DocumentExtractor.h"
#include "utils/FileScanner.h"
#include "utils/Process.h"
#include <gtest/gtest.h>
#include <miniz.h>
#include <fstream>
#include <random>

namespace fs = std::filesystem;
namespace {
class Phase2 : public testing::Test {
protected:
    fs::path root;
    void SetUp() override {
        std::random_device random;
        root = fs::temp_directory_path() / ("findex-test-" + std::to_string(random()) + "-" + std::to_string(random()));
        ASSERT_TRUE(fs::create_directory(root));
    }
    void TearDown() override { std::error_code ignored; fs::remove_all(root, ignored); }
    fs::path write(const fs::path& name, const std::string& data) {
        const auto path = root / name;
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        return path;
    }
    fs::path zip(const std::string& xml, const char* entry = "word/document.xml") {
        const auto path = root / "test.docx";
        mz_zip_archive archive{};
        if (!mz_zip_writer_init_heap(&archive, 0, 0)) throw std::runtime_error("Cannot initialize fixture ZIP");
        const bool added = mz_zip_writer_add_mem(&archive, entry, xml.data(), xml.size(), MZ_BEST_COMPRESSION);
        void* buffer = nullptr;
        size_t size = 0;
        const bool finished = added && mz_zip_writer_finalize_heap_archive(&archive, &buffer, &size);
        mz_zip_writer_end(&archive);
        if (!finished) throw std::runtime_error("Cannot create fixture ZIP");
        const std::string bytes(static_cast<char*>(buffer), size);
        mz_free(buffer);
        return write("test.docx", bytes);
    }
    static std::string xml(const std::string& body) {
        return "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>" + body + "</w:body></w:document>";
    }
};
TEST_F(Phase2, ScannerRecursesFiltersAndCollectsMetadata) {
    write("a.TXT", "hello"); write("nested/b.PdF", "pdf"); write("nested/c.DOCX", "zip");
    write("ignored.csv", "ignored"); fs::create_directory(root / "folder.txt");
    const auto result = findex::FileScanner{}.scan(root);
    ASSERT_TRUE(result.issues.empty()); ASSERT_EQ(result.files.size(), 3u);
    EXPECT_EQ(result.files[0].filename, "a.TXT"); EXPECT_EQ(result.files[0].extension, ".txt");
    EXPECT_EQ(result.files[0].sizeBytes, 5u); EXPECT_TRUE(result.files[0].path.is_absolute());
    EXPECT_EQ(result.files[0].modified, fs::last_write_time(root / "a.TXT"));
}
TEST_F(Phase2, InvalidRootAndFileRootAreReported) {
    EXPECT_FALSE(findex::FileScanner{}.scan(root / "missing").issues.empty());
    EXPECT_FALSE(findex::FileScanner{}.scan(write("a.txt", "text")).issues.empty());
    EXPECT_FALSE(findex::FileScanner{}.scan({}).issues.empty());
}
TEST_F(Phase2, EmptyDirectoryIsValid) {
    const auto result = findex::FileScanner{}.scan(root);
    EXPECT_TRUE(result.files.empty()); EXPECT_TRUE(result.issues.empty());
}
TEST_F(Phase2, DirectorySymlinksAreNotFollowed) {
    write("child/a.txt", "text");
    std::error_code ec; fs::create_directory_symlink(root, root / "child/loop", ec);
    if (ec) GTEST_SKIP() << "OS does not permit symlink creation: " << ec.message();
    EXPECT_EQ(findex::FileScanner{}.scan(root).files.size(), 1u);
}
TEST_F(Phase2, ExtractsUtf8AndPreservesWhitespace) {
    const auto result = findex::DocumentExtractor{}.extract(write("a.txt", "\xEF\xBB\xBF" "Hello caf\xC3\xA9\n\tJava & C++\r\n"));
    ASSERT_TRUE(result) << result.error;
    EXPECT_EQ(result.document->text, "Hello caf\xC3\xA9\n\tJava & C++\r\n");
}
TEST_F(Phase2, ConvertsUtf16BothByteOrdersAndSurrogates) {
    const auto little = findex::DocumentExtractor{}.extract(write("little.txt", std::string("\xFF\xFE\x41\x00\x3D\xD8\x00\xDE", 8)));
    const auto big = findex::DocumentExtractor{}.extract(write("big.txt", std::string("\xFE\xFF\x00\x41\xD8\x3D\xDE\x00", 8)));
    ASSERT_TRUE(little) << little.error; ASSERT_TRUE(big) << big.error;
    EXPECT_EQ(little.document->text, "A\xF0\x9F\x98\x80"); EXPECT_EQ(big.document->text, little.document->text);
}
TEST_F(Phase2, RejectsInvalidEncodings) {
    for (const auto& bytes : {std::string("\xC0\xAF"), std::string("\xE2\x82"), std::string("a\0b", 3), std::string("\xFF\xFE\x00\xD8", 4)})
        EXPECT_FALSE(findex::DocumentExtractor{}.extract(write("bad.txt", bytes)));
}
TEST_F(Phase2, EmptyTextSucceedsWithWarning) {
    const auto result = findex::DocumentExtractor{}.extract(write("empty.txt", ""));
    ASSERT_TRUE(result); EXPECT_TRUE(result.document->text.empty()); EXPECT_FALSE(result.warnings.empty());
}
TEST_F(Phase2, MissingUnsupportedAndDirectoryInputsFail) {
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(root / "missing.txt"));
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(write("x.csv", "x")));
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(root));
}
TEST_F(Phase2, InputAndOutputLimitsAreEnforced) {
    findex::ExtractionOptions options; options.maxFileBytes = 3;
    EXPECT_FALSE(findex::DocumentExtractor{options}.extract(write("x.txt", "long")));
    options.maxFileBytes = 100; options.maxTextBytes = 2;
    EXPECT_FALSE(findex::DocumentExtractor{options}.extract(root / "x.txt"));
}
TEST_F(Phase2, UnicodeAndShellMetacharacterPathsWork) {
    const auto path = write(fs::u8path(u8"notes caf\u00e9 & (draft).TXT"), "safe text");
    const auto result = findex::DocumentExtractor{}.extract(path);
    ASSERT_TRUE(result) << result.error; EXPECT_EQ(result.document->text, "safe text");
    EXPECT_EQ(findex::FileScanner{}.scan(root).files.size(), 1u);
}
TEST_F(Phase2, DocxPreservesRunsEntitiesParagraphsTabsAndTables) {
    const auto path = zip(xml("<w:p><w:r><w:t>Hello</w:t><w:t xml:space=\"preserve\"> </w:t><w:t>world &amp; C++</w:t><w:tab/><w:t>tab</w:t><w:br/><w:t>line</w:t></w:r></w:p><w:tbl><w:tr><w:tc><w:p><w:r><w:t>cell</w:t></w:r></w:p></w:tc></w:tr></w:tbl>"));
    const auto result = findex::DocumentExtractor{}.extract(path);
    ASSERT_TRUE(result) << result.error;
    EXPECT_EQ(result.document->text, "Hello world & C++\ttab\nline\ncell\n\t\n");
}
TEST_F(Phase2, DocxSupportsAlternatePrefixesAndStrictNamespace) {
    const auto path = zip("<x:document xmlns:x=\"http://purl.oclc.org/ooxml/wordprocessingml/main\"><x:body><x:p><x:r><x:t>strict</x:t></x:r></x:p></x:body></x:document>");
    const auto result = findex::DocumentExtractor{}.extract(path);
    ASSERT_TRUE(result) << result.error; EXPECT_EQ(result.document->text, "strict\n");
}
TEST_F(Phase2, DocxExcludesDeletedTextAndFieldInstructions) {
    const auto result = findex::DocumentExtractor{}.extract(zip(xml("<w:p><w:del><w:r><w:t>deleted</w:t></w:r></w:del><w:r><w:instrText>SECRET</w:instrText><w:t>visible</w:t></w:r></w:p>")));
    ASSERT_TRUE(result) << result.error; EXPECT_EQ(result.document->text, "visible\n");
}
TEST_F(Phase2, CorruptDocxAndMissingOrInvalidXmlFail) {
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(write("bad.docx", "not a zip")));
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(zip("text", "other.xml")));
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(zip("<broken>")));
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(zip("<document/>")));
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(zip("<!DOCTYPE w:document>" + xml(""))));
}
TEST_F(Phase2, DocxDecompressedSizeLimitIsEnforced) {
    const auto path = zip(xml("<w:p><w:r><w:t>" + std::string(10000, 'x') + "</w:t></w:r></w:p>"));
    findex::ExtractionOptions options; options.maxTextBytes = 1024;
    EXPECT_FALSE(findex::DocumentExtractor{options}.extract(path));
}
TEST_F(Phase2, RealDocxFixtureExtractsParagraphAndTable) {
    const auto result = findex::DocumentExtractor{}.extract(fs::u8path(FINDEX_FIXTURE_DIR) / "sample.docx");
    ASSERT_TRUE(result) << result.error;
    EXPECT_NE(result.document->text.find("Java multithreading"), std::string::npos);
    EXPECT_NE(result.document->text.find("Hash map"), std::string::npos);
}
TEST_F(Phase2, RealPdfFixtureExtractsBothPages) {
    const auto target = root / fs::u8path(u8"caf\u00e9 & (draft).PDF");
    fs::copy_file(fs::u8path(FINDEX_FIXTURE_DIR) / "sample.pdf", target);
    const auto result = findex::DocumentExtractor{}.extract(target);
    ASSERT_TRUE(result) << result.error;
    EXPECT_NE(result.document->text.find("Java multithreading"), std::string::npos);
    EXPECT_NE(result.document->text.find("Second page"), std::string::npos);
}
TEST_F(Phase2, CorruptPdfFailsWithoutCrashing) {
    const auto result = findex::DocumentExtractor{}.extract(write("bad.pdf", "%PDF-1.7\nbroken"));
    EXPECT_FALSE(result); EXPECT_FALSE(result.error.empty());
}
TEST_F(Phase2, MissingPdfProgramIsReported) {
    findex::ExtractionOptions options; options.pdftotext = root / "missing-program.exe";
    EXPECT_FALSE(findex::DocumentExtractor{options}.extract(fs::u8path(FINDEX_FIXTURE_DIR) / "sample.pdf"));
}
TEST_F(Phase2, PdfOutputLimitAndTimeoutAreEnforced) {
    findex::ExtractionOptions options; options.maxTextBytes = 4;
    EXPECT_FALSE(findex::DocumentExtractor{options}.extract(fs::u8path(FINDEX_FIXTURE_DIR) / "sample.pdf"));
    options.pdfTimeout = std::chrono::milliseconds(0);
    EXPECT_FALSE(findex::DocumentExtractor{options}.extract(fs::u8path(FINDEX_FIXTURE_DIR) / "sample.pdf"));
}
TEST_F(Phase2, BlankPdfSucceedsWithNoTextWarning) {
    const auto path = fs::u8path(FINDEX_FIXTURE_DIR).parent_path().parent_path() / "tests/fixtures/blank.pdf";
    const auto result = findex::DocumentExtractor{}.extract(path);
    ASSERT_TRUE(result) << result.error;
    EXPECT_FALSE(result.warnings.empty());
}
TEST_F(Phase2, PasswordProtectedPdfFailsClearly) {
    const auto path = fs::u8path(FINDEX_FIXTURE_DIR).parent_path().parent_path() / "tests/fixtures/encrypted.pdf";
    const auto result = findex::DocumentExtractor{}.extract(path);
    EXPECT_FALSE(result); EXPECT_FALSE(result.error.empty());
}
TEST_F(Phase2, ProcessDeadlineStopsRunningChild) {
    EXPECT_THROW(findex::runProcess(fs::u8path(FINDEX_TEST_CMAKE), {"-E", "sleep", "5"},
        std::chrono::milliseconds(100), root / "output.txt", 1024), std::runtime_error);
}
TEST_F(Phase2, ProcessExitStatusIsPreserved) {
    EXPECT_EQ(findex::runProcess(fs::u8path(FINDEX_TEST_CMAKE), {"-E", "true"},
        std::chrono::seconds(10), root / "output.txt", 1024), 0);
    EXPECT_NE(findex::runProcess(fs::u8path(FINDEX_TEST_CMAKE), {"-E", "false"},
        std::chrono::seconds(10), root / "output.txt", 1024), 0);
}
TEST_F(Phase2, DocxExcessiveNestingIsRejected) {
    std::string body;
    for (int i = 0; i < 260; ++i) body += "<w:sdt>";
    body += "<w:p><w:r><w:t>deep</w:t></w:r></w:p>";
    for (int i = 0; i < 260; ++i) body += "</w:sdt>";
    EXPECT_FALSE(findex::DocumentExtractor{}.extract(zip(xml(body))));
}
#ifndef _WIN32
TEST_F(Phase2, UnreadableFileIsReported) {
    const auto path = write("locked.txt", "private text");
    fs::permissions(path, fs::perms::none);
    const auto result = findex::DocumentExtractor{}.extract(path);
    fs::permissions(path, fs::perms::owner_all);
    if (result) GTEST_SKIP() << "Current user can bypass filesystem permissions";
    EXPECT_FALSE(result.error.empty());
}
TEST_F(Phase2, UnreadableDirectoryIsReportedAndSiblingsContinue) {
    fs::create_directory(root / "locked"); write("ok.txt", "ok");
    fs::permissions(root / "locked", fs::perms::none);
    const auto result = findex::FileScanner{}.scan(root);
    fs::permissions(root / "locked", fs::perms::owner_all);
    if (result.issues.empty()) GTEST_SKIP() << "Current user can bypass filesystem permissions";
    EXPECT_EQ(result.files.size(), 1u);
}
#endif
} // namespace
