# Findex

A local document content search engine being built incrementally in C++17.

## Current scope: Phase 1

The project contains a CMake build, a runnable console executable, module
folders, and a CTest startup smoke test. Document scanning, extraction, indexing,
search, ranking, and persistence are not implemented yet.

## Build and run

Prerequisites: CMake 3.20 or newer and a C++17 compiler (MSVC, GCC, or Clang).

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Run `build/Debug/findex.exe` with a Visual Studio generator on Windows.
With a single-configuration generator, run `build/findex.exe` on Windows
or `./build/findex` on Linux/macOS.

Expected output:

```text
Findex 0.1.0 - local document search engine
Phase 1: project initialization complete.
Document indexing and search are planned for later phases.
```

## Layout

- `include/core/`: shared document, search-result, and posting types.
- `include/` and `src/` module folders: extraction, processing, indexing,
  search, storage, and utilities.
- `src/main.cpp`: console entry point.
- `tests/`: future GoogleTest unit tests.
- `data/`: future sample documents.
- `docs/architecture.md`: module responsibilities and learning notes.

Empty folders contain `.gitkeep` files so Git preserves the structure.
Headers and implementations will be added when each module is implemented;
there are no placeholder APIs pretending to provide search functionality.

## Development phases

1. Project initialization (this phase).
2. Recursive file scanning and TXT, PDF, DOCX extraction.
3. Tokenization, normalization, and stop-word handling.
4. Positional inverted index.
5. Keyword, phrase, and Boolean queries.
6. Relevance ranking and snippets.
7. SQLite persistence and incremental updates.
8. Benchmarks, optimization, and final documentation.

GoogleTest will be introduced with testable module behavior in Phase 2.
The Phase 1 check runs the real executable via CTest, without downloading
unused dependencies. SQLite and extraction libraries will be added in their
respective phases. No performance claims have been measured yet.

Phase 2 requires approval before implementation.

## Windows GCC build (used on this machine)

CMake and WinLibs GCC were installed for the current user through WinGet.
Open a new terminal after installation so its PATH includes the tools.

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build
.\build\findex.exe
ctest --test-dir build --output-on-failure
```

## Verification status (2026-12-10)

- CMake 4.4.4 configured and generated the project successfully.
- GCC 16.2.0 compiled and linked the Debug executable successfully.
- Windows Application Control blocked `build/findex.exe` from launching.
- CTest discovered the startup test, but reported it as **Not Run** because
  the operating system prevented process creation. No runtime test passed.

Phase 1 runtime verification remains incomplete until the executable can run
in an environment whose application policy permits it. The startup output
shown above is expected output, not captured execution output.
