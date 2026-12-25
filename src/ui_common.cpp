// ui_common.cpp - Shared UI state helpers.
#include "ui.h"
#include "platform.h"

#include <cwchar>

namespace ui {

AppState g;
const wchar_t* const kPageWindowClass = L"OmarBookCipherPage";

UiGuard::UiGuard() : previous(g.updatingUi) {
    g.updatingUi = true;
}

UiGuard::~UiGuard() {
    g.updatingUi = previous;
}

int S(int logicalPixels) {
    return MulDiv(logicalPixels, g.dpi, 96);
}

HWND MakeControl(const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle,
                 HWND parent, int id, HFONT font) {
    HWND hwnd = CreateWindowExW(exStyle, cls, text, style | WS_CHILD, 0, 0, 10, 10, parent,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g.hInst,
                                nullptr);
    if (hwnd && font) {
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    }
    return hwnd;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    return platform::Utf8ToWide(utf8);
}

std::string WideToUtf8(const std::wstring& wide) {
    return platform::WideToUtf8(wide);
}

std::wstring GetEditText(HWND edit) {
    if (!edit) return std::wstring();
    const int len = GetWindowTextLengthW(edit);
    if (len <= 0) return std::wstring();
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    const int got = GetWindowTextW(edit, &text[0], len + 1);
    text.resize(got > 0 ? static_cast<size_t>(got) : 0);
    return text;
}

std::wstring ToCrLf(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size() + text.size() / 8 + 4);
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        if (c == L'\r') {
            if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            out += L"\r\n";
        } else if (c == L'\n') {
            out += L"\r\n";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

void SetEditTextCrLf(HWND edit, const std::wstring& text) {
    if (!edit) return;
    const std::wstring crlf = ToCrLf(text);
    SetWindowTextW(edit, crlf.c_str());
}

std::wstring Pad2W(int value) {
    wchar_t buf[16];
    std::swprintf(buf, 16, L"%02d", value);
    return std::wstring(buf);
}

void ResetEditCaret(HWND edit) {
    if (!edit) return;
    SendMessageW(edit, EM_SETSEL, 0, 0);
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
}

void UpdateStatus() {
    if (!g.status) return;
    const std::wstring note = g.statusNote.empty() ? std::wstring(L"Ready") : g.statusNote;
    const int count = g.db ? g.db->filledCellCount() : 0;
    const std::wstring dbPath = g.db ? Utf8ToWide(g.db->path()) : std::wstring(L"(no database)");
    const std::wstring text = L" " + note + L"   |   Cells filled: " +
                              std::to_wstring(count) + L" / " +
                              std::to_wstring(omarbook::kCellCount) +
                              L"   |   Pages 01-20 (rows/columns 0-9)   |   DB: " + dbPath;
    SendMessageW(g.status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(text.c_str()));
}

void ClearDecodeOutput() {
    if (g.traceEdit) SetWindowTextW(g.traceEdit, L"");
    if (g.resultEdit) SetWindowTextW(g.resultEdit, L"");
}

void RefreshPageComboLabels() {
    if (!g.pageCombo) return;
    UiGuard guard;
    SendMessageW(g.pageCombo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < omarbook::kPageCount; ++i) {
        const std::wstring label =
            L"Page " + Pad2W(omarbook::pageNumberForIndex(i));
        SendMessageW(g.pageCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    SendMessageW(g.pageCombo, CB_SETCURSEL, static_cast<WPARAM>(g.currentPage), 0);
}

void UpdatePageInfo() {
    if (!g.pageInfo) return;
    int filled = 0;
    for (int row = 0; row < omarbook::kRows; ++row) {
        for (int col = 0; col < omarbook::kCols; ++col) {
            if (!g.book.at(g.currentPage, row, col).isEmpty()) ++filled;
        }
    }
    const std::wstring text = L"Filled on this page: " + std::to_wstring(filled) +
                              L" / 100   |   Code ABCD = Row A, Column B, Page CD (pages 01-20)";
    SetWindowTextW(g.pageInfo, text.c_str());
}

}  // namespace ui
