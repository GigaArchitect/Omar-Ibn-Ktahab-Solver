// platform.h - Win32 file/path helpers and headless decode mode.
#pragma once

#include <string>

namespace platform {

std::string WideToUtf8(const std::wstring& wide);
std::wstring Utf8ToWide(const std::string& utf8);

bool ReadFileBytes(const std::wstring& path, std::string& out);
bool WriteFileBytes(const std::wstring& path, const std::string& data);

std::wstring ExeDirectory();
std::wstring JoinPath(const std::wstring& directory, const std::wstring& name);
std::wstring LocalAppDataDbPath();

// Headless mode: reads inputPath, decodes using the SQLite DB at dbPath, writes
// trace + result to outputPath. Returns 0 on success, non-zero on I/O/SQL error.
int RunCliDecode(const std::wstring& dbPath, const std::wstring& inputPath,
                 const std::wstring& outputPath);

}  // namespace platform
