// ui_decode.cpp - Decode page: input codes, lookup trace and decoded result.
#include "ui.h"

#include <algorithm>

namespace ui {

void CreateDecodePage(HINSTANCE hInst) {
    (void)hInst;
    const DWORD labelStyle = WS_VISIBLE | SS_LEFT;

    g.lblInput = MakeControl(L"STATIC", L"Encrypted codes (one 4-digit code per line):",
                             labelStyle, 0, g.pageDecode, IDC_LBL_INPUT, g.fontUi);
    g.inputEdit = MakeControl(
        L"EDIT", L"",
        WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL,
        WS_EX_CLIENTEDGE, g.pageDecode, IDC_INPUT, g.fontMono);
    SendMessageW(g.inputEdit, EM_SETLIMITTEXT, 0, 0);

    g.btnDecode = MakeControl(L"BUTTON", L"Decode",
                              WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, g.pageDecode,
                              IDC_BTN_DECODE, g.fontUi);
    g.btnClear = MakeControl(L"BUTTON", L"Clear", WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0,
                             g.pageDecode, IDC_BTN_CLEAR, g.fontUi);
    g.btnDemoCodes = MakeControl(L"BUTTON", L"Insert Demo Codes",
                                 WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, g.pageDecode,
                                 IDC_BTN_DEMO_CODES, g.fontUi);

    g.lblTrace = MakeControl(L"STATIC", L"Lookup trace:", labelStyle, 0, g.pageDecode,
                             IDC_LBL_TRACE, g.fontUi);
    g.traceEdit = MakeControl(
        L"EDIT", L"",
        WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_NOHIDESEL |
            WS_VSCROLL,
        WS_EX_CLIENTEDGE, g.pageDecode, IDC_TRACE, g.fontMono);
    SendMessageW(g.traceEdit, EM_SETLIMITTEXT, 0, 0);

    g.lblResult = MakeControl(L"STATIC", L"Decoded result:", labelStyle, 0, g.pageDecode,
                              IDC_LBL_RESULT, g.fontUi);
    g.resultEdit = MakeControl(
        L"EDIT", L"",
        WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_NOHIDESEL |
            WS_VSCROLL,
        WS_EX_CLIENTEDGE, g.pageDecode, IDC_RESULT, g.fontResult);
    SendMessageW(g.resultEdit, EM_SETLIMITTEXT, 0, 0);
}

void LayoutDecodePage() {
    if (!g.pageDecode) return;
    RECT rc;
    GetClientRect(g.pageDecode, &rc);
    const int W = rc.right;
    const int H = rc.bottom;
    const int m = S(10);
    const int gap = S(10);
    const int labelH = S(20);
    const int btnH = S(30);

    const int availW = std::max(S(200), W - 2 * m - gap);
    int leftW = (availW * 42) / 100;
    if (leftW < S(280)) leftW = S(280);
    if (leftW > availW - S(220)) leftW = std::max(S(140), availW - S(220));
    const int rightW = std::max(S(120), availW - leftW);

    const int lx = m;
    const int rx = m + leftW + gap;
    const int topLabelY = m;
    const int editTop = topLabelY + labelH + S(4);
    const int btnRowY = H - m - btnH;
    const int leftEditBottom = btnRowY - S(8);

    MoveWindow(g.lblInput, lx, topLabelY, leftW, labelH, TRUE);
    MoveWindow(g.inputEdit, lx, editTop, leftW, std::max(S(60), leftEditBottom - editTop), TRUE);

    const int wDecode = S(84);
    const int wClear = S(68);
    int bx = lx;
    MoveWindow(g.btnDecode, bx, btnRowY, wDecode, btnH, TRUE);
    bx += wDecode + S(8);
    MoveWindow(g.btnClear, bx, btnRowY, wClear, btnH, TRUE);
    bx += wClear + S(8);
    MoveWindow(g.btnDemoCodes, bx, btnRowY, std::max(S(100), lx + leftW - bx), btnH, TRUE);

    const int rightBottom = H - m;
    const int rightTotal = rightBottom - editTop;
    int traceEditH = (rightTotal * 58) / 100;
    traceEditH = std::max(S(70), traceEditH);

    MoveWindow(g.lblTrace, rx, topLabelY, rightW, labelH, TRUE);
    MoveWindow(g.traceEdit, rx, editTop, rightW, traceEditH, TRUE);

    const int resLabelY = editTop + traceEditH + S(8);
    MoveWindow(g.lblResult, rx, resLabelY, rightW, labelH, TRUE);
    const int resEditTop = resLabelY + labelH + S(4);
    MoveWindow(g.resultEdit, rx, resEditTop, rightW, std::max(S(40), rightBottom - resEditTop),
               TRUE);
}

void DoDecode() {
    const std::string input = WideToUtf8(GetEditText(g.inputEdit));
    if (omarbook::trimAscii(input).empty()) {
        SetEditTextCrLf(g.traceEdit,
                        L"Enter at least one 4-digit code in the input box (one per line).");
        SetEditTextCrLf(g.resultEdit, L"Tokens:\n  (none)\n\nFinal message:\n(empty)\n");
        ResetEditCaret(g.traceEdit);
        ResetEditCaret(g.resultEdit);
        g.statusNote = L"Nothing to decode";
        UpdateStatus();
        return;
    }

    const omarbook::DecodeResult result = omarbook::decode(input, g.book, g.settings);
    SetEditTextCrLf(g.traceEdit, Utf8ToWide(omarbook::formatTrace(result)));
    SetEditTextCrLf(g.resultEdit, Utf8ToWide(omarbook::formatResult(result)));
    ResetEditCaret(g.traceEdit);
    ResetEditCaret(g.resultEdit);

    int errors = 0;
    int warnings = 0;
    for (const omarbook::TraceEntry& t : result.trace) {
        if (t.status == omarbook::TraceStatus::Error) ++errors;
        else if (t.status == omarbook::TraceStatus::Warning) ++warnings;
    }
    std::wstring note = L"Decoded " + std::to_wstring(result.trace.size()) + L" code(s): " +
                        std::to_wstring(result.tokens.size()) + L" token(s)";
    if (errors) note += L", " + std::to_wstring(errors) + L" error(s)";
    if (warnings) note += L", " + std::to_wstring(warnings) + L" warning(s)";
    g.statusNote = note;
    UpdateStatus();
}

void OnDecodeClear() {
    SetWindowTextW(g.inputEdit, L"");
    SetWindowTextW(g.traceEdit, L"");
    SetWindowTextW(g.resultEdit, L"");
    SetFocus(g.inputEdit);
    g.statusNote = L"Cleared";
    UpdateStatus();
}

void OnInsertDemoCodes() {
    bool ok = true;
    const std::string codes = omarbook::demoEncryptedCodes(g.settings, &ok);
    SetEditTextCrLf(g.inputEdit, Utf8ToWide(codes));
    SetFocus(g.inputEdit);
    DoDecode();
    if (!ok) {
        g.statusNote =
            L"Demo codes inserted unencrypted (the row/column/page tables have no source code "
            L"for a needed value, so they cannot be inverted)";
    } else {
        g.statusNote = L"Demo codes inserted - use File > Load Demo Book Data if cells are empty";
    }
    UpdateStatus();
}

}  // namespace ui
