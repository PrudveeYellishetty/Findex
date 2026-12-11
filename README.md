# Findex

A local document content search engine being built incrementally in C++17.

Phase 2 source code is in place: recursive file discovery and TXT, PDF, and
DOCX text extraction. The Windows build succeeds, but runtime verification is
blocked by Windows Application Control. Search and indexing are not available.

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

Linux/macOS build and runtime paths have not been verified in this workspace.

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
GoogleTests. CTest also checks help output and extraction of the three samples.
Symlink tests skip if the OS denies link creation. The unreadable-directory
case is POSIX-only and skips when the user can bypass permissions.

The three files under `data/samples/` are small, locally authored fixtures.
Blank and password-protected PDF fixtures live under `tests/fixtures/`.
To regenerate fixtures, install Python packages `python-docx`, `reportlab`, and
`pypdf`, then run `python scripts/generate_fixtures.py`. Python is only needed
for fixture generation, not to build or run Findex.

## Verification status

- Windows configuration and compilation succeeded using CMake 4.4.4 and GCC 16.2.0.
- Both the application and GoogleTest executable linked successfully.
- Windows Application Control prevented these executables from starting.
- CTest discovered three test entries, but all were **Not Run**; no C++ runtime
  tests are claimed as passing.

Run the commands above once execution is permitted by the machine's application
policy. Phase 2 is not marked verified until those tests pass. Codex tool
approvals and Windows Application Control are separate permissions systems.

## Project structure and learning notes

See [architecture](docs/architecture.md) for responsibilities, C++ concepts,
complexity, and the rationale for the extraction dependencies.

- `include/core/Document.h`: common document, metadata, and issue values.
- `include/utils/` and `src/utils/`: scanner and process runner.
- `include/extraction/` and `src/extraction/`: format dispatch and extraction.
- `src/main.cpp`: command-line argument handling and batch presentation.
- `tests/`: GoogleTest coverage and error-case fixtures.
- `data/samples/`: TXT, PDF, and DOCX examples.
- `cmake/Config.h.in`: configured Poppler executable path.

## Roadmap

1. Project initialization.
2. File scanning and document extraction (source/build done; runtime verification blocked).
3. Text processing and normalization.
4. Positional inverted indexing.
5. Keyword, phrase, and Boolean search.
6. Ranking and snippets.
7. SQLite persistence and updates.
8. Benchmarks, optimization, and final documentation.

Phase 3 has not started. No search or performance claims are made yet.

Fixture review: both pages of the sample PDF were rendered and visually
inspected, and standalone Poppler extraction recovered their text. This checks
the fixture and external utility, not the blocked C++ extraction code. The
DOCX fixture was generated with python-docx; its visual rendering remains
unverified because the document renderer could not find LibreOffice.
