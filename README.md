# Omar Book Cipher

A small native Windows desktop application for solving 4-digit book ciphers.

You enter encrypted 4-digit codes (one per line). Three editable substitution
tables are applied, and the resulting code `ABCD` points at a cell in a 20-page
book (10 x 10 cells per page). Every cell can hold a letter, a word and a number
at the same time, plus an optional sequence-start marker. The contents of the
book are entered in the app and stored in a single SQLite file. Decoding
produces a line-by-line lookup trace and the assembled final message.

The GUI is written with the plain Win32 API (GDI + common controls), so the
built executable has no external runtime or toolkit dependencies. SQLite is
included as the amalgamation in `third_party/`.

## Screens / workflow

1. **Decode** tab
   - Paste encrypted codes, one 4-digit code per line, into the left box.
   - Click **Decode** to see the trace and decoded result on the right.
   - **Insert Demo Codes** fills the input with encrypted codes for the demo
     message and decodes them. Use **File > Load Demo Book Data** first if the
     book is still empty.
   - **Clear** empties the input and output boxes.
2. **Book Editor** tab
   - Pick a page (01-20).
   - Click any cell in the 10 x 10 grid to edit it in the inspector on the
     right.
   - Each cell stores up to three independent values at the same time:
     - **Letter**: exactly one letter.
     - **Word**: one word or phrase (spaces allowed, up to 64 characters).
     - **Number**: up to 5 digits.
   - **Sequence marker** is `None`, `Number seq starts`, or `Letter seq starts`.
     A marker cell can also hold any of the three values.
   - Every change is saved to the SQLite database immediately (the status bar
     confirms "Cell saved"). Empty cells are removed from the database.
   - The grid shows `L:`, `W:`, `N:` and marker labels for every value present
     in a cell.
3. **Substitution Tables** tab
   - **Row table**: input digit A (0-9) -> row 0-9.
   - **Column table**: input digit B (0-9) -> column 0-9.
   - **Direct page table**: two-digit code CD (00-99) -> page 1-20; leave a
     cell blank if that code is not mapped to any page.
   - A preview shows how `1234` resolves with the current tables.
   - **Save tables** persists the three tables; **Reset all to identity**
     restores the defaults and saves them.

## File menu

- **Open Database... (Ctrl+O)**: open another SQLite `*.db` file. Missing
  tables are created automatically, and older single-value databases are
  migrated.
- **Load Demo Book Data**: replaces all cells with a deterministic demo book
  that fills all 2000 cells. Page 01 contains a path that decodes to
  `THE SECRET HELLO IS 2026` using 14 codes. Substitution settings are
  preserved.
- **Exit**.

## Decoding rules

- Input is a set of 4-digit codes separated by newlines. Whitespace around a
  code is ignored; blank lines are skipped. Anything that is not exactly four
  digits is reported as an error and closes any open sequence.
- A raw code `ABCD` is decoded as:
  - `A` -> row via the row table (0-9)
  - `B` -> column via the column table (0-9)
  - `CD` -> page 1-20 via the direct page table, or unmapped
- Cell semantics:
  - Each cell can store all three values at once: `letter` (one letter),
    `word` (one word/phrase, spaces allowed), and `number` (up to 5 digits).
  - **No sequence open**: the cell's **word** is picked by default. If the cell
    has no word, a warning is emitted for that line.
  - **Number seq starts**: opens a number sequence (closing any previous
    sequence). If the marker cell also has a number, that number is appended.
  - **Letter seq starts**: opens a letter sequence (closing any previous
    sequence). If the marker cell also has a letter, that letter is appended.
  - **Number sequence open**: the cell's **number** is picked and appended.
  - **Letter sequence open**: the cell's **letter** is picked and appended.
  - If the picked value (number or letter) is missing in a cell while its
    sequence is open, the sequence closes there; the cell is then tried as the
    default word pickup (so its word is emitted if present, otherwise a warning
    is emitted).
  - **Empty** cell, invalid code, or unmapped page code: reported as an error
    and closes any open sequence.
- A marker that is not followed by any matching values closes with an empty
  sequence and produces a warning.
- The final message is all emitted tokens joined with single spaces. The
  Tokens list labels each token as `[word]`, `[char seq]` or `[number seq]`.

## SQLite database

By default the app opens `book.db` next to the executable. If that file cannot
be created (for example, the app is installed under `Program Files`), it falls
back to `%LOCALAPPDATA%\OmarBookCipher\book.db`. Use `--db <path>` to select a
specific file. Use **File > Open Database...** to switch files in the GUI.

Schema:

```sql
CREATE TABLE cells (
  page      INTEGER NOT NULL,   -- 0..19 (internal page index)
  row_index INTEGER NOT NULL,   -- 0..9
  col_index INTEGER NOT NULL,   -- 0..9
  letter    TEXT NOT NULL DEFAULT '',     -- 0..1 character
  word      TEXT NOT NULL DEFAULT '',     -- one word/phrase, up to 64 chars
  number    TEXT NOT NULL DEFAULT '',     -- digits, up to 5 digits
  marker    TEXT NOT NULL DEFAULT 'none', -- 'none','start_number','start_char'
  kind      TEXT NOT NULL,      -- legacy/derived kind
  value     TEXT NOT NULL DEFAULT '',     -- legacy/derived value
  PRIMARY KEY (page, row_index, col_index)
);
CREATE TABLE settings (
  key   TEXT PRIMARY KEY,       -- 'row_map', 'col_map', 'page_map'
  value TEXT NOT NULL           -- row/col: 10 digits; page_map: 100 comma-separated values
);
```

Only non-empty cells are stored. The `kind`/`value` columns are retained for
compatibility: older databases that only have those columns are upgraded in
place on open, with their values copied into `letter`/`word`/`number`/`marker`.
Older `digit_map`/`page_base` settings are also migrated into the three
substitution tables. The database is a plain single SQLite file that can be
copied, backed up, inspected with any SQLite tool, or opened from another
machine.

## Building on Windows

The project needs only a C++17 compiler, a C compiler, a Windows resource
compiler, and the Windows SDK / MinGW headers. Three build options are
included.

### Option A: MinGW-w64 (batch script)

Install MinGW-w64 (for example MSYS2 `mingw-w64-x86_64-gcc` or w64devkit) and
make sure `g++`, `gcc` and `windres` are on `PATH`. Then from a normal command
prompt in the project folder:

```bat
build.bat
```

This compiles SQLite, the manifest/icon resource, all application sources,
links `build\win\OmarBookCipher.exe` (GUI subsystem, static GCC/C++ runtime),
then builds and runs `build\win\omarbook_tests.exe`.

### Option B: Visual Studio / MSVC (batch script)

Open an **x64 Native Tools Command Prompt for VS 2019/2022** in the project
folder and run:

```bat
build_msvc.bat
```

Requires the "Desktop development with C++" workload. This produces
`build\msvc\OmarBookCipher.exe` with the static MSVC runtime (`/MT`), then
builds and runs `build\msvc\omarbook_tests.exe`.

### Option C: CMake (any generator)

Requires CMake 3.16 or newer and either Visual Studio or MinGW-w64:

```bat
cmake -S . -B build\cmake -A x64
cmake --build build\cmake --config Release
```

For MinGW with Ninja or Makefiles use `-G "MinGW Makefiles"` or
`-G "MSYS Makefiles"` instead of `-A x64` (generator options depend on the
installed CMake). On Windows this builds `OmarBookCipher.exe` (WIN32 GUI) and
`omarbook_tests.exe` into the build directory. On Linux/macOS CMake only builds
the portable `omarbook_tests` test executable.

### Command line options

```text
OmarBookCipher.exe [--db <path>] [--decode <input.txt> <output.txt>]
```

`--db` picks the SQLite file. `--decode` runs headless: reads codes from
`input.txt`, decodes them with that database, writes the lookup trace and
decoded result to `output.txt`, and exits (exit code 0 on success). This is
handy for scripted checks. Example, after using **Load Demo Book Data** and
saving the database:

```bat
OmarBookCipher.exe --db book.db --decode codes.txt result.txt
```

## Tests

`tests/test_main.cpp` checks digit maps, the direct page map, text splitting,
the multi-value cell model and limits, decoding rules (sequences, word
fallback, warnings, errors, substitution tables, pages 1-20), demo data,
SQLite persistence, and legacy database migration. A successful run prints
`2592 checks, 0 failures`.

On Linux (or from a MinGW/MSYS shell) the portable tests can also be built
directly:

```sh
gcc -O2 -std=c11 -c third_party/sqlite3.c -o build/sqlite3.o
g++ -std=c++17 -O2 -Wall -Wextra -Isrc -Ithird_party \
  tests/test_main.cpp src/core.cpp src/database.cpp build/sqlite3.o \
  -lpthread -ldl -o build/test_main
./build/test_main
```

## Source layout

| Path | Purpose |
| --- | --- |
| `src/core.h`, `src/core.cpp` | Portable cipher logic, decoding, text formatting, demo book |
| `src/database.h`, `src/database.cpp` | SQLite persistence (cells + settings) |
| `src/platform.h`, `src/platform.cpp` | Win32 file/path helpers and headless `--decode` |
| `src/ui.h`, `src/ui_common.cpp` | GUI state, control IDs, shared UI helpers |
| `src/ui_decode.cpp` | Decode page |
| `src/ui_editor.cpp` | Book Editor page (custom drawn 10 x 10 grid + inspector) |
| `src/ui_key.cpp` | Substitution Tables page |
| `src/main.cpp` | Main window, menus, tabs, page switching, startup |
| `src/winpre.h` | Common Windows includes and macros |
| `src/app.manifest`, `src/app.ico`, `src/resource.rc` | Common Controls v6 + DPI manifest, icon |
| `tests/test_main.cpp` | Self-contained tests |
| `third_party/sqlite3.c`, `third_party/sqlite3.h` | SQLite 3.51.1 amalgamation |
| `build.bat`, `build_msvc.bat`, `CMakeLists.txt` | Windows build entry points |
| `build/win/OmarBookCipher.exe` | Prebuilt 64-bit Windows executable (MinGW-w64, static runtime) |

## Notes

- Page numbers are stored internally as indices 0..19 and displayed as 01-20.
- The editor accepts one character for Letter (including Arabic letters), up to
  64 characters (including spaces) for Word, and up to 5 digits for Number.
  Number accepts both ASCII digits and Arabic-Indic / Extended Arabic-Indic
  numerals. Characters that do not fit (for example letters typed into the
  Number box) are stripped as you type.
- Values are stored as UTF-8 in SQLite and converted to UTF-16 for the Win32
  controls; all UI source files are ASCII so MSVC compiles them without a
  source-charset switch. Arabic letters, words and numerals are preserved
  without splitting multi-byte UTF-8 characters. The built-in grid and text
  controls use GDI complex-script rendering and the system Arabic font
  fallback.
- Encrypted input codes are still ASCII digits 0-9 (`ABCD`). Arabic letters
  and Arabic-Indic / Extended Arabic-Indic numerals are supported inside book
  cells and in the decoded output.
- The layout scales with the system DPI; the manifest enables DPI awareness
  and requests Common Controls v6 for modern-looking tabs and status bar.
