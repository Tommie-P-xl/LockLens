#include "appearance.h"
#include <commctrl.h>
#include <thread>
#include <cwchar>
#include <windowsx.h>

namespace {
HWND panel, list;
bool missingSelection = false;

std::shared_ptr<Job> active;
Result results;
vector<FileLine> lines;
bool updating = false;
constexpr UINT done = WM_APP + 20;


void label(int id, const wstring& value) { SetDlgItemTextW(panel, id, value.c_str()); }
void enable(int id, bool enabled) { EnableWindow(GetDlgItem(panel, id), enabled); }
void emptyState(const wchar_t* message) {
    HWND empty = GetDlgItem(panel,ID_EMPTY);
    ShowWindow(list,message ? SW_HIDE : SW_SHOW);
    if (message) label(ID_EMPTY,message);
    ShowWindow(empty,message ? SW_SHOW : SW_HIDE);
    InvalidateRect(empty,nullptr,FALSE);
}
void selectionHint() {
    label(ID_INFO,tr(L"请只选一个文件或文件夹，也可拖入这里",L"Select a single file or folder, or drop one here"));
}
wstring input() {
    wchar_t buffer[32768];
    GetDlgItemTextW(panel, ID_PATH, buffer, _countof(buffer));
    return buffer;
}
int selection() { return ListView_GetNextItem(list, -1, LVNI_SELECTED); }

FileLine* selected() {
    int i=selection();
    return i>=0 && i<static_cast<int>(lines.size())?&lines[i]:nullptr;
}
void details() {
    auto line=selected();
    const Owner* o=line && line->current>=0?&line->owners[line->current]:nullptr;
    bool allowed=o && o->allowed && !active;
    enable(ID_CLOSE,allowed);
    enable(ID_FORCE,allowed);
    label(ID_SELECTED,line?line->path:L"");
    label(ID_HINT,!line?L"":!o?tr(L"点击进程列选择一个进程",L"Click the process column to select a process"):
        !allowed?tr(L"受保护的进程仅供查看",L"Protected process. View only."):
        L"PID "+std::to_wstring(o->pid)+L"   "+o->image);
}
void reset() {
    KillTimer(panel, 2);
    lines.clear();
    results = {};
    ListView_SetItemCount(list,0);
    emptyState(tr(L"将文件或文件夹拖到这里", L"Drop one file or folder here"));
    details();
    label(ID_INFO, tr(L"文件占用", L"File usage"));
}
void showResults() {
    results = std::move(active->result);
    bool cancelled = active->cancel;
    active.reset();
    KillTimer(panel, 1);
    for (int id : {ID_PATH,ID_SCAN,ID_FILE,ID_DIR}) enable(id, true);
    label(ID_SCAN, tr(L"检测", L"Scan"));
    if (cancelled) { reset(); label(ID_INFO, tr(L"已取消检测", L"Scan cancelled")); return; }
    if (results.error) {
        emptyState(tr(L"请选择其他目标或修改路径",L"Choose another item or edit the path"));
        label(ID_INFO, tr(L"无法访问，请检查路径和权限。错误码 ", L"Check the path and permissions. Error ") +
              std::to_wstring(results.error));
        return;
    }
    const auto size = results.owners.size();

    wstring summary = results.usage.empty() ? tr(L"未检测到占用", L"No users detected") :
        std::to_wstring(size)+tr(L" 个进程  ·  删除冲突 ",L" processes  ·  Conflicts ")+
        std::to_wstring(results.conflicts)+L" / "+std::to_wstring(results.usage.size());
    if (results.skipped) summary = tr(L"检测不完整，跳过项目或目录树 ", L"Partial scan, items or trees skipped: ") +
        std::to_wstring(results.skipped) + L"   ·   " + summary;
    label(ID_INFO, summary);
    emptyState(!results.usage.empty() ? nullptr : results.skipped ?
        tr(L"部分位置无法检查，请核对路径和权限",L"Some items were skipped. Check the path and permissions.") :
        tr(L"请回到资源管理器重试删除",L"Try deleting the item again in Explorer"));
    lines=byFile(results);
    groupFiles(lines,[](const FileLine& line)->const FileLine&{return line;});
    ListView_SetItemCount(list,static_cast<int>(lines.size()));
    ui::fitStatusColumn();
    if (!lines.empty()) ListView_SetItemState(list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    details();
}

void start(wstring path) {
    if (active) return;
    reset();
    path = fullPath(path);
    if (path.empty()) return;
    updating = true;
    label(ID_PATH, path);
    updating = false;
    active = std::make_shared<Job>();
    active->path = path;
    for (int id : {ID_PATH, ID_FILE, ID_DIR}) enable(id, false);
    label(ID_SCAN, tr(L"取消", L"Cancel"));
    emptyState(tr(L"正在查找相关进程…",L"Looking for processes…"));
    label(ID_INFO, tr(L"正在检测…", L"Scanning…"));
    SetTimer(panel, 1, 250, nullptr);
    std::thread([job=active, hwnd=panel] {
        try { scan(*job); }
        catch (...) { job->result.error = ERROR_NOT_ENOUGH_MEMORY; }
        PostMessageW(hwnd, done, 0, 0);
    }).detach();
}

void browse(bool folder) {
    ComPtr<IFileOpenDialog> picker;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&picker)))) return;
    FILEOPENDIALOGOPTIONS options;
    if (FAILED(picker->GetOptions(&options))) return;
    picker->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR |
                       FOS_DONTADDTORECENT | FOS_NODEREFERENCELINKS | (folder ? FOS_PICKFOLDERS : 0));
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (SUCCEEDED(picker->Show(panel)) && SUCCEEDED(picker->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        start(path);
        CoTaskMemFree(path);
    }
}

void action(bool force) {
    auto line=selected();
    if (active || !line || line->current<0) return;
    KillTimer(panel,2);
    Owner o=line->owners[line->current];
    if (!o.allowed) return;
    wstring question = tr(L"强制结束 ", L"Force quit ") + leaf(o.image) + L"  (PID " +
        std::to_wstring(o.pid) + L") ?\n\n" + o.image + L"\n\n" +
        tr(L"该进程中所有未保存的工作都可能丢失。", L"All unsaved work in this process may be lost.");
    if (force && MessageBoxW(panel, question.c_str(), L"LockLens",
        MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    auto result = closeOwner(o, force);
    if (result == Action::Sent || result == Action::Ended) {
        enable(ID_CLOSE, false);
        enable(ID_FORCE, false);
        label(ID_INFO, result == Action::Sent ?
            tr(L"已请求关闭，请留意程序的保存提示。", L"Close requested. Check for save prompts.") :
            tr(L"已结束进程，正在重新检测…", L"Process ended. Scanning again…"));
        SetTimer(panel, 2, 1300, nullptr);
    } else if (result == Action::NoWindow) {
        label(ID_INFO, tr(L"没有可关闭的窗口，请先尝试从程序自身退出。", L"No visible window. Try quitting from the app first."));
    } else if (result == Action::Changed) {
        start(input());
    } else {
        label(ID_INFO, tr(L"进程已退出或权限不足，请重新检测。", L"Process exited or permission denied. Scan again."));
    }
}

void init(HWND hwnd, const wstring& path) {
    panel = hwnd;
    list = GetDlgItem(panel, ID_LIST);

    SendMessageW(panel, WM_SETICON, ICON_BIG, (LPARAM)LoadIconW(instance, MAKEINTRESOURCEW(ID_ICON)));

    label(ID_FILE, tr(L"文件", L"File"));
    label(ID_DIR, tr(L"文件夹", L"Folder"));
    label(ID_SCAN, tr(L"检测", L"Scan"));
    label(ID_CLOSE, tr(L"正常关闭", L"Close app"));
    label(ID_FORCE, tr(L"强制结束", L"Force quit"));
    ui::init(hwnd,list);
    DragAcceptFiles(panel, TRUE);
    start(path);
    if (missingSelection) selectionHint();
}

INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch(msg) {
    case WM_INITDIALOG: init(h, *reinterpret_cast<wstring*>(l)); return TRUE;
    case WM_SIZE: ui::resize(); return FALSE;
    case WM_GETMINMAXINFO: if (ui::window) ui::minimum(l); return FALSE;
    case WM_DPICHANGED: PostMessageW(h, WM_APP+21, 0, 0); return FALSE;
    case WM_APP+21: ui::layout(); return TRUE;
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_SYSCOLORCHANGE:
        if (ui::window) ui::refresh();
        return FALSE;
    case WM_ERASEBKGND:
        if (!ui::backdrop) return FALSE;
        ui::paintBackground((HDC)w);
        return TRUE;
    case WM_CTLCOLORDLG: return (INT_PTR)ui::backdrop;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        auto id = GetDlgCtrlID((HWND)l);
        bool card = id == ID_PATH;
        auto& c = ui::color;
        SetTextColor((HDC)w, id==ID_TITLE || id==ID_PATH ? c.text : id==ID_INFO ? c.accent : c.muted);
        SetBkColor((HDC)w,card?c.card:c.page);
        return (INT_PTR)(card?ui::surface:ui::backdrop);
    }
    case WM_DRAWITEM: {
        auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if (item.CtlID==ID_COLUMNS) ui::header(item);
        else if (item.CtlID==ID_EMPTY) ui::drawEmpty(item);
        else ui::drawButton(item);
        return TRUE;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)w;
        wchar_t path[32768]{};
        if (!active) {
            if (DragQueryFileW(drop,0xffffffff,nullptr,0)==1 &&
                DragQueryFileW(drop,0,path,_countof(path))) start(path);
            else { label(ID_PATH,L""); reset(); selectionHint(); }
        }
        DragFinish(drop);
        return TRUE;
    }
    case WM_NOTIFY: {
        auto hdr=reinterpret_cast<NMHDR*>(l);
        if (hdr->hwndFrom!=list) return FALSE;
        int i=ui::index(hdr);
        if (ui::notify(hdr,i>=0 && i<static_cast<int>(lines.size())?&lines[i]:nullptr)) return TRUE;
        if (hdr->code==LVN_ITEMCHANGED) details();
        if (hdr->code==LVN_KEYDOWN) {
            auto key=reinterpret_cast<NMLVKEYDOWN*>(l)->wVKey;
            if (key=='C' && GetKeyState(VK_CONTROL)<0 && selected()) ui::copyText(selected()->details());
            if (key==VK_F5 && !active) start(input());
        }
        if (hdr->code==NM_CLICK && reinterpret_cast<NMITEMACTIVATE*>(l)->iSubItem==2 && selected())
            PostMessageW(h,WM_CONTEXTMENU,(WPARAM)list,0);
        return FALSE;
    }
    case WM_CONTEXTMENU: {
        if ((HWND)w!=list || active) return FALSE;
        auto line=selected();
        KillTimer(panel,2);
        int cmd=ui::menu(line);
        if (cmd==ui::rescan) start(input());
        if (cmd>=ui::firstOwner && line) { line->current=cmd-ui::firstOwner; details(); }
        return TRUE;
    }
    case done: showResults(); return TRUE;
    case WM_TIMER:
        if (w == 1 && active && !active->cancel)
            label(ID_INFO, tr(L"已检查项目   ", L"Items checked   ") + std::to_wstring(active->count.load()));
        if (w == 2) { KillTimer(h, 2); start(input()); }
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_PATH:
            if (HIWORD(w) == EN_CHANGE && !updating && !active) reset();
            if (HIWORD(w)==EN_SETFOCUS || HIWORD(w)==EN_KILLFOCUS) {
                auto r=ui::box(ID_PATH);
                InflateRect(&r,ui::px(18),ui::px(10));
                RedrawWindow(h,&r,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
            }
            break;
        case ID_FILE: browse(false); break;
        case ID_DIR: browse(true); break;
        case ID_GITHUB: ui::github(); break;
        case ID_CLOSE: action(false); break;
        case ID_FORCE: action(true); break;
        case IDOK:
        case ID_SCAN:
            if (active) {
                active->cancel = true;
                enable(ID_SCAN, false);
                label(ID_INFO, tr(L"正在取消…",L"Cancelling…"));
            } else start(input());
            break;
        case IDCANCEL: SendMessageW(h, WM_CLOSE, 0, 0); break;
        default: return FALSE;
        }
        return TRUE;
    case WM_CLOSE:
        if (active) active->cancel = true;
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}
} // namespace

int WINAPI wWinMain(HINSTANCE module, HINSTANCE, PWSTR, int) {
    instance = module;
    chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
    exePath = processPath(GetCurrentProcess());
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    int argc;
    LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!args) return 1;
    int first = 1;
    if (argc > first && (!wcscmp(args[first], L"--en") || !wcscmp(args[first], L"--zh")))
        chinese = !wcscmp(args[first++], L"--zh");
    if (argc > first && (!wcscmp(args[first], L"--light") || !wcscmp(args[first], L"--dark")))
        themeOverride = !wcscmp(args[first++], L"--dark");
    wstring arg = argc > first ? args[first] : L"";
    if (arg==L"--list") {
        vector<wstring> options;
        for (int i=first+1;i<argc;++i) options.emplace_back(args[i]);
        LocalFree(args);
        try { return listPaths(options); }
        catch (...) { return 2; }
    }
    bool operation=arg==L"--operation" && argc==first+3;
    bool review=arg==L"--review-delete" || arg==L"--review-selection";
    vector<wstring> targets;
    if (arg==L"--review-delete") {
        for (int i=first+1;i<argc;++i) targets.emplace_back(args[i]);
    }
    HWND source=operation ? (HWND)_wcstoui64(args[first+1],nullptr,10) : nullptr;
    HWND explorer = operation ? (HWND)_wcstoui64(args[first+2],nullptr,10) :
        (arg == L"--selection" || arg==L"--review-selection") && argc > first+1 ?
        reinterpret_cast<HWND>(_wcstoui64(args[first+1], nullptr, 10)) : nullptr;
    bool multiple = argc>first+1 && arg!=L"--selection";
    LocalFree(args);
    bool tray = arg.empty() || arg == L"--tray";
    wstring path = tray || multiple || arg == L"--open" || arg == L"--selection" ? L"" : fullPath(arg);
    wchar_t sys[MAX_PATH];
    if (GetSystemDirectoryW(sys, MAX_PATH)) SetCurrentDirectoryW(sys);
    if (tray) return runTray(arg == L"--tray");
    INITCOMMONCONTROLSEX initControls{sizeof(initControls), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&initControls);
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (operation || review) {
        if (arg==L"--review-selection") targets=selectedPaths(explorer);
        int code=operation ? runQueue(source,explorer) : reviewDeletion(targets);
        if (SUCCEEDED(hr)) CoUninitialize();
        return code;
    }
    if (explorer) path = selectedPath(explorer);
    missingSelection = multiple || (arg==L"--selection" && path.empty());
    auto ret = DialogBoxParamW(module, MAKEINTRESOURCEW(ID_PANEL), nullptr, dialog, (LPARAM)&path);
    ui::release();

    if (SUCCEEDED(hr)) CoUninitialize();
    return ret < 0 ? 1 : 0;
}
