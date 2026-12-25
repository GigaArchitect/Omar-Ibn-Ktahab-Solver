// ui_editor.cpp - Book Editor page: 10x10 page grid and cell inspector.
#include "ui.h"

#include <algorithm>
#include <vector>

namespace ui {

namespace {

const wchar_t* const kGridClass = L"OmarBookCipherGrid";
const wchar_t* const kMarkerItems[3] = {
    L"None", L"Number seq starts", L"Letter seq starts",
};

struct GridMetrics {
    int x0 = 0;
    int y0 = 0;
    int cellW = 1;
    int cellH = 1;
    int pad = 0;
    int headerW = 0;
    int headerH = 0;
};

GridMetrics GetGridMetrics(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int pad = S(4);
    const int headerW = S(30);
    const int headerH = S(24);
    const int usableW = std::max(10, static_cast<int>(rc.right) - 2 * pad - headerW);
    const int usableH = std::max(10, static_cast<int>(rc.bottom) - 2 * pad - headerH);
    GridMetrics m;
    m.pad = pad;
    m.headerW = headerW;
    m.headerH = headerH;
    m.x0 = pad + headerW;
    m.y0 = pad + headerH;
    m.cellW = std::max(4, usableW / omarbook::kCols);
    m.cellH = std::max(4, usableH / omarbook::kRows);
    return m;
}

void FillSolidRect(HDC dc, const RECT& r, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
}

void DrawCenteredText(HDC dc, const RECT& r, const std::wstring& text, COLORREF color,
                      HFONT font, UINT extraFlags) {
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT rr = r;
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rr,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | extraFlags);
    SelectObject(dc, oldFont);
}

COLORREF CellFillColor(const omarbook::Cell& cell) {
    if (cell.marker == omarbook::Marker::StartNumber) return RGB(237, 233, 254);
    if (cell.marker == omarbook::Marker::StartChar) return RGB(252, 231, 243);
    if (!cell.letter.empty() && !cell.word.empty() && !cell.number.empty()) {
        return RGB(240, 249, 255);
    }
    return RGB(255, 255, 255);
}

void DrawCellLines(HDC dc, const RECT& cellRect, const omarbook::Cell& cell) {
    std::vector<std::wstring> lines;
    std::vector<COLORREF> colors;
    if (cell.marker == omarbook::Marker::StartNumber) {
        lines.push_back(L"NUM START");
        colors.push_back(RGB(91, 33, 182));
    } else if (cell.marker == omarbook::Marker::StartChar) {
        lines.push_back(L"CHAR START");
        colors.push_back(RGB(157, 23, 77));
    }
    if (!cell.word.empty()) {
        lines.push_back(L"W:" + Utf8ToWide(cell.word));
        colors.push_back(RGB(22, 101, 52));
    }
    if (!cell.letter.empty()) {
        lines.push_back(L"L:" + Utf8ToWide(cell.letter));
        colors.push_back(RGB(30, 64, 175));
    }
    if (!cell.number.empty()) {
        lines.push_back(L"N:" + Utf8ToWide(cell.number));
        colors.push_back(RGB(146, 64, 14));
    }
    if (lines.empty()) return;

    RECT textRect = cellRect;
    textRect.left += S(1);
    textRect.right -= S(1);
    const int count = static_cast<int>(lines.size());
    for (int i = 0; i < count; ++i) {
        RECT band{textRect.left, textRect.top + (textRect.bottom - textRect.top) * i / count,
                  textRect.right,
                  textRect.top + (textRect.bottom - textRect.top) * (i + 1) / count};
        DrawCenteredText(dc, band, lines[static_cast<size_t>(i)],
                         colors[static_cast<size_t>(i)], g.fontGridSmall, DT_END_ELLIPSIS);
    }
}

void PaintGrid(HWND hwnd, HDC target) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int W = rc.right;
    const int H = rc.bottom;
    if (W <= 0 || H <= 0) return;

    HDC mem = CreateCompatibleDC(target);
    HBITMAP bmp = CreateCompatibleBitmap(target, W, H);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    FillRect(mem, &rc, GetSysColorBrush(COLOR_BTNFACE));

    const GridMetrics gm = GetGridMetrics(hwnd);
    const int gridW = gm.cellW * omarbook::kCols;
    const int gridH = gm.cellH * omarbook::kRows;

    for (int row = 0; row < omarbook::kRows; ++row) {
        for (int col = 0; col < omarbook::kCols; ++col) {
            RECT cellRect{gm.x0 + col * gm.cellW, gm.y0 + row * gm.cellH,
                          gm.x0 + (col + 1) * gm.cellW, gm.y0 + (row + 1) * gm.cellH};
            const omarbook::Cell& cell = g.book.at(g.currentPage, row, col);
            FillSolidRect(mem, cellRect, CellFillColor(cell));
            DrawCellLines(mem, cellRect, cell);
        }
    }

    const RECT corner{gm.pad, gm.pad, gm.x0, gm.y0};
    FillSolidRect(mem, corner, RGB(226, 232, 240));
    for (int col = 0; col < omarbook::kCols; ++col) {
        RECT hr{gm.x0 + col * gm.cellW, gm.pad, gm.x0 + (col + 1) * gm.cellW, gm.y0};
        FillSolidRect(mem, hr, RGB(226, 232, 240));
        DrawCenteredText(mem, hr, std::to_wstring(col), RGB(51, 65, 85), g.fontUiBold, 0);
    }
    for (int row = 0; row < omarbook::kRows; ++row) {
        RECT hr{gm.pad, gm.y0 + row * gm.cellH, gm.x0, gm.y0 + (row + 1) * gm.cellH};
        FillSolidRect(mem, hr, RGB(226, 232, 240));
        DrawCenteredText(mem, hr, std::to_wstring(row), RGB(51, 65, 85), g.fontUiBold, 0);
    }

    HPEN linePen = CreatePen(PS_SOLID, 1, RGB(203, 213, 225));
    HGDIOBJ oldPen = SelectObject(mem, linePen);
    HGDIOBJ oldBrush = SelectObject(mem, GetStockObject(NULL_BRUSH));
    const int top = gm.pad;
    const int left = gm.pad;
    const int right = gm.x0 + gridW;
    const int bottom = gm.y0 + gridH;
    for (int col = 0; col <= omarbook::kCols; ++col) {
        const int x = gm.x0 + col * gm.cellW;
        MoveToEx(mem, x, top, nullptr);
        LineTo(mem, x, bottom);
    }
    for (int row = 0; row <= omarbook::kRows; ++row) {
        const int y = gm.y0 + row * gm.cellH;
        MoveToEx(mem, left, y, nullptr);
        LineTo(mem, right, y);
    }

    const int selW = std::max(2, S(2));
    HPEN selPen = CreatePen(PS_SOLID, selW, RGB(37, 99, 235));
    SelectObject(mem, selPen);
    RECT sel{gm.x0 + g.selectedCol * gm.cellW + selW / 2 + 1,
             gm.y0 + g.selectedRow * gm.cellH + selW / 2 + 1,
             gm.x0 + (g.selectedCol + 1) * gm.cellW - selW / 2 - 1,
             gm.y0 + (g.selectedRow + 1) * gm.cellH - selW / 2 - 1};
    if (sel.right > sel.left && sel.bottom > sel.top) {
        Rectangle(mem, sel.left, sel.top, sel.right, sel.bottom);
    }

    HPEN borderPen = CreatePen(PS_SOLID, std::max(1, S(1)), RGB(100, 116, 139));
    SelectObject(mem, borderPen);
    Rectangle(mem, left, top, right + 1, bottom + 1);

    SelectObject(mem, oldBrush);
    SelectObject(mem, oldPen);
    DeleteObject(linePen);
    DeleteObject(selPen);
    DeleteObject(borderPen);

    BitBlt(target, 0, 0, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

LRESULT CALLBACK GridProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            PaintGrid(hwnd, dc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            OnGridClick(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

std::wstring SanitizeEdit(HWND edit, int limit, bool digitsOnly) {
    const std::wstring text = GetEditText(edit);
    std::wstring next;
    int kept = 0;
    for (size_t i = 0; i < text.size();) {
        const wchar_t c = text[i];
        size_t units = 1;
        uint32_t codepoint = static_cast<uint32_t>(c);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 &&
            text[i + 1] <= 0xDFFF) {
            units = 2;
            codepoint = 0x10000U +
                        ((static_cast<uint32_t>(c) - 0xD800U) << 10) +
                        (static_cast<uint32_t>(text[i + 1]) - 0xDC00U);
        }
        if (digitsOnly && !omarbook::isUnicodeDigit(codepoint)) {
            i += units;
            continue;
        }
        if (kept >= limit) break;
        next.append(text, i, units);
        ++kept;
        i += units;
    }
    if (next != text) {
        UiGuard guard;
        SetWindowTextW(edit, next.c_str());
        SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(next.size()),
                     static_cast<LPARAM>(next.size()));
    }
    return next;
}

void ApplyCellFromInspector() {
    if (g.updatingUi || !g.db) return;
    if (!g.letterEdit || !g.wordEdit || !g.numberEdit || !g.markerCombo) return;

    const std::wstring letterW =
        SanitizeEdit(g.letterEdit, omarbook::kMaxLetterLength, false);
    const std::wstring wordW =
        SanitizeEdit(g.wordEdit, omarbook::kMaxWordLength, false);
    const std::wstring numberW =
        SanitizeEdit(g.numberEdit, omarbook::kMaxNumberLength, true);
    const int markerSel =
        static_cast<int>(SendMessageW(g.markerCombo, CB_GETCURSEL, 0, 0));

    omarbook::Cell cell;
    cell.letter = WideToUtf8(letterW);
    cell.word = WideToUtf8(wordW);
    cell.number = WideToUtf8(numberW);
    cell.marker = markerSel == 1 ? omarbook::Marker::StartNumber
                  : (markerSel == 2 ? omarbook::Marker::StartChar
                                    : omarbook::Marker::None);
    omarbook::normalizeCell(cell);

    const omarbook::Cell& current =
        g.book.at(g.currentPage, g.selectedRow, g.selectedCol);
    if (current.letter == cell.letter && current.word == cell.word &&
        current.number == cell.number && current.marker == cell.marker) {
        UpdateCellHint(cell.marker);
        return;
    }

    std::string error;
    if (!g.db->saveCell(g.currentPage, g.selectedRow, g.selectedCol, cell, error)) {
        const std::wstring message =
            L"Could not save the cell to the database:\n" + Utf8ToWide(error);
        MessageBoxW(g.mainWnd, message.c_str(), L"Database Error", MB_OK | MB_ICONERROR);
        LoadCellIntoInspector();
        return;
    }

    g.book.at(g.currentPage, g.selectedRow, g.selectedCol) = cell;
    g.statusNote = L"Cell saved";
    UpdateCellHint(cell.marker);
    UpdatePageInfo();
    UpdateStatus();
    if (g.gridWnd) InvalidateRect(g.gridWnd, nullptr, FALSE);
}

}  // namespace

void CreateEditorPage(HINSTANCE hInst) {
    (void)hInst;
    const DWORD labelStyle = WS_VISIBLE | SS_LEFT;

    g.lblPage = MakeControl(L"STATIC", L"Page:", labelStyle, 0, g.pageEditor, IDC_LBL_PAGE,
                            g.fontUi);
    g.pageCombo = MakeControl(L"COMBOBOX", L"", WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST |
                                                       WS_VSCROLL,
                              WS_EX_CLIENTEDGE, g.pageEditor, IDC_PAGE_COMBO, g.fontUi);
    g.pageInfo = MakeControl(L"STATIC", L"", labelStyle, 0, g.pageEditor, IDC_PAGE_INFO,
                             g.fontUi);
    g.gridWnd = MakeControl(kGridClass, L"", WS_VISIBLE | WS_TABSTOP, 0, g.pageEditor, IDC_GRID,
                            g.fontUi);

    g.inspectorGroup = MakeControl(L"BUTTON", L"Selected cell", WS_VISIBLE | BS_GROUPBOX, 0,
                                   g.pageEditor, IDC_INSPECTOR_GROUP, g.fontUi);
    g.cellPos = MakeControl(L"STATIC", L"", labelStyle, 0, g.pageEditor, IDC_CELL_POS,
                            g.fontUiBold);

    g.lblLetter = MakeControl(L"STATIC", L"Letter (one letter):", labelStyle, 0, g.pageEditor,
                              IDC_LBL_LETTER, g.fontUi);
    g.letterEdit = MakeControl(L"EDIT", L"",
                               WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                               g.pageEditor, IDC_LETTER_EDIT, g.fontUi);
    SendMessageW(g.letterEdit, EM_SETLIMITTEXT, omarbook::kMaxLetterLength, 0);

    g.lblWord = MakeControl(L"STATIC", L"Word (one word or phrase, spaces allowed):",
                            labelStyle, 0, g.pageEditor, IDC_LBL_WORD, g.fontUi);
    g.wordEdit = MakeControl(L"EDIT", L"",
                             WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                             g.pageEditor, IDC_WORD_EDIT, g.fontUi);
    SendMessageW(g.wordEdit, EM_SETLIMITTEXT, omarbook::kMaxWordLength, 0);

    g.lblNumber = MakeControl(L"STATIC", L"Number (up to 5 digits):", labelStyle, 0,
                              g.pageEditor, IDC_LBL_NUMBER, g.fontUi);
    g.numberEdit = MakeControl(L"EDIT", L"",
                               WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                               g.pageEditor, IDC_NUMBER_EDIT, g.fontUi);
    SendMessageW(g.numberEdit, EM_SETLIMITTEXT, omarbook::kMaxNumberLength, 0);

    g.lblMarker = MakeControl(L"STATIC", L"Sequence marker:", labelStyle, 0, g.pageEditor,
                              IDC_LBL_MARKER, g.fontUi);
    g.markerCombo = MakeControl(L"COMBOBOX", L"", WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST |
                                                        WS_VSCROLL,
                                WS_EX_CLIENTEDGE, g.pageEditor, IDC_MARKER_COMBO, g.fontUi);
    for (const wchar_t* item : kMarkerItems) {
        SendMessageW(g.markerCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));
    }

    g.cellHint = MakeControl(L"STATIC", L"", labelStyle, 0, g.pageEditor, IDC_CELL_HINT,
                             g.fontUi);
    g.autoSaveLabel = MakeControl(L"STATIC", L"Changes are saved automatically.",
                                  labelStyle, 0, g.pageEditor, IDC_AUTOSAVE_LABEL, g.fontUi);
    EnableWindow(g.autoSaveLabel, FALSE);
}

void LayoutEditorPage() {
    if (!g.pageEditor || !g.gridWnd) return;
    RECT rc;
    GetClientRect(g.pageEditor, &rc);
    const int W = rc.right;
    const int H = rc.bottom;
    const int m = S(10);
    const int gap = S(10);

    const int topY = m;
    MoveWindow(g.lblPage, m, topY + S(5), S(40), S(22), TRUE);
    MoveWindow(g.pageCombo, m + S(44), topY, S(110), S(240), TRUE);
    const int infoX = m + S(44) + S(110) + S(14);
    MoveWindow(g.pageInfo, infoX, topY + S(5), std::max(S(100), W - m - infoX), S(22), TRUE);

    const int contentTop = topY + S(32);
    const int contentH = std::max(S(200), H - m - contentTop);
    const int totalW = std::max(S(300), W - 2 * m - gap);
    int inspectorW = S(300);
    if (totalW - inspectorW < S(400)) {
        inspectorW = std::max(S(220), totalW - S(400));
    }
    const int gridW = std::max(S(200), totalW - inspectorW);

    MoveWindow(g.gridWnd, m, contentTop, gridW, contentH, TRUE);
    const int ix = m + gridW + gap;
    const int iy = contentTop;
    const int iw = inspectorW;
    const int ih = contentH;
    MoveWindow(g.inspectorGroup, ix, iy, iw, ih, TRUE);

    const int pad = S(12);
    const int cx = ix + pad;
    const int cw = std::max(S(100), iw - 2 * pad);
    int cy = iy + S(24);
    MoveWindow(g.cellPos, cx, cy, cw, S(22), TRUE);
    cy += S(28);

    MoveWindow(g.lblLetter, cx, cy, cw, S(18), TRUE);
    cy += S(20);
    MoveWindow(g.letterEdit, cx, cy, cw, S(24), TRUE);
    cy += S(32);

    MoveWindow(g.lblWord, cx, cy, cw, S(18), TRUE);
    cy += S(20);
    MoveWindow(g.wordEdit, cx, cy, cw, S(24), TRUE);
    cy += S(32);

    MoveWindow(g.lblNumber, cx, cy, cw, S(18), TRUE);
    cy += S(20);
    MoveWindow(g.numberEdit, cx, cy, cw, S(24), TRUE);
    cy += S(32);

    MoveWindow(g.lblMarker, cx, cy, cw, S(18), TRUE);
    cy += S(20);
    MoveWindow(g.markerCombo, cx, cy, cw, S(180), TRUE);
    cy += S(34);

    const int hintH = std::max(S(46), (iy + ih - S(28)) - cy);
    MoveWindow(g.cellHint, cx, cy, cw, hintH, TRUE);
    MoveWindow(g.autoSaveLabel, cx, iy + ih - S(28), cw, S(22), TRUE);
}

bool RegisterGridClass(HINSTANCE hInst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = GridProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kGridClass;
    return RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

void LoadCellIntoInspector() {
    if (!g.cellPos || !g.letterEdit || !g.wordEdit || !g.numberEdit || !g.markerCombo) return;
    const omarbook::Cell& cell = g.book.at(g.currentPage, g.selectedRow, g.selectedCol);
    UiGuard guard;
    const std::wstring pos =
        L"Row " + std::to_wstring(g.selectedRow) + L", Column " +
        std::to_wstring(g.selectedCol) + L", Page " +
        Pad2W(omarbook::pageNumberForIndex(g.currentPage));
    SetWindowTextW(g.cellPos, pos.c_str());

    SetWindowTextW(g.letterEdit, Utf8ToWide(cell.letter).c_str());
    SetWindowTextW(g.wordEdit, Utf8ToWide(cell.word).c_str());
    SetWindowTextW(g.numberEdit, Utf8ToWide(cell.number).c_str());
    const int markerSel = cell.marker == omarbook::Marker::StartNumber
                              ? 1
                              : (cell.marker == omarbook::Marker::StartChar ? 2 : 0);
    SendMessageW(g.markerCombo, CB_SETCURSEL, static_cast<WPARAM>(markerSel), 0);
    UpdateCellHint(cell.marker);
}

void UpdateCellHint(omarbook::Marker marker) {
    if (!g.cellHint) return;
    const wchar_t* markerNote = L"No sequence marker: decoding picks the Word from this cell.";
    if (marker == omarbook::Marker::StartNumber) {
        markerNote =
            L"Number seq starts: following cells contribute their Number until a cell has "
            L"no Number (then its Word is picked and the sequence closes).";
    } else if (marker == omarbook::Marker::StartChar) {
        markerNote =
            L"Letter seq starts: following cells contribute their Letter until a cell has "
            L"no Letter (then its Word is picked and the sequence closes).";
    }
    const std::wstring text =
        L"Each cell can hold all three values at once: a Letter (one letter, English or "
        L"Arabic), a Word (one word or phrase with spaces, up to 64 chars) and a Number "
        L"(up to 5 digits, ASCII or Arabic-Indic numerals).\n" +
        std::wstring(markerNote);
    SetWindowTextW(g.cellHint, text.c_str());
}

void OnGridClick(int x, int y) {
    if (!g.gridWnd) return;
    const GridMetrics gm = GetGridMetrics(g.gridWnd);
    if (x < gm.x0 || y < gm.y0) return;
    const int col = (x - gm.x0) / gm.cellW;
    const int row = (y - gm.y0) / gm.cellH;
    if (col < 0 || col >= omarbook::kCols || row < 0 || row >= omarbook::kRows) return;
    g.selectedRow = row;
    g.selectedCol = col;
    LoadCellIntoInspector();
    InvalidateRect(g.gridWnd, nullptr, FALSE);
}

void OnPageComboChanged() {
    if (g.updatingUi) return;
    const int sel = static_cast<int>(SendMessageW(g.pageCombo, CB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= omarbook::kPageCount) return;
    g.currentPage = sel;
    LoadCellIntoInspector();
    UpdatePageInfo();
    if (g.gridWnd) InvalidateRect(g.gridWnd, nullptr, FALSE);
    g.statusNote = L"Page " + Pad2W(omarbook::pageNumberForIndex(g.currentPage));
    UpdateStatus();
}

void OnMarkerComboChanged() {
    if (g.updatingUi) return;
    ApplyCellFromInspector();
}

void OnCellValueEditChanged() {
    if (g.updatingUi) return;
    ApplyCellFromInspector();
}

}  // namespace ui
