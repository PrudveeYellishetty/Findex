# Findex architecture

## Current data flow

`main -> FileScanner -> DocumentInfo[] -> DocumentExtractor -> Document -> TextProcessor`

`FileScanner::scan` walks a directory tree and returns both supported files and
per-path issues. A vector acts as a stack of directories still to visit. This
avoids deep C++ recursion and allows inaccessible subdirectories to be reported
while other directories continue. It skips symlinks to avoid link cycles and
sorts results by path for predictable output.

`FileScanner::inspect` collects an absolute path, filename, lower-case extension,
byte size, and last-modified time. The extractor inspects the file again because
files can change between discovery and extraction; Phase 2 is not an atomic
filesystem snapshot.

`DocumentExtractor::extract` dispatches by extension and returns an
`ExtractionResult`. On success, its `std::optional<Document>` contains metadata
and UTF-8 text. On failure, the optional is empty and `error` describes why.
Empty readable documents succeed with a warning. The command-line loop handles
each result independently, so one corrupt file does not abort the batch.

## Extraction decisions

TXT uses `std::ifstream` in binary mode. Bounded reads detect I/O errors and
avoid unbounded allocations. UTF-8 is validated. A UTF-8 BOM is removed, and
BOM-marked UTF-16 is decoded with explicit surrogate-pair checks. Whitespace
and punctuation are preserved for the later text-processing phase.

DOCX is a ZIP package. miniz decompresses only `word/document.xml` in memory,
so archive paths are never written to the filesystem. pugixml builds a DOM;
traversal recognizes WordprocessingML namespaces, even with different prefixes.
It gathers text from the body and inserts paragraph, line, and cell separators.
DTD declarations are rejected and XML/text size and traversal-depth limits are
checked. Main-body extraction intentionally omits headers, footers, notes, and
embedded documents. No regex-based XML parsing is used.

PDF uses Poppler's `pdftotext` utility. Linking Poppler C++ directly would avoid
process startup overhead but adds compiler/ABI and dependency setup complexity
on Windows. A direct utility invocation provides a practical Phase 2 boundary:
Windows uses `CreateProcessW` with quoted arguments; POSIX uses `fork/execv`.
Neither path invokes a command shell. The helper enforces a deadline, checks
output size, and reports unsuccessful exits. Its output lives in a unique
RAII-owned temporary directory. This has per-document process overhead and
requires the external Poppler installation at runtime.

Sources: [Poppler command documentation](https://manpages.debian.org/bookworm/poppler-utils/pdftotext.1.en.html),
[Poppler Windows packaging](https://github.com/oschwartz10612/poppler-windows),
[miniz](https://github.com/richgel999/miniz), and
[pugixml manual](https://pugixml.org/docs/manual.html).

## Important C++ concepts

- Value types (`DocumentInfo`, `Document`, `FileIssue`) own their data. No manual
  shared ownership or long-lived raw pointers are needed.
- `std::filesystem::path` represents native paths; the Windows entry point uses
  wide arguments and converts displayed text to UTF-8.
- `std::vector` stores scan results, pending directories, and error lists.
- RAII closes file streams, releases ZIP reader state and Windows process handles,
  and cleans up temporary files when scope ends, including exception paths.
- Exceptions from file/parsing operations are caught at the extraction boundary
  and converted to a result. Scanner errors use `std::error_code` where possible.
- `const` methods communicate that scanning and extraction do not change the
  configured scanner/extractor state.
- CMake builds a reusable `findex_core` library used by both the CLI and tests.
  Exact C++17 mode avoids compiler-default differences such as C++20 `char8_t`.

## Complexity

Scanning visits filesystem entries once, then sorts F supported files:
O(E + F log F) time, excluding filesystem latency. Stored metadata and pending
directories consume O(F + D) memory. TXT decoding is O(B) in file bytes.
DOCX reads the archive and XML into memory and visits the XML tree; limits bound
input/XML sizes. Namespace lookup adds work proportional to nesting depth,
which is capped at 256. PDF time and memory depend on Poppler and document
complexity. These are algorithmic descriptions, not measured benchmarks.

## Text processing (Phase 3)

`TextProcessor::process` converts UTF-8 text into `ProcessedText`. Each `Token`
owns a normalized term and records an ordinal plus its original UTF-8 byte span.
The result retains every token; `searchableTokenIndices` selects non-stop words
without copying token strings or renumbering positions. The future index can
use this selection for keyword retrieval and the complete stream for phrases.

Tokenization, UTF-8 validation, lowercase lookup, punctuation handling, and
stop-word filtering are implemented in C++. Checked-in Unicode 15.0.0 tables
provide character categories and lowercase mappings, without runtime Python
or an external text-processing library. See [text-processing.md](text-processing.md)
for the rules, limitations, complexity, and worked examples.

## Later modules

| Module | Planned responsibility |
| --- | --- |
| indexing | Document registration and term/document/position mapping |
| search | Query parsing, candidate retrieval, and ranking |
| storage | SQLite persistence and index restoration |

These folders remain placeholders. Phase 2 does not build an index or answer
search queries. Phase 2 builds and runtime tests pass in Windows and Linux CI;
the README links the verification run and documents the remaining local Windows
Application Control restriction.
