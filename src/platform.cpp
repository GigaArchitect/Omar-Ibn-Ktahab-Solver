// platform.cpp - Win32 file/path helpers and headless decode mode.
#include "winpre.h"

#include "platform.h"
#include "core.h"
#include "database.h"

#include <algorithm>

namespace platform {

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                      nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string utf8(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), &utf8[0], n,
                        nullptr, nullptr);
    return utf8;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                                      nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring wide(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &wide[0], n);
    return wide;
}

bool ReadFileBytes(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    char buffer[65536];
    DWORD read = 0;
    bool ok = true;
    for (;;) {
        if (!ReadFile(file, buffer, sizeof(buffer), &read, nullptr)) {
            ok = false;
            break;
        }
        if (read == 0) break;
        out.append(buffer, read);
    }
    CloseHandle(file);
    return ok;
}

bool WriteFileBytes(const std::wstring& path, const std::string& data) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const char* cursor = data.data();
    size_t remaining = data.size();
    bool ok = true;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(remaining, 1u << 20));
        DWORD written = 0;
        if (!WriteFile(file, cursor, chunk, &written, nullptr) || written == 0) {
            ok = false;
            break;
        }
        cursor += written;
        remaining -= written;
    }
    CloseHandle(file);
    return ok;
}

std::wstring ExeDirectory() {
    wchar_t buffer[32768];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, 32768);
    if (n == 0 || n >= 32768) return std::wstring(L".");
    std::wstring path(buffer, n);
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring(L".") : path.substr(0, pos);
}

std::wstring JoinPath(const std::wstring& directory, const std::wstring& name) {
    if (directory.empty()) return name;
    const wchar_t last = directory.back();
    if (last == L'\\' || last == L'/') return directory + name;
    return directory + L"\\" + name;
}

std::wstring LocalAppDataDbPath() {
    wchar_t buffer[32768];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, 32768);
    if (n == 0 || n >= 32768) return std::wstring();
    const std::wstring dir = JoinPath(std::wstring(buffer, n), L"OmarBookCipher");
    CreateDirectoryW(dir.c_str(), nullptr);
    return JoinPath(dir, L"book.db");
}

int RunCliDecode(const std::wstring& dbPath, const std::wstring& inputPath,
                 const std::wstring& outputPath) {
    std::string input;
    if (!ReadFileBytes(inputPath, input)) {
        WriteFileBytes(outputPath, "ERROR: cannot read input file.\n");
        return 2;
    }

    omarbook::Database database;
    std::string error;
    if (!database.open(WideToUtf8(dbPath), error)) {
        WriteFileBytes(outputPath, "ERROR: cannot open database: " + error + "\n");
        return 2;
    }
    omarbook::Book book;
    omarbook::Settings settings;
    if (!database.loadBook(book, error) || !database.loadSettings(settings, error)) {
        WriteFileBytes(outputPath, "ERROR: cannot load database: " + error + "\n");
        return 2;
    }

    const omarbook::DecodeResult result = omarbook::decode(input, book, settings);
    const std::string output = omarbook::formatTrace(result) + "\n" + omarbook::formatResult(result);
    if (!WriteFileBytes(outputPath, output)) return 2;
    return 0;
}

}  // namespace platform
