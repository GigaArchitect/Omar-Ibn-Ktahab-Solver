// database.h - Small SQLite persistence layer (WAL-free, single file).
#pragma once

#include <string>

#include "core.h"

struct sqlite3;

namespace omarbook {

class Database {
public:
    Database() = default;
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    // Opens (or creates) the SQLite file and ensures the schema exists.
    // On failure, the previous state is closed and error describes the problem.
    bool open(const std::string& utf8Path, std::string& error);
    void close();
    bool isOpen() const { return db_ != nullptr; }
    const std::string& path() const { return path_; }

    bool loadBook(Book& book, std::string& error);
    // Saves all three values (letter, word, number) and the sequence marker.
    bool saveCell(int page, int row, int col, const Cell& cell, std::string& error);
    // Legacy single-value overload; builds a Cell from kind and value.
    bool saveCell(int page, int row, int col, CellKind kind, const std::string& value,
                  std::string& error);
    // Replaces every cell in the database with the contents of book (transaction).
    bool saveBook(const Book& book, std::string& error);

    bool loadSettings(Settings& settings, std::string& error);
    bool saveSettings(const Settings& settings, std::string& error);

    // Number of non-empty cells currently stored (-1 on SQL error).
    int filledCellCount(std::string* error = nullptr);

private:
    bool exec(const char* sql, std::string& error);
    bool upsertSetting(const char* key, const std::string& value, std::string& error);

    sqlite3* db_ = nullptr;
    std::string path_;
};

}  // namespace omarbook
