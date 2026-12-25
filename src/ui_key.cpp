// ui_key.cpp - Decryption tables page: row table, column table and direct page table.
#include "ui.h"

#include <algorithm>

namespace ui {

namespace {

std::wstring TrimWide(const std::wstring& text) {
    size_t a = 0;
    size_t b = text.size();
    while (a < b && (text[a] == L' ' || text[a] == L'\t' || text[a] == L'\r' || text[a] == L'\n')) {
        ++a;
    }
    while (b > a && (text[b - 1] == L' ' || text[b - 1] == L'\t' || text[b - 1] == L'\r' ||
                     text[b - 1] == L'\n')) {
        --b;
    }
    return text.substr(a, b - a);
}

std::wstring PageCodeText(int code) {
    return Pad2W(code);
}

}  // namespace

void CreateKeyPage(HINSTANCE hInst) {
    (void)hInst;
    const wchar_t* intro =
        L"Codes have the form ABCD: A = row digit, B = column digit, CD = two-digit page code.\n"
        L"Row table: input digit A -> row 0-9.   Column table: input digit B -> column 0-9.\n"
        L"Page table: two-digit code CD (00-99) -> page number 1-20; leave blank if not mapped.";
    g.lblKeyIntro = MakeControl(L"STATIC", intro, WS_VISIBLE | SS_LEFT, 0, g.pageKey,
                                IDC_LBL_KEY_INTRO, g.fontUi);

    // Row digit substitution table: raw A (0-9) -> row (0-9).
    g.lblRowTable = MakeControl(L"STATIC",
                                L"Row substitution (input digit A -> row 0-9):",
                                WS_VISIBLE | SS_LEFT, 0, g.pageKey, IDC_LBL_ROW_TABLE, g.fontUiBold);
    for (int i = 0; i < 10; ++i) {
        const std::wstring label(1, static_cast<wchar_t>(L'0' + i));
        g.rowLabels[i] = MakeControl(L"STATIC", label.c_str(), WS_VISIBLE | SS_CENTER, 0,
                                     g.pageKey, IDC_ROW_LABEL_BASE + i, g.fontGridSmall);
        const std::wstring value(1, static_cast<wchar_t>(
                                         L'0' + g.settings.rowMap.to[static_cast<size_t>(i)]));
        g.rowEdits[i] = MakeControl(
            L"EDIT", value.c_str(),
            WS_VISIBLE | WS_TABSTOP | ES_CENTER | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
            g.pageKey, IDC_ROW_EDIT_BASE + i, g.fontUiBold);
        SendMessageW(g.rowEdits[i], EM_SETLIMITTEXT, 1, 0);
    }

    // Column digit substitution table: raw B (0-9) -> column (0-9).
    g.lblColTable = MakeControl(L"STATIC",
                                L"Column substitution (input digit B -> column 0-9):",
                                WS_VISIBLE | SS_LEFT, 0, g.pageKey, IDC_LBL_COL_TABLE, g.fontUiBold);
    for (int i = 0; i < 10; ++i) {
        const std::wstring label(1, static_cast<wchar_t>(L'0' + i));
        g.colLabels[i] = MakeControl(L"STATIC", label.c_str(), WS_VISIBLE | SS_CENTER, 0,
                                     g.pageKey, IDC_COL_LABEL_BASE + i, g.fontGridSmall);
        const std::wstring value(1, static_cast<wchar_t>(
                                         L'0' + g.settings.colMap.to[static_cast<size_t>(i)]));
        g.colEdits[i] = MakeControl(
            L"EDIT", value.c_str(),
            WS_VISIBLE | WS_TABSTOP | ES_CENTER | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
            g.pageKey, IDC_COL_EDIT_BASE + i, g.fontUiBold);
        SendMessageW(g.colEdits[i], EM_SETLIMITTEXT, 1, 0);
    }

    // Direct page substitution table: raw two-digit code CD (00-99) -> page 1-20.
    g.lblPageTable = MakeControl(
        L"STATIC",
        L"Page substitution (code CD: tens digit on the left, ones digit across the top -> page "
        L"1-20; blank = not mapped):",
        WS_VISIBLE | SS_LEFT, 0, g.pageKey, IDC_LBL_PAGE_TABLE, g.fontUiBold);
    for (int col = 0; col < 10; ++col) {
        const std::wstring label(1, static_cast<wchar_t>(L'0' + col));
        g.pageColHeaders[col] = MakeControl(L"STATIC", label.c_str(), WS_VISIBLE | SS_CENTER, 0,
                                            g.pageKey, IDC_PAGE_COL_HEADER_BASE + col, g.fontGridSmall);
    }
    for (int row = 0; row < 10; ++row) {
        const std::wstring label(1, static_cast<wchar_t>(L'0' + row));
        g.pageRowLabels[row] = MakeControl(L"STATIC", label.c_str(), WS_VISIBLE | SS_CENTER, 0,
                                           g.pageKey, IDC_PAGE_ROW_LABEL_BASE + row, g.fontGridSmall);
        for (int col = 0; col < 10; ++col) {
            const int code = row * 10 + col;
            const int page = g.settings.pageMap.to[static_cast<size_t>(code)];
            const std::wstring value = page >= 1 ? std::to_wstring(page) : std::wstring();
            g.pageEdits[code] = MakeControl(
                L"EDIT", value.c_str(),
                WS_VISIBLE | WS_TABSTOP | ES_CENTER | ES_NUMBER | ES_AUTOHSCROLL,
                WS_EX_CLIENTEDGE, g.pageKey, IDC_PAGE_EDIT_BASE + code, g.fontUi);
            SendMessageW(g.pageEdits[code], EM_SETLIMITTEXT, 2, 0);
        }
    }

    g.keyPreview = MakeControl(L"STATIC", L"", WS_VISIBLE | SS_LEFT, 0, g.pageKey,
                               IDC_KEY_PREVIEW, g.fontUiBold);
    g.btnSaveKey = MakeControl(L"BUTTON", L"Save tables", WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                               0, g.pageKey, IDC_BTN_SAVE_KEY, g.fontUi);
    g.btnResetKey = MakeControl(L"BUTTON", L"Reset all to identity (0-9 / pages 01-20)",
                                WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, g.pageKey,
                                IDC_BTN_RESET_KEY, g.fontUi);

    const wchar_t* note =
        L"Notes:\n"
        L"- The three tables are stored in the SQLite database (settings table).\n"
        L"- Row and column entries must be one digit 0-9. Page entries must be 1-20, or blank for "
        L"not mapped.\n"
        L"- Demo codes are encrypted by inverting these tables when possible; if a needed row, "
        L"column or page has no source code, demo codes are inserted unencrypted.";
    g.lblKeyNote = MakeControl(L"STATIC", note, WS_VISIBLE | SS_LEFT, 0, g.pageKey,
                               IDC_LBL_KEY_NOTE, g.fontUi);
}

void LayoutKeyPage() {
    if (!g.pageKey) return;
    RECT rc;
    GetClientRect(g.pageKey, &rc);
    const int W = rc.right;
    const int H = rc.bottom;
    const int m = S(14);

    int y = m;
    MoveWindow(g.lblKeyIntro, m, y, std::max(S(200), W - 2 * m), S(58), TRUE);
    y += S(64);

    auto layoutDigitTable = [&](int x, int tableY, int width, HWND label, HWND* labels,
                                HWND* edits) -> int {
        MoveWindow(label, x, tableY, width, S(18), TRUE);
        const int cellW = std::max(S(24), width / 10);
        const int editW = S(28);
        for (int i = 0; i < 10; ++i) {
            MoveWindow(labels[i], x + i * cellW, tableY + S(19), cellW, S(14), TRUE);
            const int ex = x + i * cellW + std::max(0, (cellW - editW) / 2);
            MoveWindow(edits[i], ex, tableY + S(34), editW, S(22), TRUE);
        }
        return tableY + S(60);
    };

    const int gap = S(14);
    const int half = (W - 2 * m - gap) / 2;
    if (half >= S(220)) {
        const int yAfter = layoutDigitTable(m, y, half, g.lblRowTable, g.rowLabels, g.rowEdits);
        layoutDigitTable(m + half + gap, y, W - 2 * m - half - gap, g.lblColTable, g.colLabels,
                         g.colEdits);
        y = yAfter + S(10);
    } else {
        y = layoutDigitTable(m, y, W - 2 * m, g.lblRowTable, g.rowLabels, g.rowEdits) + S(6);
        y = layoutDigitTable(m, y, W - 2 * m, g.lblColTable, g.colLabels, g.colEdits) + S(10);
    }

    MoveWindow(g.lblPageTable, m, y, std::max(S(200), W - 2 * m), S(18), TRUE);
    y += S(22);
    const int rowLabelW = S(22);
    const int maxGridW = std::max(S(200), W - 2 * m);
    const int colW = std::max(S(26), std::min(S(38), (maxGridW - rowLabelW) / 10));
    const int gridX = m;
    for (int col = 0; col < 10; ++col) {
        MoveWindow(g.pageColHeaders[col], gridX + rowLabelW + col * colW, y, colW, S(14), TRUE);
    }
    y += S(17);

    // Reserve room below the page table for the preview, buttons and note.
    int rowH = S(24);
    const int remaining = H - y - S(120);
    if (remaining > 0) {
        rowH = std::max(S(20), std::min(S(26), remaining / 10));
    }
    const int editW = std::max(S(22), colW - S(4));
    for (int row = 0; row < 10; ++row) {
        const int rowY = y + row * rowH;
        MoveWindow(g.pageRowLabels[row], gridX, rowY, rowLabelW, rowH, TRUE);
        for (int col = 0; col < 10; ++col) {
            const int code = row * 10 + col;
            MoveWindow(g.pageEdits[code], gridX + rowLabelW + col * colW + (colW - editW) / 2,
                       rowY, editW, std::max(S(18), rowH - S(3)), TRUE);
        }
    }
    y += 10 * rowH;

    y += S(8);
    MoveWindow(g.keyPreview, m, y, std::max(S(200), W - 2 * m), S(22), TRUE);
    y += S(30);
    MoveWindow(g.btnSaveKey, m, y, S(130), S(30), TRUE);
    MoveWindow(g.btnResetKey, m + S(140), y, S(250), S(30), TRUE);
    y += S(38);
    MoveWindow(g.lblKeyNote, m, y, std::max(S(200), W - 2 * m),
               std::max(S(30), H - m - y), TRUE);
}

void UpdateKeyPreview() {
    if (!g.keyPreview) return;
    const int row = g.settings.rowMap.to[1];  // input digit A = 1
    const int col = g.settings.colMap.to[2];  // input digit B = 2
    const int pageCode = 34;                  // input digits CD = 34
    const int page = g.settings.pageMap.to[static_cast<size_t>(pageCode)];

    std::wstring text = L"Preview for encrypted 1234: ";
    if (row >= 0 && row < omarbook::kRows) {
        text += L"Row " + std::to_wstring(row);
    } else {
        text += L"Row (invalid)";
    }
    text += L", ";
    if (col >= 0 && col < omarbook::kCols) {
        text += L"Column " + std::to_wstring(col);
    } else {
        text += L"Column (invalid)";
    }
    text += L", Page ";
    if (page >= 1 && page <= omarbook::kPageCount) {
        text += Pad2W(page);
    } else {
        text += L"(code 34 is not mapped)";
    }
    SetWindowTextW(g.keyPreview, text.c_str());
}

void OnSaveKeyClicked() {
    if (!g.db) return;
    omarbook::Settings next;

    for (int i = 0; i < 10; ++i) {
        const std::wstring t = TrimWide(GetEditText(g.rowEdits[i]));
        if (t.size() != 1 || t[0] < L'0' || t[0] > L'9') {
            const std::wstring message =
                L"Row substitution for input digit " + std::to_wstring(i) +
                L" must be a single digit 0-9.";
            MessageBoxW(g.mainWnd, message.c_str(), L"Invalid row table",
                        MB_OK | MB_ICONWARNING);
            SetFocus(g.rowEdits[i]);
            return;
        }
        next.rowMap.to[static_cast<size_t>(i)] = t[0] - L'0';
        if (t != GetEditText(g.rowEdits[i])) SetWindowTextW(g.rowEdits[i], t.c_str());
    }

    for (int i = 0; i < 10; ++i) {
        const std::wstring t = TrimWide(GetEditText(g.colEdits[i]));
        if (t.size() != 1 || t[0] < L'0' || t[0] > L'9') {
            const std::wstring message =
                L"Column substitution for input digit " + std::to_wstring(i) +
                L" must be a single digit 0-9.";
            MessageBoxW(g.mainWnd, message.c_str(), L"Invalid column table",
                        MB_OK | MB_ICONWARNING);
            SetFocus(g.colEdits[i]);
            return;
        }
        next.colMap.to[static_cast<size_t>(i)] = t[0] - L'0';
        if (t != GetEditText(g.colEdits[i])) SetWindowTextW(g.colEdits[i], t.c_str());
    }

    for (int code = 0; code < omarbook::PageMap::kCodeCount; ++code) {
        const std::wstring t = TrimWide(GetEditText(g.pageEdits[code]));
        if (t.empty()) {
            next.pageMap.to[static_cast<size_t>(code)] = -1;
            continue;
        }
        bool digits = t.size() <= 2;
        int value = 0;
        for (wchar_t c : t) {
            if (c < L'0' || c > L'9') {
                digits = false;
                break;
            }
            value = value * 10 + static_cast<int>(c - L'0');
        }
        if (!digits || value < 1 || value > omarbook::kPageCount) {
            const std::wstring message =
                L"Page code " + PageCodeText(code) +
                L" must map to a page number from 1 to 20, or be left blank (not mapped).";
            MessageBoxW(g.mainWnd, message.c_str(), L"Invalid page table",
                        MB_OK | MB_ICONWARNING);
            SetFocus(g.pageEdits[code]);
            return;
        }
        next.pageMap.to[static_cast<size_t>(code)] = value;
        const std::wstring normalized = std::to_wstring(value);
        if (normalized != GetEditText(g.pageEdits[code])) {
            SetWindowTextW(g.pageEdits[code], normalized.c_str());
        }
    }

    std::string error;
    if (!g.db->saveSettings(next, error)) {
        const std::wstring message =
            L"Could not save the substitution tables:\n" + Utf8ToWide(error);
        MessageBoxW(g.mainWnd, message.c_str(), L"Database Error", MB_OK | MB_ICONERROR);
        return;
    }
    g.settings = next;
    UpdateKeyPreview();
    ClearDecodeOutput();

    int mapped = 0;
    for (int v : g.settings.pageMap.to) {
        if (v >= 1 && v <= omarbook::kPageCount) ++mapped;
    }
    g.statusNote = L"Substitution tables saved (" + std::to_wstring(mapped) +
                   L" page codes mapped)";
    UpdateStatus();
}

void OnResetKeyClicked() {
    {
        UiGuard guard;
        for (int i = 0; i < 10; ++i) {
            const std::wstring digit(1, static_cast<wchar_t>(L'0' + i));
            SetWindowTextW(g.rowEdits[i], digit.c_str());
            SetWindowTextW(g.colEdits[i], digit.c_str());
        }
        for (int code = 0; code < omarbook::PageMap::kCodeCount; ++code) {
            const int page = (code >= 1 && code <= omarbook::kPageCount) ? code : -1;
            const std::wstring value = page >= 1 ? std::to_wstring(page) : std::wstring();
            SetWindowTextW(g.pageEdits[code], value.c_str());
        }
    }
    OnSaveKeyClicked();
}

}  // namespace ui
