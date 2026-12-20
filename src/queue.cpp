#include "appearance.h"
#include "deletion.h"
#include <thread>
#include <set>
#include <deque>
#include <map>

namespace {
constexpr UINT addOperation=WM_APP+60;
constexpr UINT drainPending=WM_APP+61;
constexpr wchar_t queueTitle[]=L"LockLens · Explorer";
struct Batch {
    DeleteTask task;
    HWND explorer=nullptr;
    PathIssue issue=PathIssue::None;
    bool verified=false;
};
struct Work {
    Job job;
    std::atomic<bool> finished{false};
};
struct Row {
    Target target;
    std::shared_ptr<Batch> batch;
    std::shared_ptr<Work> work;
    vector<bool> chosen;
    bool checked=false, ready=false;
    wstring error;
};
using Entry=std::shared_ptr<Row>;
using Entries=vector<Entry>;
Entries rows;
HWND panel, items, processes;
std::deque<std::pair<HWND,HWND>> incoming;
bool syncing=false, busy=false;
bool manual=false;
int focused=-1;
HIMAGELIST padding=nullptr;

void label(int id,const wstring& value) { SetDlgItemTextW(panel,id,value.c_str()); }
void enable(int id,bool state) { EnableWindow(GetDlgItem(panel,id),state); }
wstring number(size_t n) { return std::to_wstring(n); }
wstring processName(const Owner& o) {
    return (o.image.empty()?wstring(tr(L"无法读取",L"Unknown")):leaf(o.image))+L"  ·  PID "+number(o.pid);
}
void setCell(HWND table,int row,int column,wstring value) {
    ListView_SetItemText(table,row,column,value.data());
}
void insert(HWND table,int index,wstring value) {
    LVITEMW item{};
    item.iItem=index;
    item.mask=LVIF_TEXT;
    item.pszText=value.data();
    ListView_InsertItem(table,&item);
}
bool eligible(const Entry& entry) {
    if (!entry->ready || !entry->target.identified || entry->batch->issue!=PathIssue::None ||
        !entry->batch->verified) return false;
    const auto& result=entry->work->job.result;
    return !result.error && !result.skipped;
}
const wchar_t* reason(PathIssue issue) {
    switch (issue) {
    case PathIssue::MissingSelection: return tr(L"未读取到原选中项",L"Original selection unavailable");
    case PathIssue::Source: return tr(L"选中路径与删除来源不符或来源未知",L"Source folder unknown or different");
    case PathIssue::Identity: return tr(L"无法读取文件标识",L"File identity unavailable");
    case PathIssue::Count: return tr(L"选中数量超过删除任务数量",L"Too many selected items");
    case PathIssue::Ambiguous: return tr(L"多个位置有同名项目，无法确定目标",L"Multiple matching paths");
    case PathIssue::Unavailable: return tr(L"项目已移动、不可访问或为链接",L"Item missing, inaccessible or a link");
    default: return tr(L"占用项目与原任务名称不符",L"Blocked name could not be matched");
    }
}
void actions() {
    size_t checked=0, selectedOwners=0;
    bool ready=true, canDelete=true;
    for (auto& entry:rows) {
        if (!entry->checked) continue;
        ++checked;
        if (!eligible(entry)) { ready=false; continue; }
        auto chosen=std::count(entry->chosen.begin(),entry->chosen.end(),true);
        selectedOwners+=chosen;
        if (!entry->chosen.empty() && !chosen) canDelete=false;
    }
    label(ID_INFO,tr(L"已勾选  ",L"Selected  ")+number(checked)+L" / "+number(rows.size())+
          tr(L"  项",L"  items"));
    enable(ID_ABORT,!busy && checked);
    enable(ID_CLOSE,!busy && ready && canDelete && selectedOwners);
    enable(ID_FORCE,!busy && checked && ready && canDelete);
    label(ID_FORCE,selectedOwners || !checked || !ready || !canDelete ? tr(L"结束进程并永久删除",L"End and delete permanently") :
                                               tr(L"永久删除所选项",L"Delete checked items"));
    enable(ID_SCAN,!busy);
    enable(ID_ALL,!busy && checked<rows.size());
    enable(ID_NONE,!busy && checked>0);
}
void updateRow(int index) {
    auto& entry=rows[index];
    auto& path=entry->target.path;
    wstring state,summary;
    if (path.empty()) state=tr(L"路径未知",L"Unknown path");
    else if (!entry->ready) state=tr(L"检测中 ",L"Scan ")+number(entry->work->job.count.load());
    else {
        auto& result=entry->work->job.result;
        if (!entry->error.empty()) state=entry->error;
        else if (!eligible(entry)) state=tr(L"仅供查看",L"View only");
        else if (result.owners.empty()) state=tr(L"未见占用",L"No lock");
        else if (result.conflicts) state=tr(L"删除冲突 ",L"Conflicts ")+number(result.conflicts);
        else state=tr(L"正在使用",L"In use");
        if (!result.owners.empty()) {
            summary=leaf(result.owners.front().image);
            if (result.owners.size()>1) summary+=L" +"+number(result.owners.size()-1);
        }
    }
    setCell(items,index,1,summary);
    setCell(items,index,2,state);
}
void details() {
    syncing=true;
    ListView_DeleteAllItems(processes);
    enable(ID_USAGE,false);
    label(ID_USAGE,tr(L"占用明细",L"Usage details"));
    if (focused<0 || focused>=static_cast<int>(rows.size())) {
        label(ID_SELECTED,L"");
        label(ID_IMAGE,tr(L"选择一行查看占用进程",L"Select a row to inspect processes"));
    } else {
        auto& row=rows[focused];
        label(ID_SELECTED,row->target.path.empty()?row->batch->task.original.summary:row->target.path);
        auto issue=row->batch->issue;
        label(ID_IMAGE,tr(L"正在检测占用…",L"Scanning for open files…"));
        if (row->target.path.empty()) {
            label(ID_IMAGE,wstring(reason(issue))+tr(L"。请重新选中原项目后刷新。",L". Reselect the target and rescan."));
        } else if (issue!=PathIssue::None) {
            label(ID_IMAGE,wstring(reason(issue))+tr(L"。正在只读检测候选路径…",L". Checking candidate only…"));
        }
        if (row->ready) {
            auto& result=row->work->job.result;
            auto& owners=result.owners;
            enable(ID_USAGE,!result.error && !result.usage.empty());
            if (result.error==ERROR_FILE_INVALID) label(ID_IMAGE,tr(L"文件已被移动或替换。请重新检查原路径。",L"Target moved or replaced. Check the original path."));
            else if (result.error) label(ID_IMAGE,tr(L"无法检查路径，系统错误 ",L"Cannot inspect path. Windows error ")+number(result.error));
            else if (issue!=PathIssue::None) label(ID_IMAGE,wstring(reason(issue))+(owners.empty()?
                tr(L"。候选路径未查到进程。",L". No process found on candidate."):
                tr(L"。以下是候选路径的只读结果。",L". Candidate only. View only.")));
            else if (result.skipped) label(ID_IMAGE,tr(L"仅供查看，跳过项目或目录树 ",L"View only. Skipped items or trees ")+number(result.skipped));
            else if (!eligible(row)) label(ID_IMAGE,reason(PathIssue::Name));
            else if (owners.empty()) label(ID_IMAGE,tr(L"未检测到占用进程",L"No process detected"));
            else label(ID_IMAGE,tr(L"删除冲突 ",L"Conflicts ")+number(result.conflicts)+L" / "+number(result.usage.size())+
                tr(L" 项  ·  勾选要结束的进程",L" items in use  ·  Check processes to end"));
            for (int i=0;i<static_cast<int>(owners.size());++i) {
                auto& o=owners[i];
                insert(processes,i,processName(o));
                setCell(processes,i,1,o.allowed?o.image:tr(L"受保护 · 仅供查看",L"Protected · View only"));
                ListView_SetCheckState(processes,i,row->chosen[i]);
            }
        }
        const auto& description=row->batch->task.original.description;
        if (!description.empty() && (row->target.path.empty() ||
            (row->ready && !eligible(row) && row->work->job.result.owners.empty()))) {
            label(ID_USAGE,tr(L"系统提示",L"Explorer info"));
            enable(ID_USAGE,true);
            insert(processes,0,tr(L"资源管理器提示",L"Explorer message"));
            setCell(processes,0,1,description.substr(0,description.find_first_of(L"\r\n")));
        }
    }
    syncing=false;
    actions();
}
void rebuild(int focus) {
    syncing=true;
    ListView_DeleteAllItems(items);
    for (int i=0;i<static_cast<int>(rows.size());++i) {
        auto& row=rows[i];
        insert(items,i,row->target.path.empty()?row->batch->task.original.item:leaf(row->target.path));
        ListView_SetCheckState(items,i,row->checked);
        updateRow(i);
    }
    focused=std::min(focus,static_cast<int>(rows.size())-1);
    if (focused>=0) {
        ListView_SetItemState(items,focused,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
        ListView_EnsureVisible(items,focused,FALSE);
    }
    syncing=false;
    details();
}
void scanEntries(const Entries& entries) {
    vector<std::shared_ptr<Work>> work;
    for (auto& row:entries) {
        if (row->target.path.empty()) continue;
        if (row->work) row->work->job.cancel=true;
        row->ready=false;
        row->chosen.clear();
        row->work=std::make_shared<Work>();
        row->work->job.path=row->target.path;
        work.push_back(row->work);
    }
    if (work.empty()) return;
    SetTimer(panel,1,120,nullptr);
    // One sequential worker per incoming selection, never one thread per file.
    std::thread([work=std::move(work)] {
        for (auto& item:work) {
            if (item->job.cancel) continue;
            try { scan(item->job); }
            catch (...) { item->job.result.error=ERROR_NOT_ENOUGH_MEMORY; }
            item->finished=true;
        }
    }).detach();
}
void pollResults() {
    bool changed=false, waiting=false;
    for (int i=0;i<static_cast<int>(rows.size());++i) {
        auto& row=rows[i];
        if (row->ready || !row->work) continue;
        if (!row->work->finished) { waiting=true; updateRow(i); continue; }
        row->ready=true;
        changed=true;
        auto& job=row->work->job;
        if (row->target.identified && !row->target.unchanged()) job.result.error=ERROR_FILE_INVALID;
        // Explorer can stop at any descendant, including the second file
        // held by the same process. Never match just the owner's example.
        if (row->batch->issue==PathIssue::None && !row->batch->verified && !job.result.error) {
            for (auto& use:job.result.usage) if (row->batch->task.matches(use.path)) {
                row->batch->verified=true;
                break;
            }
        }
        for (auto& o:job.result.owners) {
            row->chosen.push_back(eligible(row) && job.result.owners.size()==1 && o.allowed && o.conflict);
        }
    }
    if (!waiting) KillTimer(panel,1);
    if (changed) {
        for (int i=0;i<static_cast<int>(rows.size());++i) updateRow(i);
        details();
    }
}

bool append(HWND dialog,HWND explorer) {
    auto selection=selectedPaths(explorer);
    size_t before=rows.size();
    int total=1;
    for (int i=0;i<total;++i) {
        auto group=std::make_shared<Batch>();
        auto& task=group->task;
        bool attached=task.attach(dialog,i);
        total=task.tiles;
        if (!attached) continue;
        bool known=false;
        for (auto& old:rows) {
            auto& t=old->batch->task;
            if (!t.detached && t.dialog==dialog && t.original.item==task.original.item &&
                t.original.summary==task.original.summary) { known=true; break; }
        }
        if (known) continue;
        auto resolved=task.resolve(selection);
        group->explorer=explorer;
        group->issue=resolved.issue;
        group->verified=resolved.verified();
        if (resolved.targets.empty()) resolved.targets.emplace_back();
        for (auto& target:resolved.targets) {
            auto row=std::make_shared<Row>();
            row->batch=group;
            row->target=std::move(target);
            rows.push_back(row);
        }
    }
    if (before==rows.size()) return false;
    if (!before && rows.size()==1) rows.front()->checked=true;
    if (panel) {
        Entries added(rows.begin()+before,rows.end());
        scanEntries(added);
        rebuild(focused<0?0:focused);
        label(ID_HINT,tr(L"新项目已加入，之前的勾选保持不变。",L"New items added. Your selection has been preserved."));
        if (IsIconic(panel)) ShowWindow(panel,SW_RESTORE);
        if (GetForegroundWindow()==dialog) SetForegroundWindow(panel);
    }
    return true;
}

struct Review { wstring title, warning, content, yes; };
INT_PTR CALLBACK reviewProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch(msg) {
    case WM_INITDIALOG: {
        auto& r=*reinterpret_cast<Review*>(l);
        SetDlgItemTextW(h,ID_TITLE,r.title.c_str());
        SetDlgItemTextW(h,ID_HINT,r.warning.c_str());
        ui::themeScrollbar(GetDlgItem(h,ID_REVIEW));
        SendDlgItemMessageW(h,ID_REVIEW,EM_SETLIMITTEXT,0,0);
        if (!SetDlgItemTextW(h,ID_REVIEW,r.content.c_str()) ||
            GetWindowTextLengthW(GetDlgItem(h,ID_REVIEW))!=static_cast<int>(r.content.size())) {
            EndDialog(h,IDCANCEL);
            return TRUE;
        }
        SetDlgItemTextW(h,ID_FORCE,r.yes.c_str());
        if (r.yes.empty()) ShowWindow(GetDlgItem(h,ID_FORCE),SW_HIDE);
        SetDlgItemTextW(h,IDCANCEL,tr(L"返回",L"Back"));
        for (int id:{ID_TITLE,ID_HINT,ID_REVIEW,ID_FORCE,IDCANCEL})
            SendDlgItemMessageW(h,id,WM_SETFONT,(WPARAM)(id==ID_TITLE?ui::title:ui::body),TRUE);
        BOOL dark=darkMode() && !ui::highContrast;
        DwmSetWindowAttribute(h,20,&dark,sizeof(dark));
        SetFocus(GetDlgItem(h,IDCANCEL));
        return FALSE;
    }
    case WM_THEMECHANGED: case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE: {
        ui::refresh();
        BOOL dark=darkMode() && !ui::highContrast;
        DwmSetWindowAttribute(h,20,&dark,sizeof(dark));
        RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN);
        return FALSE;
    }
    case WM_CTLCOLORDLG: return (INT_PTR)ui::backdrop;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: {
        bool card=GetDlgCtrlID((HWND)l)==ID_REVIEW;
        SetBkColor((HDC)w,card?ui::color.card:ui::color.page);
        SetTextColor((HDC)w,ui::color.text);
        return (INT_PTR)(card?ui::surface:ui::backdrop);
    }
    case WM_DRAWITEM: ui::drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
    case WM_COMMAND:
        if (LOWORD(w)==IDCANCEL || LOWORD(w)==ID_FORCE) { EndDialog(h,LOWORD(w)); return TRUE; }
        break;
    case WM_CLOSE: EndDialog(h,IDCANCEL); return TRUE;
    }
    return FALSE;
}

bool confirm(const Entries& picked,bool erase) {
    Review r;
    r.title=erase?tr(L"确认永久删除所选项目？",L"Delete checked items permanently?"):
                  tr(L"确认仅结束所选进程？",L"End checked processes only?");
    r.yes=erase?tr(L"确认永久删除",L"Delete permanently"):tr(L"确认结束进程",L"End processes");
    r.warning=erase?tr(L"未保存的工作可能丢失。所列文件夹包含全部子项，不经过回收站。请逐项核对。",
                       L"Unsaved work may be lost. Listed folders include all contents. This bypasses the Recycle Bin."):
                    tr(L"未保存的工作可能丢失。所选项目将保留，可稍后自行删除。",
                       L"Unsaved work may be lost. Items will be kept for manual deletion.");
    std::set<DWORD> ids;
    for (auto& row:picked) for (size_t i=0;i<row->chosen.size();++i)
        if (row->chosen[i]) ids.insert(row->work->job.result.owners[i].pid);
    r.content=tr(L"项目数  ",L"Items  ")+number(picked.size())+tr(L"    进程数  ",L"    Processes  ")+number(ids.size())+L"\r\n";
    for (auto& other:rows) {
        if (other->checked || !other->ready) continue;
        for (auto& o:other->work->job.result.owners) if (ids.count(o.pid)) {
            r.content+=tr(L"注意：以下未勾选项目也在使用该进程，但不会删除此项。\r\n",
                          L"Shared process also used by this unchecked item. It will be kept.\r\n");
            r.content+=other->target.path+L"\r\n";
            break;
        }
    }
    for (auto& row:picked) {
        r.content+=L"\r\n"+row->target.path+L"\r\n";
        for (size_t i=0;i<row->chosen.size();++i) if (row->chosen[i]) {
            auto& o=row->work->job.result.owners[i];
            r.content+=L"    PID "+number(o.pid)+L"    "+o.image+L"\r\n";
        }
    }
    return DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_CONFIRM),panel,reviewProc,(LPARAM)&r)==ID_FORCE;
}

void perform(int command) {
    Entries picked;
    for (auto& entry:rows) if (entry->checked) picked.push_back(entry);
    if (picked.empty()) return;
    bool cancel=command==ID_ABORT, erase=command==ID_FORCE;
    if (!cancel) {
        for (auto& row:picked) {
            if (!eligible(row)) return;
            for (auto& other:rows) if (erase && other!=row && !other->target.path.empty() &&
                row->target.overlaps(other->target)) {
                label(ID_HINT,tr(L"项目路径重叠。请先取消重复项目。",L"Overlapping paths. Cancel duplicates first."));
                return;
            }
        }
        if (!confirm(picked,erase)) return;
    }
    // Freeze the review set. A later arrival cannot participate in this action.
    std::set<Batch*> groups;
    for (auto& row:picked) {
        auto& batch=*row->batch;
        if (!cancel && (!row->target.unchanged() || (!batch.task.detached && !batch.task.current()))) {
            label(ID_HINT,tr(L"原任务或文件已变化，未结束进程或删除。请重新检查。",
                             L"The task or target changed. No process ended or file deleted."));
            return;
        }
        groups.insert(&batch);
    }
    // Even a partial selection stops the entire Explorer batch before a lock
    // can be released. Unticked rows remain in this window, with no retry pending.
    for (auto group:groups) if (!(cancel && !IsWindowVisible(group->task.dialog)) && !group->task.cancel()) {
        label(ID_HINT,tr(L"无法确认原任务已停止。请在资源管理器处理，未自动结束或删除。",
                         L"Could not stop Explorer. Check the original dialog. No automatic deletion."));
        return;
    }
    std::set<std::pair<DWORD,ULONGLONG>> stopped;
    Entries completed;
    for (auto& row:picked) {
        row->error.clear();
        if (!cancel) {
            if (!row->target.unchanged()) row->error=tr(L"目标已变化",L"Changed");
            auto& owners=row->work->job.result.owners;
            for (size_t i=0;i<owners.size() && row->error.empty();++i) {
                if (!row->chosen[i]) continue;
                auto& o=owners[i];
                auto key=std::make_pair(o.pid,(ULONGLONG(o.created.dwHighDateTime)<<32)|o.created.dwLowDateTime);
                if (stopped.count(key)) continue;
                if (closeOwner(o,true)!=Action::Ended) row->error=tr(L"进程已变化",L"Check process");
                else stopped.insert(key);
            }
            if (erase && row->error.empty()) {
                Job check;
                check.path=row->target.path;
                scan(check);
                if (check.result.error || check.result.skipped || !check.result.owners.empty())
                    row->error=tr(L"请重新检测",L"Rescan");
                else if (!row->target.erase()) row->error=tr(L"删除未完成",L"Not deleted");
            }
        }
        if (row->error.empty()) {
            if (row->work) row->work->job.cancel=true;
            completed.push_back(row);
        }
    }
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Entry& row){
        return std::find(completed.begin(),completed.end(),row)!=completed.end();
    }),rows.end());
    if (rows.empty() && incoming.empty()) { EndDialog(panel,0); return; }
    if (!stopped.empty()) scanEntries(rows);
    rebuild(0);
    label(ID_HINT,completed.size()==picked.size() ?
        tr(L"已处理勾选项，剩余项目保留在列表中。",L"Checked items processed. Remaining items stay in this list.") :
        tr(L"部分操作未完成。请核对剩余项目并刷新。",L"Some items need attention. Verify and rescan."));
}

void colors() {
    ui::refresh();
    ListView_SetBkColor(processes,ui::color.card);
    ListView_SetTextBkColor(processes,ui::color.card);
    ListView_SetTextColor(processes,ui::color.text);
}
void layout() {
    ui::layout();
    for (int id:{ID_SELECTED,ID_ALL,ID_NONE,ID_PROCESSES})
        SendDlgItemMessageW(panel,id,WM_SETFONT,(WPARAM)ui::body,TRUE);
    RECT rc;
    GetClientRect(items,&rc);
    int width=rc.right-GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(panel))-3;
    ListView_SetColumnWidth(items,0,width*49/100);
    ListView_SetColumnWidth(items,1,width*30/100);
    ListView_SetColumnWidth(items,2,width*21/100);
    ListView_SetColumnWidth(processes,0,width*43/100);
    ListView_SetColumnWidth(processes,1,width*57/100);
    auto old=padding;
    padding=ImageList_Create(1,ui::px(31),ILC_COLOR32,1,1);
    ListView_SetImageList(processes,padding,LVSIL_SMALL);
    if (old) ImageList_Destroy(old);
}

void drawRow(HWND table,NMLVCUSTOMDRAW& paint) {
    auto dc=paint.nmcd.hdc;
    int i=static_cast<int>(paint.nmcd.dwItemSpec);
    RECT r{},client{};
    ListView_GetItemRect(table,i,&r,LVIR_BOUNDS);
    GetClientRect(table,&client);
    r.right=client.right;
    bool checked=ListView_GetCheckState(table,i)!=0;
    bool selected=ListView_GetItemState(table,i,LVIS_SELECTED)!=0;
    auto& c=ui::color;
    FillRect(dc,&r,ui::surface);
    if (selected) ui::rounded(dc,r,c.selection,c.selection,9);
    int mid=(r.top+r.bottom)/2;
    RECT box{ui::px(3),mid-ui::px(7),ui::px(18),mid+ui::px(8)};
    auto bg=checked?c.accent:c.card;
    if (table==items || (focused>=0 && focused<static_cast<int>(rows.size()) && eligible(rows[focused])))
        ui::rounded(dc,box,bg,checked?bg:c.muted,6);
    if (checked) {
        auto pen=CreatePen(PS_SOLID,ui::px(2),c.onAccent);
        auto old=SelectObject(dc,pen);
        MoveToEx(dc,ui::px(6),mid,nullptr);
        LineTo(dc,ui::px(9),mid+ui::px(3));
        LineTo(dc,ui::px(15),mid-ui::px(3));
        SelectObject(dc,old);
        DeleteObject(pen);
    }
    int x=0;
    for (int col=0;col<(table==items?3:2);++col) {
        auto part=r;
        part.left=x+ui::px(col?8:27);
        x+=ListView_GetColumnWidth(table,col);
        part.right=x-ui::px(4);
        wchar_t text[1024]{};
        ListView_GetItemText(table,i,col,text,_countof(text));
        ui::text(dc,part,text,col==2?c.accent:col?c.muted:c.text,col==0?ui::bold:ui::body);
    }
    if (selected && GetFocus()==table) { InflateRect(&r,-2,-2); DrawFocusRect(dc,&r); }
}

void init(HWND h) {
    panel=h;
    SetWindowTextW(h,manual ? L"LockLens · Review" : queueTitle);
    SendMessageW(h,WM_SETICON,ICON_BIG,(LPARAM)LoadIconW(instance,MAKEINTRESOURCEW(ID_ICON)));
    items=GetDlgItem(h,ID_LIST);
    processes=GetDlgItem(h,ID_PROCESSES);
    label(ID_TITLE,tr(L"永久删除遇到占用",L"Permanent deletion blocked"));
    label(ID_GUIDE,tr(L"勾选要处理的项目，单击名称查看进程。未勾选项目不会被删除。",
                      L"Check targets, then click a name to review processes. Unchecked items are kept."));
    label(ID_HINT,tr(L"操作会停止对应的原删除批次。已删除的项目无法恢复。",L"The original batch will stop. Items already deleted cannot be restored."));
    if (manual) {
        label(ID_TITLE,tr(L"永久删除前检查",L"Review before deleting"));
        label(ID_HINT,tr(L"这里只处理勾选项。请先停止其他窗口或命令中的删除任务。",L"Stop any other delete operation first. Only checked items will be handled here."));
    }
    label(ID_USAGE,tr(L"占用明细",L"Usage details"));
    label(ID_ABORT,tr(L"取消删除",L"Cancel delete"));
    label(ID_CLOSE,tr(L"仅结束进程",L"End processes only"));
    label(ID_ALL,tr(L"全选",L"All"));
    label(ID_NONE,tr(L"取消全选",L"Clear"));
    label(ID_SCAN,tr(L"刷新",L"Rescan"));
    for (auto table:{items,processes}) {
        ui::themeScrollbar(table);
        ListView_SetExtendedListViewStyle(table,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|
            LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
        for (int i=0;i<(table==items?3:2);++i) {
            LVCOLUMNW col{};
            col.mask=LVCF_WIDTH;
            col.cx=100;
            ListView_InsertColumn(table,i,&col);
        }
    }
    ui::window=h;
    ui::list=items;
    for (int id:{ID_ALL,ID_NONE,ID_SCAN,ID_ABORT,ID_CLOSE,ID_FORCE,ID_USAGE})
        SetWindowSubclass(GetDlgItem(h,id),ui::hoverButton,1,0);
    layout();
    colors();
    scanEntries(rows);
    rebuild(0);
    PostMessageW(h,drainPending,0,0);
}
void checkAll(bool checked) {
    syncing=true;
    for (int i=0;i<static_cast<int>(rows.size());++i) {
        rows[i]->checked=checked;
        ListView_SetCheckState(items,i,checked);
    }
    syncing=false;
    actions();
}
void changed(const NMLISTVIEW& change) {
    if (syncing || busy || change.iItem<0 || !(change.uChanged & LVIF_STATE)) return;
    int i=change.iItem;
    HWND table=change.hdr.hwndFrom;
    if (table==items && (change.uNewState & LVIS_SELECTED) && focused!=i) {
        focused=i;
        details();
    }
    if (!((change.uNewState^change.uOldState)&LVIS_STATEIMAGEMASK)) return;
    bool checked=ListView_GetCheckState(table,i)!=0;
    if (table==items) {
        rows[i]->checked=checked;
        if (checked && focused!=i)
            ListView_SetItemState(items,i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    } else if (table==processes && focused>=0) {
        auto& row=rows[focused];
        if (checked && (!eligible(row) || i>=static_cast<int>(row->chosen.size()) ||
                        !row->work->job.result.owners[i].allowed)) {
            syncing=true;
            ListView_SetCheckState(table,i,FALSE);
            syncing=false;
            return;
        }
        if (i<static_cast<int>(row->chosen.size())) row->chosen[i]=checked;
    }
    actions();
}
INT_PTR CALLBACK queueProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch (msg) {
    case WM_INITDIALOG: init(h); return TRUE;
    case addOperation:
        if (manual) return TRUE;
        incoming.emplace_back((HWND)w,(HWND)l);
        PostMessageW(h,drainPending,0,0);
        return TRUE;
    case drainPending: {
        if (busy) return TRUE;
        busy=true;
        while (!incoming.empty()) {
            auto next=incoming.front();
            incoming.pop_front();
            append(next.first,next.second);
        }
        busy=false;
        if (rows.empty()) { EndDialog(h,0); return TRUE; }
        actions();
        auto source=rows.back()->batch->task.dialog;
        if (GetForegroundWindow()==source) {
            SetForegroundWindow(h);
            if (GetForegroundWindow()==source) {
                constexpr UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE;
                SetWindowPos(h,HWND_TOPMOST,0,0,0,0,flags);
                SetWindowPos(h,HWND_NOTOPMOST,0,0,0,0,flags);
            }
        }
        return TRUE;
    }
    case WM_THEMECHANGED: case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE:
        if (panel) colors();
        return FALSE;
    case WM_DPICHANGED: PostMessageW(h,WM_APP+62,0,0); return FALSE;
    case WM_APP+62: layout(); return TRUE;
    case WM_CTLCOLORDLG: return (INT_PTR)ui::backdrop;
    case WM_CTLCOLORSTATIC: {
        auto id=GetDlgCtrlID((HWND)l);
        SetTextColor((HDC)w,id==ID_TITLE?ui::color.text:id==ID_INFO?ui::color.accent:ui::color.muted);
        SetBkColor((HDC)w,ui::color.page);
        return (INT_PTR)ui::backdrop;
    }
    case WM_DRAWITEM: ui::drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
    case WM_NOTIFY: {
        auto hdr=reinterpret_cast<NMHDR*>(l);
        if (hdr->hwndFrom!=items && hdr->hwndFrom!=processes) return FALSE;
        if (hdr->code==LVN_ITEMCHANGED) changed(*reinterpret_cast<NMLISTVIEW*>(l));
        if (hdr->code==NM_CUSTOMDRAW) {
            auto& paint=*reinterpret_cast<NMLVCUSTOMDRAW*>(l);
            if (paint.nmcd.dwDrawStage==CDDS_PREPAINT) {
                SetWindowLongPtrW(h,DWLP_MSGRESULT,CDRF_NOTIFYITEMDRAW);
                return TRUE;
            }
            if (paint.nmcd.dwDrawStage==CDDS_ITEMPREPAINT) {
                drawRow(hdr->hwndFrom,paint);
                SetWindowLongPtrW(h,DWLP_MSGRESULT,CDRF_SKIPDEFAULT);
                return TRUE;
            }
        }
        return FALSE;
    }
    case WM_TIMER: if (!busy) pollResults(); return TRUE;
    case WM_COMMAND: {
        if (busy) return TRUE;
        int id=LOWORD(w);
        if (id==IDCANCEL) { PostMessageW(h,WM_CLOSE,0,0); return TRUE; }
        if (!IsWindowEnabled(GetDlgItem(h,id))) return TRUE;
        if (id==ID_USAGE && focused>=0) {
            busy=true;
            auto& row=rows[focused];
            if (row->ready && !row->work->job.result.owners.empty()) showUsage(panel,row->work->job.result);
            else {
                auto& original=row->batch->task.original;
                Review r{tr(L"资源管理器提示",L"Explorer message"),
                    tr(L"以下为系统原文，未核验进程身份。",L"Original message. Process identity is unverified."),
                    original.item+L"\r\n\r\n"+original.description,L""};
                DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_CONFIRM),h,reviewProc,(LPARAM)&r);
            }
            busy=false;
            PostMessageW(h,drainPending,0,0);
        }
        if (id==ID_ALL || id==ID_NONE) checkAll(id==ID_ALL);
        if (id==ID_SCAN) {
            for (auto& r:rows) {
                r->error.clear();
                // A later selection can supply a viewing hint, never authority
                // to delete an item that wasn't verified on arrival.
                if (!r->target.path.empty()) continue;
                auto& group=*r->batch;
                auto result=group.task.resolve(selectedPaths(group.explorer));
                if (result.targets.size()==1) r->target=std::move(result.targets.front());
                if (result.issue!=PathIssue::None) group.issue=result.issue;
            }
            scanEntries(rows);
            rebuild(focused);
        }
        if (id==ID_ABORT || id==ID_CLOSE || id==ID_FORCE) {
            busy=true;
            perform(id);
            busy=false;
            if (IsWindow(h)) PostMessageW(h,drainPending,0,0);
        }
        return TRUE;
    }
    case WM_CLOSE:
        if (!busy) EndDialog(h,42);
        return TRUE;
    }
    return FALSE;
}
int showQueue() {
    auto result=DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_QUEUE),nullptr,queueProc,0);
    for (auto& row:rows) if (row->work) row->work->job.cancel=true;
    rows.clear();
    ui::release();
    if (padding) ImageList_Destroy(padding);
    return result<0?42:static_cast<int>(result);
}
} // namespace

void showUsage(HWND owner,const Result& result) {
    Review r;
    r.title=tr(L"占用明细",L"Usage details");
    r.warning=tr(L"删除冲突 ",L"Conflicts ")+number(result.conflicts)+
        tr(L" 项    其他占用 ",L"    Other open items ")+number(result.usage.size()-result.conflicts)+
        tr(L" 项    跳过 ",L"    Skipped ")+number(result.skipped)+
        tr(L"\r\n冲突按路径判断。同一文件的多个进程不一定都阻止删除。",
           L"\r\nA conflict applies to a path. Some of its processes may allow deletion.");
    std::map<DWORD,wstring> names;
    for (const auto& o:result.owners) names[o.pid]=processName(o);
    for (bool conflict:{true,false}) {
        for (const auto& use:result.usage) {
            if (use.conflict!=conflict) continue;
            r.content+=(conflict?tr(L"[删除冲突]  ",L"[Conflict]  "):tr(L"[正在使用]  ",L"[In use]  "))+use.path+L"\r\n";
            for (DWORD pid:use.pids) r.content+=L"    "+names.at(pid)+L"\r\n";
            r.content+=L"\r\n";
        }
    }
    DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_CONFIRM),owner,reviewProc,(LPARAM)&r);
}

int reviewDeletion(const vector<wstring>& paths) {
    // Explicit requests have no Explorer operation to cancel. Keep them
    // isolated from the live queue and require an explicit selection.
    manual=true;
    auto batch=std::make_shared<Batch>();
    batch->verified=true;
    batch->task.detached=true;
    for (const auto& path:paths) {
        auto row=std::make_shared<Row>();
        if (!row->target.capture(path)) {
            MessageBoxW(nullptr,tr(L"包含无效或无法核验的路径，未执行操作。请使用完整路径。",
                L"Invalid or unverifiable item. Use full paths. No action taken."),L"LockLens",MB_ICONWARNING);
            return 1;
        }
        row->batch=batch;
        rows.push_back(row);
    }
    if (rows.empty()) {
        MessageBoxW(nullptr,tr(L"请先在资源管理器选中项目，或传入完整路径。",L"Select Explorer items or supply full paths."),L"LockLens",MB_ICONINFORMATION);
        return 1;
    }
    return showQueue();
}

int runQueue(HWND source,HWND explorer) {
    Handle single(CreateMutexW(nullptr,FALSE,L"Local\\LockLens.DeleteQueue.v1"));
    if (!single) return 42;
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        for (int tries=0;tries<50;++tries) {
            HWND existing=FindWindowW(L"#32770",queueTitle);
            DWORD pid=0;
            GetWindowThreadProcessId(existing,&pid);
            Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
            if (process && !_wcsicmp(processPath(process.h).c_str(),exePath.c_str()) &&
                PostMessageW(existing,addOperation,(WPARAM)source,(LPARAM)explorer)) return 0;
            Sleep(40);
        }
        if (FindWindowW(L"#32770",queueTitle)) return 42;
    }
    if (!append(source,explorer)) return 42;
    return showQueue();
}
