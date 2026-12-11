# Findex

A local document content search engine being built incrementally in C++17.

Findex discovers and extracts TXT, PDF, and DOCX documents. Phase 3 adds
tokenization, Unicode lowercase normalization, and configurable stop-word
filtering. Search and indexing are not available yet.

## Build on Windows

Prerequisites: CMake 3.20+, Git, a C++17 compiler, and Poppler's `pdftotext`.
This machine uses WinLibs GCC and the Poppler Windows package:

```powershell
winget install --id Kitware.CMake --exact
winget install --id BrechtSanders.WinLibs.POSIX.UCRT --exact
winget install --id oschwartz10612.Poppler --exact
```

Open a new terminal after installation so PATH includes the installed tools.

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
ctest --test-dir build --output-on-failure
.\build\findex.exe scan .\data\samples
.\build\findex.exe extract .\data\samples
.\build\findex.exe process .\data\samples
```

For Visual Studio, use a separate build directory with its generator and add
`--config Debug` to the build command and `-C Debug` to CTest. The executable
will be under `build-vs/Debug/`.

## Build on Linux/macOS

Install a C++17 compiler, Git, CMake, and Poppler utilities through your package
manager (`poppler-utils` on Debian/Ubuntu or `poppler` with Homebrew).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
ctest --test-dir build --output-on-failure
./build/findex extract ./data/samples
```

Linux and Windows builds and runtime behavior are verified in CI. macOS has
not been tested.

CMake downloads pinned source revisions of miniz 3.1.0, pugixml 1.15, and
GoogleTest 1.17.0 on the first configuration. Subsequent builds reuse them in
`build/_deps`. Use `-DBUILD_TESTING=OFF` to omit GoogleTest and tests.
If Poppler is outside PATH, configure with
`-DFINDEX_PDFTOTEXT="C:/path/to/pdftotext.exe"` (or its Unix absolute path).
The selected path is embedded in the build; reconfigure if Poppler moves.
Keep its accompanying libraries and data installed.

## Commands

- `findex --help`: show usage.
- `findex scan <directory>`: recursively list supported regular files with
  absolute paths, normalized extensions, and sizes.
- `findex extract <directory>`: print extracted text and warnings for each
  discovered file, continuing after individual extraction failures.
- `findex process <directory>`: extract text, print token counts, and list
  searchable normalized terms with their original zero-based word positions.

For text `The JAVA and C++ threads.`, processing produces five total tokens and
three searchable tokens: `1: java`, `3: c++`, `4: threads`. The gaps preserve
the positions of removed stop words. The library also retains the full token
stream so future phrase search can check stop words rather than losing them.
See [Phase 3 design and examples](docs/text-processing.md) for exact rules.

Quote directory names containing spaces. Exit status is 0 for success,
1 for scan/extraction errors, and 2 for invalid arguments. An empty directory
is valid. A bad root directory is an error. Symbolic links are skipped.
Metadata also contains each file's modification time for future indexing.

## Supported content and limits

| Format | Extraction approach | Boundaries |
| --- | --- | --- |
| TXT | Standard C++ streams; UTF-8 validation and BOM-based UTF-16 decoding | UTF-8, UTF-8 BOM, UTF-16 LE/BE BOM; legacy encodings are rejected |
| PDF | Poppler `pdftotext`, launched directly without a shell | Text-based PDFs; no OCR or password entry; layout/reading order depend on Poppler |
| DOCX | miniz reads `word/document.xml`; pugixml parses its XML | Main document body, paragraphs, runs, tabs, breaks, and tables; not headers, footers, notes, drawings, or embedded files |

DOCX extraction handles transitional and strict WordprocessingML namespaces,
XML entities, and whitespace-only text runs. Tracked deletions and field
instructions are excluded. Table cells are separated by tabs, and paragraphs
by newlines; this is plain text extraction, not visual layout reconstruction.

Default limits: 64 MiB input per file, 32 MiB extracted text or uncompressed
DOCX document XML, and 30 seconds per PDF process. XML traversal is limited to
256 levels. These are configurable through `ExtractionOptions`. The PDF output
file is checked while the process runs and again while reading it; it is not a
hard operating-system memory or disk quota. Temporary PDF output is removed
through RAII. No source documents are modified.

An empty document returns a warning. An image-only PDF requires OCR, which is
outside Phase 2. Corrupt, unreadable, unsupported, or oversized files return
errors through `ExtractionResult` instead of terminating the batch.

## Tests and fixtures

`tests/test_phase2.cpp` contains scanner, encoding, DOCX, PDF, and error-path
GoogleTests. CTest also checks help output, extraction of the three samples,
invalid command/root exit codes, and continuation after a corrupt document.
Process tests check real child-process timeouts and successful/failed exit codes.
`tests/test_text_processor.cpp` tests tokenization, original positions and byte
spans, lowercase mappings, stop-word options, malformed UTF-8, and the complete
extraction-to-processing path for all three formats. A separate CLI check tests
processing output and continuation after a bad file.
Symlink tests skip if the OS denies link creation. The unreadable-directory
case is POSIX-only and skips when the user can bypass permissions.

The three files under `data/samples/` are small, locally authored fixtures.
Blank and password-protected PDF fixtures live under `tests/fixtures/`.
To regenerate fixtures, install Python packages `python-docx`, `reportlab`, and
`pypdf`, then run `python scripts/generate_fixtures.py`. Python is only needed
for fixture generation, not to build or run Findex.

## Verification status

The [Phase 2 CI run](https://github.com/PrudveeYellishetty/Findex/actions/runs/48848730489)
passed on Ubuntu 24.04 and Windows Server 2022 for implementation commit
`4d6d66e`. Both jobs built the application and tests, then passed all four CTest
entries: GoogleTests, CLI help, sample extraction, and CLI error handling.
The workflow runs automatically on pushes and pull requests.

Phase 3 compiles locally; its new tests are awaiting CI verification.

The local Windows GCC build also succeeds. This development machine's Windows
Application Control still blocks launching its generated executables. That is
a local execution restriction, not a passing local test result; the runtime
verification above comes from CI. Codex tool approvals do not override Windows
Application Control.

## Project structure and learning notes

See [architecture](docs/architecture.md) for responsibilities, C++ concepts,
complexity, and the rationale for the extraction dependencies.

- `include/core/Document.h`: common document, metadata, and issue values.
- `include/utils/` and `src/utils/`: scanner and process runner.
- `include/extraction/` and `src/extraction/`: format dispatch and extraction.
- `include/processing/TextProcessor.h`: token/result types and processor options.
- `src/processing/`: tokenizer and checked-in Unicode character data.
- `src/main.cpp`: command-line argument handling and batch presentation.
- `tests/`: GoogleTest coverage and error-case fixtures.
- `data/samples/`: TXT, PDF, and DOCX examples.
- `cmake/Config.h.in`: configured Poppler executable path.

## Roadmap

1. Project initialization.
2. File scanning and document extraction (complete and verified in CI).
3. Text processing and normalization (implemented; verification in progress).
4. Positional inverted indexing.
5. Keyword, phrase, and Boolean search.
6. Ranking and snippets.
7. SQLite persistence and updates.
8. Benchmarks, optimization, and final documentation.

Phase 4 has not started. No search or performance claims are made yet.

Fixture review: both PDF pages were rendered and inspected. The single-page
DOCX sample was visually inspected in Microsoft Word at 100% zoom, including
its Unicode text, line break, and table. CI also exercises the real C++
extractors against both samples. Git marks PDF and DOCX fixtures as binary to
preserve their bytes across operating systems.
