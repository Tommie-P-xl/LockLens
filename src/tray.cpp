#include "appearance.h"
#include "deletion.h"
#include <exdisp.h>
#include <shlguid.h>
#include <strsafe.h>

namespace {
constexpr wchar_t trayClass[] = L"LockLens.Tray.v1";
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t fileKey[] = L"Software\\Classes\\*\\shell\\LockLens";
constexpr wchar_t folderKey[] = L"Software\\Classes\\Directory\\shell\\LockLens";
constexpr UINT trayEvent = WM_APP+1;
enum { Open = 1, Inspect, Startup, Context, Exit, Prompt, ReviewSelection, Diagnostics, CopyDiagnostics };
HWND tray, tip, button, lastExplorer, sourceDialog;
HWINEVENTHOOK hook, titleHook, showHook;
struct PendingWindow {
    HWND dialog=nullptr, source=nullptr;
    DWORD pid=0, thread=0, sourceThread=0, sourcePid=0;
    std::shared_ptr<Handle> checker;
    bool reported=false;
};
bool diagnostic=false;
ULONGLONG diagnosticStart=0;
unsigned eventsSeen=0, launched=0, unresolved=0;
vector<PendingWindow> pending;
UINT taskbar;
bool hotkey;
NOTIFYICONDATAW icon{};
wstring quoted() { return L"\"" + exePath + L"\""; }
wstring command() { return quoted() + L" \"%1\""; }
wstring startup() { return quoted() + L" --tray"; }

wstring readValue(const wstring& key, LPCWSTR name = nullptr) {
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
        return {};
    vector<wchar_t> buf(size/sizeof(wchar_t)+1);
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, buf.data(), &size) != ERROR_SUCCESS)
        return {};
    return buf.data();
}
bool writeValue(const wstring& key, LPCWSTR name, const wstring& data) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, data.c_str(),
        DWORD((data.size()+1)*sizeof(wchar_t))) == ERROR_SUCCESS;
}
bool menuOn(const wstring& key) { return readValue(key+L"\\command") == command(); }
bool toggleMenu(bool remove) {
    bool ok = true;
    for (wstring key : {fileKey,folderKey}) {
        if (remove) {
            if (menuOn(key)) {
                auto child = key + L"\\command";
                if (RegDeleteKeyW(HKEY_CURRENT_USER, child.c_str()) ||
                    RegDeleteKeyW(HKEY_CURRENT_USER, key.c_str())) ok = false;
            }
        } else if (!writeValue(key+L"\\command", nullptr, command()) ||
                   !writeValue(key, nullptr, tr(L"使用 LockLens 检测占用",L"Check usage with LockLens")) ||
                   !writeValue(key, L"Icon", quoted()) ||
                   !writeValue(key, L"MultiSelectModel", L"Single")) ok = false;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return ok;
}

void launch(HWND source = nullptr,bool review=false) {
    wstring cmd = quoted() + tr(L" --zh", L" --en") +
                  (source ? (review?L" --review-selection ":L" --selection ") + std::to_wstring((UINT_PTR)source) : L" --open");
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exePath.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0,
                       nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else MessageBoxW(nullptr, tr(L"无法打开检测窗口。", L"Could not open the inspector."), L"LockLens", MB_ICONERROR);
}
void popup() {
    HMENU menu = CreatePopupMenu();
    bool automatic = !_wcsicmp(readValue(runKey,L"LockLens").c_str(),startup().c_str());
    DWORD approval[16]{}, bytes=sizeof(approval);
    bool blocked = automatic && RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run",
        L"LockLens", RRF_RT_REG_BINARY, nullptr, approval, &bytes)==ERROR_SUCCESS &&
        bytes>=sizeof(DWORD) && (approval[0] & 1u);
    bool installed = menuOn(fileKey) || menuOn(folderKey);
    AppendMenuW(menu, MF_STRING, Open, tr(L"打开检测窗口",L"Open inspector"));
    wstring entry = tr(L"检测资源管理器选中项",L"Inspect Explorer selection");
    if (hotkey) entry += L"\tCtrl+Alt+F10";
    AppendMenuW(menu, MF_STRING | (IsWindow(lastExplorer) ? 0 : MF_GRAYED), Inspect, entry.c_str());
    AppendMenuW(menu, MF_STRING | (IsWindow(lastExplorer) ? 0 : MF_GRAYED), ReviewSelection,
        tr(L"永久删除前检查所选项…",L"Review selection before deleting…"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (automatic && !blocked ? MF_CHECKED : 0), Startup,
        blocked ? tr(L"开机自启 · 系统已禁用…",L"Start with Windows · Disabled by system…") :
        automatic ? tr(L"开机自启 · 已开启", L"Start with Windows · On") :
                    tr(L"开机自启 · 已关闭", L"Start with Windows · Off"));
    AppendMenuW(menu, MF_STRING | (installed ? MF_CHECKED : 0), Context,
        tr(L"添加到右键菜单",L"Add to Explorer context menu"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (diagnostic?MF_CHECKED:0), Diagnostics,
        tr(L"记录本次托盘诊断",L"Record tray diagnostics"));
    if (diagnostic) AppendMenuW(menu, MF_STRING, CopyDiagnostics,
        tr(L"复制托盘诊断",L"Copy tray diagnostics"));
    AppendMenuW(menu, MF_STRING, Exit, tr(L"退出 LockLens", L"Exit LockLens"));
    SetMenuDefaultItem(menu, Open, FALSE);
    POINT pos;
    GetCursorPos(&pos);
    SetForegroundWindow(tray);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN,
                             pos.x, pos.y, 0, tray, nullptr);
    PostMessageW(tray, WM_NULL, 0, 0);
    DestroyMenu(menu);
    bool ok = true;
    ui::window=tray;
    switch (cmd) {
    case Open: launch(); break;
    case Inspect: launch(lastExplorer); break;
    case ReviewSelection: launch(lastExplorer,true); break;
    case Startup:
        if (blocked) {
            auto answer=MessageBoxW(tray,tr(L"Windows 已禁用此启动项。是否打开启动应用设置？选择“否”将移除本程序的启动项。",
                L"Windows disabled this entry. Open Startup Apps? Choose No to remove the entry."),
                L"LockLens",MB_YESNOCANCEL|MB_ICONINFORMATION);
            if (answer==IDYES) ShellExecuteW(nullptr,L"open",L"ms-settings:startupapps",nullptr,nullptr,SW_SHOWNORMAL);
            if (answer!=IDNO) break;
        }
        ok = automatic ? RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey,L"LockLens") == ERROR_SUCCESS :
            writeValue(runKey, L"LockLens", startup());
        break;
    case Context: ok = toggleMenu(installed); break;
    case Diagnostics:
        diagnostic=!diagnostic;
        eventsSeen=launched=unresolved=0;
        diagnosticStart=GetTickCount64();
        break;
    case CopyDiagnostics:
        ui::copyText(L"LockLens tray\r\nsession_ms="+std::to_wstring(GetTickCount64()-diagnosticStart)+
            L"\r\noperations_seen="+std::to_wstring(eventsSeen)+L"\r\ninspectors_started="+std::to_wstring(launched)+
            L"\r\nnot_recognized="+std::to_wstring(unresolved));
        break;
    case Exit: DestroyWindow(tray); break;
    }
    if (!ok) MessageBoxW(nullptr, tr(L"无法更新当前用户的设置。", L"Could not update your settings."),
                         L"LockLens", MB_ICONERROR);
}

bool explorerWindow(HWND h) {
    wchar_t name[80]{};
    GetClassNameW(h, name, _countof(name));
    return !wcscmp(name, L"CabinetWClass") || !wcscmp(name, L"ExploreWClass") ||
           !wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW");
}
// UI Automation runs only in the short-lived inspector, never on the tray's event thread.
PendingWindow* bindOperation(HWND h) {
    auto old=std::find_if(pending.begin(),pending.end(),[&](const auto& item){return item.dialog==h;});
    DWORD ownerPid=0;
    const DWORD ownerThread=GetWindowThreadProcessId(h,&ownerPid);
    if (old!=pending.end()) {
        if (old->pid==ownerPid && old->thread==ownerThread) return &*old;
        pending.erase(old);
    }
    wchar_t cls[64]{};
    GetClassNameW(h,cls,_countof(cls));
    if (wcscmp(cls,L"OperationStatusWindow")) return nullptr;
    PendingWindow entry;
    entry.dialog=h;
    entry.pid=ownerPid;
    entry.thread=ownerThread;
    if (!entry.thread || !isExplorerProcess(entry.pid)) return nullptr;
    const auto owner=GetAncestor(h,GA_ROOTOWNER);
    entry.source=explorerWindow(owner)?owner:lastExplorer;
    if (IsWindowVisible(entry.source))
        entry.sourceThread=GetWindowThreadProcessId(entry.source,&entry.sourcePid);
    if (diagnostic) ++eventsSeen;
    pending.push_back(std::move(entry));
    SetTimer(tray,3,250,nullptr);
    return &pending.back();
}
bool openInterruptedDelete(PendingWindow& item) {
    if (item.reported) return true;
    DWORD pid=0;
    HWND source=item.source;
    if (!item.sourceThread || !IsWindowVisible(source) ||
        GetWindowThreadProcessId(source,&pid)!=item.sourceThread || pid!=item.sourcePid)
        source=nullptr;
    auto cmd=quoted()+tr(L" --zh", L" --en")+L" --operation "+std::to_wstring((UINT_PTR)item.dialog)+
        L" "+std::to_wstring((UINT_PTR)source);
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exePath.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))
        return false;
    CloseHandle(pi.hThread);
    item.checker=std::make_shared<Handle>(pi.hProcess);
    item.reported=true;
    if (diagnostic) ++launched;
    return true;
}
void prompt(bool automatic=true) {
    HWND h = sourceDialog;
    if (!h || GetForegroundWindow() != h || !inUseTitle(h)) return;
    if (automatic) if (auto item=bindOperation(h)) {
        if (openInterruptedDelete(*item)) return;
    }
    RECT r{};
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetWindowRect(h, &r) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    UINT dpi = GetDpiForWindow(h);
    ui::window = tip;
    ui::readColors();
    int w = MulDiv(185, dpi, 96), height = MulDiv(36, dpi, 96);
    int x = std::max<int>(monitor.rcWork.left, std::min<int>(r.right-w, monitor.rcWork.right-w));
    int y = r.bottom+1+height <= monitor.rcWork.bottom ? r.bottom+1 : std::max<int>(monitor.rcWork.top,r.top-height-1);
    SetWindowPos(button, nullptr, 0, 0, w, height, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(tip, HWND_TOPMOST, x, y, w, height, SWP_SHOWWINDOW | SWP_NOACTIVATE);
}
void CALLBACK titleChanged(HWINEVENTHOOK, DWORD, HWND h, LONG id, LONG, DWORD, DWORD) {
    if (h != sourceDialog || id != OBJID_WINDOW) return;
    if (inUseTitle(h)) SetTimer(tray,1,180,nullptr);
    else ShowWindow(tip, SW_HIDE);
}
// Operation windows can appear without ever owning the foreground. Remember
// their source at show time rather than consulting the next focused window.
void CALLBACK shown(HWINEVENTHOOK,DWORD,HWND h,LONG object,LONG child,DWORD,DWORD) {
    if (!h || object!=OBJID_WINDOW || child!=CHILDID_SELF || GetAncestor(h,GA_ROOT)!=h) return;
    bindOperation(h);
}
void CALLBACK foreground(HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) {
    if (!h || h == tip) return;
    if (h == sourceDialog && IsWindowVisible(tip) && inUseTitle(h)) return;
    ShowWindow(tip, SW_HIDE);
    KillTimer(tray, 1);
    if (titleHook) { UnhookWinEvent(titleHook); titleHook = nullptr; }
    sourceDialog = nullptr;
    if (explorerWindow(h)) { lastExplorer = h; return; }
    wchar_t name[64]{};
    GetClassNameW(h, name, _countof(name));
    if (wcscmp(name, L"#32770") && wcscmp(name, L"OperationStatusWindow")) return;
    DWORD pid = 0;
    DWORD thread = GetWindowThreadProcessId(h, &pid);
    if (!isExplorerProcess(pid)) return;
    sourceDialog = h;
    HWND owner = GetAncestor(h, GA_ROOTOWNER);
    if (explorerWindow(owner)) lastExplorer = owner;
    bindOperation(h);
    titleHook = SetWinEventHook(EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE, nullptr,
                                titleChanged, pid, thread, WINEVENT_OUTOFCONTEXT);
    SetTimer(tray, 1, 180, nullptr);
}
LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == taskbar && taskbar) { Shell_NotifyIconW(NIM_ADD, &icon); return 0; }
    switch (msg) {
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_SYSCOLORCHANGE:
        if (button && IsWindowVisible(tip)) {
            ui::readColors();
            InvalidateRect(button,nullptr,TRUE);
        }
        break;
    case WM_DRAWITEM:
        if (w == Prompt) {
            auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(l);
            auto& c = ui::color;
            auto r = item.rcItem;
            ui::rounded(item.hDC,r,(item.itemState & ODS_SELECTED)?c.selection:c.card,c.accent,0);
            wchar_t caption[80];
            GetWindowTextW(button,caption,_countof(caption));
            LOGFONTW font{};
            font.lfHeight = -ui::px(14);
            font.lfWeight = FW_SEMIBOLD;
            wcscpy_s(font.lfFaceName,tr(L"Microsoft YaHei UI",L"Segoe UI"));
            auto face=CreateFontIndirectW(&font);
            ui::text(item.hDC,r,caption,c.accent,face,DT_CENTER);
            DeleteObject(face);
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(w) == Prompt) { ShowWindow(tip, SW_HIDE); launch(lastExplorer); }
        return 0;
    case WM_TIMER:
        if (w==1) { KillTimer(h,1); prompt(); }
        if (w==3) {
            // Large deletes can reach the first conflict minutes later.
            // Keep only live Explorer operation windows, not a global poll.
            pending.erase(std::remove_if(pending.begin(),pending.end(),[](auto& job) {
                DWORD pid=0;
                if (GetWindowThreadProcessId(job.dialog,&pid)!=job.thread || pid!=job.pid ||
                    !IsWindowVisible(job.dialog)) return true;
                if (!inUseTitle(job.dialog)) {
                    job.reported=false;
                    job.checker.reset();
                } else if (!job.reported) openInterruptedDelete(job);
                else if (job.checker && WaitForSingleObject(job.checker->h,0)==WAIT_OBJECT_0) {
                    DWORD code=0;
                    if (GetExitCodeProcess(job.checker->h,&code) && code==42) {
                        if (diagnostic) ++unresolved;
                        if (job.dialog==sourceDialog) prompt(false);
                    }
                    job.checker.reset();
                }
                return false;
            }),pending.end());
            if (pending.empty()) KillTimer(h,3);
            else SetTimer(h,3,1000,nullptr);
        }
        return 0;
    case WM_HOTKEY: {
        auto front = GetForegroundWindow();
        launch(explorerWindow(front) ? front : front == sourceDialog ? lastExplorer : nullptr);
        return 0;
    }
    case trayEvent:
        if (l == WM_LBUTTONUP) launch();
        if (l == WM_RBUTTONUP) popup();
        return 0;
    case WM_DESTROY:
        if (h == tray) {
            if (hook) UnhookWinEvent(hook);
            if (showHook) UnhookWinEvent(showHook);
            pending.clear();
            if (titleHook) UnhookWinEvent(titleHook);
            if (hotkey) UnregisterHotKey(tray, 1);
            Shell_NotifyIconW(NIM_DELETE, &icon);
            PostQuitMessage(0);
        }
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
} // namespace

int runTray(bool silent) {
    Handle single(CreateMutexW(nullptr, FALSE, L"Local\\LockLens.Tray.v1"));
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!silent) launch();
        return 0;
    }
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = proc;
    cls.lpszClassName = trayClass;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&cls)) return 1;
    tray = CreateWindowExW(WS_EX_TOOLWINDOW, trayClass, L"LockLens", WS_POPUP, 0,0,0,0,
                           nullptr, nullptr, instance, nullptr);
    if (!tray) return 1;
    tip = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, trayClass, L"", WS_POPUP,
                          0,0,0,0,tray,nullptr,instance,nullptr);
    button = CreateWindowW(L"BUTTON", tr(L"LockLens · 检测占用", L"LockLens · Check usage"),
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,0,0,0,0,tip,(HMENU)(UINT_PTR)Prompt,instance,nullptr);
    SendMessageW(button, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), FALSE);
    taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize = sizeof(icon);
    icon.hWnd = tray;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    icon.uCallbackMessage = trayEvent;
    icon.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(ID_ICON));
    hotkey = RegisterHotKey(tray, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F10) != FALSE;
    StringCchCopyW(icon.szTip, _countof(icon.szTip), tr(L"LockLens · 单击检测，右击设置", L"LockLens · Click to inspect, right-click for settings"));
    if (hotkey) StringCchCatW(icon.szTip, _countof(icon.szTip), L"\nCtrl + Alt + F10");
    if (!Shell_NotifyIconW(NIM_ADD, &icon) && !silent) { launch(); return 1; }
    hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, foreground,
                           0, 0, WINEVENT_OUTOFCONTEXT);
    showHook=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,nullptr,shown,0,0,
                             WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    foreground(nullptr, 0, GetForegroundWindow(), 0,0,0,0);
    MSG msg;
    while (GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}

// Never silently discard members of a mixed or virtual selection.
vector<wstring> selectedPaths(HWND explorer) {
    if (!explorerWindow(explorer)) return {};
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&windows)))) return {};
    wchar_t cls[64]{};
    GetClassNameW(explorer, cls, _countof(cls));
    bool desktop = !wcscmp(cls, L"WorkerW") || !wcscmp(cls,L"Progman");
    long count = 1;
    if (!desktop && FAILED(windows->get_Count(&count))) return {};
    for (long i = 0; i < count; ++i) {
        ComPtr<IDispatch> disp;
        VARIANT v{}, blank{};
        v.vt = VT_I4;
        v.lVal = desktop ? CSIDL_DESKTOP : i;
        if (desktop) {
            long hwnd;
            if (FAILED(windows->FindWindowSW(&v, &blank, SWC_DESKTOP, &hwnd,
                        SWFO_NEEDDISPATCH, &disp)) || !disp) continue;
        } else {
            if (FAILED(windows->Item(v, &disp)) || !disp) continue;
            ComPtr<IWebBrowserApp> app;
            SHANDLE_PTR hwnd;
            if (FAILED(disp.As(&app)) || FAILED(app->get_HWND(&hwnd)) || (HWND)hwnd != explorer) continue;
        }
        ComPtr<IServiceProvider> services;
        ComPtr<IShellBrowser> browser;
        ComPtr<IShellView> view;
        ComPtr<IFolderView2> folder;
        ComPtr<IShellItemArray> items;
        HWND viewHwnd;
        DWORD n;
        if (FAILED(disp.As(&services)) ||
            FAILED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) ||
            FAILED(browser->QueryActiveShellView(&view)) || FAILED(view->GetWindow(&viewHwnd)) ||
            !IsWindowVisible(viewHwnd) || FAILED(view.As(&folder)) ||
            FAILED(folder->GetSelection(FALSE, &items)) || !items ||
            FAILED(items->GetCount(&n)) || !n) continue;
        vector<wstring> paths;
        for (DWORD j=0;j<n;++j) {
            ComPtr<IShellItem> item;
            PWSTR name=nullptr;
            if (FAILED(items->GetItemAt(j,&item)) ||
                FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&name)) || !name) return {};
            paths.emplace_back(name);
            CoTaskMemFree(name);
        }
        return paths;
    }
    return {};
}
wstring selectedPath(HWND explorer) {
    auto paths=selectedPaths(explorer);
    return paths.size()==1 ? paths.front() : L"";
}
