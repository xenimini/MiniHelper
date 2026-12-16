#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

namespace fs = std::filesystem;

#define COLOR_BG           RGB(220, 220, 220)
#define COLOR_BUTTON       RGB(225, 101, 185)
#define COLOR_TEXT         RGB(0, 0, 0)
#define COLOR_LIST_TEXT    RGB(0, 0, 0)

struct Rule {
    std::wstring folder;
    std::wstring extensions;
    int age = 0;
    bool inMinutes = false;
};

std::vector<Rule> rules;
HWND hListView, hMainWnd, hIntervalEdit;
HFONT hFont;
HBRUSH hBgBrush;
bool autoMode = false;
bool toRecycleBin = false;
UINT_PTR timerId = 1;

const wchar_t* RULES_FILE = L"rules.txt";
std::wstring targetFolder = L"K:\\ОЧИСТКА";

const wchar_t* AVAILABLE_EXTS[] = {
    L"pdf", L"docx", L"doc", L"xlsx", L"xls", L"pptx", L"ppt",
    L"zip", L"rar", L"7z", L"png", L"jpg", L"jpeg", L"gif",
    L"txt", L"exe", L"msi", L"mp4", L"mp3", L"tmp"
};
const int EXT_COUNT = sizeof(AVAILABLE_EXTS) / sizeof(AVAILABLE_EXTS[0]);

void LoadRules();
void SaveRules();
void UpdateListView();
void AddRuleDialog(HWND parent, int editIndex = -1);
void RunCleaning(bool silent = false);
bool MatchExtension(const std::wstring& path, const std::wstring& exts);
bool IsOlderThan(const fs::path& p, int age, bool inMinutes);
bool MoveToRecycleBin(const std::wstring& path);

void DrawRoundedButton(LPDRAWITEMSTRUCT dis, const wchar_t* text) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED);
    COLORREF btnColor = pressed ? RGB(200, 80, 160) : COLOR_BUTTON;

    HBRUSH brush = CreateSolidBrush(btnColor);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(180, 70, 140));
    SelectObject(hdc, brush);
    SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 14, 14);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, COLOR_TEXT);
    SelectObject(hdc, hFont);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    DeleteObject(brush);
    DeleteObject(pen);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        hFont = CreateFontW(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        hBgBrush = CreateSolidBrush(COLOR_BG);

        hListView = CreateWindowW(WC_LISTVIEWW, NULL,
            WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT,
            20, 15, 560, 180, hwnd, (HMENU)1, NULL, NULL);

        ListView_SetExtendedListViewStyle(hListView, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        ListView_SetBkColor(hListView, COLOR_BG);
        ListView_SetTextColor(hListView, COLOR_LIST_TEXT);
        ListView_SetTextBkColor(hListView, COLOR_BG);

        LVCOLUMNW col = { 0 };
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.cx = 540;
        col.pszText = (LPWSTR)L"Правила очистки";
        ListView_InsertColumn(hListView, 0, &col);

        CreateWindowW(L"STATIC", L"Куда отправлять:", WS_CHILD | WS_VISIBLE, 20, 205, 130, 20, hwnd, NULL, NULL, NULL);
        CreateWindowW(L"BUTTON", L"В папку", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
            150, 203, 80, 22, hwnd, (HMENU)20, NULL, NULL);
        CreateWindowW(L"BUTTON", L"В Корзину", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
            240, 203, 100, 22, hwnd, (HMENU)21, NULL, NULL);
        SendMessageW(GetDlgItem(hwnd, 20), BM_SETCHECK, BST_CHECKED, 0);

        CreateWindowW(L"STATIC", L"Интервал (мин):", WS_CHILD | WS_VISIBLE, 360, 205, 110, 20, hwnd, NULL, NULL, NULL);
        hIntervalEdit = CreateWindowW(L"EDIT", L"5", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER,
            470, 203, 45, 22, hwnd, (HMENU)10, NULL, NULL);

        CreateWindowW(L"BUTTON", L"Автоочистка: ВЫКЛ",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            20, 235, 180, 32, hwnd, (HMENU)5, NULL, NULL);

        CreateWindowW(L"BUTTON", L"Добавить правило",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            20, 280, 150, 34, hwnd, (HMENU)2, NULL, NULL);

        CreateWindowW(L"BUTTON", L"Изменить выбранное",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            180, 280, 160, 34, hwnd, (HMENU)6, NULL, NULL);

        CreateWindowW(L"BUTTON", L"Удалить отмеченные",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            350, 280, 160, 34, hwnd, (HMENU)3, NULL, NULL);

        CreateWindowW(L"BUTTON", L"Запустить сейчас",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            220, 325, 180, 36, hwnd, (HMENU)4, NULL, NULL);

        SendMessageW(hListView, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessageW(hIntervalEdit, WM_SETFONT, (WPARAM)hFont, TRUE);

        LoadRules();
        UpdateListView();
        break;
    }

    case WM_TIMER:
        if (wParam == timerId && autoMode)
            RunCleaning(true);
        break;

    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wParam;
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, hBgBrush);
        return 1;
    }

    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
        if (dis->CtlType == ODT_BUTTON) {
            wchar_t text[64];
            GetWindowTextW(dis->hwndItem, text, 64);
            DrawRoundedButton(dis, text);
            return TRUE;
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == 2) AddRuleDialog(hwnd, -1);
        else if (id == 6) { // Изменить выбранное
            int sel = ListView_GetNextItem(hListView, -1, LVNI_SELECTED);
            if (sel == -1) {
                MessageBoxW(hwnd, L"Сначала выберите правило в списке (кликни по строке).", L"MyCleaner", MB_OK | MB_ICONINFORMATION);
                break;
            }
            AddRuleDialog(hwnd, sel);
        }
        else if (id == 3) {
            std::vector<int> toDelete;
            int count = ListView_GetItemCount(hListView);
            for (int i = 0; i < count; ++i)
                if (ListView_GetCheckState(hListView, i))
                    toDelete.push_back(i);
            if (!toDelete.empty()) {
                for (int i = (int)toDelete.size() - 1; i >= 0; --i)
                    rules.erase(rules.begin() + toDelete[i]);
                SaveRules();
                UpdateListView();
            }
        }
        else if (id == 4) RunCleaning(false);
        else if (id == 5) {
            autoMode = !autoMode;
            HWND hBtn = GetDlgItem(hwnd, 5);
            if (autoMode) {
                wchar_t buf[16] = {};
                GetWindowTextW(hIntervalEdit, buf, 16);
                int minutes = _wtoi(buf);
                if (minutes < 1) minutes = 1;
                SetTimer(hwnd, timerId, minutes * 60 * 1000, NULL);
                SetWindowTextW(hBtn, L"Автоочистка: ВКЛ");
            }
            else {
                KillTimer(hwnd, timerId);
                SetWindowTextW(hBtn, L"Автоочистка: ВЫКЛ");
            }
        }
        else if (id == 20) toRecycleBin = false;
        else if (id == 21) toRecycleBin = true;
        break;
    }

    case WM_DESTROY:
        if (autoMode) KillTimer(hwnd, timerId);
        DeleteObject(hFont);
        DeleteObject(hBgBrush);
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

void AddRuleDialog(HWND parent, int editIndex) {
    bool isEdit = (editIndex >= 0 && editIndex < (int)rules.size());
    const wchar_t* title = isEdit ? L"Изменить правило" : L"Добавить правило";

    HWND hDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"STATIC", title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        150, 150, 480, 450, parent, NULL, NULL, NULL);

    CreateWindowW(L"STATIC", L"Папка:", WS_CHILD | WS_VISIBLE, 20, 15, 60, 20, hDlg, NULL, NULL, NULL);
    HWND hFolder = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        80, 13, 250, 24, hDlg, (HMENU)101, NULL, NULL);
    CreateWindowW(L"BUTTON", L"Обзор", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        340, 12, 90, 26, hDlg, (HMENU)102, NULL, NULL);

    CreateWindowW(L"STATIC", L"Выберите расширения:", WS_CHILD | WS_VISIBLE, 20, 50, 200, 20, hDlg, NULL, NULL, NULL);
    HWND hExtList = CreateWindowW(L"LISTBOX", NULL,
        WS_CHILD | WS_VISIBLE | WS_BORDER | LBS_MULTIPLESEL | WS_VSCROLL,
        20, 75, 430, 160, hDlg, (HMENU)103, NULL, NULL);

    for (int i = 0; i < EXT_COUNT; ++i)
        SendMessageW(hExtList, LB_ADDSTRING, 0, (LPARAM)AVAILABLE_EXTS[i]);

    CreateWindowW(L"STATIC", L"Старше:", WS_CHILD | WS_VISIBLE, 20, 250, 60, 20, hDlg, NULL, NULL, NULL);
    HWND hAge = CreateWindowW(L"EDIT", L"7", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER,
        80, 248, 60, 24, hDlg, (HMENU)104, NULL, NULL);

    CreateWindowW(L"BUTTON", L"дней", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
        160, 248, 70, 24, hDlg, (HMENU)105, NULL, NULL);
    CreateWindowW(L"BUTTON", L"минут", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        240, 248, 80, 24, hDlg, (HMENU)106, NULL, NULL);

    // Заполняем, если редактирование
    if (isEdit) {
        const Rule& r = rules[editIndex];
        SetWindowTextW(hFolder, r.folder.c_str());
        SetWindowTextW(hAge, std::to_wstring(r.age).c_str());
        if (r.inMinutes)
            SendMessageW(GetDlgItem(hDlg, 106), BM_SETCHECK, BST_CHECKED, 0);
        else
            SendMessageW(GetDlgItem(hDlg, 105), BM_SETCHECK, BST_CHECKED, 0);

        // Выделяем расширения
        std::wstringstream ss(r.extensions);
        std::wstring token;
        while (std::getline(ss, token, L',')) {
            token.erase(0, token.find_first_not_of(L" \t"));
            auto end = token.find_last_not_of(L" \t");
            if (end != std::wstring::npos) token.erase(end + 1);
            for (int i = 0; i < EXT_COUNT; ++i) {
                if (token == AVAILABLE_EXTS[i]) {
                    SendMessageW(hExtList, LB_SETSEL, TRUE, i);
                    break;
                }
            }
        }
    }
    else {
        SendMessageW(GetDlgItem(hDlg, 105), BM_SETCHECK, BST_CHECKED, 0);
    }

    CreateWindowW(L"BUTTON", L"Сохранить", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        120, 340, 120, 36, hDlg, (HMENU)107, NULL, NULL);
    CreateWindowW(L"BUTTON", L"Отмена", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        260, 340, 120, 36, hDlg, (HMENU)108, NULL, NULL);

    SetWindowLongPtrW(hDlg, GWLP_WNDPROC, (LONG_PTR)+[](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
        static int editIdx = -1;
        if (msg == WM_CREATE) {
            // сохраняем индекс через SetProp или просто через глобальную, но проще передать через lParam при создании — упростим
        }
        if (msg == WM_COMMAND) {
            int id = LOWORD(wParam);
            if (id == 102) {
                BROWSEINFOW bi = { 0 };
                bi.hwndOwner = hwnd;
                bi.lpszTitle = L"Выберите папку";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
                if (pidl) {
                    wchar_t path[MAX_PATH];
                    if (SHGetPathFromIDListW(pidl, path))
                        SetWindowTextW(GetDlgItem(hwnd, 101), path);
                    CoTaskMemFree(pidl);
                }
            }
            else if (id == 107) {
                wchar_t folder[512] = {}, ageStr[32] = {};
                GetWindowTextW(GetDlgItem(hwnd, 101), folder, 512);
                GetWindowTextW(GetDlgItem(hwnd, 104), ageStr, 32);

                if (wcslen(folder) == 0) {
                    MessageBoxW(hwnd, L"Выберите папку!", L"Внимание", MB_OK | MB_ICONWARNING);
                    return 0;
                }

                bool inMinutes = (SendMessageW(GetDlgItem(hwnd, 106), BM_GETCHECK, 0, 0) == BST_CHECKED);

                HWND hList = GetDlgItem(hwnd, 103);
                int selCount = (int)SendMessageW(hList, LB_GETSELCOUNT, 0, 0);
                std::wstring exts;
                if (selCount > 0) {
                    std::vector<int> sel(selCount);
                    SendMessageW(hList, LB_GETSELITEMS, selCount, (LPARAM)sel.data());
                    for (int i = 0; i < selCount; ++i) {
                        if (!exts.empty()) exts += L",";
                        exts += AVAILABLE_EXTS[sel[i]];
                    }
                }

                Rule r;
                r.folder = folder;
                r.extensions = exts;
                r.age = _wtoi(ageStr);
                if (r.age < 0) r.age = 0;
                r.inMinutes = inMinutes;

                // Определяем, редактирование или добавление (простой способ через заголовок)
                wchar_t title[64];
                GetWindowTextW(hwnd, title, 64);
                bool editing = (wcsstr(title, L"Изменить") != nullptr);

                if (editing) {
                    int sel = ListView_GetNextItem(hListView, -1, LVNI_SELECTED);
                    if (sel >= 0 && sel < (int)rules.size())
                        rules[sel] = r;
                }
                else {
                    rules.push_back(r);
                }

                SaveRules();
                UpdateListView();
                DestroyWindow(hwnd);
            }
            else if (id == 108) DestroyWindow(hwnd);
        }
        else if (msg == WM_DRAWITEM) {
            LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
            if (dis->CtlType == ODT_BUTTON) {
                wchar_t text[64];
                GetWindowTextW(dis->hwndItem, text, 64);
                DrawRoundedButton(dis, text);
                return TRUE;
            }
        }
        else if (msg == WM_CLOSE) DestroyWindow(hwnd);
        else if (msg == WM_ERASEBKGND) {
            HDC hdc = (HDC)wParam;
            RECT rc; GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, hBgBrush);
            return 1;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
        });

    EnableWindow(parent, FALSE);
    MSG msg;
    while (IsWindow(hDlg) && GetMessageW(&msg, NULL, 0, 0)) {
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
}

void UpdateListView() {
    ListView_DeleteAllItems(hListView);
    for (size_t i = 0; i < rules.size(); ++i) {
        const auto& r = rules[i];
        std::wstring unit = r.inMinutes ? L"мин." : L"дн.";
        std::wstring line = r.folder + L"  →  " +
            (r.extensions.empty() ? L"все файлы" : r.extensions) +
            L"  (старше " + std::to_wstring(r.age) + L" " + unit + L")";

        LVITEMW item = { 0 };
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.pszText = (LPWSTR)line.c_str();
        ListView_InsertItem(hListView, &item);
    }
}

void LoadRules() {
    rules.clear();
    std::wifstream file(RULES_FILE);
    if (!file) return;
    std::wstring line;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::wstringstream ss(line);
        Rule r;
        std::getline(ss, r.folder, L'|');
        std::getline(ss, r.extensions, L'|');
        std::wstring ageStr, minStr;
        std::getline(ss, ageStr, L'|');
        std::getline(ss, minStr);
        r.age = _wtoi(ageStr.c_str());
        r.inMinutes = (minStr == L"1");
        if (!r.folder.empty()) rules.push_back(r);
    }
}

void SaveRules() {
    std::wofstream file(RULES_FILE);
    for (const auto& r : rules)
        file << r.folder << L"|" << r.extensions << L"|" << r.age << L"|" << (r.inMinutes ? L"1" : L"0") << L"\n";
}

bool MatchExtension(const std::wstring& filepath, const std::wstring& exts) {
    if (exts.empty()) return true;
    std::wstring ext = fs::path(filepath).extension().wstring();
    if (!ext.empty() && ext[0] == L'.') ext = ext.substr(1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);

    std::wstringstream ss(exts);
    std::wstring token;
    while (std::getline(ss, token, L',')) {
        token.erase(0, token.find_first_not_of(L" \t"));
        auto endpos = token.find_last_not_of(L" \t");
        if (endpos != std::wstring::npos) token.erase(endpos + 1);
        std::transform(token.begin(), token.end(), token.begin(), ::towlower);
        if (token == ext) return true;
    }
    return false;
}

bool IsOlderThan(const fs::path& p, int age, bool inMinutes) {
    if (age <= 0) return true;
    try {
        auto ftime = fs::last_write_time(p);
        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        auto diff = std::chrono::system_clock::now() - sctp;

        if (inMinutes)
            return diff > std::chrono::minutes(age);
        else
            return diff > std::chrono::hours(24LL * age);
    }
    catch (...) { return false; }
}

bool MoveToRecycleBin(const std::wstring& path) {
    std::wstring doubleNull = path + L'\0';
    SHFILEOPSTRUCTW op = { 0 };
    op.wFunc = FO_DELETE;
    op.pFrom = doubleNull.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
    return SHFileOperationW(&op) == 0;
}

void RunCleaning(bool silent) {
    if (rules.empty()) {
        if (!silent) MessageBoxW(hMainWnd, L"Нет правил.", L"MyCleaner", MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (!toRecycleBin)
        fs::create_directories(targetFolder);

    std::vector<fs::path> toProcess;
    std::wstring preview;

    for (const auto& rule : rules) {
        if (!fs::exists(rule.folder)) continue;
        try {
            for (const auto& entry : fs::directory_iterator(rule.folder)) {
                if (!entry.is_regular_file()) continue;
                auto path = entry.path();
                if (!MatchExtension(path.wstring(), rule.extensions)) continue;
                if (!IsOlderThan(path, rule.age, rule.inMinutes)) continue;

                toProcess.push_back(path);
                if (!silent && preview.size() < 1500)
                    preview += path.filename().wstring() + L"\n";
            }
        }
        catch (...) {}
    }

    if (toProcess.empty()) {
        if (!silent) MessageBoxW(hMainWnd, L"Подходящих файлов не найдено.", L"MyCleaner", MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (!silent) {
        std::wstring dest = toRecycleBin ? L"Корзину" : targetFolder;
        std::wstring msg = L"Будут отправлены в " + dest + L":\n\n" + preview + L"\nПродолжить?";
        if (MessageBoxW(hMainWnd, msg.c_str(), L"Подтверждение", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
    }

    int done = 0;
    for (const auto& src : toProcess) {
        try {
            if (toRecycleBin) {
                if (MoveToRecycleBin(src.wstring())) ++done;
            }
            else {
                fs::path dest = fs::path(targetFolder) / src.filename();
                int n = 1;
                while (fs::exists(dest)) {
                    dest = fs::path(targetFolder) / (src.stem().wstring() + L" (" + std::to_wstring(n++) + L")" + src.extension().wstring());
                }
                fs::rename(src, dest);
                ++done;
            }
        }
        catch (...) {}
    }

    if (!silent)
        MessageBoxW(hMainWnd, (L"Готово! Обработано файлов: " + std::to_wstring(done)).c_str(),
            L"MyCleaner", MB_OK | MB_ICONINFORMATION);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icex = { sizeof(icex), ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icex);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"MyCleanerClass";
    wc.hbrBackground = CreateSolidBrush(COLOR_BG);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);

    hMainWnd = CreateWindowExW(0, L"MyCleanerClass", L"MyCleaner",
        WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 620, 420,
        NULL, NULL, hInst, NULL);

    if (!hMainWnd) return 0;
    ShowWindow(hMainWnd, nCmdShow);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}