// test_main.cpp - Self-contained tests for core logic and SQLite persistence.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
#include <process.h>
#define OMAR_GETPID _getpid
#else
#include <unistd.h>
#define OMAR_GETPID getpid
#endif

#include <sqlite3.h>

#include "core.h"
#include "database.h"

using namespace omarbook;

static int gChecks = 0;
static int gFailures = 0;

#define CHECK(cond)                                                           \
    do {                                                                      \
        ++gChecks;                                                            \
        if (!(cond)) {                                                        \
            ++gFailures;                                                      \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                     \
    } while (0)

#define CHECK_EQ_STR(actual, expected)                                        \
    do {                                                                      \
        ++gChecks;                                                            \
        const std::string a_ = (actual);                                      \
        const std::string e_ = (expected);                                    \
        if (a_ != e_) {                                                       \
            ++gFailures;                                                      \
            std::fprintf(stderr, "FAIL %s:%d: expected \"%s\", got \"%s\"\n", \
                         __FILE__, __LINE__, e_.c_str(), a_.c_str());         \
        }                                                                     \
    } while (0)

static bool hasToken(const DecodeResult& r, TokenType type, const std::string& text) {
    for (const auto& t : r.tokens) {
        if (t.type == type && t.text == text) return true;
    }
    return false;
}

static bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

static void testDigitMap() {
    DigitMap identity = DigitMap::identity();
    CHECK_EQ_STR(identity.toString(), "0123456789");
    CHECK(identity.isPermutation());

    DigitMap m;
    std::string err;
    CHECK(DigitMap::fromString("9876543210", m, &err));
    CHECK_EQ_STR(m.toString(), "9876543210");
    CHECK(m.isPermutation());
    DigitMap inv;
    CHECK(m.inverse(inv));
    CHECK_EQ_STR(inv.toString(), "9876543210");  // this map is its own inverse
    for (int d = 0; d < 10; ++d) {
        CHECK(m.to[static_cast<size_t>(inv.to[static_cast<size_t>(d)])] == d);
    }

    CHECK(DigitMap::fromString("3579012468", m, &err));
    CHECK(m.isPermutation());
    CHECK(m.inverse(inv));
    CHECK_EQ_STR(inv.toString(), "4560718293");
    // Spot checks: map[0]=3 so inverse[3]=0; map[4]=0 so inverse[0]=4.
    CHECK(inv.to[3] == 0);
    CHECK(inv.to[0] == 4);

    CHECK(!DigitMap::fromString("123", m, &err));
    CHECK(!err.empty());
    CHECK(!DigitMap::fromString("123456789a", m, &err));
    CHECK(!DigitMap::fromString("123456789", m, &err));

    CHECK(DigitMap::fromString("0012345678", m, &err));
    CHECK(m.isPermutation() == false);
    CHECK(!m.inverse(inv));
}

static void testPageMap() {
    PageMap id = PageMap::identity();
    CHECK(id.isValid());
    CHECK(id.to[0] == -1);
    for (int code = 1; code <= kPageCount; ++code) {
        CHECK(id.to[static_cast<size_t>(code)] == code);
    }
    CHECK(id.to[21] == -1);
    CHECK(id.to[99] == -1);

    PageMap empty = PageMap::empty();
    CHECK(empty.isValid());
    for (int code = 0; code < PageMap::kCodeCount; ++code) {
        CHECK(empty.to[static_cast<size_t>(code)] == -1);
    }

    // Round-trip through text.
    PageMap custom = PageMap::empty();
    custom.to[0] = 1;
    custom.to[34] = 20;
    custom.to[99] = 7;
    PageMap parsed;
    std::string err;
    CHECK(PageMap::fromString(custom.toString(), parsed, &err));
    CHECK(parsed == custom);
    CHECK(PageMap::fromString(id.toString(), parsed, &err));
    CHECK(parsed == id);
    CHECK(custom.isValid());

    // Invalid strings and invalid entries.
    CHECK(!PageMap::fromString("1,2,3", parsed, &err));
    CHECK(!err.empty());
    CHECK(!PageMap::fromString(std::string(100, '1') + ",1", parsed, &err));
    const std::string valid = id.toString();
    std::string bad = valid;
    bad.replace(0, 2, "0");  // code 00 mapped to page 0 (invalid)
    CHECK(!PageMap::fromString(bad, parsed, &err));
    bad = valid;
    bad.replace(0, 2, "21");  // page 21 invalid
    CHECK(!PageMap::fromString(bad, parsed, &err));
    bad = valid;
    bad.replace(0, 2, "x");
    CHECK(!PageMap::fromString(bad, parsed, &err));
    CHECK(!PageMap::fromString(valid + ",1", parsed, &err));

    PageMap invalid = PageMap::empty();
    invalid.to[5] = 21;
    CHECK(!invalid.isValid());
    invalid.to[5] = 0;
    CHECK(!invalid.isValid());

    // Legacy digit map conversion.
    DigitMap legacy;
    CHECK(DigitMap::fromString("9876543210", legacy, &err));
    const PageMap migrated = PageMap::fromLegacyDigitMap(legacy);
    CHECK(migrated.isValid());
    // 89 -> digits substituted to 10 -> page 10; 90 -> 09 -> page 9.
    CHECK(migrated.to[89] == 10);
    CHECK(migrated.to[90] == 9);
    CHECK(migrated.to[12] == -1);  // 87 -> outside 1..20
    CHECK(PageMap::fromLegacyDigitMap(DigitMap::identity()) == PageMap::identity());
}

static void testTextHelpers() {
    std::vector<std::string> lines = splitLinesKeepEmpty("a\r\nb\n\nc\rd");
    CHECK(lines.size() == 5);
    if (lines.size() == 5) {
        CHECK_EQ_STR(lines[0], "a");
        CHECK_EQ_STR(lines[1], "b");
        CHECK_EQ_STR(lines[2], "");
        CHECK_EQ_STR(lines[3], "c");
        CHECK_EQ_STR(lines[4], "d");
    }
    lines = splitLinesKeepEmpty("a\n");
    CHECK(lines.size() == 1);
    lines = splitLinesKeepEmpty("");
    CHECK(lines.empty());

    CHECK_EQ_STR(trimAscii(" \t hello \r\n"), "hello");
    CHECK_EQ_STR(trimAscii("   "), "");

    CHECK_EQ_STR(formatLookupCode(0, 0, 1), "0001");
    CHECK_EQ_STR(formatLookupCode(1, 2, 20), "1220");
    CHECK_EQ_STR(formatLookupCode(9, 9, 20), "9920");
    CHECK(pageNumberForIndex(0) == 1);
    CHECK(pageNumberForIndex(19) == 20);
    CHECK(pageIndexForNumber(1) == 0);
    CHECK(pageIndexForNumber(20) == 19);
    CHECK(pageIndexForNumber(0) == -1);
    CHECK(pageIndexForNumber(21) == -1);
}

static void testCellModel() {
    CHECK(kMaxLetterLength == 1);
    CHECK(kMaxWordLength == 64);
    CHECK(kMaxNumberLength == 5);

    Cell empty;
    CHECK(empty.isEmpty());

    Cell all;
    all.letter = "HELLO";
    all.word = std::string(70, 'W');
    all.number = "1234567";
    all.marker = Marker::StartNumber;
    normalizeCell(all);
    CHECK_EQ_STR(all.letter, "H");
    CHECK(all.word.size() == static_cast<size_t>(kMaxWordLength));
    CHECK_EQ_STR(all.number, "12345");
    CHECK(all.marker == Marker::StartNumber);
    CHECK(!all.isEmpty());

    Cell wordWithSpaces;
    wordWithSpaces.word = "TWO WORDS";
    normalizeCell(wordWithSpaces);
    CHECK_EQ_STR(wordWithSpaces.word, "TWO WORDS");

    Cell markerOnly;
    markerOnly.marker = Marker::StartChar;
    normalizeCell(markerOnly);
    CHECK(!markerOnly.isEmpty());

    CHECK_EQ_STR(markerId(Marker::None), "none");
    CHECK_EQ_STR(markerId(Marker::StartNumber), "start_number");
    CHECK_EQ_STR(markerId(Marker::StartChar), "start_char");
    CHECK(markerFromId("none") == Marker::None);
    CHECK(markerFromId("start_number") == Marker::StartNumber);
    CHECK(markerFromId("start_char") == Marker::StartChar);
    CHECK(markerFromId("unknown") == Marker::None);
}

// UTF-8 samples: Arabic letters (U+0645, U+0631, U+062D, U+0628, U+0627),
// the word "marhaba" and Arabic-Indic digits 2, 0, 2, 6 (U+0662..U+0666).
static const char kArabicMe[] = "\xD9\x85";                                // U+0645
static const char kArabicR[] = "\xD8\xB1";                                 // U+0631
static const char kArabicH[] = "\xD8\xAD";                                 // U+062D
static const char kArabicB[] = "\xD8\xA8";                                 // U+0628
static const char kArabicA[] = "\xD8\xA7";                                 // U+0627
static const char kArabicWord[] = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7";
static const char kArabicDigits[] = "\xD9\xA2\xD9\xA0\xD9\xA2\xD9\xA6";

static void testUnicodeCells() {
    CHECK(utf8LengthInCodepoints(kArabicWord) == 5);
    CHECK(utf8LengthInCodepoints(kArabicDigits) == 4);
    CHECK(utf8LengthInCodepoints("abc") == 3);
    CHECK(utf8LengthInCodepoints("") == 0);

    CHECK(isUnicodeDigit('0'));
    CHECK(isUnicodeDigit('9'));
    CHECK(isUnicodeDigit(0x0660));
    CHECK(isUnicodeDigit(0x0669));
    CHECK(isUnicodeDigit(0x06F0));
    CHECK(isUnicodeDigit(0x06F9));
    CHECK(!isUnicodeDigit(0x066A));
    CHECK(!isUnicodeDigit(0x0645));
    CHECK(!isUnicodeDigit('A'));

    std::string longWord;
    for (int i = 0; i < 13; ++i) longWord += kArabicWord;  // 65 code points
    CHECK(utf8LengthInCodepoints(longWord) == 65);

    Cell cell;
    cell.letter = std::string(kArabicMe) + "X";
    cell.word = longWord;
    cell.number = std::string(kArabicDigits) + "\xD9\xA1";  // 5 Arabic digits
    normalizeCell(cell);
    CHECK_EQ_STR(cell.letter, kArabicMe);
    CHECK(utf8LengthInCodepoints(cell.word) == static_cast<size_t>(kMaxWordLength));
    CHECK(cell.word == utf8Truncate(longWord, static_cast<size_t>(kMaxWordLength)));
    CHECK(utf8LengthInCodepoints(cell.number) == static_cast<size_t>(kMaxNumberLength));
    CHECK(cell.number == std::string(kArabicDigits) + "\xD9\xA1");
    CHECK(!cell.isEmpty());

    // Decode Arabic words, letters and Arabic-Indic numerals.
    Book book;
    Cell wordCell;
    wordCell.word = kArabicWord;
    normalizeCell(wordCell);
    book.at(0, 0, 0) = wordCell;
    Cell marker;
    marker.marker = Marker::StartChar;
    book.at(0, 0, 1) = marker;
    const char* letters[] = {kArabicMe, kArabicR, kArabicH, kArabicB, kArabicA};
    for (int i = 0; i < 5; ++i) {
        Cell letter;
        letter.letter = letters[i];
        normalizeCell(letter);
        book.at(0, 0, 2 + i) = letter;
    }
    Cell numberMarker;
    numberMarker.marker = Marker::StartNumber;
    book.at(0, 0, 7) = numberMarker;
    const char* digits[] = {"\xD9\xA2", "\xD9\xA0", "\xD9\xA2", "\xD9\xA6"};
    for (int i = 0; i < 4; ++i) {
        Cell number;
        number.number = digits[i];
        normalizeCell(number);
        book.at(0, 1, i) = number;
    }
    Settings settings;
    const std::string input =
        "0001\n0101\n0201\n0301\n0401\n0501\n0601\n0701\n1001\n1101\n1201\n1301\n";
    DecodeResult r = decode(input, book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.messages.empty());
    CHECK(r.tokens.size() == 3);
    CHECK(hasToken(r, TokenType::Word, kArabicWord));
    CHECK(hasToken(r, TokenType::CharSeq, kArabicWord));
    CHECK(hasToken(r, TokenType::NumberSeq, kArabicDigits));
    CHECK_EQ_STR(r.finalText, std::string(kArabicWord) + " " + kArabicWord + " " + kArabicDigits);
    if (r.trace.size() == 12) {
        CHECK_EQ_STR(r.trace[2].cellLetter, kArabicMe);
        CHECK_EQ_STR(r.trace[8].cellNumber, "\xD9\xA2");
        CHECK_EQ_STR(r.trace[9].cellNumber, "\xD9\xA0");
    }
    const std::string trace = formatTrace(r);
    const std::string result = formatResult(r);
    CHECK(contains(trace, kArabicMe));
    CHECK(contains(result, kArabicDigits));
}

static Cell makeCell(const char* letter, const char* word, const char* number,
                     Marker marker = Marker::None) {
    Cell c;
    if (letter) c.letter = letter;
    if (word) c.word = word;
    if (number) c.number = number;
    c.marker = marker;
    normalizeCell(c);
    return c;
}

static Book makeTestBook() {
    Book book;
    auto put = [&book](int page, int row, int col, Cell cell) {
        normalizeCell(cell);
        book.at(page, row, col) = cell;
    };

    // Page 01 (index 0).
    put(0, 0, 0, makeCell("", "HELLO", ""));
    put(0, 0, 1, makeCell("", "", "", Marker::StartChar));
    // Multi-value cells: all three values coexist.
    put(0, 0, 2, makeCell("A", "ay", "11"));
    put(0, 0, 3, makeCell("B", "bee", "22"));
    put(0, 0, 4, makeCell("", "ABEND", ""));

    put(0, 1, 0, makeCell("", "", "", Marker::StartNumber));
    put(0, 1, 1, makeCell("C", "twelve", "12"));
    put(0, 1, 2, makeCell("", "thirty", "34"));
    put(0, 1, 3, makeCell("D", "END", ""));
    put(0, 1, 4, makeCell("", "", "99"));

    put(0, 2, 0, makeCell("Q", "WORD Q", "55555"));
    put(0, 2, 1, makeCell("R", "word r", "42", Marker::StartChar));
    put(0, 2, 2, makeCell("S", "ess", "43"));
    put(0, 2, 3, makeCell("", "CLOSED", "44"));
    put(0, 2, 4, makeCell("T", "seven", "7", Marker::StartNumber));
    put(0, 2, 5, makeCell("U", "eight", "8"));
    put(0, 2, 6, makeCell("", "", "9"));
    put(0, 2, 7, makeCell("", "AFTER", ""));

    put(0, 3, 0, makeCell("", "", "", Marker::StartChar));
    put(0, 3, 1, makeCell("", "W", ""));
    put(0, 3, 2, makeCell("Z", "", ""));
    put(0, 3, 3, makeCell("", "", "9"));
    put(0, 4, 0, Cell{});  // empty cell

    put(0, 5, 0, makeCell("M", "markerword", "5", Marker::StartChar));
    put(0, 5, 1, makeCell("N", "second", "6"));
    put(0, 5, 2, makeCell("", "DONE", ""));

    put(1, 0, 0, makeCell("", "PAGE2", ""));
    put(19, 0, 0, makeCell("", "PAGE20", ""));
    put(19, 1, 0, makeCell("", "ROW1", ""));
    put(19, 1, 1, makeCell("", "R1C1", ""));
    put(19, 9, 9, makeCell("", "LAST", ""));
    return book;
}

static void testDecodeBasics() {
    const Book book = makeTestBook();
    const Settings settings;  // identity tables, pages 1-20

    // Basic path with multi-value cells: word, letter sequence ending in a
    // cell without a letter (word fallback), number sequence ending in a cell
    // without a number (word fallback).
    DecodeResult r = decode(
        "0001\n0101\n0201\n0301\n0401\n1001\n1101\n1201\n1301\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.trace.size() == 9);
    CHECK(r.tokens.size() == 5);
    CHECK(hasToken(r, TokenType::Word, "HELLO"));
    CHECK(hasToken(r, TokenType::CharSeq, "AB"));
    CHECK(hasToken(r, TokenType::Word, "ABEND"));
    CHECK(hasToken(r, TokenType::NumberSeq, "1234"));
    CHECK(hasToken(r, TokenType::Word, "END"));
    CHECK_EQ_STR(r.finalText, "HELLO AB ABEND 1234 END");
    CHECK(r.messages.empty());
    if (r.trace.size() == 9) {
        CHECK(r.trace[0].pageNumber == 1);
        CHECK(r.trace[0].row == 0 && r.trace[0].col == 0);
        CHECK_EQ_STR(r.trace[0].decrypted, "0001");
        CHECK_EQ_STR(r.trace[0].cellWord, "HELLO");
        CHECK(r.trace[0].cellLetter.empty());
        CHECK(r.trace[0].marker == Marker::None);
        CHECK(r.trace[0].status == TraceStatus::Ok);
        CHECK(r.trace[1].marker == Marker::StartChar);
        CHECK_EQ_STR(r.trace[2].cellLetter, "A");
        CHECK_EQ_STR(r.trace[2].cellWord, "ay");
        CHECK_EQ_STR(r.trace[2].cellNumber, "11");
        CHECK(contains(r.trace[2].note, "Letter \"A\""));
        CHECK(r.trace[4].marker == Marker::None);
        CHECK(contains(r.trace[4].note, "sequence ended"));
        CHECK(contains(r.trace[4].note, "Word \"ABEND\""));
        CHECK(r.trace[5].pageIndex == 0 && r.trace[5].row == 1 && r.trace[5].col == 0);
        CHECK(r.trace[5].marker == Marker::StartNumber);
        CHECK(contains(r.trace[8].note, "sequence ended"));
        CHECK(contains(r.trace[8].note, "Word \"END\""));
    }

    // Default pickup is the word even when letter and number are present.
    r = decode("2001\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.tokens.size() == 1);
    CHECK(hasToken(r, TokenType::Word, "WORD Q"));
    CHECK_EQ_STR(r.finalText, "WORD Q");
    CHECK(r.messages.empty());
    if (r.trace.size() == 1) {
        CHECK_EQ_STR(r.trace[0].cellLetter, "Q");
        CHECK_EQ_STR(r.trace[0].cellWord, "WORD Q");
        CHECK_EQ_STR(r.trace[0].cellNumber, "55555");
        CHECK(r.trace[0].status == TraceStatus::Ok);
    }

    // Line numbering with blank lines and surrounding whitespace.
    r = decode("\n  0001  \r\n\n2001\n", book, settings);
    CHECK(r.trace.size() == 2);
    if (r.trace.size() == 2) {
        CHECK(r.trace[0].line == 2);
        CHECK_EQ_STR(r.trace[0].raw, "0001");
        CHECK(r.trace[1].line == 4);
    }
    CHECK_EQ_STR(r.finalText, "HELLO WORD Q");

    // Empty input.
    r = decode("  \n\n\t\n", book, settings);
    CHECK(r.trace.empty());
    CHECK(r.tokens.empty());
    CHECK_EQ_STR(r.finalText, "");
    CHECK(contains(formatTrace(r), "No codes were entered"));

    // Invalid codes.
    r = decode("12a4\n123\n12345\n", book, settings);
    CHECK(r.trace.size() == 3);
    CHECK(r.hasErrors);
    for (const auto& t : r.trace) {
        CHECK(t.status == TraceStatus::Error);
        CHECK(t.decrypted.empty());
        CHECK(!t.hasLookup);
    }

    // Unmapped page codes: 00 and 21 are outside the identity page table.
    r = decode("0000\n0021\n", book, settings);
    CHECK(r.trace.size() == 2);
    CHECK(r.hasErrors);
    for (const auto& t : r.trace) {
        CHECK(!t.hasLookup);
        CHECK(t.status == TraceStatus::Error);
        CHECK(t.decrypted.empty());
        CHECK(contains(t.note, "not mapped"));
    }
    CHECK(contains(r.trace[0].note, "00"));
    CHECK(contains(r.trace[1].note, "21"));
    CHECK(contains(r.trace[0].note, "1-20"));

    // Last page (20) with identity page table.
    r = decode("9920\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK_EQ_STR(r.finalText, "LAST");
    CHECK(r.trace[0].pageIndex == 19);
    CHECK(r.trace[0].pageNumber == 20);

    // Empty cell.
    r = decode("4001\n", book, settings);
    CHECK(r.hasErrors);
    CHECK(r.trace[0].status == TraceStatus::Error);
    CHECK(contains(r.trace[0].note, "empty"));
    CHECK(r.tokens.empty());

    // A cell holding only a letter or only a number has no word to pick when
    // no sequence is open.
    r = decode("3201\n3301\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.tokens.empty());
    CHECK(r.trace.size() == 2);
    for (const auto& t : r.trace) {
        CHECK(t.status == TraceStatus::Warning);
        CHECK(contains(t.note, "no word"));
    }
}

static void testDirectPageMap() {
    const Book book = makeTestBook();

    // Direct page table: code 00 and code 34 both resolve to page 1; code 99
    // resolves to page 20; code 01 is explicitly unmapped.
    Settings settings;
    settings.pageMap = PageMap::empty();
    settings.pageMap.to[0] = 1;
    settings.pageMap.to[34] = 1;
    settings.pageMap.to[99] = 20;
    settings.pageMap.to[1] = -1;

    DecodeResult r = decode("0000\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.trace.size() == 1);
    CHECK(r.trace[0].pageIndex == 0);
    CHECK(r.trace[0].pageNumber == 1);
    CHECK_EQ_STR(r.trace[0].decrypted, "0001");
    CHECK_EQ_STR(r.finalText, "HELLO");

    // Another raw page code mapped to the same page number.
    r = decode("0034\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.trace[0].pageIndex == 0);
    CHECK(r.trace[0].pageNumber == 1);
    CHECK_EQ_STR(r.trace[0].decrypted, "0001");
    CHECK_EQ_STR(r.finalText, "HELLO");

    // Page codes are direct two-digit values, not digit-substituted: 99 -> page 20.
    r = decode("9999\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.trace[0].pageIndex == 19);
    CHECK(r.trace[0].pageNumber == 20);
    CHECK_EQ_STR(r.trace[0].decrypted, "9920");
    CHECK_EQ_STR(r.finalText, "LAST");

    // Code 01 (and 20) are not mapped in this table.
    r = decode("0001\n0020\n", book, settings);
    CHECK(r.hasErrors);
    CHECK(r.trace.size() == 2);
    for (const auto& t : r.trace) {
        CHECK(!t.hasLookup);
        CHECK(t.status == TraceStatus::Error);
        CHECK(contains(t.note, "not mapped"));
    }
    CHECK(contains(r.trace[0].note, "01"));
    CHECK(contains(r.trace[1].note, "20"));
}

static void testDecodeSequences() {
    const Book book = makeTestBook();
    const Settings settings;

    // Start marker without following values.
    DecodeResult r = decode("0101\n", book, settings);
    CHECK(r.tokens.empty());
    CHECK(r.messages.size() == 1);
    if (!r.messages.empty()) CHECK(contains(r.messages[0], "letter sequence"));

    r = decode("1001\n", book, settings);
    CHECK(r.tokens.empty());
    CHECK(r.messages.size() == 1);
    if (!r.messages.empty()) CHECK(contains(r.messages[0], "number sequence"));

    // Start marker immediately followed by a word: empty sequence warning + word.
    r = decode("3001\n3101\n", book, settings);
    CHECK(r.tokens.size() == 1);
    CHECK(hasToken(r, TokenType::Word, "W"));
    CHECK(r.messages.size() == 1);
    if (!r.messages.empty()) CHECK(contains(r.messages[0], "letter sequence"));

    // Letter and number without a start marker are ignored with warnings.
    r = decode("3201\n3301\n", book, settings);
    CHECK(r.tokens.empty());
    CHECK(r.trace.size() == 2);
    for (const auto& t : r.trace) CHECK(t.status == TraceStatus::Warning);
    CHECK(r.messages.empty());

    // A sequence-ending cell with a word closes the sequence and emits the
    // word; a later letter-only cell needs a new start and warns instead.
    r = decode("0101\n0201\n0401\n3201\n", book, settings);
    CHECK(hasToken(r, TokenType::CharSeq, "A"));
    CHECK(hasToken(r, TokenType::Word, "ABEND"));
    CHECK_EQ_STR(r.finalText, "A ABEND");
    CHECK(r.trace.size() == 4);
    CHECK(r.trace[3].status == TraceStatus::Warning);
    CHECK(contains(r.trace[3].note, "no word"));

    // A marker cell starts a sequence and contributes its own matching value.
    r = decode("5001\n5101\n5201\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.tokens.size() == 2);
    CHECK(hasToken(r, TokenType::CharSeq, "MN"));
    CHECK(hasToken(r, TokenType::Word, "DONE"));
    CHECK_EQ_STR(r.finalText, "MN DONE");
    CHECK(r.messages.empty());

    r = decode("2101\n2201\n2301\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.tokens.size() == 2);
    CHECK(hasToken(r, TokenType::CharSeq, "RS"));
    CHECK(hasToken(r, TokenType::Word, "CLOSED"));
    CHECK_EQ_STR(r.finalText, "RS CLOSED");
    CHECK(r.messages.empty());

    r = decode("2401\n2501\n2601\n2701\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.tokens.size() == 2);
    CHECK(hasToken(r, TokenType::NumberSeq, "789"));
    CHECK(hasToken(r, TokenType::Word, "AFTER"));
    CHECK_EQ_STR(r.finalText, "789 AFTER");
    CHECK(r.messages.empty());

    // A number marker closes a char sequence, and a char marker closes a number run.
    r = decode("0101\n0201\n1001\n1101\n0101\n0301\n0401\n", book, settings);
    CHECK(r.tokens.size() == 4);
    CHECK(hasToken(r, TokenType::CharSeq, "A"));
    CHECK(hasToken(r, TokenType::NumberSeq, "12"));
    CHECK(hasToken(r, TokenType::CharSeq, "B"));
    CHECK(hasToken(r, TokenType::Word, "ABEND"));
    CHECK_EQ_STR(r.finalText, "A 12 B ABEND");
    CHECK(r.messages.empty());

    // Invalid line closes an active sequence.
    r = decode("0101\n0201\nxxxx\n3201\n3301\n", book, settings);
    CHECK(hasToken(r, TokenType::CharSeq, "A"));
    CHECK(r.hasErrors);
    CHECK(r.trace.size() == 5);
    CHECK(r.trace[2].status == TraceStatus::Error);
    CHECK(r.trace[3].status == TraceStatus::Warning);  // Z without new start
    CHECK(r.trace[4].status == TraceStatus::Warning);  // 9 without start

    // An open sequence at end of input is flushed.
    r = decode("0101\n0201\n0301\n", book, settings);
    CHECK(!r.hasErrors);
    CHECK(r.tokens.size() == 1);
    CHECK(hasToken(r, TokenType::CharSeq, "AB"));
    CHECK(r.messages.empty());
}

static void testRowColumnTables() {
    const Book book = makeTestBook();
    std::string err;

    // Reverse row table: raw 8 -> row 1; identity column and page tables.
    Settings rowReverse;
    CHECK(DigitMap::fromString("9876543210", rowReverse.rowMap, &err));
    DecodeResult r = decode("8020\n", book, rowReverse);
    CHECK(!r.hasErrors);
    CHECK(r.trace.size() == 1);
    CHECK(r.trace[0].row == 1);
    CHECK(r.trace[0].col == 0);
    CHECK(r.trace[0].pageNumber == 20);
    CHECK_EQ_STR(r.trace[0].decrypted, "1020");
    CHECK_EQ_STR(r.finalText, "ROW1");

    // Reverse column table: raw 9 -> column 0; identity row and page tables.
    Settings colReverse;
    CHECK(DigitMap::fromString("9876543210", colReverse.colMap, &err));
    r = decode("0920\n", book, colReverse);
    CHECK(!r.hasErrors);
    CHECK(r.trace[0].row == 0);
    CHECK(r.trace[0].col == 0);
    CHECK(r.trace[0].pageNumber == 20);
    CHECK_EQ_STR(r.trace[0].decrypted, "0020");
    CHECK_EQ_STR(r.finalText, "PAGE20");

    // Both row and column tables reversed: raw 88 -> row 1, column 1, page 20.
    Settings both;
    CHECK(DigitMap::fromString("9876543210", both.rowMap, &err));
    CHECK(DigitMap::fromString("9876543210", both.colMap, &err));
    r = decode("8820\n", book, both);
    CHECK(!r.hasErrors);
    CHECK(r.trace[0].row == 1 && r.trace[0].col == 1);
    CHECK_EQ_STR(r.trace[0].decrypted, "1120");
    CHECK_EQ_STR(r.finalText, "R1C1");

    // Page table is independent of row/column tables and maps raw two-digit codes.
    Settings pageOnly;
    pageOnly.pageMap = PageMap::empty();
    pageOnly.pageMap.to[34] = 20;
    r = decode("0034\n", book, pageOnly);
    CHECK(!r.hasErrors);
    CHECK(r.trace[0].row == 0 && r.trace[0].col == 0);
    CHECK(r.trace[0].pageNumber == 20 && r.trace[0].pageIndex == 19);
    CHECK_EQ_STR(r.trace[0].decrypted, "0020");
    CHECK_EQ_STR(r.finalText, "PAGE20");
}

static void testDemoBook() {
    const Book demo = makeDemoBook();
    CHECK_EQ_STR(demo.at(0, 0, 0).word, "THE");
    CHECK(demo.at(0, 0, 0).letter.empty());
    CHECK(demo.at(0, 0, 0).number.empty());
    CHECK(demo.at(0, 0, 2).marker == Marker::StartChar);
    CHECK(demo.at(0, 0, 9).marker == Marker::StartNumber);
    CHECK_EQ_STR(demo.at(0, 1, 3).number, "6");

    // Non-path cells hold all three values at once.
    const Cell& sample = demo.at(19, 9, 9);
    CHECK(sample.letter.size() == 1);
    CHECK(!sample.word.empty());
    CHECK(sample.number.size() == 1);

    for (const Cell& c : demo.cells) {
        CHECK(!c.isEmpty());
    }

    const std::vector<std::string> codes = demoLookupCodes();
    CHECK(codes.size() == 14);
    CHECK_EQ_STR(codes[0], "0001");
    CHECK_EQ_STR(codes[9], "0901");
    CHECK_EQ_STR(codes[10], "1001");
    CHECK_EQ_STR(codes[13], "1301");

    const Settings identity;
    const std::string input = demoEncryptedCodes(identity);
    DecodeResult r = decode(input, demo, identity);
    CHECK(!r.hasErrors);
    CHECK(r.messages.empty());
    CHECK_EQ_STR(r.finalText, "THE SECRET HELLO IS 2026");
    CHECK(hasToken(r, TokenType::Word, "THE"));
    CHECK(hasToken(r, TokenType::Word, "SECRET"));
    CHECK(hasToken(r, TokenType::CharSeq, "HELLO"));
    CHECK(hasToken(r, TokenType::Word, "IS"));
    CHECK(hasToken(r, TokenType::NumberSeq, "2026"));

    const std::string trace = formatTrace(r);
    CHECK(contains(trace, "L01  [ok   ]"));
    CHECK(contains(trace, "Page 01, Row 0, Col 0"));
    CHECK(contains(trace, "Marker: letter sequence starts"));
    CHECK(contains(trace, "-> appended to letter sequence"));
    const std::string result = formatResult(r);
    CHECK(contains(result, "[number seq]  2026"));
    CHECK(contains(result, "Final message:\nTHE SECRET HELLO IS 2026"));
}

static void testDemoEncryption() {
    const Book demo = makeDemoBook();
    std::string err;

    Settings custom;
    CHECK(DigitMap::fromString("3579012468", custom.rowMap, &err));
    CHECK(DigitMap::fromString("9876543210", custom.colMap, &err));
    custom.pageMap = PageMap::empty();
    custom.pageMap.to[42] = 1;  // page 1 comes only from raw page code 42

    bool ok = false;
    const std::string encrypted = demoEncryptedCodes(custom, &ok);
    CHECK(ok);
    // row 0 <- raw 4, col 0 <- raw 9, page 1 <- raw code 42.
    CHECK(contains(encrypted, "4942"));
    CHECK(encrypted.find("4942") == 0);

    DecodeResult dr = decode(encrypted, demo, custom);
    CHECK(!dr.hasErrors);
    CHECK(dr.messages.empty());
    CHECK_EQ_STR(dr.finalText, "THE SECRET HELLO IS 2026");
    CHECK(dr.tokens.size() == 5);

    // Duplicate row mappings are fine as long as every needed row has a source.
    Settings dup;
    CHECK(DigitMap::fromString("0100000000", dup.rowMap, &err));
    dup.pageMap = PageMap::empty();
    dup.pageMap.to[7] = 1;
    ok = false;
    const std::string encDup = demoEncryptedCodes(dup, &ok);
    CHECK(ok);
    dr = decode(encDup, demo, dup);
    CHECK(!dr.hasErrors);
    CHECK_EQ_STR(dr.finalText, "THE SECRET HELLO IS 2026");

    // If a needed row has no source mapping, encryption falls back to the raw
    // lookup codes and reports ok = false.
    Settings noSource;
    CHECK(DigitMap::fromString("0000000000", noSource.rowMap, &err));
    std::string plainJoined;
    for (const std::string& code : demoLookupCodes()) {
        if (!plainJoined.empty()) plainJoined += "\n";
        plainJoined += code;
    }
    ok = true;
    CHECK_EQ_STR(demoEncryptedCodes(noSource, &ok), plainJoined);
    CHECK(!ok);

    // A missing page source also causes fallback.
    Settings noPage;
    ok = true;
    CHECK_EQ_STR(demoEncryptedCodes(noPage, &ok), plainJoined);
    CHECK(ok);  // identity maps page 01, so all needed values have sources

    Settings emptyPages;
    emptyPages.pageMap = PageMap::empty();
    ok = true;
    CHECK_EQ_STR(demoEncryptedCodes(emptyPages, &ok), plainJoined);
    CHECK(!ok);
}

static void removeDbFiles(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(path + "-journal", ec);
    std::filesystem::remove(path + "-wal", ec);
    std::filesystem::remove(path + "-shm", ec);
}

static void testDatabase() {
    namespace fs = std::filesystem;
    const std::string dir = fs::temp_directory_path().string();
    const std::string suffix =
        std::to_string(static_cast<long long>(OMAR_GETPID()));
    const std::string dbPath = dir + "/omarbook_test_" + suffix + ".db";
    const std::string legacyPath = dir + "/omarbook_legacy_" + suffix + ".db";
    const std::string legacyCellsPath =
        dir + "/omarbook_legacy_cells_" + suffix + ".db";
    removeDbFiles(dbPath);
    removeDbFiles(legacyPath);
    removeDbFiles(legacyCellsPath);

    std::string err;
    {
        Database db;
        CHECK(!db.isOpen());
        CHECK(db.open(dbPath, err));

        Book book;
        CHECK(db.loadBook(book, err));
        CHECK(db.filledCellCount() == 0);

        Settings settings;
        CHECK(db.loadSettings(settings, err));
        CHECK_EQ_STR(settings.rowMap.toString(), "0123456789");
        CHECK_EQ_STR(settings.colMap.toString(), "0123456789");
        CHECK(settings.pageMap == PageMap::identity());

        // Save multi-value cells (all three values at once, markers, spaces).
        CHECK(db.saveCell(0, 0, 0, makeCell("A", "HELLO WORLD", "12345",
                                           Marker::StartNumber), err));
        CHECK(db.saveCell(0, 0, 1, makeCell("B", "TWO WORDS", "7"), err));
        CHECK(db.saveCell(0, 0, 2, makeCell("", "", "", Marker::StartChar), err));
        CHECK(db.saveCell(0, 1, 0, makeCell("A", "", ""), err));
        CHECK(db.saveCell(0, 1, 1, makeCell("", "", "42"), err));
        CHECK(db.saveCell(5, 9, 9, makeCell("", "DEEP", ""), err));
        CHECK(db.filledCellCount() == 6);
        CHECK(!db.saveCell(20, 0, 0, makeCell("", "BAD", ""), err));
        CHECK(!err.empty());

        // Overwrite a multi-value cell, then delete one by saving an empty cell.
        CHECK(db.saveCell(0, 0, 0, makeCell("Z", "CHANGED WORD", "99999"), err));
        CHECK(db.saveCell(5, 9, 9, Cell{}, err));
        CHECK(db.filledCellCount() == 5);

        // Persist row/column/page settings.
        Settings toSave;
        CHECK(DigitMap::fromString("9876543210", toSave.rowMap, &err));
        CHECK(DigitMap::fromString("1234567890", toSave.colMap, &err));
        toSave.pageMap = PageMap::empty();
        toSave.pageMap.to[0] = 1;
        toSave.pageMap.to[99] = 20;
        CHECK(db.saveSettings(toSave, err));
        CHECK(db.saveCell(0, 2, 0, makeCell("", "X", ""), err));
    }
    {
        Database db;
        CHECK(db.open(dbPath, err));
        Book book;
        CHECK(db.loadBook(book, err));
        CHECK_EQ_STR(book.at(0, 0, 0).letter, "Z");
        CHECK_EQ_STR(book.at(0, 0, 0).word, "CHANGED WORD");
        CHECK_EQ_STR(book.at(0, 0, 0).number, "99999");
        CHECK(book.at(0, 0, 0).marker == Marker::None);
        CHECK_EQ_STR(book.at(0, 0, 1).letter, "B");
        CHECK_EQ_STR(book.at(0, 0, 1).word, "TWO WORDS");
        CHECK_EQ_STR(book.at(0, 0, 1).number, "7");
        CHECK(book.at(0, 0, 2).marker == Marker::StartChar);
        CHECK(book.at(0, 0, 2).letter.empty());
        CHECK(book.at(0, 0, 2).word.empty());
        CHECK(book.at(0, 0, 2).number.empty());
        CHECK(!book.at(0, 0, 2).isEmpty());
        CHECK_EQ_STR(book.at(0, 1, 0).letter, "A");
        CHECK(book.at(0, 1, 0).word.empty());
        CHECK(book.at(0, 1, 0).number.empty());
        CHECK_EQ_STR(book.at(0, 1, 1).number, "42");
        CHECK(book.at(5, 9, 9).isEmpty());
        CHECK_EQ_STR(book.at(0, 2, 0).word, "X");
        CHECK(db.filledCellCount() == 6);
        CHECK(db.filledCellCount(&err) == 6);
        CHECK(err.empty());

        Settings settings;
        CHECK(db.loadSettings(settings, err));
        CHECK_EQ_STR(settings.rowMap.toString(), "9876543210");
        CHECK_EQ_STR(settings.colMap.toString(), "1234567890");
        CHECK(settings.pageMap.to[0] == 1);
        CHECK(settings.pageMap.to[99] == 20);
        CHECK(settings.pageMap.to[1] == -1);

        // Replace the whole book with demo data.
        const Book demo = makeDemoBook();
        CHECK(db.saveBook(demo, err));
        CHECK(db.filledCellCount() == kCellCount);
        Book loaded;
        CHECK(db.loadBook(loaded, err));
        CHECK_EQ_STR(loaded.at(0, 0, 0).word, "THE");
        CHECK(loaded.at(0, 0, 2).marker == Marker::StartChar);
        CHECK_EQ_STR(loaded.at(0, 1, 3).number, "6");
        CHECK(!loaded.at(19, 9, 9).letter.empty());
        CHECK(!loaded.at(19, 9, 9).word.empty());
        CHECK(!loaded.at(19, 9, 9).number.empty());

        // Deleting every cell via saveBook on an empty book.
        Book empty;
        CHECK(db.saveBook(empty, err));
        CHECK(db.filledCellCount() == 0);

        // Saving identity settings again resets all three tables.
        CHECK(db.saveSettings(Settings{}, err));
        CHECK(db.loadSettings(settings, err));
        CHECK_EQ_STR(settings.rowMap.toString(), "0123456789");
        CHECK_EQ_STR(settings.colMap.toString(), "0123456789");
        CHECK(settings.pageMap == PageMap::identity());
    }
    {
        // Legacy database with a single digit_map: loadSettings migrates it.
        sqlite3* raw = nullptr;
        CHECK(sqlite3_open(legacyPath.c_str(), &raw) == SQLITE_OK);
        if (raw) {
            const char* sql =
                "CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
                "INSERT INTO settings(key, value) VALUES ('digit_map', '9876543210');"
                "INSERT INTO settings(key, value) VALUES ('page_base', '0');";
            CHECK(sqlite3_exec(raw, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
            sqlite3_close(raw);
        }
        Database db;
        CHECK(db.open(legacyPath, err));
        Settings settings;
        CHECK(db.loadSettings(settings, err));
        CHECK_EQ_STR(settings.rowMap.toString(), "9876543210");
        CHECK_EQ_STR(settings.colMap.toString(), "9876543210");
        DigitMap legacyMap;
        CHECK(DigitMap::fromString("9876543210", legacyMap, &err));
        CHECK(settings.pageMap == PageMap::fromLegacyDigitMap(legacyMap));

        // Saving writes the new keys and removes the old ones.
        CHECK(db.saveSettings(Settings{}, err));
        db.close();
        raw = nullptr;
        CHECK(sqlite3_open(legacyPath.c_str(), &raw) == SQLITE_OK);
        if (raw) {
            sqlite3_stmt* stmt = nullptr;
            const char* sql1 =
                "SELECT COUNT(*) FROM settings WHERE key IN ('digit_map', 'page_base')";
            CHECK(sqlite3_prepare_v2(raw, sql1, -1, &stmt, nullptr) == SQLITE_OK);
            if (stmt) {
                CHECK(sqlite3_step(stmt) == SQLITE_ROW);
                CHECK(sqlite3_column_int(stmt, 0) == 0);
                sqlite3_finalize(stmt);
            }
            stmt = nullptr;
            const char* sql2 =
                "SELECT COUNT(*) FROM settings WHERE key IN ('row_map', 'col_map', 'page_map')";
            CHECK(sqlite3_prepare_v2(raw, sql2, -1, &stmt, nullptr) == SQLITE_OK);
            if (stmt) {
                CHECK(sqlite3_step(stmt) == SQLITE_ROW);
                CHECK(sqlite3_column_int(stmt, 0) == 3);
                sqlite3_finalize(stmt);
            }
            sqlite3_close(raw);
        }
    }
    {
        // Legacy cells table with only kind/value columns: open migrates it to
        // the letter/word/number/marker schema.
        sqlite3* raw = nullptr;
        CHECK(sqlite3_open(legacyCellsPath.c_str(), &raw) == SQLITE_OK);
        if (raw) {
            const char* sql =
                "CREATE TABLE cells ("
                "  page INTEGER NOT NULL,"
                "  row_index INTEGER NOT NULL,"
                "  col_index INTEGER NOT NULL,"
                "  kind TEXT NOT NULL,"
                "  value TEXT NOT NULL DEFAULT '',"
                "  PRIMARY KEY (page, row_index, col_index)"
                ");"
                "CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
                "INSERT INTO cells VALUES (0,0,0,'word','LEGACY WORD');"
                "INSERT INTO cells VALUES (0,0,1,'letter','A');"
                "INSERT INTO cells VALUES (0,0,2,'number','42');"
                "INSERT INTO cells VALUES (0,0,3,'start_char','B');"
                "INSERT INTO cells VALUES (0,0,4,'start_number','7');";
            CHECK(sqlite3_exec(raw, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
            sqlite3_close(raw);
        }
        Database db;
        CHECK(db.open(legacyCellsPath, err));
        Book book;
        CHECK(db.loadBook(book, err));
        CHECK_EQ_STR(book.at(0, 0, 0).word, "LEGACY WORD");
        CHECK_EQ_STR(book.at(0, 0, 1).letter, "A");
        CHECK_EQ_STR(book.at(0, 0, 2).number, "42");
        CHECK_EQ_STR(book.at(0, 0, 3).letter, "B");
        CHECK(book.at(0, 0, 3).marker == Marker::StartChar);
        CHECK_EQ_STR(book.at(0, 0, 4).number, "7");
        CHECK(book.at(0, 0, 4).marker == Marker::StartNumber);
        CHECK(db.filledCellCount() == 5);

        // Saving new multi-value data into the migrated schema works.
        CHECK(db.saveCell(0, 1, 0, makeCell("C", "NEW WORD", "54321"), err));
        CHECK(db.filledCellCount() == 6);
        CHECK(db.loadBook(book, err));
        CHECK_EQ_STR(book.at(0, 1, 0).letter, "C");
        CHECK_EQ_STR(book.at(0, 1, 0).word, "NEW WORD");
        CHECK_EQ_STR(book.at(0, 1, 0).number, "54321");
    }
    {
        // Opening a path in a nonexistent directory must fail cleanly.
        Database db;
        const bool opened = db.open(dir + "/omarbook_missing_dir_xyz/test.db", err);
        CHECK(!opened);
        CHECK(!err.empty());
        CHECK(!db.isOpen());
    }
    removeDbFiles(dbPath);
    removeDbFiles(legacyPath);
    removeDbFiles(legacyCellsPath);
}

int main() {
    testDigitMap();
    testPageMap();
    testTextHelpers();
    testCellModel();
    testUnicodeCells();
    testDecodeBasics();
    testDirectPageMap();
    testDecodeSequences();
    testRowColumnTables();
    testDemoBook();
    testDemoEncryption();
    testDatabase();

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
