# Findex architecture

## Intended data flow

Directory -> FileScanner -> DocumentExtractor -> TextProcessor -> InvertedIndex

Query -> QueryParser -> SearchEngine -> Ranker -> displayed SearchResult

IndexManager will coordinate indexing; DatabaseManager will persist and restore
metadata and index data through SQLite. Extraction and database libraries will
support the application; the search algorithms will be implemented in C++.

## Responsibilities

| Module | Responsibility |
| --- | --- |
| core | Shared value types such as Document, SearchResult, and IndexEntry |
| utils | File discovery and filesystem metadata |
| extraction | Read TXT, PDF, and DOCX into a common document representation |
| processing | Convert extracted text into normalized tokens |
| indexing | Register documents and map terms to documents and word positions |
| search | Parse queries, retrieve candidates, and rank results |
| storage | Save and restore data using SQLite |

Public interfaces belong in `include/`; implementations belong in `src/`.
The entry point stays small and will delegate behavior to modules as they arrive.
These are planned boundaries, not implemented features in Phase 1.

## Phase 1 learning notes

`main()` is the executable's entry point. It writes a startup message through
`std::cout` and returns zero to report successful execution to the operating
system. No dynamic allocation or shared state is necessary in this phase.

CMake generates build files; the compiler translates C++ into object code and
the linker produces the executable. `add_executable` declares the target and
its source files. `target_compile_features` requires C++17 for that target;
`CXX_EXTENSIONS OFF` avoids reliance on compiler-specific language extensions.
Compiler warnings help catch mistakes while keeping the build portable.

CTest launches the executable and checks its startup banner and exit status.
This is a smoke test of build integration, not a unit test of search behavior.
GoogleTest will test individual modules as they are implemented.

The project uses value ownership and standard containers by default. RAII and
smart pointers will be introduced where actual resource ownership needs them,
not added to an initialization executable without a reason.
