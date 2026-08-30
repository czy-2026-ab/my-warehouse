# 窗口式记账系统（三语言实现）

同一套记账功能，分别用 **C++ / JavaScript / Python** 实现，均为「窗口式」图形界面。
功能一致：添加（收入/支出）、编辑、删除、按日期排序展示、实时统计（总收入/总支出/结余）、数据本地持久化。

---

## 目录结构

```
bookkeeping/
├── python/
│   └── bookkeeper.py      # Python 3 + tkinter（标准库，零依赖）
├── js/
│   └── index.html         # 纯前端 HTML+CSS+JS（浏览器窗口，localStorage 持久化）
└── cpp/
    ├── main.cpp           # C++ / Win32 API（原生，零第三方库）
    └── bookkeeper.exe     # 已编译好的 64 位可执行文件（MinGW-w64 生成）
```

---

## 运行方式

### 1) Python（推荐 Python 3.8+，含 3.14.7）
```bash
cd python
python bookkeeper.py
```
- 数据保存在同目录 `ledger.json`
- 顶部菜单「文件 → 导出 CSV」可导出为表格

### 2) JavaScript
直接用浏览器打开 `js/index.html` 即可（双击文件，或拖进 Chrome/Edge）。
- 数据保存在浏览器 `localStorage`（key: `ledger_v1`），刷新/重开不丢
- 纯前端，无需服务器、无需联网

### 3) C++
- 直接运行已编译的 `cpp/bookkeeper.exe`（Windows 64 位）
- 数据保存在 exe 同目录 `ledger.csv`（UTF-8 带 BOM，可用 Excel 直接打开）
- 重新编译（任选一种工具链）：

  **MinGW-w64**
  ```bash
  g++ -std=c++17 -O2 -mwindows main.cpp -o bookkeeper.exe -lcomctl32
  ```
  **MSVC（Visual Studio 开发者命令提示符）**
  ```bat
  cl /std:c++17 /EHsc /DUNICODE /D_UNICODE main.cpp /link comctl32.lib user32.lib gdi32.lib kernel32.lib /SUBSYSTEM:WINDOWS
  ```
  > `-mwindows` / `/SUBSYSTEM:WINDOWS` 表示编译为图形界面程序（无黑色控制台窗口）。

---


## 已验证
| 语言 | 验证方式 | 结果 |
|------|----------|------|
| Python | `python -m py_compile` | ✅ 通过 |
| JS | `node --check`（提取内联脚本） | ✅ 通过 |
| C++ | TDM-GCC 4.9.2 `g++ -std=c++11 -mwindows -lcomctl32` 编译 | ✅ 生成 exe |

> 注：本环境为无图形界面的沙箱，GUI 窗口的实际交互（点击/渲染）需在你本机运行验证；
> 上述为静态编译/语法层面的验证。
