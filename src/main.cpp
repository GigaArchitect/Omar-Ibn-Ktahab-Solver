// main.cpp - Native Win32 GUI for Omar Book Cipher.
//
// Builds with MinGW-w64 g++, MSVC (cl) or zig c++ targeting Windows.
// Uses only Win32 + GDI + comctl32 + SQLite (vendored amalgamation), so there
// are no external runtime dependencies.

#include "winpre.h"

#include "ui.h"
#include "platform.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#endif

namespace ui {

using namespace omarbook;

namespace {

const wchar_t* const kMainWindowClass = L"OmarBookCipherMain";
const wchar_t* const kAppTitle = L"Omar Book Cipher - 4-Digit Book Code Solver";

HFONT CreateAppFont(int pointSize, int weight, const wchar_t* face) {
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(pointSize, g.dpi, 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    return CreateFontIndirectW(&lf);
}

void CreateFonts() {
    g.fontUi = CreateAppFont(10, FW_NORMAL, L"Segoe UI");
    g.fontUiBold = CreateAppFont(10, FW_SEMIBOLD, L"Segoe UI");
    g.fontMono = CreateAppFont(10, FW_NORMAL, L"Consolas");
    g.fontGrid = CreateAppFont(9, FW_NORMAL, L"Segoe UI");
    g.fontGridSmall = CreateAppFont(8, FW_BOLD, L"Segoe UI");
    g.fontResult = CreateAppFont(11, FW_SEMIBOLD, L"Segoe UI");
}

void DeleteFonts() {
    HFONT fonts[] = {g.fontUi, g.fontUiBold, g.fontMono, g.fontGrid, g.fontGridSmall,
                     g.fontResult};
    for (HFONT f : fonts) {
        if (f) DeleteObject(f);
    }
}

void ShowError(const std::wstring& title, const std::wstring& message) {
    MessageBoxW(g.mainWnd, message.c_str(), title.c_str(), MB_OK | MB_ICONERROR);
}

// ---------------------------------------------------------------------------
// Window procedures
// ---------------------------------------------------------------------------

LRESULT CALLBACK PageProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            // Buttons, combos and edits on each page are children of the page
            // window, so their notifications arrive here. Forward them to the
            // main window command handler.
            if (g.mainWnd) {
                return SendMessageW(g.mainWnd, WM_COMMAND, wParam, lParam);
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            HWND control = reinterpret_cast<HWND>(lParam);
            const int id = control ? GetDlgCtrlID(control) : 0;
            if (id == IDC_TRACE || id == IDC_RESULT) {
                SetBkColor(dc, RGB(255, 255, 255));
                SetTextColor(dc, RGB(17, 24, 39));
                return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
            }
            SetBkMode(dc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_CTLCOLORBTN: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkMode(dc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void ShowTab(int index) {
    const bool show0 = index == 0;
    const bool show1 = index == 1;
    const bool show2 = index == 2;
    if (g.pageDecode) ShowWindow(g.pageDecode, show0 ? SW_SHOW : SW_HIDE);
    if (g.pageEditor) ShowWindow(g.pageEditor, show1 ? SW_SHOW : SW_HIDE);
    if (g.pageKey) ShowWindow(g.pageKey, show2 ? SW_SHOW : SW_HIDE);
    HWND active = show0 ? g.pageDecode : (show1 ? g.pageEditor : g.pageKey);
    if (active) {
        SetWindowPos(active, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (show1 && g.gridWnd) InvalidateRect(g.gridWnd, nullptr, FALSE);
}

void LayoutMain() {
    if (!g.mainWnd || !g.tabs || !g.status) return;
    RECT rc;
    GetClientRect(g.mainWnd, &rc);
    const int W = rc.right;
    const int H = rc.bottom;
    const int m = S(10);

    SendMessageW(g.status, WM_SIZE, 0, 0);
    RECT sr;
    GetWindowRect(g.status, &sr);
    const int statusH = sr.bottom - sr.top;

    const int tabsW = std::max(100, W - 2 * m);
    const int tabsH = std::max(100, H - m - statusH - S(8));
    MoveWindow(g.tabs, m, S(10), tabsW, tabsH, TRUE);

    RECT content;
    GetClientRect(g.tabs, &content);
    TabCtrl_AdjustRect(g.tabs, FALSE, &content);
    MapWindowPoints(g.tabs, g.mainWnd, reinterpret_cast<POINT*>(&content), 2);
    const int pw = std::max(10, static_cast<int>(content.right - content.left));
    const int ph = std::max(10, static_cast<int>(content.bottom - content.top));
    HWND pages[3] = {g.pageDecode, g.pageEditor, g.pageKey};
    for (HWND page : pages) {
        if (page) MoveWindow(page, content.left, content.top, pw, ph, TRUE);
    }
    LayoutDecodePage();
    LayoutEditorPage();
    LayoutKeyPage();
}

void SyncUiFromState() {
    UiGuard guard;
    for (int i = 0; i < 10; ++i) {
        const std::wstring rowDigit(
            1, static_cast<wchar_t>(L'0' + g.settings.rowMap.to[static_cast<size_t>(i)]));
        SetWindowTextW(g.rowEdits[i], rowDigit.c_str());
        const std::wstring colDigit(
            1, static_cast<wchar_t>(L'0' + g.settings.colMap.to[static_cast<size_t>(i)]));
        SetWindowTextW(g.colEdits[i], colDigit.c_str());
    }
    for (int code = 0; code < omarbook::PageMap::kCodeCount; ++code) {
        const int page = g.settings.pageMap.to[static_cast<size_t>(code)];
        const std::wstring value = page >= 1 ? std::to_wstring(page) : std::wstring();
        SetWindowTextW(g.pageEdits[code], value.c_str());
    }
    RefreshPageComboLabels();
    SendMessageW(g.pageCombo, CB_SETCURSEL, static_cast<WPARAM>(g.currentPage), 0);
    LoadCellIntoInspector();
    UpdateKeyPreview();
    UpdatePageInfo();
    if (g.gridWnd) InvalidateRect(g.gridWnd, nullptr, FALSE);
    UpdateStatus();
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) LayoutMain();
            return 0;

        case WM_GETMINMAXINFO: {
            MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize.x = S(900);
            info->ptMinTrackSize.y = S(600);
            return 0;
        }

        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (code == BN_CLICKED) {
                switch (id) {
                    case IDC_BTN_DECODE: DoDecode(); return 0;
                    case IDC_BTN_CLEAR: OnDecodeClear(); return 0;
                    case IDC_BTN_DEMO_CODES: OnInsertDemoCodes(); return 0;
                    case IDC_BTN_SAVE_KEY: OnSaveKeyClicked(); return 0;
                    case IDC_BTN_RESET_KEY: OnResetKeyClicked(); return 0;
                    case IDM_FILE_OPEN: OnOpenDatabase(); return 0;
                    case IDM_FILE_DEMO_BOOK: OnLoadDemoBook(); return 0;
                    case IDM_FILE_EXIT: SendMessageW(hwnd, WM_CLOSE, 0, 0); return 0;
                    case IDM_HELP_ABOUT: ShowAbout(); return 0;
                    default: break;
                }
            } else if (code == CBN_SELCHANGE) {
                switch (id) {
                    case IDC_PAGE_COMBO: OnPageComboChanged(); return 0;
                    case IDC_MARKER_COMBO: OnMarkerComboChanged(); return 0;
                    default: break;
                }
            } else if (code == EN_CHANGE) {
                if (id == IDC_LETTER_EDIT || id == IDC_WORD_EDIT ||
                    id == IDC_NUMBER_EDIT) {
                    OnCellValueEditChanged();
                    return 0;
                }
            }
            break;
        }

        case WM_NOTIFY: {
            NMHDR* header = reinterpret_cast<NMHDR*>(lParam);
            if (header && header->hwndFrom == g.tabs && header->code == TCN_SELCHANGE) {
                ShowTab(TabCtrl_GetCurSel(g.tabs));
                return 0;
            }
            break;
        }

        case WM_DESTROY:
            if (g.accel) {
                DestroyAcceleratorTable(g.accel);
                g.accel = nullptr;
            }
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HMENU CreateAppMenu() {
    HMENU menu = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_FILE_OPEN, L"&Open Database...\tCtrl+O");
    AppendMenuW(file, MF_STRING, IDM_FILE_DEMO_BOOK, L"Load &Demo Book Data");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_FILE_EXIT, L"E&xit");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&File");

    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_HELP_ABOUT, L"&About");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Help");
    return menu;
}

HWND CreatePageWindow(HINSTANCE hInst, int id, bool visible) {
    return CreateWindowExW(WS_EX_CONTROLPARENT, kPageWindowClass, L"",
                           WS_CHILD | WS_CLIPCHILDREN | (visible ? WS_VISIBLE : 0), 0, 0, 10, 10,
                           g.mainWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst,
                           nullptr);
}

bool CreateMainControls(HINSTANCE hInst) {
    SetMenu(g.mainWnd, CreateAppMenu());

    g.tabs = CreateWindowExW(0, WC_TABCONTROLW, L"",
                             WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP, 0, 0, 10, 10,
                             g.mainWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TABS)),
                             hInst, nullptr);
    if (!g.tabs) return false;
    SendMessageW(g.tabs, WM_SETFONT, reinterpret_cast<WPARAM>(g.fontUi), FALSE);
    const wchar_t* tabNames[3] = {L"Decode", L"Book Editor", L"Substitution Tables"};
    for (int i = 0; i < 3; ++i) {
        TCITEMW item{};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(tabNames[i]);
        TabCtrl_InsertItem(g.tabs, i, &item);
    }

    // Pages are sibling windows placed over the tab display area, so they must
    // be created after the tab control to stay above it in z-order.
    g.pageDecode = CreatePageWindow(hInst, IDC_PAGE_DECODE, true);
    g.pageEditor = CreatePageWindow(hInst, IDC_PAGE_EDITOR, false);
    g.pageKey = CreatePageWindow(hInst, IDC_PAGE_KEY, false);
    if (!g.pageDecode || !g.pageEditor || !g.pageKey) return false;

    CreateDecodePage(hInst);
    CreateEditorPage(hInst);
    CreateKeyPage(hInst);

    g.status = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                               0, 0, 0, 0, g.mainWnd,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS)), hInst,
                               nullptr);
    if (!g.status) return false;

    ACCEL accel{};
    accel.fVirt = FCONTROL | FVIRTKEY;
    accel.key = 'O';
    accel.cmd = IDM_FILE_OPEN;
    g.accel = CreateAcceleratorTableW(&accel, 1);
    return true;
}

bool RegisterWindowClasses(HINSTANCE hInst) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainProc;
    wc.hInstance = hInst;
    HICON icon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIcon = icon;
    wc.hIconSm = icon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = kMainWindowClass;
    if (!RegisterClassExW(&wc)) return false;

    WNDCLASSEXW page{};
    page.cbSize = sizeof(page);
    page.style = CS_HREDRAW | CS_VREDRAW;
    page.lpfnWndProc = PageProc;
    page.hInstance = hInst;
    page.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    page.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    page.lpszClassName = kPageWindowClass;
    if (!RegisterClassExW(&page)) return false;

    return RegisterGridClass(hInst);
}

}  // namespace

void OnOpenDatabase() {
    std::vector<wchar_t> file(32768, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g.mainWnd;
    ofn.lpstrFilter = L"SQLite Database (*.db)\0*.db\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file.data();
    ofn.nMaxFile = static_cast<DWORD>(file.size());
    ofn.lpstrTitle = L"Open Book Database";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
    ofn.lpstrDefExt = L"db";
    if (!GetOpenFileNameW(&ofn)) return;

    std::unique_ptr<Database> newDb(new Database());
    std::string error;
    if (!newDb->open(WideToUtf8(file.data()), error)) {
        ShowError(L"Open Database", L"Could not open the database:\n" + Utf8ToWide(error));
        return;
    }
    Book newBook;
    Settings newSettings;
    if (!newDb->loadBook(newBook, error) || !newDb->loadSettings(newSettings, error)) {
        ShowError(L"Open Database", L"Could not read the database:\n" + Utf8ToWide(error));
        return;
    }

    g.db = std::move(newDb);
    g.book = newBook;
    g.settings = newSettings;
    if (g.currentPage < 0 || g.currentPage >= kPageCount) g.currentPage = 0;
    SyncUiFromState();
    ClearDecodeOutput();
    g.statusNote = L"Opened database";
    UpdateStatus();
}

void OnLoadDemoBook() {
    if (!g.db) return;
    const int answer = MessageBoxW(
        g.mainWnd,
        L"Replace ALL cells in the current database with the built-in demo book?\n\n"
        L"This overwrites the existing book content in the database file.",
        L"Load Demo Book Data", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
    if (answer != IDYES) return;

    const Book demo = makeDemoBook();
    std::string error;
    if (!g.db->saveBook(demo, error)) {
        ShowError(L"Load Demo Book Data",
                  L"Could not write the demo book to the database:\n" + Utf8ToWide(error));
        return;
    }
    g.book = demo;
    UpdatePageInfo();
    LoadCellIntoInspector();
    if (g.gridWnd) InvalidateRect(g.gridWnd, nullptr, FALSE);
    g.statusNote =
        L"Demo book loaded (2000 cells) - use 'Insert Demo Codes' on the Decode tab";
    UpdateStatus();
}

void ShowAbout() {
    const wchar_t* text =
        L"Omar Book Cipher - 4-digit book code solver\n\n"
        L"Code format ABCD:\n"
        L"  A = row digit (substituted to row 0-9)\n"
        L"  B = column digit (substituted to column 0-9)\n"
        L"  CD = two-digit page code (substituted to page number 1-20)\n\n"
        L"Each book cell stores all three values at once: a letter (one letter,\n"
        L"English or Arabic), a word (one word or phrase, spaces allowed, up to\n"
        L"64 chars) and a number (up to 5 digits, ASCII or Arabic-Indic numerals),\n"
        L"plus an optional sequence marker:\n"
        L"  'Number seq starts' / 'Letter seq starts' open a sequence.\n"
        L"  While a number sequence is open, cells contribute their number;\n"
        L"  while a letter sequence is open, cells contribute their letter.\n"
        L"  When no sequence is open, the cell's word is picked by default,\n"
        L"  and a missing picked value closes the open sequence.\n\n"
        L"Row, column and direct page substitution tables are edited on the\n"
        L"'Substitution Tables' tab. The book and tables are stored in a SQLite file\n"
        L"(default: book.db next to the executable).\n\n"
        L"Credits:\n"
        L"  Name: Mustafa Nasser\n"
        L"  GitHub: GigaArchitect\n"
        L"  Phone: +201289031133";
    MessageBoxW(g.mainWnd, text, L"About Omar Book Cipher", MB_OK | MB_ICONINFORMATION);
}

}  // namespace ui

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;
    using namespace ui;
    using namespace omarbook;

    g.hInst = hInstance;

    // Command line: [--db path] [--decode input.txt output.txt]
    std::wstring dbArg;
    std::wstring decodeIn;
    std::wstring decodeOut;
    bool decodeMode = false;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            const std::wstring arg = argv[i];
            if (arg == L"--db" && i + 1 < argc) {
                dbArg = argv[++i];
            } else if (arg == L"--decode" && i + 2 < argc) {
                decodeMode = true;
                decodeIn = argv[++i];
                decodeOut = argv[++i];
            }
        }
        LocalFree(argv);
    }

    if (decodeMode) {
        const std::wstring dbPath =
            dbArg.empty() ? platform::JoinPath(platform::ExeDirectory(), L"book.db") : dbArg;
        return platform::RunCliDecode(dbPath, decodeIn, decodeOut);
    }

    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TAB_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    HDC screen = GetDC(nullptr);
    g.dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(nullptr, screen);
    if (g.dpi <= 0) g.dpi = 96;
    CreateFonts();

    // Open database: explicit --db path, else book.db next to the exe, else
    // %LOCALAPPDATA%\OmarBookCipher\book.db.
    std::unique_ptr<Database> db(new Database());
    std::string error;
    std::wstring chosenPath;
    bool opened = false;
    if (!dbArg.empty()) {
        chosenPath = dbArg;
        opened = db->open(WideToUtf8(chosenPath), error);
    } else {
        chosenPath = platform::JoinPath(platform::ExeDirectory(), L"book.db");
        opened = db->open(WideToUtf8(chosenPath), error);
        if (!opened) {
            const std::wstring fallback = platform::LocalAppDataDbPath();
            if (!fallback.empty()) {
                error.clear();
                opened = db->open(WideToUtf8(fallback), error);
                chosenPath = fallback;
            }
        }
    }
    if (!opened) {
        const std::wstring message = L"Could not open the SQLite database:\n" + chosenPath +
                                     L"\n\n" + platform::Utf8ToWide(error);
        MessageBoxW(nullptr, message.c_str(), L"Omar Book Cipher", MB_OK | MB_ICONERROR);
        return 1;
    }
    g.db = std::move(db);
    if (!g.db->loadBook(g.book, error) || !g.db->loadSettings(g.settings, error)) {
        const std::wstring message =
            L"Could not read the SQLite database:\n" + chosenPath + L"\n\n" +
            platform::Utf8ToWide(error);
        MessageBoxW(nullptr, message.c_str(), L"Omar Book Cipher", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!RegisterWindowClasses(hInstance)) {
        MessageBoxW(nullptr, L"Could not register window classes.", L"Omar Book Cipher",
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    const int defaultW = S(1160);
    const int defaultH = S(800);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int winW = defaultW;
    int winH = defaultH;
    if (work.right > work.left && work.bottom > work.top) {
        winW = std::min(defaultW, static_cast<int>(work.right - work.left) - S(20));
        winH = std::min(defaultH, static_cast<int>(work.bottom - work.top) - S(20));
        if (winW < 400) winW = defaultW;
        if (winH < 300) winH = defaultH;
    }
    const int posX = std::max(static_cast<int>(work.left), static_cast<int>(work.left) +
                                                               (static_cast<int>(work.right - work.left) - winW) / 2);
    const int posY = std::max(static_cast<int>(work.top), static_cast<int>(work.top) +
                                                              (static_cast<int>(work.bottom - work.top) - winH) / 2);

    g.mainWnd = CreateWindowExW(WS_EX_CONTROLPARENT, kMainWindowClass, kAppTitle,
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, posX, posY, winW, winH,
                                nullptr, nullptr, hInstance, nullptr);
    if (!g.mainWnd) {
        MessageBoxW(nullptr, L"Could not create the main window.", L"Omar Book Cipher",
                    MB_OK | MB_ICONERROR);
        return 1;
    }
    if (!CreateMainControls(hInstance)) {
        MessageBoxW(nullptr, L"Could not create the window controls.", L"Omar Book Cipher",
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    g.currentPage = 0;
    g.selectedRow = 0;
    g.selectedCol = 0;
    g.statusNote = L"Ready";
    SyncUiFromState();
    LayoutMain();

    ShowWindow(g.mainWnd, nCmdShow == SW_HIDE ? SW_SHOWNORMAL : nCmdShow);
    UpdateWindow(g.mainWnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (g.accel && TranslateAcceleratorW(g.mainWnd, g.accel, &msg)) continue;
        if (IsDialogMessageW(g.mainWnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g.db) g.db->close();
    g.db.reset();
    DeleteFonts();
    return static_cast<int>(msg.wParam);
}
