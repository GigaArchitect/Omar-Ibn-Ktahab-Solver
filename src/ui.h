// ui.h - Shared state and declarations for the Win32 GUI.
#pragma once

#include "winpre.h"
#include "core.h"
#include "database.h"

#include <memory>
#include <string>

namespace ui {

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND mainWnd = nullptr;
    HWND tabs = nullptr;
    HWND status = nullptr;
    HWND pageDecode = nullptr;
    HWND pageEditor = nullptr;
    HWND pageKey = nullptr;

    // Decode page
    HWND lblInput = nullptr;
    HWND inputEdit = nullptr;
    HWND btnDecode = nullptr;
    HWND btnClear = nullptr;
    HWND btnDemoCodes = nullptr;
    HWND lblTrace = nullptr;
    HWND traceEdit = nullptr;
    HWND lblResult = nullptr;
    HWND resultEdit = nullptr;

    // Editor page
    HWND lblPage = nullptr;
    HWND pageCombo = nullptr;
    HWND pageInfo = nullptr;
    HWND gridWnd = nullptr;
    HWND inspectorGroup = nullptr;
    HWND cellPos = nullptr;
    HWND lblLetter = nullptr;
    HWND letterEdit = nullptr;
    HWND lblWord = nullptr;
    HWND wordEdit = nullptr;
    HWND lblNumber = nullptr;
    HWND numberEdit = nullptr;
    HWND lblMarker = nullptr;
    HWND markerCombo = nullptr;
    HWND cellHint = nullptr;
    HWND autoSaveLabel = nullptr;

    // Key page
    HWND lblKeyIntro = nullptr;
    HWND lblRowTable = nullptr;
    HWND rowLabels[10] = {};
    HWND rowEdits[10] = {};
    HWND lblColTable = nullptr;
    HWND colLabels[10] = {};
    HWND colEdits[10] = {};
    HWND lblPageTable = nullptr;
    HWND pageColHeaders[10] = {};
    HWND pageRowLabels[10] = {};
    HWND pageEdits[100] = {};
    HWND keyPreview = nullptr;
    HWND btnSaveKey = nullptr;
    HWND btnResetKey = nullptr;
    HWND lblKeyNote = nullptr;

    std::unique_ptr<omarbook::Database> db;
    omarbook::Book book;
    omarbook::Settings settings;

    int currentPage = 0;    // 0..19
    int selectedRow = 0;    // 0..9
    int selectedCol = 0;    // 0..9
    bool updatingUi = false;
    std::wstring statusNote;
    int dpi = 96;

    HFONT fontUi = nullptr;
    HFONT fontUiBold = nullptr;
    HFONT fontMono = nullptr;
    HFONT fontGrid = nullptr;
    HFONT fontGridSmall = nullptr;
    HFONT fontResult = nullptr;
    HACCEL accel = nullptr;
};

extern AppState g;

extern const wchar_t* const kPageWindowClass;

enum ControlId {
    IDC_TABS = 100,
    IDC_STATUS = 101,

    IDC_PAGE_DECODE = 200,
    IDC_PAGE_EDITOR = 201,
    IDC_PAGE_KEY = 202,

    IDC_LBL_INPUT = 1000,
    IDC_INPUT = 1001,
    IDC_BTN_DECODE = 1002,
    IDC_BTN_CLEAR = 1003,
    IDC_BTN_DEMO_CODES = 1004,
    IDC_LBL_TRACE = 1005,
    IDC_TRACE = 1006,
    IDC_LBL_RESULT = 1007,
    IDC_RESULT = 1008,

    IDC_LBL_PAGE = 1100,
    IDC_PAGE_COMBO = 1101,
    IDC_PAGE_INFO = 1102,
    IDC_GRID = 1103,
    IDC_INSPECTOR_GROUP = 1104,
    IDC_CELL_POS = 1105,
    IDC_LBL_LETTER = 1106,
    IDC_LETTER_EDIT = 1107,
    IDC_LBL_WORD = 1108,
    IDC_WORD_EDIT = 1109,
    IDC_LBL_NUMBER = 1112,
    IDC_NUMBER_EDIT = 1113,
    IDC_LBL_MARKER = 1114,
    IDC_MARKER_COMBO = 1115,
    IDC_CELL_HINT = 1110,
    IDC_AUTOSAVE_LABEL = 1111,

    IDC_LBL_KEY_INTRO = 1200,
    IDC_LBL_ROW_TABLE = 1201,
    IDC_ROW_LABEL_BASE = 1210,
    IDC_ROW_EDIT_BASE = 1220,
    IDC_LBL_COL_TABLE = 1230,
    IDC_COL_LABEL_BASE = 1231,
    IDC_COL_EDIT_BASE = 1241,
    IDC_LBL_PAGE_TABLE = 1251,
    IDC_PAGE_COL_HEADER_BASE = 1252,
    IDC_PAGE_ROW_LABEL_BASE = 1262,
    IDC_PAGE_EDIT_BASE = 1272,
    IDC_KEY_PREVIEW = 1380,
    IDC_BTN_SAVE_KEY = 1381,
    IDC_BTN_RESET_KEY = 1382,
    IDC_LBL_KEY_NOTE = 1383,

    IDM_FILE_OPEN = 40001,
    IDM_FILE_DEMO_BOOK = 40002,
    IDM_FILE_EXIT = 40003,
    IDM_HELP_ABOUT = 40100,
};

// RAII guard that suppresses control-change handlers while updating the UI.
struct UiGuard {
    bool previous;
    UiGuard();
    ~UiGuard();
};

// Helper to create a child control with font and ID.
HWND MakeControl(const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle,
                 HWND parent, int id, HFONT font);

int S(int logicalPixels);  // DPI scaling (96 DPI = 1.0)

std::wstring Utf8ToWide(const std::string& utf8);
std::string WideToUtf8(const std::wstring& wide);
std::wstring GetEditText(HWND edit);
void SetEditTextCrLf(HWND edit, const std::wstring& text);
std::wstring ToCrLf(const std::wstring& text);
std::wstring Pad2W(int value);
void ResetEditCaret(HWND edit);

// Shared UI refresh helpers.
void UpdateStatus();
void ClearDecodeOutput();
void RefreshPageComboLabels();
void UpdatePageInfo();

// Pages.
void CreateDecodePage(HINSTANCE hInst);
void LayoutDecodePage();
void DoDecode();
void OnDecodeClear();
void OnInsertDemoCodes();

void CreateEditorPage(HINSTANCE hInst);
void LayoutEditorPage();
bool RegisterGridClass(HINSTANCE hInst);
void LoadCellIntoInspector();
void UpdateCellHint(omarbook::Marker marker);
void OnGridClick(int x, int y);
void OnPageComboChanged();
void OnMarkerComboChanged();
void OnCellValueEditChanged();

void CreateKeyPage(HINSTANCE hInst);
void LayoutKeyPage();
void UpdateKeyPreview();
void OnSaveKeyClicked();
void OnResetKeyClicked();

// Main window operations.
void OnOpenDatabase();
void OnLoadDemoBook();
void ShowAbout();

}  // namespace ui
