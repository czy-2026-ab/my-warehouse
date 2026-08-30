// ============================================================================
// 窗口式记账系统 —— C++ 版本 (现代 C++ / Win32 API)
// ----------------------------------------------------------------------------
// 说明：
//   * 使用原生 Win32 API + 通用控件(ListView / StatusBar)，不依赖任何第三方库
//   * 数据保存在与 exe 同目录下的 ledger.csv（UTF-8 带 BOM）
//   * 编译：见同目录 README.md（MSVC 或 MinGW-w64 均可）
//
// 注：题目中写的 "C++18" 并非官方标准版本号（C++ 标准序列为
// 11/14/17/20/23…），此处按现代 C++（C++20）实现，可用 -std:c++20 编译。
// ============================================================================

// 强制使用 Unicode 版 Win32 API，保证宽字符(L"...")与各接口类型一致
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <fstream>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

// 链接通用控件库（MSVC 用 pragma；MinGW 在命令行加 -lcomctl32）
#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#endif

// ------------------------- 控件 / 菜单 ID -------------------------
#define IDC_LIST    100
#define IDC_STATUS  101
#define BTN_ADD     102
#define BTN_EDIT    103
#define BTN_DEL     104
#define BTN_STATS   105

#define IDM_EXIT    1000
#define IDM_ADD     1001
#define IDM_EDIT    1002
#define IDM_DEL     1003
#define IDM_STATS   1004
#define IDM_CLEAR   1005

// 添加/编辑对话框控件 ID
#define DLG_TYPE    200   // 类型（下拉框）
#define DLG_DATE    201
#define DLG_CAT     202
#define DLG_AMT     203
#define DLG_NOTE    204
#define DLG_OK      205
#define DLG_CANCEL  206

// ------------------------- 数据结构 -------------------------
struct Tx {
    int id;
    std::wstring date;
    std::wstring type;     // L"收入" / L"支出"
    std::wstring category;
    double amount;
    std::wstring note;
};

// ------------------------- 全局状态 -------------------------
HINSTANCE g_hInst   = NULL;
HWND      g_hMain   = NULL;
HWND      g_hList   = NULL;
HWND      g_hStatus = NULL;
std::vector<Tx> g_ledger;
int       g_nextId  = 1;
int       g_editId  = 0;   // <=0 表示新增；>0 表示正在编辑的记录 id
int       g_dlgResult = 0;  // 对话框返回值：1=确定，0=取消

// ------------------------- 字符串 / 编码工具 -------------------------
// 宽字符 -> UTF-8
std::string W2U8(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, NULL, 0, NULL, NULL);
    std::string out(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, &out[0], n, NULL, NULL);
    return out;
}
// UTF-8 -> 宽字符
std::wstring U82W(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, NULL, 0);
    std::wstring out(n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], n);
    return out;
}
// 数字格式化（界面用，宽字符，保留 2 位小数）
std::wstring fmt2(double v) {
    wchar_t b[64];
    swprintf(b, 64, L"%.2f", v);
    return b;
}
// 数字格式化（写文件用，UTF-8）
std::string fmt2u8(double v) {
    char b[64];
    snprintf(b, sizeof(b), "%.2f", v);
    return b;
}
// 今天日期 yyyy-mm-dd
std::wstring todayStr() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t b[32];
    swprintf(b, 32, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    return b;
}

// 数据文件路径：与 exe 同目录
std::wstring dataPath() {
    wchar_t buf[MAX_PATH];
    GetModuleFileName(NULL, buf, MAX_PATH);
    std::wstring p(buf);
    size_t pos = p.find_last_of(L"\\/");
    p = p.substr(0, pos + 1) + L"ledger.csv";
    return p;
}

// 极其简单的 CSV 行解析（支持双引号字段，引号内 "" 转义）
std::vector<std::string> parseCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string cur;
    bool inq = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inq) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
                else inq = false;
            } else cur += c;
        } else {
            if (c == '"') inq = true;
            else if (c == ',') { fields.push_back(cur); cur.clear(); }
            else cur += c;
        }
    }
    fields.push_back(cur);
    return fields;
}

// ------------------------- 持久化 -------------------------
void saveLedger() {
    std::ofstream f(W2U8(dataPath()), std::ios::binary);
    if (!f) return;
    f.write("\xEF\xBB\xBF", 3);            // UTF-8 BOM
    for (auto& t : g_ledger) {
        f << t.id << ","
          << "\"" << W2U8(t.date) << "\","
          << "\"" << W2U8(t.type) << "\","
          << "\"" << W2U8(t.category) << "\","
          << fmt2u8(t.amount) << ","
          << "\"" << W2U8(t.note) << "\"\n";
    }
}

void loadLedger() {
    std::ifstream f(W2U8(dataPath()), std::ios::binary);
    g_ledger.clear();
    g_nextId = 1;
    if (!f) return;
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        if (first) {  // 去掉可能的 BOM
            first = false;
            if (line.size() >= 3 && (unsigned char)line[0] == 0xEF &&
                (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
                line = line.substr(3);
        }
        auto fld = parseCsvLine(line);
        if (fld.size() < 6) continue;
        Tx t;
        t.id = atoi(fld[0].c_str());
        t.date = U82W(fld[1]);
        t.type = U82W(fld[2]);
        t.category = U82W(fld[3]);
        t.amount = atof(fld[4].c_str());
        t.note = U82W(fld[5]);
        if (t.id >= g_nextId) g_nextId = t.id + 1;
        g_ledger.push_back(t);
    }
}

// ------------------------- 列表 / 状态栏刷新 -------------------------
void refreshList() {
    ListView_DeleteAllItems(g_hList);
    int i = 0;
    for (auto& t : g_ledger) {
        LVITEM item = {0};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.iSubItem = 0;
        std::wstring idStr = std::to_wstring(t.id);
        item.pszText = (LPWSTR)idStr.c_str();
        ListView_InsertItem(g_hList, &item);
        ListView_SetItemText(g_hList, i, 1, (LPWSTR)t.date.c_str());
        ListView_SetItemText(g_hList, i, 2, (LPWSTR)t.type.c_str());
        ListView_SetItemText(g_hList, i, 3, (LPWSTR)t.category.c_str());
        std::wstring amt = fmt2(t.amount);
        ListView_SetItemText(g_hList, i, 4, (LPWSTR)amt.c_str());
        ListView_SetItemText(g_hList, i, 5, (LPWSTR)t.note.c_str());
        ++i;
    }
}

void updateStatus() {
    double inc = 0, exp = 0;
    for (auto& t : g_ledger)
        if (t.type == L"收入") inc += t.amount; else exp += t.amount;
    std::wstring s = L"  记录数: " + std::to_wstring(g_ledger.size())
        + L"    总收入: " + fmt2(inc)
        + L"    总支出: " + fmt2(exp)
        + L"    结余: " + fmt2(inc - exp);
    SendMessage(g_hStatus, SB_SETTEXT, 0, (LPARAM)s.c_str());
}

// 取当前 ListView 选中行的记录 id（无选中返回 0）
int getSelectedId() {
    int i = ListView_GetNextItem(g_hList, -1, LVNI_SELECTED);
    if (i < 0) return 0;
    wchar_t buf[32];
    ListView_GetItemText(g_hList, i, 0, buf, 32);
    return _wtoi(buf);
}

Tx* findTx(int id) {
    for (auto& t : g_ledger)
        if (t.id == id) return &t;
    return nullptr;
}

// ------------------------- 添加/编辑对话框 -------------------------
// 读取对话框字段并写入账本；成功返回 true（并关闭对话框）
bool commitAdd(HWND h) {
    wchar_t buf[256];
    HWND cb = GetDlgItem(h, DLG_TYPE);
    int sel = (int)SendMessage(cb, CB_GETCURSEL, 0, 0);
    std::wstring type = (sel == 1) ? L"收入" : L"支出";

    GetWindowText(GetDlgItem(h, DLG_DATE), buf, 256); std::wstring date = buf;
    GetWindowText(GetDlgItem(h, DLG_CAT),  buf, 256); std::wstring cat  = buf;
    if (cat.empty()) cat = L"未分类";
    GetWindowText(GetDlgItem(h, DLG_AMT),  buf, 256); std::wstring amtS = buf;
    GetWindowText(GetDlgItem(h, DLG_NOTE), buf, 256); std::wstring note = buf;

    if (date.empty()) { MessageBox(h, L"日期不能为空", L"提示", MB_OK); return false; }
    double amt = wcstod(amtS.c_str(), NULL);
    if (!(amt > 0)) { MessageBox(h, L"金额必须为大于 0 的数字", L"提示", MB_OK); return false; }

    if (g_editId > 0) {
        Tx* t = findTx(g_editId);
        if (t) { t->date = date; t->type = type; t->category = cat; t->amount = amt; t->note = note; }
    } else {
        Tx t;
        t.id = g_nextId++;
        t.date = date; t.type = type; t.category = cat; t.amount = amt; t.note = note;
        g_ledger.push_back(t);
    }
    saveLedger();
    refreshList();
    updateStatus();
    return true;
}

// 模态显示添加/编辑对话框
void DoModalAdd(HWND hwnd) {
    g_dlgResult = 0;
    RECT r;
    GetWindowRect(hwnd, &r);
    int x = r.left + (r.right - r.left) / 2 - 165;
    int y = r.top + (r.bottom - r.top) / 2 - 130;

    HWND hdlg = CreateWindowEx(
        0, L"AddDlgClass", (g_editId > 0 ? L"编辑记录" : L"添加记录"),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        x, y, 330, 250, hwnd, NULL, g_hInst, NULL);
    if (!hdlg) return;

    // 预填字段
    if (g_editId > 0) {
        Tx* t = findTx(g_editId);
        if (t) {
            SetWindowText(GetDlgItem(hdlg, DLG_DATE), t->date.c_str());
            SendMessage(GetDlgItem(hdlg, DLG_TYPE), CB_SELECTSTRING, -1, (LPARAM)t->type.c_str());
            SetWindowText(GetDlgItem(hdlg, DLG_CAT),  t->category.c_str());
            SetWindowText(GetDlgItem(hdlg, DLG_AMT),  fmt2(t->amount).c_str());
            SetWindowText(GetDlgItem(hdlg, DLG_NOTE), t->note.c_str());
        }
    } else {
        SetWindowText(GetDlgItem(hdlg, DLG_DATE), todayStr().c_str());
    }

    EnableWindow(hwnd, FALSE);
    ShowWindow(hdlg, SW_SHOW);
    SetForegroundWindow(hdlg);

    // 模态消息循环
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        if (!IsDialogMessage(hdlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (g_dlgResult != 0) break;   // 对话框已关闭
    }

    EnableWindow(hwnd, TRUE);
    SetForegroundWindow(hwnd);
}

// 添加/编辑对话框的窗口过程
LRESULT CALLBACK AddDlgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE: {
            // 类型下拉框
            HWND cb = CreateWindowEx(0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_CHILD | WS_VISIBLE,
                90, 15, 210, 200, h, (HMENU)DLG_TYPE, g_hInst, NULL);
            SendMessage(cb, CB_ADDSTRING, 0, (LPARAM)L"支出");
            SendMessage(cb, CB_ADDSTRING, 0, (LPARAM)L"收入");
            SendMessage(cb, CB_SETCURSEL, 0, 0);

            CreateWindowEx(0, L"STATIC", L"日期:", SS_LEFT | WS_CHILD | WS_VISIBLE,
                15, 18, 60, 20, h, NULL, g_hInst, NULL);
            CreateWindowEx(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE,
                90, 15, 210, 22, h, (HMENU)DLG_DATE, g_hInst, NULL);

            CreateWindowEx(0, L"STATIC", L"分类:", SS_LEFT | WS_CHILD | WS_VISIBLE,
                15, 48, 60, 20, h, NULL, g_hInst, NULL);
            CreateWindowEx(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE,
                90, 45, 210, 22, h, (HMENU)DLG_CAT, g_hInst, NULL);

            CreateWindowEx(0, L"STATIC", L"金额:", SS_LEFT | WS_CHILD | WS_VISIBLE,
                15, 78, 60, 20, h, NULL, g_hInst, NULL);
            CreateWindowEx(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE,
                90, 75, 210, 22, h, (HMENU)DLG_AMT, g_hInst, NULL);

            CreateWindowEx(0, L"STATIC", L"备注:", SS_LEFT | WS_CHILD | WS_VISIBLE,
                15, 108, 60, 20, h, NULL, g_hInst, NULL);
            CreateWindowEx(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE,
                90, 105, 210, 22, h, (HMENU)DLG_NOTE, g_hInst, NULL);

            CreateWindowEx(0, L"BUTTON", L"确定",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                90, 150, 90, 30, h, (HMENU)DLG_OK, g_hInst, NULL);
            CreateWindowEx(0, L"BUTTON", L"取消",
                WS_CHILD | WS_VISIBLE,
                200, 150, 90, 30, h, (HMENU)DLG_CANCEL, g_hInst, NULL);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(w);
            if (id == DLG_OK && HIWORD(w) == BN_CLICKED) {
                if (commitAdd(h)) { g_dlgResult = 1; DestroyWindow(h); }
                return 0;
            }
            if (id == DLG_CANCEL && HIWORD(w) == BN_CLICKED) {
                g_dlgResult = 0; DestroyWindow(h); return 0;
            }
            break;
        }
        case WM_CLOSE:
            g_dlgResult = 0; DestroyWindow(h); return 0;
    }
    return DefWindowProc(h, m, w, l);
}

// ------------------------- 主窗口 -------------------------
void showStats(HWND h) {
    double inc = 0, exp = 0;
    for (auto& t : g_ledger)
        if (t.type == L"收入") inc += t.amount; else exp += t.amount;
    std::wstring s = L"记录数: " + std::to_wstring(g_ledger.size())
        + L"\n总收入: " + fmt2(inc)
        + L"\n总支出: " + fmt2(exp)
        + L"\n结余: " + fmt2(inc - exp);
    MessageBox(h, s.c_str(), L"统计", MB_OK);
}

void OnCommand(HWND h, WPARAM w) {
    int id = LOWORD(w);
    switch (id) {
        case BTN_ADD:
        case IDM_ADD:
            g_editId = 0; DoModalAdd(h); break;

        case BTN_EDIT:
        case IDM_EDIT: {
            int sid = getSelectedId();
            if (!sid) { MessageBox(h, L"请先选择一条记录", L"提示", MB_OK); break; }
            g_editId = sid; DoModalAdd(h); break;
        }
        case BTN_DEL:
        case IDM_DEL: {
            int sid = getSelectedId();
            if (!sid) { MessageBox(h, L"请先选择一条记录", L"提示", MB_OK); break; }
            if (MessageBox(h, L"确定删除这条记录吗？", L"确认", MB_YESNO) == IDYES) {
                auto it = std::find_if(g_ledger.begin(), g_ledger.end(),
                    [sid](const Tx& t) { return t.id == sid; });
                if (it != g_ledger.end()) g_ledger.erase(it);
                saveLedger(); refreshList(); updateStatus();
            }
            break;
        }
        case BTN_STATS:
        case IDM_STATS:
            showStats(h); break;

        case IDM_CLEAR:
            if (MessageBox(h, L"确定清空所有记录？", L"确认", MB_YESNO) == IDYES) {
                g_ledger.clear(); g_nextId = 1;
                saveLedger(); refreshList(); updateStatus();
            }
            break;

        case IDM_EXIT:
            DestroyWindow(h); break;
    }
}

void OnSize(HWND h) {
    RECT r; GetClientRect(h, &r);
    int margin = 10;
    int statusH = 22;
    int btnY = r.bottom - statusH - 40;
    int listH = btnY - margin * 2 - 6;
    if (listH < 50) listH = 50;

    MoveWindow(g_hList, margin, margin, r.right - margin * 2, listH, TRUE);

    int bx = margin;
    MoveWindow(GetDlgItem(h, BTN_ADD),   bx, btnY, 90, 30, TRUE); bx += 100;
    MoveWindow(GetDlgItem(h, BTN_EDIT),  bx, btnY, 90, 30, TRUE); bx += 100;
    MoveWindow(GetDlgItem(h, BTN_DEL),   bx, btnY, 90, 30, TRUE); bx += 100;
    MoveWindow(GetDlgItem(h, BTN_STATS), bx, btnY, 90, 30, TRUE);

    MoveWindow(g_hStatus, 0, r.bottom - statusH, r.right, statusH, TRUE);
}

void OnCreate(HWND h) {
    // 列表视图
    g_hList = CreateWindowEx(0, WC_LISTVIEW, L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | WS_BORDER,
        10, 10, 700, 300, h, (HMENU)IDC_LIST, g_hInst, NULL);
    ListView_SetExtendedListViewStyle(g_hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

    LVCOLUMN c = {0};
    c.mask = LVCF_TEXT | LVCF_WIDTH;
    const wchar_t* headers[] = { L"ID", L"日期", L"类型", L"分类", L"金额", L"备注" };
    int widths[] = { 50, 100, 70, 100, 100, 200 };
    for (int i = 0; i < 6; ++i) {
        c.cx = widths[i];
        c.pszText = (LPWSTR)headers[i];
        ListView_InsertColumn(g_hList, i, &c);
    }

    // 状态栏
    g_hStatus = CreateWindowEx(0, STATUSCLASSNAME, L"",
        SBARS_SIZEGRIP | WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, h, (HMENU)IDC_STATUS, g_hInst, NULL);

    // 按钮
    CreateWindowEx(0, L"BUTTON", L"添加", WS_CHILD | WS_VISIBLE, 10, 360, 90, 30,
        h, (HMENU)BTN_ADD, g_hInst, NULL);
    CreateWindowEx(0, L"BUTTON", L"编辑", WS_CHILD | WS_VISIBLE, 110, 360, 90, 30,
        h, (HMENU)BTN_EDIT, g_hInst, NULL);
    CreateWindowEx(0, L"BUTTON", L"删除", WS_CHILD | WS_VISIBLE, 210, 360, 90, 30,
        h, (HMENU)BTN_DEL, g_hInst, NULL);
    CreateWindowEx(0, L"BUTTON", L"统计", WS_CHILD | WS_VISIBLE, 310, 360, 90, 30,
        h, (HMENU)BTN_STATS, g_hInst, NULL);

    // 菜单
    HMENU menu = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenu(file, MF_STRING, IDM_EXIT, L"退出");
    AppendMenu(menu, MF_POPUP, (UINT_PTR)file, L"文件");

    HMENU act = CreatePopupMenu();
    AppendMenu(act, MF_STRING, IDM_ADD,   L"添加");
    AppendMenu(act, MF_STRING, IDM_EDIT,  L"编辑");
    AppendMenu(act, MF_STRING, IDM_DEL,   L"删除");
    AppendMenu(act, MF_STRING, IDM_STATS, L"统计");
    AppendMenu(act, MF_SEPARATOR, 0, NULL);
    AppendMenu(act, MF_STRING, IDM_CLEAR, L"清空全部");
    AppendMenu(menu, MF_POPUP, (UINT_PTR)act, L"操作");
    SetMenu(h, menu);

    loadLedger();
    refreshList();
    updateStatus();
}

LRESULT CALLBACK MainWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE:  OnCreate(h);  return 0;
        case WM_SIZE:    OnSize(h);    return 0;
        case WM_COMMAND: OnCommand(h, w); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProc(h, m, w, l);
}

// ------------------------- 程序入口 -------------------------
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    g_hInst = hInst;

    // 初始化通用控件（ListView / StatusBar）
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    // 注册主窗口类
    WNDCLASS wc = {0};
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"BookkeeperMain";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClass(&wc);

    // 注册添加/编辑对话框类
    WNDCLASS wc2 = {0};
    wc2.lpfnWndProc = AddDlgProc;
    wc2.hInstance = hInst;
    wc2.lpszClassName = L"AddDlgClass";
    wc2.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClass(&wc2);

    g_hMain = CreateWindowEx(0, L"BookkeeperMain", L"记账系统 v1.0 (C++)",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 800, 520,
        NULL, NULL, hInst, NULL);
    ShowWindow(g_hMain, nCmdShow);
    UpdateWindow(g_hMain);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
