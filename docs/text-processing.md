# Phase 3: text preprocessing

## Purpose and API

Extractors return readable text. A search index needs consistent terms: `Java`,
`JAVA`, and `java` should map to the same key. `TextProcessor` supplies those
terms without building an index or interpreting query operators.

```cpp
#include "processing/TextProcessor.h"

findex::TextProcessor processor;
auto result = processor.process("The JAVA and C++ threads.");
// result.tokens: the, java, and, c++, threads
// result.searchableTokenIndices: 1, 3, 4
```

`Token` stores `term`, `position`, `byteOffset`, and `byteLength`. The span always
refers to the ORIGINAL UTF-8 string, even when lowercase conversion or apostrophe
normalization changes the term's byte length. This will support snippets later.
The result owns its strings; it does not retain references to the input view.

`ProcessedText::tokens` includes stop words. The index selection skips them by
default. For `Java and threads`, the searchable terms have positions 0 and 2,
not 0 and 1. Keeping the full stream also lets a later phrase matcher distinguish
`Java and threads` from `Java or threads`; preserving gaps alone would not.

## Tokenization and normalization rules

1. Decode and validate UTF-8. Invalid, overlong, surrogate, truncated, and
   out-of-range sequences throw `std::invalid_argument` with a byte offset.
2. A word starts with a Unicode letter or number. Subsequent letters, numbers,
   and combining marks stay in that token. Isolated combining marks are ignored.
3. Whitespace, punctuation, underscores, hyphens, and emoji separate words;
   removing punctuation does not concatenate neighboring words.
4. Internal ASCII apostrophes and U+2019 normalize to ASCII apostrophes:
   `Don't` and `don’t` both become `don't`. Outer quotation marks are separators.
5. Terminal `++` and `#` suffixes are retained (`C++`, `C#`, `F#`, `SQL++`).
   An internal arithmetic expression such as `x+y` splits into `x` and `y`.
6. Apply locale-independent, per-code-point Unicode lowercase mappings.
7. Select tokens not present in the configured stop-word set.

The default set is a small English list declared in `TextProcessingOptions`.
Negation words `not`, `no`, and `never` are deliberately retained. Stop words are
not universal; a future product setting can choose an appropriate language list.
Single-letter tokens and numbers are retained unless explicitly listed as stops.

```cpp
findex::TextProcessingOptions options;
options.removeStopWords = false; // Select all terms, keeping the same positions.
findex::TextProcessor keepAll(options);

options.removeStopWords = true;
options.stopWords = {"THE", "and"}; // Custom entries are normalized at construction.
findex::TextProcessor custom(options);
```

An empty custom set excludes nothing. Each stop-word entry must be exactly one
token, without surrounding punctuation or spaces; malformed entries are rejected.
The processor has no mutable per-document state and can be reused for documents
and query terms. A future query parser must interpret Boolean syntax BEFORE
preprocessing terms, because words such as `and` and `or` are stop words.

## Unicode policy and deliberate boundaries

`UnicodeData.h` is generated character data, not a third-party tokenizer. The
UTF-8 decoder, category lookup, boundary rules, and filtering are our C++ code.
The table covers Unicode 15.0.0 letters, numbers, marks, and lowercase mappings.
`scripts/generate_unicode_tables.py` regenerates it with Python whose
`unicodedata.unidata_version` is 15.0.0. The checked-in table means ordinary
builds and application execution do not require Python or network access for
Unicode data.

Accents are retained. This phase does not implement NFC/NFKC normalization,
accent stripping, full case folding, locale-specific casing, or dictionary-based
word segmentation. Precomposed `é` and decomposed `e` plus U+0301 therefore remain
distinct. `ß` and `ss` remain distinct. Greek sigma is lowercased per code point,
without contextual or case-fold equivalence. Contiguous Chinese letters form a
single token; this is not a Chinese linguistic segmenter. Unsupported/newer
Unicode characters outside the pinned tables act as delimiters.

Stemming is intentionally deferred. Lowercase and apostrophe normalization meet
this phase's basic word-normalization requirement while preserving technical
identifiers and avoiding ad hoc suffix rules. `run` and `running` remain separate
terms. Any future stemming policy must be shared by indexing and query handling.

## Implementation concepts and cost

- `std::string_view` avoids copying the input while it is read; returned tokens
  own their normalized `std::string` values.
- `std::vector` stores token order and indices. Filtered indices avoid a second
  copy of each normalized term.
- `std::unordered_set` provides average constant-time stop-word membership checks
  after hashing the term.
- Sorted `constexpr` character tables are searched with `std::lower_bound`.
- The processor's `const` API has no per-call state outside local variables.

For B input bytes and fixed Unicode tables of R ranges/mappings, traversal and
normalization cost O(B log R); filtering hashes O(B) normalized bytes on average.
Memory is O(B + T) for normalized strings and T token records/indices, with
per-token allocation overhead. Tokens are not silently truncated. There are no
performance claims or measurements yet.

## Validation

GoogleTests cover empty input, punctuation, lowercase, English stop words,
custom/disabled filtering, exact positions/spans, apostrophes, programming terms,
Latin/Greek/Cyrillic/Telugu/Chinese text, combining marks, Unicode separators,
lowercase expansion, malformed UTF-8, repeated/large inputs, and independent calls.
Integration tests feed actual TXT/PDF/DOCX extraction into the processor. The CLI
test checks the expected positional output and continuation after a corrupt file.
The Windows/Linux CI workflow runs these tests alongside the Phase 2 suite.
