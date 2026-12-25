// core.h - Platform-independent book cipher logic for Omar Book Cipher.
//
// Data model:
//   * A code is four digits ABCD (raw input digits).
//   * A = row digit, B = column digit, CD = two-digit page code.
//   * Three substitution tables are applied:
//       - row table:    digit A (0-9) -> row (0-9)
//       - column table: digit B (0-9) -> column (0-9)
//       - page table:   two-digit code CD (00-99) -> page number 1-20, or
//         "not mapped".
//   * The book has 20 pages, numbered 1-20, each page is a 10x10 grid of
//     cells with rows and columns numbered 0-9.
//   * Each cell can hold any combination of a letter (1 char), a word (one
//     word/phrase, spaces allowed) and a number (up to 5 digits), and can
//     optionally be marked as starting a number or letter sequence.
//
// Decoding rules:
//   * A StartNumber / StartChar marker opens a number / letter sequence and
//     closes any previously open sequence. A marker cell may also carry values.
//   * While a number sequence is open, the cell's number value is picked.
//   * While a letter sequence is open, the cell's letter value is picked.
//   * When no sequence is open, the cell's word value is picked by default.
//   * A missing picked value closes the open sequence; the cell is then tried
//     as the default word pickup.
//   * Empty cells, invalid codes and unmapped page codes are errors.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace omarbook {

constexpr int kPageCount = 20;
constexpr int kRows = 10;
constexpr int kCols = 10;
constexpr int kCellCount = kPageCount * kRows * kCols;

constexpr int kMaxLetterLength = 1;   // one Unicode letter
constexpr int kMaxWordLength = 64;    // one word or phrase (spaces allowed), 64 code points
constexpr int kMaxNumberLength = 5;   // up to 5 digits (ASCII or Arabic-Indic numerals)

// UTF-8 helpers that never split a multi-byte character.
size_t utf8LengthInCodepoints(const std::string& text);
std::string utf8Truncate(const std::string& text, size_t maxCodepoints);
// Returns true for ASCII digits 0-9, Arabic-Indic digits U+0660..U+0669 and
// Extended Arabic-Indic / Persian digits U+06F0..U+06F9.
bool isUnicodeDigit(uint32_t codepoint);

enum class Marker : int {
    None = 0,
    StartNumber = 1,
    StartChar = 2,
};

enum class CellKind {
    Empty,
    Word,
    Letter,
    Number,
    StartNumber,
    StartChar
};

struct Cell {
    // A cell can store all three values at the same time, plus a sequence marker.
    std::string letter;  // 0..1 character
    std::string word;    // 0..kMaxWordLength characters
    std::string number;  // 0..kMaxNumberLength digits
    Marker marker = Marker::None;

    // Convenience fields derived from the three values and the marker by
    // normalizeCell(); kept for compatibility with decode traces and legacy DBs.
    CellKind kind = CellKind::Empty;
    std::string value;

    bool isEmpty() const {
        return letter.empty() && word.empty() && number.empty() &&
               marker == Marker::None;
    }
};

// Recomputes the derived kind/value fields from letter, word, number and marker.
void normalizeCell(Cell& cell);

inline int cellIndex(int page, int row, int col) {
    return (page * kRows + row) * kCols + col;
}

inline bool validCoords(int page, int row, int col) {
    return page >= 0 && page < kPageCount && row >= 0 && row < kRows &&
           col >= 0 && col < kCols;
}

struct Book {
    std::array<Cell, kCellCount> cells{};

    Cell& at(int page, int row, int col) { return cells[cellIndex(page, row, col)]; }
    const Cell& at(int page, int row, int col) const {
        return cells[cellIndex(page, row, col)];
    }
};

// Stable identifiers used in the SQLite file.
const char* markerId(Marker marker);                // "none", "start_number", ...
Marker markerFromId(const std::string& id);         // unknown -> None
const char* markerDisplayName(Marker marker);       // "None", "Number seq starts", ...

// ---------------------------------------------------------------------------
// Substitution tables
// ---------------------------------------------------------------------------

// A 10-entry digit substitution table: to[rawDigit] = output digit.
struct DigitMap {
    std::array<int, 10> to{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}};

    static DigitMap identity();
    // Parses exactly 10 digits, e.g. "9876543210". Returns false on bad input.
    static bool fromString(const std::string& text, DigitMap& out, std::string* error = nullptr);
    std::string toString() const;  // 10 characters
    bool isPermutation() const;
    // Only meaningful if isPermutation() is true.
    bool inverse(DigitMap& out) const;
    bool operator==(const DigitMap& other) const { return to == other.to; }
    bool operator!=(const DigitMap& other) const { return !(*this == other); }
};

// Direct page substitution table: to[code] = page number 1..20, or -1 if the
// two-digit code (00..99) is not mapped to any page.
struct PageMap {
    static constexpr int kCodeCount = 100;
    std::array<int, kCodeCount> to{};

    PageMap();  // identity: code 01..20 -> page 1..20, others unmapped

    static PageMap identity();
    static PageMap empty();
    // Converts an old single-digit substitution map into a direct page map:
    // applies the digit map to both digits of CD and keeps pages 1..20.
    static PageMap fromLegacyDigitMap(const DigitMap& digitMap);

    static bool fromString(const std::string& text, PageMap& out,
                           std::string* error = nullptr);
    std::string toString() const;  // 100 comma-separated values (-1 or 1..20)
    bool isValid() const;
    bool operator==(const PageMap& other) const { return to == other.to; }
    bool operator!=(const PageMap& other) const { return !(*this == other); }
};

struct Settings {
    DigitMap rowMap;    // raw digit A -> row 0..9
    DigitMap colMap;    // raw digit B -> column 0..9
    PageMap pageMap;    // raw two-digit value CD -> page 1..20 / unmapped
};

// ---------------------------------------------------------------------------
// Decoding
// ---------------------------------------------------------------------------

enum class TraceStatus { Ok, Warning, Error };

struct TraceEntry {
    int line = 0;               // 1-based line number in the input text
    std::string raw;            // trimmed input line
    std::string decrypted;      // resolved coordinate code "ABCD" ("" if unmapped/invalid)
    bool hasLookup = false;     // resolved code points at a book cell
    int pageIndex = -1;         // 0..19
    int pageNumber = -1;        // 1..20
    int row = -1;               // 0..9
    int col = -1;               // 0..9
    CellKind kind;              // cell content kind
    std::string cellLetter;
    std::string cellWord;
    std::string cellNumber;
    Marker marker = Marker::None;
    TraceStatus status = TraceStatus::Ok;
    std::string note;           // human readable description of the outcome
};

enum class TokenType { NumberSeq, CharSeq, Word };

struct OutputToken {
    TokenType type = TokenType::Word;
    std::string text;
};

struct DecodeResult {
    std::vector<TraceEntry> trace;
    std::vector<OutputToken> tokens;
    std::vector<std::string> messages;  // warnings not tied to a single line
    std::string finalText;              // tokens joined with single spaces
    bool hasErrors = false;
};

// Splits into lines, accepting \r\n, \n and \r. Empty lines are preserved so
// that line numbers stay accurate; a trailing newline does not add an extra
// blank line.
std::vector<std::string> splitLinesKeepEmpty(const std::string& text);
std::string trimAscii(const std::string& text);

std::string formatLookupCode(int row, int col, int pageNumber);  // ABCD
int pageNumberForIndex(int pageIndex);                            // 0..19 -> 1..20
int pageIndexForNumber(int pageNumber);                           // 1..20 -> 0..19, else -1

DecodeResult decode(const std::string& input, const Book& book, const Settings& settings);

// Text renderings used by both the GUI and the headless CLI.
std::string formatTrace(const DecodeResult& result);
std::string formatResult(const DecodeResult& result);

inline const char* cellKindId(CellKind kind) {
    switch (kind) {
        case CellKind::Empty: return "empty";
        case CellKind::Word: return "word";
        case CellKind::Letter: return "letter";
        case CellKind::Number: return "number";
        case CellKind::StartNumber: return "start_number";
        case CellKind::StartChar: return "start_char";
    }
    return "unknown";
}

inline bool cellKindHasValue(CellKind kind) {
    return kind != CellKind::Empty;
}

CellKind cellKindFromId(const std::string& id);

// ---------------------------------------------------------------------------
// Demo data
// ---------------------------------------------------------------------------

// Fills all 2000 cells with deterministic sample content, including a path on
// page index 0 (page 01) that decodes to: THE SECRET HELLO IS 2026
Book makeDemoBook();

// Lookup codes (already structured ABCD, not encrypted) for the demo path.
std::vector<std::string> demoLookupCodes();

// Encrypts lookup codes by inverting the row, column and page tables so that
// applying the tables to the result yields the original lookup codes. If some
// needed row/column value or page has no source entry, returns the lookup
// codes unchanged and sets *ok = false when ok is non-null.
std::string encryptLookupCodes(const std::vector<std::string>& lookupCodes,
                               const Settings& settings, bool* ok = nullptr);

// Convenience: demo input lines encrypted for the given tables.
std::string demoEncryptedCodes(const Settings& settings, bool* ok = nullptr);

}  // namespace omarbook
