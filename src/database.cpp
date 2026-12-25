// database.cpp - SQLite persistence implementation.
#include "database.h"

#include <sqlite3.h>

namespace omarbook {

namespace {

const char* kSchemaSql =
    "CREATE TABLE IF NOT EXISTS cells ("
    "  page INTEGER NOT NULL,"
    "  row_index INTEGER NOT NULL,"
    "  col_index INTEGER NOT NULL,"
    "  kind TEXT NOT NULL,"
    "  value TEXT NOT NULL DEFAULT '',"
    "  letter TEXT NOT NULL DEFAULT '',"
    "  word TEXT NOT NULL DEFAULT '',"
    "  number TEXT NOT NULL DEFAULT '',"
    "  marker TEXT NOT NULL DEFAULT 'none',"
    "  PRIMARY KEY (page, row_index, col_index)"
    ");"
    "CREATE TABLE IF NOT EXISTS settings ("
    "  key TEXT PRIMARY KEY,"
    "  value TEXT NOT NULL"
    ");";

std::string lastError(sqlite3* db) {
    return db ? std::string(sqlite3_errmsg(db)) : std::string("database is not open");
}

bool hasCellColumn(sqlite3* db, const char* name) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "PRAGMA table_info(cells)", -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }
    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* col = sqlite3_column_text(stmt, 1);
        if (col && std::string(reinterpret_cast<const char*>(col)) == name) {
            found = true;
            break;
        }
    }
    sqlite3_finalize(stmt);
    return found;
}

bool migrateCells(sqlite3* db, std::string& error) {
    const char* columns[] = {"letter", "word", "number", "marker"};
    for (const char* col : columns) {
        if (hasCellColumn(db, col)) continue;
        const std::string defaultSql =
            std::string(col) == "marker" ? "'none'" : "''";
        const std::string sql =
            std::string("ALTER TABLE cells ADD COLUMN ") + col +
            " TEXT NOT NULL DEFAULT " + defaultSql;
        char* message = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &message) != SQLITE_OK) {
            error = message ? std::string(message) : lastError(db);
            if (message) sqlite3_free(message);
            return false;
        }
        if (message) sqlite3_free(message);
    }
    // Populate the new columns from legacy kind/value rows.
    const char* backfill =
        "UPDATE cells SET "
        "  letter = CASE WHEN (letter = '' AND word = '' AND number = '') "
        "                  AND kind IN ('letter', 'start_char') THEN value ELSE letter END, "
        "  word = CASE WHEN (letter = '' AND word = '' AND number = '') "
        "                AND kind = 'word' THEN value ELSE word END, "
        "  number = CASE WHEN (letter = '' AND word = '' AND number = '') "
        "                  AND kind IN ('number', 'start_number') THEN value ELSE number END, "
        "  marker = CASE WHEN (marker = 'none' OR marker = '') AND kind = 'start_number' "
        "                  THEN 'start_number' "
        "                WHEN (marker = 'none' OR marker = '') AND kind = 'start_char' "
        "                  THEN 'start_char' "
        "                WHEN marker = '' THEN 'none' "
        "                ELSE marker END";
    char* message = nullptr;
    if (sqlite3_exec(db, backfill, nullptr, nullptr, &message) != SQLITE_OK) {
        error = message ? std::string(message) : lastError(db);
        if (message) sqlite3_free(message);
        return false;
    }
    if (message) sqlite3_free(message);
    return true;
}

std::string columnText(sqlite3_stmt* stmt, int column) {
    const unsigned char* text = sqlite3_column_text(stmt, column);
    if (!text) return std::string();
    const int bytes = sqlite3_column_bytes(stmt, column);
    return std::string(reinterpret_cast<const char*>(text), static_cast<size_t>(bytes));
}

void bindText(sqlite3_stmt* stmt, int index, const std::string& value) {
    sqlite3_bind_text(stmt, index, value.c_str(), static_cast<int>(value.size()),
                      SQLITE_TRANSIENT);
}

}  // namespace

Database::~Database() {
    close();
}

bool Database::exec(const char* sql, std::string& error) {
    char* message = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &message);
    if (rc != SQLITE_OK) {
        error = message ? std::string(message) : lastError(db_);
        if (message) sqlite3_free(message);
        return false;
    }
    if (message) sqlite3_free(message);
    return true;
}

bool Database::open(const std::string& utf8Path, std::string& error) {
    close();
    error.clear();
    if (utf8Path.empty()) {
        error = "database path is empty";
        return false;
    }

    sqlite3* db = nullptr;
    const int rc = sqlite3_open_v2(utf8Path.c_str(), &db,
                                   SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (rc != SQLITE_OK) {
        error = db ? lastError(db) : "cannot open database";
        if (db) sqlite3_close(db);
        return false;
    }
    sqlite3_busy_timeout(db, 3000);

    db_ = db;
    path_ = utf8Path;

    if (!exec(kSchemaSql, error) || !migrateCells(db_, error)) {
        close();
        return false;
    }
    return true;
}

void Database::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
    path_.clear();
}

bool Database::loadBook(Book& book, std::string& error) {
    error.clear();
    if (!db_) {
        error = "database is not open";
        return false;
    }
    book = Book{};

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT page, row_index, col_index, kind, value, letter, word, number, marker "
        "FROM cells";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = lastError(db_);
        return false;
    }

    bool ok = true;
    int rc = SQLITE_ROW;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const int page = sqlite3_column_int(stmt, 0);
        const int row = sqlite3_column_int(stmt, 1);
        const int col = sqlite3_column_int(stmt, 2);
        if (!validCoords(page, row, col)) continue;  // ignore out-of-range rows
        Cell& cell = book.at(page, row, col);
        cell.letter = columnText(stmt, 5);
        cell.word = columnText(stmt, 6);
        cell.number = columnText(stmt, 7);
        cell.marker = markerFromId(columnText(stmt, 8));
        if (cell.isEmpty() && cell.marker == Marker::None) {
            // Fallback for legacy rows whose kind/value were not split yet.
            const CellKind kind = cellKindFromId(columnText(stmt, 3));
            const std::string value = columnText(stmt, 4);
            if (kind == CellKind::Word) cell.word = value;
            else if (kind == CellKind::Letter) cell.letter = value;
            else if (kind == CellKind::Number) cell.number = value;
        }
        normalizeCell(cell);
    }
    if (rc != SQLITE_DONE) {
        error = lastError(db_);
        ok = false;
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool Database::saveCell(int page, int row, int col, const Cell& inCell, std::string& error) {
    error.clear();
    if (!db_) {
        error = "database is not open";
        return false;
    }
    if (!validCoords(page, row, col)) {
        error = "invalid cell coordinates";
        return false;
    }

    Cell cell = inCell;
    normalizeCell(cell);
    sqlite3_stmt* stmt = nullptr;
    if (cell.isEmpty()) {
        const char* sql =
            "DELETE FROM cells WHERE page = ?1 AND row_index = ?2 AND col_index = ?3";
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            error = lastError(db_);
            return false;
        }
        sqlite3_bind_int(stmt, 1, page);
        sqlite3_bind_int(stmt, 2, row);
        sqlite3_bind_int(stmt, 3, col);
    } else {
        const char* sql =
            "INSERT INTO cells "
            "  (page, row_index, col_index, kind, value, letter, word, number, marker) "
            "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9) "
            "ON CONFLICT(page, row_index, col_index) DO UPDATE SET "
            "  kind = excluded.kind, value = excluded.value, "
            "  letter = excluded.letter, word = excluded.word, "
            "  number = excluded.number, marker = excluded.marker";
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            error = lastError(db_);
            return false;
        }
        sqlite3_bind_int(stmt, 1, page);
        sqlite3_bind_int(stmt, 2, row);
        sqlite3_bind_int(stmt, 3, col);
        bindText(stmt, 4, cellKindId(cell.kind));
        bindText(stmt, 5, cell.value);
        bindText(stmt, 6, cell.letter);
        bindText(stmt, 7, cell.word);
        bindText(stmt, 8, cell.number);
        bindText(stmt, 9, markerId(cell.marker));
    }

    const int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) error = lastError(db_);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool Database::saveCell(int page, int row, int col, CellKind kind, const std::string& value,
                        std::string& error) {
    Cell cell;
    cell.kind = kind;
    cell.value = cellKindHasValue(kind) ? value : std::string();
    if (kind == CellKind::Letter || kind == CellKind::StartChar) cell.letter = cell.value;
    else if (kind == CellKind::Number || kind == CellKind::StartNumber) cell.number = cell.value;
    else if (kind == CellKind::Word) cell.word = cell.value;
    if (kind == CellKind::StartChar) cell.marker = Marker::StartChar;
    else if (kind == CellKind::StartNumber) cell.marker = Marker::StartNumber;
    normalizeCell(cell);
    return saveCell(page, row, col, cell, error);
}

bool Database::saveBook(const Book& book, std::string& error) {
    error.clear();
    if (!db_) {
        error = "database is not open";
        return false;
    }
    if (!exec("BEGIN IMMEDIATE", error)) return false;

    if (!exec("DELETE FROM cells", error)) {
        std::string ignored;
        exec("ROLLBACK", ignored);
        return false;
    }

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO cells "
        "  (page, row_index, col_index, kind, value, letter, word, number, marker) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = lastError(db_);
        std::string ignored;
        exec("ROLLBACK", ignored);
        return false;
    }

    bool ok = true;
    for (int page = 0; page < kPageCount && ok; ++page) {
        for (int row = 0; row < kRows && ok; ++row) {
            for (int col = 0; col < kCols && ok; ++col) {
                Cell cell = book.at(page, row, col);
                normalizeCell(cell);
                if (cell.isEmpty()) continue;
                sqlite3_reset(stmt);
                sqlite3_clear_bindings(stmt);
                sqlite3_bind_int(stmt, 1, page);
                sqlite3_bind_int(stmt, 2, row);
                sqlite3_bind_int(stmt, 3, col);
                bindText(stmt, 4, cellKindId(cell.kind));
                bindText(stmt, 5, cell.value);
                bindText(stmt, 6, cell.letter);
                bindText(stmt, 7, cell.word);
                bindText(stmt, 8, cell.number);
                bindText(stmt, 9, markerId(cell.marker));
                if (sqlite3_step(stmt) != SQLITE_DONE) {
                    error = lastError(db_);
                    ok = false;
                }
            }
        }
    }
    sqlite3_finalize(stmt);

    if (ok && !exec("COMMIT", error)) ok = false;
    if (!ok) {
        std::string ignored;
        exec("ROLLBACK", ignored);
    }
    return ok;
}

bool Database::loadSettings(Settings& settings, std::string& error) {
    error.clear();
    settings = Settings{};
    if (!db_) {
        error = "database is not open";
        return false;
    }

    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT key, value FROM settings";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = lastError(db_);
        return false;
    }

    bool hasRow = false;
    bool hasCol = false;
    bool hasPage = false;
    std::string legacyDigitMap;
    bool ok = true;
    int rc = SQLITE_ROW;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const std::string key = columnText(stmt, 0);
        const std::string value = columnText(stmt, 1);
        if (key == "row_map") {
            DigitMap parsed;
            if (DigitMap::fromString(value, parsed)) {
                settings.rowMap = parsed;
                hasRow = true;
            }
        } else if (key == "col_map") {
            DigitMap parsed;
            if (DigitMap::fromString(value, parsed)) {
                settings.colMap = parsed;
                hasCol = true;
            }
        } else if (key == "page_map") {
            PageMap parsed;
            if (PageMap::fromString(value, parsed)) {
                settings.pageMap = parsed;
                hasPage = true;
            }
        } else if (key == "digit_map") {
            // Older databases stored a single digit map used for all digits.
            legacyDigitMap = value;
        }
    }
    if (rc != SQLITE_DONE) {
        error = lastError(db_);
        ok = false;
    }
    sqlite3_finalize(stmt);

    // Migrate legacy single-digit-map settings: use it for rows and columns,
    // and derive a direct page table from it.
    if (ok && !legacyDigitMap.empty()) {
        DigitMap legacy;
        if (DigitMap::fromString(legacyDigitMap, legacy)) {
            if (!hasRow) settings.rowMap = legacy;
            if (!hasCol) settings.colMap = legacy;
            if (!hasPage) settings.pageMap = PageMap::fromLegacyDigitMap(legacy);
        }
    }
    return ok;
}

bool Database::upsertSetting(const char* key, const std::string& value, std::string& error) {
    error.clear();
    if (!db_) {
        error = "database is not open";
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO settings (key, value) VALUES (?1, ?2) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        error = lastError(db_);
        return false;
    }
    bindText(stmt, 1, std::string(key));
    bindText(stmt, 2, value);
    const int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) error = lastError(db_);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool Database::saveSettings(const Settings& settings, std::string& error) {
    error.clear();
    if (!db_) {
        error = "database is not open";
        return false;
    }
    if (!exec("BEGIN IMMEDIATE", error)) return false;
    bool ok = upsertSetting("row_map", settings.rowMap.toString(), error);
    if (ok) ok = upsertSetting("col_map", settings.colMap.toString(), error);
    if (ok) ok = upsertSetting("page_map", settings.pageMap.toString(), error);
    if (ok) ok = exec("DELETE FROM settings WHERE key IN ('digit_map', 'page_base')", error);
    if (ok) {
        ok = exec("COMMIT", error);
    } else {
        std::string ignored;
        exec("ROLLBACK", ignored);
    }
    return ok;
}

int Database::filledCellCount(std::string* error) {
    if (error) error->clear();
    if (!db_) {
        if (error) *error = "database is not open";
        return -1;
    }
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT COUNT(*) FROM cells WHERE kind <> 'empty' OR letter <> '' "
        "OR word <> '' OR number <> '' OR marker <> 'none'";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        if (error) *error = lastError(db_);
        return -1;
    }
    int count = -1;
    if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
    else if (error) *error = lastError(db_);
    sqlite3_finalize(stmt);
    return count;
}

}  // namespace omarbook
