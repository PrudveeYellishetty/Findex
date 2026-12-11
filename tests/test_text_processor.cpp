#include "processing/TextProcessor.h"
#include "extraction/DocumentExtractor.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <stdexcept>

namespace {
std::vector<std::string> terms(const findex::ProcessedText& text, bool filtered = false)
{
    std::vector<std::string> result;
    if (filtered) for (const auto i : text.searchableTokenIndices) result.push_back(text.tokens[i].term);
    else for (const auto& token : text.tokens) result.push_back(token.term);
    return result;
}
TEST(TextProcessor, SplitsPunctuationAndLowercases) {
    const auto result = findex::TextProcessor{}.process("JAVA, threads! foo-bar\n42\tfile_name.pdf");
    EXPECT_EQ(terms(result), (std::vector<std::string>{"java", "threads", "foo", "bar", "42", "file", "name", "pdf"}));
}
TEST(TextProcessor, EmptyWhitespaceAndSymbolsHaveNoTokens) {
    for (const auto& text : {"", " \t\r\n", "...,!?---", "++ #", "\xF0\x9F\x98\x80"}) {
        const auto result = findex::TextProcessor{}.process(text);
        EXPECT_TRUE(result.tokens.empty()); EXPECT_TRUE(result.searchableTokenIndices.empty());
    }
}
TEST(TextProcessor, StopWordsDoNotErasePhraseInformation) {
    const auto result = findex::TextProcessor{}.process("The JAVA and threads");
    EXPECT_EQ(terms(result), (std::vector<std::string>{"the", "java", "and", "threads"}));
    ASSERT_EQ(result.searchableTokenIndices, (std::vector<std::size_t>{1, 3}));
    EXPECT_EQ(result.tokens[1].position, 1u); EXPECT_EQ(result.tokens[3].position, 3u);
    EXPECT_EQ(result.tokens[2].term, "and");
}
TEST(TextProcessor, AllStopWordsStillHaveACompleteStream) {
    const auto result = findex::TextProcessor{}.process("the AND a");
    EXPECT_EQ(result.tokens.size(), 3u); EXPECT_TRUE(result.searchableTokenIndices.empty());
}
TEST(TextProcessor, StopWordFilteringCanBeDisabled) {
    findex::TextProcessingOptions options; options.removeStopWords = false;
    const auto result = findex::TextProcessor{options}.process("the and a");
    EXPECT_EQ(result.searchableTokenIndices, (std::vector<std::size_t>{0, 1, 2}));
}
TEST(TextProcessor, CustomStopWordsAreNormalized) {
    findex::TextProcessingOptions options; options.stopWords = {"JAVA", "DON\xE2\x80\x99T"};
    const auto result = findex::TextProcessor{options}.process("Java don't THE threads");
    EXPECT_EQ(terms(result, true), (std::vector<std::string>{"the", "threads"}));
}
TEST(TextProcessor, EmptyCustomStopListKeepsEverything) {
    findex::TextProcessingOptions options; options.stopWords.clear();
    EXPECT_EQ(terms(findex::TextProcessor{options}.process("The and"), true), (std::vector<std::string>{"the", "and"}));
}
TEST(TextProcessor, InvalidCustomStopEntriesAreRejected) {
    for (const auto& entry : {"", "two words", " word", "word!", "\xFF"}) {
        findex::TextProcessingOptions options; options.stopWords = {entry};
        EXPECT_THROW((findex::TextProcessor{options}), std::invalid_argument);
    }
}
TEST(TextProcessor, InternalApostrophesNormalizeButQuotesDoNotJoinWords) {
    const auto result = findex::TextProcessor{}.process(u8"'Don't' don\u2019t O'Reilly dogs' 'quoted'");
    EXPECT_EQ(terms(result), (std::vector<std::string>{"don't", "don't", "o'reilly", "dogs", "quoted"}));
}
TEST(TextProcessor, KeepsTechnicalNamesAndSplitsArithmetic) {
    const auto result = findex::TextProcessor{}.process("C++ C# F# SQL++ x+y foo++bar C+++ #tag");
    EXPECT_EQ(terms(result), (std::vector<std::string>{"c++", "c#", "f#", "sql++", "x", "y", "foo", "bar", "c", "tag"}));
}
TEST(TextProcessor, TracksOriginalByteSpans) {
    const std::string input = u8"  CAF\u00c9, Java\u2019s C++!";
    const auto result = findex::TextProcessor{}.process(input);
    ASSERT_EQ(result.tokens.size(), 3u);
    EXPECT_EQ(result.tokens[0].byteOffset, 2u); EXPECT_EQ(result.tokens[0].byteLength, 5u);
    EXPECT_EQ(input.substr(result.tokens[1].byteOffset, result.tokens[1].byteLength), u8"Java\u2019s");
    EXPECT_EQ(result.tokens[1].term, "java's");
    EXPECT_EQ(input.substr(result.tokens[2].byteOffset, result.tokens[2].byteLength), "C++");
}
TEST(TextProcessor, UnicodeLettersNumbersAndCombiningMarksAreRetained) {
    const auto result = findex::TextProcessor{}.process(u8"CAF\u00c9 \u0391\u0392\u0393 \u041c\u0418\u0420 \u0c24\u0c46\u0c32\u0c41\u0c17\u0c41 \u4e2d\u6587 e\u0301 \u0661\u0662");
    EXPECT_EQ(terms(result), (std::vector<std::string>{u8"caf\u00e9", u8"\u03b1\u03b2\u03b3", u8"\u043c\u0438\u0440", u8"\u0c24\u0c46\u0c32\u0c41\u0c17\u0c41", u8"\u4e2d\u6587", u8"e\u0301", u8"\u0661\u0662"}));
}
TEST(TextProcessor, UnicodeSpacesPunctuationAndEmojiSeparateWords) {
    const auto result = findex::TextProcessor{}.process(u8"one\u00a0two\u2014three\u3002four\U0001f600five");
    EXPECT_EQ(terms(result), (std::vector<std::string>{"one", "two", "three", "four", "five"}));
}
TEST(TextProcessor, LowercaseExpansionPreservesOriginalOffsets) {
    const auto result = findex::TextProcessor{}.process(u8"\u0130 X");
    ASSERT_EQ(result.tokens.size(), 2u);
    EXPECT_EQ(result.tokens[0].term, u8"i\u0307");
    EXPECT_EQ(result.tokens[0].byteLength, 2u); EXPECT_EQ(result.tokens[1].byteOffset, 3u);
}
TEST(TextProcessor, DoesNotClaimStemmingAccentFoldingOrCanonicalNormalization) {
    const auto result = findex::TextProcessor{}.process(u8"run running caf\u00e9 cafe\u0301 Stra\u00dfe STRASSE");
    EXPECT_EQ(terms(result), (std::vector<std::string>{"run", "running", u8"caf\u00e9", u8"cafe\u0301", u8"stra\u00dfe", "strasse"}));
}
TEST(TextProcessor, MalformedUtf8FailsRatherThanSilentlyDroppingBytes) {
    for (const auto& input : {"\x80", "\xC0\xAF", "\xE2\x82", "\xED\xA0\x80", "\xF4\x90\x80\x80", "x\xFF", "\xE2X"})
        EXPECT_THROW(findex::TextProcessor{}.process(input), std::invalid_argument);
}
TEST(TextProcessor, BomAndEmbeddedNulAreSeparators) {
    EXPECT_EQ(terms(findex::TextProcessor{}.process(std::string("\xEF\xBB\xBF" "one\0two", 10))), (std::vector<std::string>{"one", "two"}));
}
TEST(TextProcessor, PreservesNegationAndRepeatedTerms) {
    EXPECT_EQ(terms(findex::TextProcessor{}.process("not no never Java JAVA"), true), (std::vector<std::string>{"not", "no", "never", "java", "java"}));
}
TEST(TextProcessor, ProcessorHasNoStateBetweenDocuments) {
    const findex::TextProcessor processor;
    processor.process("many previous terms");
    const auto result = processor.process("Next");
    ASSERT_EQ(result.tokens.size(), 1u); EXPECT_EQ(result.tokens[0].position, 0u);
}
TEST(TextProcessor, LongTokensAndManyTokensAreNotTruncated) {
    const std::string longWord(100000, 'A');
    const auto result = findex::TextProcessor{}.process(longWord);
    ASSERT_EQ(result.tokens.size(), 1u); EXPECT_EQ(result.tokens[0].term, std::string(100000, 'a'));
    std::string input;
    for (int i = 0; i < 10000; ++i) input += "word ";
    const auto many = findex::TextProcessor{}.process(input);
    ASSERT_EQ(many.tokens.size(), 10000u); EXPECT_EQ(many.tokens.back().position, 9999u);
}
TEST(TextProcessor, EverySampleFormatFeedsTheSameProcessor) {
    for (const auto& name : {"sample.txt", "sample.pdf", "sample.docx"}) {
        const auto extracted = findex::DocumentExtractor{}.extract(std::filesystem::u8path(FINDEX_FIXTURE_DIR) / name);
        ASSERT_TRUE(extracted) << name << ": " << extracted.error;
        const auto processed = findex::TextProcessor{}.process(extracted.document->text);
        const auto selected = terms(processed, true);
        EXPECT_NE(std::find(selected.begin(), selected.end(), "java"), selected.end()) << name;
        EXPECT_NE(std::find(selected.begin(), selected.end(), "multithreading"), selected.end()) << name;
        EXPECT_NE(std::find(selected.begin(), selected.end(), "c++"), selected.end()) << name;
    }
}
} // namespace
