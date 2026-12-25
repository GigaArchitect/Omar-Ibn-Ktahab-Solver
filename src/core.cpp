// core.cpp - Platform-independent book cipher logic.
#include "core.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

namespace omarbook {

// ---------------------------------------------------------------------------
// Cell markers
// ---------------------------------------------------------------------------

const char* markerId(Marker marker) {
    switch (marker) {
        case Marker::StartNumber: return "start_number";
        case Marker::StartChar: return "start_char";
        case Marker::None:
        default: return "none";
    }
}

Marker markerFromId(const std::string& id) {
    if (id == "start_number") return Marker::StartNumber;
    if (id == "start_char") return Marker::StartChar;
    return Marker::None;
}

const char* markerDisplayName(Marker marker) {
    switch (marker) {
        case Marker::StartNumber: return "Number seq starts";
        case Marker::StartChar: return "Letter seq starts";
        case Marker::None:
        default: return "None";
    }
}

static uint32_t decodeUtf8At(const std::string& text, size_t pos, size_t& length) {
    const unsigned char lead = static_cast<unsigned char>(text[pos]);
    uint32_t cp = lead;
    size_t need = 1;
    if (lead >= 0xF0 && lead <= 0xF7) {
        need = 4;
        cp = lead & 0x07;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        need = 3;
        cp = lead & 0x0F;
    } else if (lead >= 0xC2 && lead <= 0xDF) {
        need = 2;
        cp = lead & 0x1F;
    } else if (lead >= 0x80) {
        // Invalid lead or continuation byte: consume one byte safely.
        length = 1;
        return 0xFFFD;
    }
    if (pos + need > text.size()) {
        length = 1;
        return 0xFFFD;
    }
    for (size_t i = 1; i < need; ++i) {
        const unsigned char next = static_cast<unsigned char>(text[pos + i]);
        if ((next & 0xC0) != 0x80) {
            length = 1;
            return 0xFFFD;
        }
        cp = (cp << 6) | (next & 0x3F);
    }
    length = need;
    return cp;
}

size_t utf8LengthInCodepoints(const std::string& text) {
    size_t count = 0;
    for (size_t pos = 0; pos < text.size();) {
        size_t length = 1;
        decodeUtf8At(text, pos, length);
        pos += length;
        ++count;
    }
    return count;
}

std::string utf8Truncate(const std::string& text, size_t maxCodepoints) {
    if (maxCodepoints == 0) return std::string();
    size_t pos = 0;
    size_t count = 0;
    while (pos < text.size() && count < maxCodepoints) {
        size_t length = 1;
        decodeUtf8At(text, pos, length);
        pos += length;
        ++count;
    }
    return text.substr(0, pos);
}

bool isUnicodeDigit(uint32_t codepoint) {
    if (codepoint >= 0x30 && codepoint <= 0x39) return true;      // 0-9
    if (codepoint >= 0x0660 && codepoint <= 0x0669) return true;  // Arabic-Indic
    if (codepoint >= 0x06F0 && codepoint <= 0x06F9) return true;  // Extended Arabic-Indic
    return false;
}

void normalizeCell(Cell& cell) {
    cell.letter = utf8Truncate(cell.letter, static_cast<size_t>(kMaxLetterLength));
    cell.word = utf8Truncate(cell.word, static_cast<size_t>(kMaxWordLength));
    cell.number = utf8Truncate(cell.number, static_cast<size_t>(kMaxNumberLength));
    if (cell.marker == Marker::StartNumber) {
        cell.kind = CellKind::StartNumber;
        cell.value = cell.number;
    } else if (cell.marker == Marker::StartChar) {
        cell.kind = CellKind::StartChar;
        cell.value = cell.letter;
    } else if (!cell.word.empty()) {
        cell.kind = CellKind::Word;
        cell.value = cell.word;
    } else if (!cell.letter.empty()) {
        cell.kind = CellKind::Letter;
        cell.value = cell.letter;
    } else if (!cell.number.empty()) {
        cell.kind = CellKind::Number;
        cell.value = cell.number;
    } else {
        cell.kind = CellKind::Empty;
        cell.value.clear();
    }
}

// ---------------------------------------------------------------------------
// DigitMap
// ---------------------------------------------------------------------------

DigitMap DigitMap::identity() {
    return DigitMap{};
}

bool DigitMap::fromString(const std::string& text, DigitMap& out,
                          std::string* error) {
    if (text.size() != 10) {
        if (error) *error = "digit map must contain exactly 10 digits";
        return false;
    }
    DigitMap parsed;
    for (int i = 0; i < 10; ++i) {
        if (text[static_cast<size_t>(i)] < '0' || text[static_cast<size_t>(i)] > '9') {
            if (error) *error = "digit map must contain only digits 0-9";
            return false;
        }
        parsed.to[static_cast<size_t>(i)] = text[static_cast<size_t>(i)] - '0';
    }
    out = parsed;
    return true;
}

std::string DigitMap::toString() const {
    std::string s(10, '0');
    for (int i = 0; i < 10; ++i) {
        s[static_cast<size_t>(i)] = static_cast<char>('0' + to[static_cast<size_t>(i)]);
    }
    return s;
}

bool DigitMap::isPermutation() const {
    bool seen[10] = {};
    for (int i = 0; i < 10; ++i) {
        const int v = to[static_cast<size_t>(i)];
        if (v < 0 || v > 9 || seen[v]) return false;
        seen[v] = true;
    }
    return true;
}

bool DigitMap::inverse(DigitMap& out) const {
    if (!isPermutation()) return false;
    DigitMap inv;
    for (int enc = 0; enc < 10; ++enc) {
        const int dec = to[static_cast<size_t>(enc)];
        inv.to[static_cast<size_t>(dec)] = enc;
    }
    out = inv;
    return true;
}

// ---------------------------------------------------------------------------
// PageMap
// ---------------------------------------------------------------------------

PageMap::PageMap() {
    to.fill(-1);
    for (int code = 1; code <= kPageCount; ++code) {
        to[static_cast<size_t>(code)] = code;
    }
}

PageMap PageMap::identity() {
    return PageMap();
}

PageMap PageMap::empty() {
    PageMap map;
    map.to.fill(-1);
    return map;
}

PageMap PageMap::fromLegacyDigitMap(const DigitMap& digitMap) {
    PageMap map = PageMap::empty();
    for (int code = 0; code < kCodeCount; ++code) {
        const int tens = digitMap.to[static_cast<size_t>(code / 10)];
        const int ones = digitMap.to[static_cast<size_t>(code % 10)];
        const int page = tens * 10 + ones;
        if (page >= 1 && page <= kPageCount) map.to[static_cast<size_t>(code)] = page;
    }
    return map;
}

bool PageMap::fromString(const std::string& text, PageMap& out, std::string* error) {
    PageMap parsed = PageMap::empty();
    size_t pos = 0;
    for (int i = 0; i < kCodeCount; ++i) {
        size_t comma = text.find(',', pos);
        if (comma == std::string::npos && i != kCodeCount - 1) {
            if (error) *error = "page map must contain exactly 100 values";
            return false;
        }
        if (comma == std::string::npos) comma = text.size();
        const std::string token = trimAscii(text.substr(pos, comma - pos));
        int value = 0;
        bool okToken = false;
        if (token == "-1") {
            value = -1;
            okToken = true;
        } else if (!token.empty() && token.size() <= 2) {
            okToken = true;
            for (char c : token) {
                if (c < '0' || c > '9') {
                    okToken = false;
                    break;
                }
                value = value * 10 + (c - '0');
            }
            if (okToken && (value < 1 || value > kPageCount)) okToken = false;
        }
        if (!okToken) {
            if (error) *error = "page map entries must be -1 or page numbers 1-20";
            return false;
        }
        parsed.to[static_cast<size_t>(i)] = value;
        pos = comma + 1;
        if (i == kCodeCount - 1 && comma != text.size()) {
            if (error) *error = "page map must contain exactly 100 values";
            return false;
        }
    }
    out = parsed;
    return true;
}

std::string PageMap::toString() const {
    std::string out;
    out.reserve(kCodeCount * 3);
    for (int i = 0; i < kCodeCount; ++i) {
        if (i) out.push_back(',');
        out += std::to_string(to[static_cast<size_t>(i)]);
    }
    return out;
}

bool PageMap::isValid() const {
    for (int v : to) {
        if (v != -1 && (v < 1 || v > kPageCount)) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Text helpers
// ---------------------------------------------------------------------------

static bool isAsciiSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

std::string trimAscii(const std::string& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && isAsciiSpace(text[begin])) ++begin;
    while (end > begin && isAsciiSpace(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

std::vector<std::string> splitLinesKeepEmpty(const std::string& text) {
    std::vector<std::string> lines;
    std::string current;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            lines.push_back(current);
            current.clear();
        } else if (c == '\n') {
            lines.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    // A trailing newline terminates the last line; it does not start a new one.
    if (!current.empty()) lines.push_back(current);
    return lines;
}

static std::string pad2(int value) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d", value);
    return buf;
}

std::string formatLookupCode(int row, int col, int pageNumber) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%d%02d", row, col, pageNumber);
    return buf;
}

int pageNumberForIndex(int pageIndex) {
    return pageIndex + 1;
}

int pageIndexForNumber(int pageNumber) {
    const int index = pageNumber - 1;
    if (index < 0 || index >= kPageCount) return -1;
    return index;
}

// ---------------------------------------------------------------------------
// Decoding
// ---------------------------------------------------------------------------

DecodeResult decode(const std::string& input, const Book& book, const Settings& settings) {
    DecodeResult result;
    const std::vector<std::string> lines = splitLinesKeepEmpty(input);

    bool active = false;
    TokenType activeType = TokenType::NumberSeq;
    std::string buffer;

    auto flush = [&]() {
        if (!active) return;
        if (buffer.empty()) {
            if (activeType == TokenType::NumberSeq) {
                result.messages.push_back(
                    "Warning: a number sequence was started, but no number values followed it.");
            } else {
                result.messages.push_back(
                    "Warning: a letter sequence was started, but no letter values followed it.");
            }
        } else {
            result.tokens.push_back(OutputToken{activeType, buffer});
        }
        active = false;
        activeType = TokenType::NumberSeq;
        buffer.clear();
    };

    auto emitWordOrWarn = [&](TraceEntry& entry, const Cell& cell, const char* closedKind) {
        if (!cell.word.empty()) {
            result.tokens.push_back(OutputToken{TokenType::Word, cell.word});
            entry.status = TraceStatus::Ok;
            entry.note = std::string(closedKind) + " sequence ended (no " +
                         (std::strcmp(closedKind, "Number") == 0 ? "number" : "letter") +
                         " in this cell); Word \"" + cell.word + "\"";
        } else {
            entry.status = TraceStatus::Warning;
            entry.note = std::string("Warning: no ") +
                         (std::strcmp(closedKind, "Number") == 0 ? "number" : "letter") +
                         " in this cell to continue the " +
                         (std::strcmp(closedKind, "Number") == 0 ? "number" : "letter") +
                         " sequence; sequence closed and no word was picked up";
        }
    };

    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string raw = trimAscii(lines[li]);
        if (raw.empty()) continue;  // blank lines are ignored

        TraceEntry entry;
        entry.line = static_cast<int>(li) + 1;
        entry.raw = raw;

        bool allDigits = raw.size() == 4;
        for (size_t i = 0; i < raw.size() && allDigits; ++i) {
            if (raw[i] < '0' || raw[i] > '9') allDigits = false;
        }
        if (!allDigits) {
            flush();
            entry.status = TraceStatus::Error;
            entry.note = "Invalid code: expected exactly 4 digits (0-9)";
            result.hasErrors = true;
            result.trace.push_back(entry);
            continue;
        }

        const int row = settings.rowMap.to[static_cast<size_t>(raw[0] - '0')];
        const int col = settings.colMap.to[static_cast<size_t>(raw[1] - '0')];
        const int pageCode = (raw[2] - '0') * 10 + (raw[3] - '0');
        const int pageNumber = settings.pageMap.to[static_cast<size_t>(pageCode)];
        const int pageIndex = pageIndexForNumber(pageNumber);

        if (row < 0 || row >= kRows || col < 0 || col >= kCols || pageIndex < 0) {
            flush();
            entry.status = TraceStatus::Error;
            if (row < 0 || row >= kRows) {
                entry.note = "Row substitution produced a value outside 0-9";
            } else if (col < 0 || col >= kCols) {
                entry.note = "Column substitution produced a value outside 0-9";
            } else {
                entry.note = "Page code " + pad2(pageCode) +
                             " is not mapped to a page (valid pages 1-20)";
            }
            result.hasErrors = true;
            result.trace.push_back(entry);
            continue;
        }

        const Cell& cell = book.at(pageIndex, row, col);
        entry.hasLookup = true;
        entry.pageIndex = pageIndex;
        entry.pageNumber = pageNumber;
        entry.row = row;
        entry.col = col;
        entry.decrypted = formatLookupCode(row, col, pageNumber);
        entry.cellLetter = trimAscii(cell.letter);
        entry.cellWord = trimAscii(cell.word);
        entry.cellNumber = trimAscii(cell.number);
        // Fall back to legacy kind/value cells when the three fields are unset.
        if (entry.cellLetter.empty() && entry.cellWord.empty() &&
            entry.cellNumber.empty() && !cell.value.empty()) {
            if (cell.kind == CellKind::Word) entry.cellWord = trimAscii(cell.value);
            else if (cell.kind == CellKind::Letter || cell.kind == CellKind::StartChar) {
                entry.cellLetter = trimAscii(cell.value);
            } else if (cell.kind == CellKind::Number || cell.kind == CellKind::StartNumber) {
                entry.cellNumber = trimAscii(cell.value);
            }
        }
        Marker marker = cell.marker;
        if (marker == Marker::None) {
            if (cell.kind == CellKind::StartNumber) marker = Marker::StartNumber;
            else if (cell.kind == CellKind::StartChar) marker = Marker::StartChar;
        }
        entry.marker = marker;

        const std::string letter = entry.cellLetter;
        const std::string word = entry.cellWord;
        const std::string number = entry.cellNumber;

        entry.kind = cell.kind;
        if (marker == Marker::StartNumber) entry.kind = CellKind::StartNumber;
        else if (marker == Marker::StartChar) entry.kind = CellKind::StartChar;
        else if (entry.kind == CellKind::Empty) {
            if (!word.empty()) entry.kind = CellKind::Word;
            else if (!letter.empty()) entry.kind = CellKind::Letter;
            else if (!number.empty()) entry.kind = CellKind::Number;
        }

        if (letter.empty() && word.empty() && number.empty() &&
            marker == Marker::None && cell.kind != CellKind::Word) {
            flush();
            entry.status = TraceStatus::Error;
            entry.note = "Cell is empty (nothing stored at this location)";
            result.hasErrors = true;
            result.trace.push_back(entry);
            continue;
        }

        if (marker == Marker::StartNumber) {
            flush();
            active = true;
            activeType = TokenType::NumberSeq;
            buffer.clear();
            if (!number.empty()) {
                buffer += number;
                entry.status = TraceStatus::Ok;
                entry.note = "Marker: number sequence starts; Number \"" + number +
                             "\" -> appended to number sequence";
            } else {
                entry.status = TraceStatus::Ok;
                entry.note = "Marker: number sequence starts";
            }
        } else if (marker == Marker::StartChar) {
            flush();
            active = true;
            activeType = TokenType::CharSeq;
            buffer.clear();
            if (!letter.empty()) {
                buffer += letter;
                entry.status = TraceStatus::Ok;
                entry.note = "Marker: letter sequence starts; Letter \"" + letter +
                             "\" -> appended to letter sequence";
            } else {
                entry.status = TraceStatus::Ok;
                entry.note = "Marker: letter sequence starts";
            }
        } else if (active && activeType == TokenType::NumberSeq) {
            if (!number.empty()) {
                buffer += number;
                entry.status = TraceStatus::Ok;
                entry.note = "Number \"" + number + "\" -> appended to number sequence";
            } else {
                flush();
                emitWordOrWarn(entry, cell, "Number");
            }
        } else if (active && activeType == TokenType::CharSeq) {
            if (!letter.empty()) {
                buffer += letter;
                entry.status = TraceStatus::Ok;
                entry.note = "Letter \"" + letter + "\" -> appended to letter sequence";
            } else {
                flush();
                emitWordOrWarn(entry, cell, "Letter");
            }
        } else {
            // No sequence is open: the word is the default pickup.
            if (!word.empty()) {
                result.tokens.push_back(OutputToken{TokenType::Word, word});
                entry.status = TraceStatus::Ok;
                entry.note = "Word \"" + word + "\"";
            } else {
                entry.status = TraceStatus::Warning;
                entry.note = "Warning: this cell has no word value and no letter/number "
                             "sequence is open (letter/number cannot be used without a "
                             "sequence start)";
            }
        }

        result.trace.push_back(entry);
    }

    flush();

    for (size_t i = 0; i < result.tokens.size(); ++i) {
        if (i) result.finalText += ' ';
        result.finalText += result.tokens[i].text;
    }
    return result;
}

std::string formatTrace(const DecodeResult& result) {
    std::string out;
    for (const TraceEntry& t : result.trace) {
        const char* status = t.status == TraceStatus::Ok
                                 ? "ok"
                                 : (t.status == TraceStatus::Warning ? "warn" : "error");
        char prefix[64];
        std::snprintf(prefix, sizeof(prefix), "L%02d  [%-5s] ", t.line, status);
        out += prefix;
        out += t.raw;
        if (!t.decrypted.empty()) {
            out += " -> ";
            out += t.decrypted;
        }
        out += " | ";
        if (t.hasLookup) {
            char loc[96];
            std::snprintf(loc, sizeof(loc), "Page %02d, Row %d, Col %d | ", t.pageNumber,
                          t.row, t.col);
            out += loc;
        }
        out += t.note;
        out += "\n";
    }
    for (const std::string& m : result.messages) {
        out += "       [warn]  ";
        out += m;
        out += "\n";
    }
    if (out.empty()) {
        out = "No codes were entered.\n";
    }
    return out;
}

std::string formatResult(const DecodeResult& result) {
    std::string out = "Tokens:\n";
    if (result.tokens.empty()) {
        out += "  (none)\n";
    } else {
        for (const OutputToken& token : result.tokens) {
            const char* label = token.type == TokenType::Word
                                    ? "[word]"
                                    : (token.type == TokenType::CharSeq ? "[char seq]"
                                                                        : "[number seq]");
            char prefix[48];
            std::snprintf(prefix, sizeof(prefix), "  %-13s ", label);
            out += prefix;
            out += token.text;
            out += "\n";
        }
    }
    out += "\nFinal message:\n";
    out += result.finalText.empty() ? "(empty)" : result.finalText;
    out += "\n";
    return out;
}

CellKind cellKindFromId(const std::string& id) {
    if (id == "word") return CellKind::Word;
    if (id == "letter") return CellKind::Letter;
    if (id == "number") return CellKind::Number;
    if (id == "start_number") return CellKind::StartNumber;
    if (id == "start_char") return CellKind::StartChar;
    if (id == "empty") return CellKind::Empty;
    return CellKind::Empty;
}

// ---------------------------------------------------------------------------
// Demo data
// ---------------------------------------------------------------------------

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

Book makeDemoBook() {
    static const char* const kWords[] = {
        "THE",   "OF",    "AND",   "TO",    "IN",    "IS",     "FOR",   "WITH",
        "ON",    "THAT",  "BY",    "AT",    "FROM",  "AS",     "IT",    "HE",
        "WAS",   "ARE",   "BE",    "OR",    "HIS",   "AN",     "WHICH", "THIS",
        "ALSO",  "BOOK",  "PAGE",  "ROW",   "COLUMN","CODE",   "CIPHER","SECRET",
        "KEY",   "WORD",  "LETTER","NUMBER","READ",  "FIND",   "OPEN",  "LOOK",
        "TIME",  "LIFE",  "HAND",  "ROAD",  "CITY",  "HOUSE",  "WATER", "LIGHT",
        "NIGHT", "STORY",
    };
    const size_t wordCount = sizeof(kWords) / sizeof(kWords[0]);

    Book book;
    for (int page = 0; page < kPageCount; ++page) {
        for (int row = 0; row < kRows; ++row) {
            for (int col = 0; col < kCols; ++col) {
                const int idx = cellIndex(page, row, col);
                const uint32_t h = hash32(static_cast<uint32_t>(idx) + 0x9e3779b9U);
                Cell& cell = book.at(page, row, col);

                // Every cell carries a letter, a word and a number at once.
                cell.word = kWords[(h >> 16) % wordCount];
                cell.letter.assign(1, static_cast<char>('A' + ((h >> 20) % 26U)));
                cell.number.assign(1, static_cast<char>('0' + ((h >> 24) % 10U)));
                if (idx > 0 && idx % 53 == 7) {
                    cell.marker = Marker::StartNumber;
                } else if (idx > 0 && idx % 67 == 11) {
                    cell.marker = Marker::StartChar;
                }
                normalizeCell(cell);
            }
        }
    }

    // The demo path on page index 0 (page 01) decodes to:
    //   THE SECRET HELLO IS 2026
    auto put = [&book](int row, int col, Cell cell) {
        normalizeCell(cell);
        book.at(0, row, col) = std::move(cell);
    };
    auto wordCell = [](const char* word) {
        Cell c;
        c.word = word;
        return c;
    };
    auto letterCell = [](const char* letter) {
        Cell c;
        c.letter = letter;
        return c;
    };
    auto numberCell = [](const char* number) {
        Cell c;
        c.number = number;
        return c;
    };
    put(0, 0, wordCell("THE"));
    put(0, 1, wordCell("SECRET"));
    {
        Cell c;
        c.marker = Marker::StartChar;
        put(0, 2, c);
    }
    put(0, 3, letterCell("H"));
    put(0, 4, letterCell("E"));
    put(0, 5, letterCell("L"));
    put(0, 6, letterCell("L"));
    put(0, 7, letterCell("O"));
    put(0, 8, wordCell("IS"));
    {
        Cell c;
        c.marker = Marker::StartNumber;
        put(0, 9, c);
    }
    put(1, 0, numberCell("2"));
    put(1, 1, numberCell("0"));
    put(1, 2, numberCell("2"));
    put(1, 3, numberCell("6"));

    return book;
}

std::vector<std::string> demoLookupCodes() {
    static const int kPath[][2] = {
        {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7},
        {0, 8}, {0, 9}, {1, 0}, {1, 1}, {1, 2}, {1, 3},
    };
    std::vector<std::string> codes;
    const int pageNumber = pageNumberForIndex(0);  // page 1
    for (const auto& rc : kPath) {
        codes.push_back(formatLookupCode(rc[0], rc[1], pageNumber));
    }
    return codes;
}

static std::string joinCodes(const std::vector<std::string>& codes) {
    std::string out;
    for (const std::string& code : codes) {
        if (!out.empty()) out.push_back('\n');
        out += code;
    }
    return out;
}

std::string encryptLookupCodes(const std::vector<std::string>& lookupCodes,
                               const Settings& settings, bool* ok) {
    if (ok) *ok = true;

    int rowSource[kRows];
    int colSource[kCols];
    int pageSource[kPageCount + 1];
    std::fill(std::begin(rowSource), std::end(rowSource), -1);
    std::fill(std::begin(colSource), std::end(colSource), -1);
    std::fill(std::begin(pageSource), std::end(pageSource), -1);

    for (int raw = 0; raw < 10; ++raw) {
        const int row = settings.rowMap.to[static_cast<size_t>(raw)];
        if (row >= 0 && row < kRows && rowSource[row] < 0) rowSource[row] = raw;
        const int col = settings.colMap.to[static_cast<size_t>(raw)];
        if (col >= 0 && col < kCols && colSource[col] < 0) colSource[col] = raw;
    }
    for (int code = 0; code < PageMap::kCodeCount; ++code) {
        const int page = settings.pageMap.to[static_cast<size_t>(code)];
        if (page >= 1 && page <= kPageCount && pageSource[page] < 0) {
            pageSource[page] = code;
        }
    }

    std::string out;
    for (const std::string& code : lookupCodes) {
        bool allDigits = code.size() == 4;
        for (char c : code) {
            if (c < '0' || c > '9') allDigits = false;
        }
        if (!allDigits) {
            if (!out.empty()) out.push_back('\n');
            out += code;
            continue;
        }
        const int row = code[0] - '0';
        const int col = code[1] - '0';
        const int page = (code[2] - '0') * 10 + (code[3] - '0');
        if (rowSource[row] < 0 || colSource[col] < 0 || page < 1 || page > kPageCount ||
            pageSource[page] < 0) {
            if (ok) *ok = false;
            return joinCodes(lookupCodes);
        }
        if (!out.empty()) out.push_back('\n');
        out.push_back(static_cast<char>('0' + rowSource[row]));
        out.push_back(static_cast<char>('0' + colSource[col]));
        out.push_back(static_cast<char>('0' + pageSource[page] / 10));
        out.push_back(static_cast<char>('0' + pageSource[page] % 10));
    }
    return out;
}

std::string demoEncryptedCodes(const Settings& settings, bool* ok) {
    return encryptLookupCodes(demoLookupCodes(), settings, ok);
}

}  // namespace omarbook
