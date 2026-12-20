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
struct Source {
    Target root;
    bool initial=true;
    std::set<wstring> dismissed;
    explicit Source(const Target& target):root(target) {}
};
struct Row {
    FileLine line;
    std::shared_ptr<Source> source;
    Target target;
    std::shared_ptr<Batch> batch;
    std::shared_ptr<Work> work;
    vector<bool> chosen;
    bool ready=false;
    wstring error;
};
using Entry=std::shared_ptr<Row>;
using Entries=vector<Entry>;
Entries rows;
HWND panel, items;
std::deque<std::pair<HWND,HWND>> incoming;
bool syncing=false, busy=false;
bool manual=false;
int focused=-1;


void label(int id,const wstring& value) { SetDlgItemTextW(panel,id,value.c_str()); }
void enable(int id,bool state) { EnableWindow(GetDlgItem(panel,id),state); }
wstring number(size_t n) { return std::to_wstring(n); }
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

Entry at(int i) {
    return i>=0 && i<static_cast<int>(rows.size())?rows[i]:nullptr;
}
bool unchanged(const Entry& row) {
    auto& root=row->source->root;
    return row->target.unchanged() && (root.path==row->target.path ||
        (root.folder && root.unchanged() && root.overlaps(row->target)));
}
using ProcessKey=std::pair<DWORD,ULONGLONG>;
ProcessKey keyOf(const Owner& o) {
    return {o.pid,(ULONGLONG(o.created.dwHighDateTime)<<32)|o.created.dwLowDateTime};
}
std::set<ProcessKey> selectedProcesses() {
    std::set<ProcessKey> ids;
    for (auto& row:rows) if (row->line.checked && eligible(row))
        for (size_t i=0;i<row->chosen.size();++i)
            if (row->chosen[i]) ids.insert(keyOf(row->line.owners[i]));
    return ids;
}
bool covered(const Entry& row,const std::set<ProcessKey>& ids) {
    for (const auto& owner:row->line.owners)
        if (!owner.allowed || !ids.count(keyOf(owner))) return false;
    return true;
}
void actions() {
    auto ids=selectedProcesses();
    size_t checked=0, conflicts=0;
    bool ready=true, canDelete=true;
    for (auto& row:rows) {
        conflicts+=row->line.conflict;
        if (!row->line.checked) continue;
        ++checked;
        if (!eligible(row)) { ready=false; continue; }
        if (!covered(row,ids)) canDelete=false;
    }
    label(ID_INFO,tr(L"已选  ",L"Selected  ")+number(checked)+L" / "+number(rows.size())+
        tr(L"      删除冲突  ",L"      Conflicts  ")+number(conflicts));
    ui::checkState=!checked?0:checked==rows.size()?1:2;
    label(ID_TOGGLE,ui::checkState==1?tr(L"取消全选",L"Clear selection"):tr(L"全选",L"Select all"));
    InvalidateRect(GetDlgItem(panel,ID_TOGGLE),nullptr,FALSE);
    enable(ID_ABORT,!busy && checked);
    enable(ID_CLOSE,!busy && ready && !ids.empty());
    enable(ID_FORCE,!busy && checked && ready && canDelete);
    label(ID_FORCE,!ids.empty() || !checked || !ready || !canDelete ? tr(L"结束进程并永久删除",L"End and delete permanently") :
                                               tr(L"永久删除所选项",L"Delete checked items"));
}
void details() {
    auto row=at(focused);
    if (!row) { label(ID_SELECTED,L""); label(ID_HINT,L""); return; }
    auto& line=row->line;
    auto& batch=*row->batch;
    auto& source=batch.task.original;
    wstring hint;
    if (!row->error.empty()) hint=row->error;
    else if (batch.issue!=PathIssue::None) hint=reason(batch.issue);
    else if (!row->ready) hint=tr(L"正在检测…",L"Scanning…");
    else if (row->work->job.result.error==ERROR_FILE_INVALID) hint=tr(L"文件已被移动或替换",L"File moved or replaced");
    else if (row->work->job.result.error) hint=tr(L"无法检查路径，系统错误 ",L"Windows error ")+number(row->work->job.result.error);
    else if (row->work->job.result.skipped) hint=tr(L"只读，跳过项目或目录树 ",L"View only. Skipped items or trees ")+number(row->work->job.result.skipped);
    else if (!row->target.identified) hint=reason(PathIssue::Identity);
    else if (!batch.verified) hint=reason(PathIssue::Name);
    else if (line.restricted) hint=tr(L"受保护的进程仅供查看",L"Protected process. View only.");
    else if (row->target.folder) hint=tr(L"仅可删除空文件夹",L"Only empty folders can be removed.");
    else if (line.owners.size()>1 || (!line.owners.empty() && !row->chosen[0])) hint=tr(L"点击进程列选择要结束的进程",L"Click the process column to choose processes.");
    else if (!line.owners.empty()) hint=line.owners[0].image;
    else hint=tr(L"未检测到占用进程",L"No process detected");
    label(ID_SELECTED,line.path.empty()?source.description.empty()?source.summary:source.description:line.path);
    label(ID_HINT,hint);
}
void rebuild(Entry focus,bool sort=true) {
    syncing=true;
    if (sort) groupFiles(rows,[](const Entry& r)->const FileLine& {return r->line;});
    auto pos=std::find(rows.begin(),rows.end(),focus);
    focused=rows.empty()?-1:pos==rows.end()?0:static_cast<int>(pos-rows.begin());
    ListView_SetItemCountEx(items,static_cast<int>(rows.size()),LVSICF_NOSCROLL|LVSICF_NOINVALIDATEALL);
    ui::fitStatusColumn();
    if (focused>=0)
        ListView_SetItemState(items,focused,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    InvalidateRect(items,nullptr,FALSE);
    syncing=false;
    details();
    actions();
}
void scanEntries(const Entries& entries) {
    vector<std::shared_ptr<Work>> work;
    std::map<Source*,std::shared_ptr<Work>> jobs;
    for (auto& row:entries) {
        if (!row->source) row->source=std::make_shared<Source>(row->target);
        auto& source=*row->source;
        auto& line=row->line;
        bool checked=line.checked;
        line={};
        line.describe(row->target.path,row->batch->task.original.item);
        line.checked=checked;
        row->chosen.clear();
        row->ready=false;
        if (source.root.path.empty()) {
            line.cells[4]=tr(L"路径未知",L"Unknown path");
            line.restricted=true;
            continue;
        }
        line.cells[4]=tr(L"检测中",L"Scanning");
        if (row->work) row->work->job.cancel=true;
        auto& job=jobs[&source];
        if (!job) {
            job=std::make_shared<Work>();
            job->job.path=source.root.path;
            work.push_back(job);
        }
        row->work=job;
    }
    if (work.empty()) return;
    SetTimer(panel,1,130,nullptr);
    std::thread([work=std::move(work)] {
        for (auto& item:work) {
            if (item->job.cancel) continue;
            try { scan(item->job); }
            catch (...) { item->job.result.error=ERROR_NOT_ENOUGH_MEMORY; }
            item->finished=true;
        }
    }).detach();
}
void populate(const Entries& prior,Entries& next) {
    const auto& first=prior.front();
    auto& group=*first->batch;
    auto& source=*first->source;
    auto& result=first->work->job.result;
    if (source.root.identified && !source.root.unchanged()) result.error=ERROR_FILE_INVALID;
    if (group.issue==PathIssue::None && !group.verified && !result.error) {
        for (const auto& use:result.usage) if (group.task.matches(use.path)) {
            group.verified=true;
            break;
        }
    }
    std::map<wstring,Entry> old;
    for (auto& row:prior) old.emplace(row->target.path,row);
    auto finish=[&](Entry row,FileLine line) {
        line.checked=row->line.checked;
        row->line=std::move(line);
        row->ready=true;
        if (!unchanged(row)) {
            row->error=reason(PathIssue::Identity);
            row->target.identified=false;
        }
        next.push_back(row);
    };
    size_t start=next.size();
    for (auto& line:byFile(result)) {
        if (source.dismissed.count(line.path)) continue;
        auto found=old.find(line.path);
        Entry row;
        if (found!=old.end()) {
            row=found->second;
            old.erase(found);
        } else {
            // New descendants never inherit a checked folder or a prior select-all.
            row=std::make_shared<Row>();
            row->batch=first->batch;
            row->source=first->source;
            row->work=first->work;
            if (!row->target.inspect(line.path)) row->target.path=line.path;
        }
        finish(row,std::move(line));
    }
    // A previously locked sibling may have been released by ending a shared
    // process. Keep its exact path and identity available for the next action.
    for (auto& pair:old) {
        auto row=pair.second;
        if (source.initial && source.root.folder && next.size()>start) continue;
        FileLine line;
        line.describe(row->target.path);
        finish(row,std::move(line));
    }
    source.initial=false;
}
void pollResults() {
    bool waiting=false;
    auto focus=at(focused);
    std::map<Work*,Entries> finished;
    Entries next;
    for (int i=0;i<static_cast<int>(rows.size());++i) {
        auto& row=rows[i];
        if (row->ready || !row->work) continue;
        if (row->work->finished) finished.try_emplace(row->work.get());
        else {
            waiting=true;
            auto count=row->work->job.count.load();
            if (count) {
                row->line.cells[4]=tr(L"检测中 ",L"Scan ")+number(count);
                ListView_RedrawItems(items,i,i);
            }
        }
    }
    if (!waiting) KillTimer(panel,1);
    if (finished.empty()) return;
    // Take the entire group together even if its worker finished mid-loop.
    for (auto& row:rows) {
        auto found=finished.find(row->work.get());
        if (found==finished.end()) next.push_back(row);
        else found->second.push_back(row);
    }
    for (auto& pair:finished) populate(pair.second,next);
    rows.swap(next);
    for (auto& row:rows) if (row->ready) {
        auto& line=row->line;
        if (!eligible(row)) {
            line.cells[4]=tr(L"仅供查看",L"View only");
        } else {
            if (line.cells[4]==tr(L"仅供查看",L"View only")) line.describe(row->target.path);
            if (row->target.folder) line.cells[4]=tr(L"文件夹",L"Folder");
            if (!row->error.empty()) line.cells[4]=tr(L"请检查",L"Check");
        }
        if (row->chosen.empty()) for (const auto& o:line.owners)
            row->chosen.push_back(eligible(row) && o.allowed && line.owners.size()==1 && o.conflict);
    }
    rebuild(focus,!waiting);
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
    if (!before && rows.size()==1) rows.front()->line.checked=!rows.front()->target.folder;
    if (panel) {
        Entries added(rows.begin()+before,rows.end());
        scanEntries(added);
        rebuild(at(focused));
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
    r.warning=erase?tr(L"未保存的工作可能丢失。只删除列出的文件和空文件夹，不经过回收站。",
                       L"Unsaved work may be lost. Only listed files and empty folders will be deleted. No Recycle Bin."):
                    tr(L"未保存的工作可能丢失。所选项目将保留，可稍后自行删除。",
                       L"Unsaved work may be lost. Items will be kept for manual deletion.");
    auto ids=selectedProcesses();
    r.content=tr(L"项目数  ",L"Items  ")+number(picked.size())+tr(L"    进程数  ",L"    Processes  ")+number(ids.size())+L"\r\n";
    for (auto& other:rows) {
        if (other->line.checked || !other->ready) continue;
        for (auto& o:other->line.owners) if (ids.count(keyOf(o))) {
            r.content+=tr(L"注意：以下未勾选项目也在使用该进程，但不会删除此项。\r\n",
                          L"Shared process also used by this unchecked item. It will be kept.\r\n");
            r.content+=other->target.path+L"\r\n";
            break;
        }
    }
    for (auto& row:picked) {
        r.content+=L"\r\n"+row->target.path+L"\r\n";
        for (auto& o:row->line.owners) if (ids.count(keyOf(o))) {
            r.content+=L"    PID "+number(o.pid)+L"    "+o.image+L"\r\n";
        }
    }
    return DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_CONFIRM),panel,reviewProc,(LPARAM)&r)==ID_FORCE;
}

void perform(int command) {
    Entries picked;
    for (auto& entry:rows) if (entry->line.checked) picked.push_back(entry);
    if (picked.empty()) return;
    const auto ids=selectedProcesses();
    if (command==ID_CLOSE && ids.empty()) return;
    bool cancel=command==ID_ABORT, erase=command==ID_FORCE;
    if (!cancel) {
        std::set<wstring> seen,duplicate;
        for (auto& row:rows) if (!seen.insert(row->target.path).second) duplicate.insert(row->target.path);
        for (auto& row:picked) {
            if (!eligible(row)) return;
            if (erase && !covered(row,ids)) return;
            if (erase && duplicate.count(row->target.path)) {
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
        if (!cancel && (!unchanged(row) || (!groups.count(&batch) && !batch.task.detached && !batch.task.current()))) {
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
    if (erase) std::stable_sort(picked.begin(),picked.end(),[](const Entry& a,const Entry& b) {
        return a->target.path.size()>b->target.path.size();
    });
    std::set<ProcessKey> stopped;
    std::set<Row*> completed;
    for (auto& row:picked) {
        row->error.clear();
        if (!cancel) {
            if (!unchanged(row)) row->error=tr(L"目标已变化",L"Changed");
            auto& owners=row->line.owners;
            for (size_t i=0;i<owners.size() && row->error.empty();++i) {
                auto& o=owners[i];
                auto key=keyOf(o);
                if (!ids.count(key) || stopped.count(key)) continue;
                if (closeOwner(o,true)!=Action::Ended) row->error=tr(L"进程已变化",L"Check process");
                else stopped.insert(key);
            }
            if (erase && row->error.empty()) {
                Job check;
                check.path=row->target.path;
                check.single=true;
                scan(check);
                if (check.result.error || check.result.skipped || !check.result.owners.empty())
                    row->error=tr(L"请重新检测",L"Rescan");
                else if (!unchanged(row) || !row->target.erase()) row->error=row->target.folder?
                    tr(L"文件夹非空或无法删除",L"Folder not empty or unavailable"):tr(L"删除未完成",L"Not deleted");
            }
        }
        if (row->error.empty()) {
            row->source->dismissed.insert(row->target.path);
            completed.insert(row.get());
        }
    }
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Entry& row){
        return completed.count(row.get())!=0;
    }),rows.end());
    if (cancel) {
        std::set<Work*> live;
        for (auto& row:rows) live.insert(row->work.get());
        for (auto& row:picked) if (row->work && !live.count(row->work.get())) row->work->job.cancel=true;
    }
    if (rows.empty() && incoming.empty()) { EndDialog(panel,0); return; }
    if (!stopped.empty()) scanEntries(rows);
    rebuild(nullptr);
    label(ID_HINT,completed.size()==picked.size() ?
        tr(L"已处理勾选项，剩余项目保留在列表中。",L"Checked items processed. Remaining items stay in this list.") :
        tr(L"部分操作未完成。请核对剩余项目并刷新。",L"Some items need attention. Verify and rescan."));
}


void init(HWND h) {
    panel=h;
    SetWindowTextW(h,manual?L"LockLens · Review":queueTitle);
    SendMessageW(h,WM_SETICON,ICON_BIG,(LPARAM)LoadIconW(instance,MAKEINTRESOURCEW(ID_ICON)));
    items=GetDlgItem(h,ID_LIST);
    label(ID_ABORT,tr(L"取消删除",L"Cancel delete"));
    label(ID_CLOSE,tr(L"仅结束进程",L"End processes only"));
    ui::init(h,items,true);
    scanEntries(rows);
    rebuild(nullptr);
    PostMessageW(h,drainPending,0,0);
}
void checkAll(bool checked) {
    for (auto& row:rows) row->line.checked=checked;
    InvalidateRect(items,nullptr,FALSE);
    actions();
}
void toggle(int i) {
    if (auto row=at(i)) {
        row->line.checked=!row->line.checked;
        ListView_RedrawItems(items,i,i);
        actions();
    }
}
void rescan() {
    for (auto& r:rows) {
        r->error.clear();
        if (!r->target.path.empty()) continue;
        auto& group=*r->batch;
        auto result=group.task.resolve(selectedPaths(group.explorer));
        if (result.targets.size()==1) {
            r->target=std::move(result.targets.front());
            r->source.reset();
        }
        // A path learned after interruption stays read-only.
        if (result.issue!=PathIssue::None) group.issue=result.issue;
    }
    scanEntries(rows);
    rebuild(at(focused),false);
}
void choose() {
    if (busy) return;
    busy=true;
    auto row=at(focused);
    vector<bool> ticks;
    if (row) {
        ticks=row->chosen;
        if (row->line.checked && eligible(row)) {
            auto ids=selectedProcesses();
            for (size_t i=0;i<ticks.size();++i) ticks[i]=ids.count(keyOf(row->line.owners[i]))!=0;
        }
    }
    int cmd=ui::menu(row?&row->line:nullptr,&ticks,row && eligible(row));
    if (cmd==ui::rescan) rescan();
    if (cmd>=ui::firstOwner && row && eligible(row)) {
        int i=cmd-ui::firstOwner;
        if (i<static_cast<int>(row->chosen.size()) && row->line.owners[i].allowed) {
            auto key=keyOf(row->line.owners[i]);
            for (auto& other:rows) {
                if (!eligible(other) || (other!=row && !(other->line.checked && row->line.checked))) continue;
                for (size_t j=0;j<other->chosen.size();++j) {
                    const auto& o=other->line.owners[j];
                    if (o.allowed && keyOf(o)==key) other->chosen[j]=!ticks[i];
                }
            }
            ticks[i]=!ticks[i];
            label(ID_HINT,tr(L"已选进程  ",L"Selected processes  ")+
                number(std::count(ticks.begin(),ticks.end(),true))+L" / "+number(ticks.size()));
        }
    }
    busy=false;
    PostMessageW(panel,drainPending,0,0);
}
LRESULT CALLBACK shortcuts(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    if (msg==WM_KEYDOWN && w==VK_F5 && !busy) { rescan(); return 0; }
    return DefSubclassProc(h,msg,w,l);
}

INT_PTR CALLBACK queueProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch (msg) {
    case WM_INITDIALOG:
        init(h);
        for(int id:{ID_LIST,ID_TOGGLE,ID_CLOSE,ID_FORCE,ID_ABORT,ID_GITHUB})
            SetWindowSubclass(GetDlgItem(h,id),shortcuts,2,0);
        SetFocus(items);
        return FALSE;
    case WM_SIZE: ui::resize(); return FALSE;
    case WM_GETMINMAXINFO: if (ui::window) ui::minimum(l); return FALSE;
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
        if (ui::window) ui::refresh();
        return FALSE;
    case WM_DPICHANGED: PostMessageW(h,WM_APP+62,0,0); return FALSE;
    case WM_APP+62: ui::layout(); return TRUE;
    case WM_CTLCOLORDLG: return (INT_PTR)ui::backdrop;
    case WM_CTLCOLORSTATIC: {
        auto id=GetDlgCtrlID((HWND)l);
        SetTextColor((HDC)w,id==ID_TITLE?ui::color.text:id==ID_INFO?ui::color.accent:ui::color.muted);
        SetBkColor((HDC)w,ui::color.page);
        return (INT_PTR)ui::backdrop;
    }
    case WM_DRAWITEM: {
        auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if (item.CtlID==ID_COLUMNS || item.CtlID==ID_TOGGLE) ui::header(item);
        else ui::drawButton(item);
        return TRUE;
    }
    case WM_CONTEXTMENU:
        if ((HWND)w==items) { choose(); return TRUE; }
        return FALSE;
    case WM_NOTIFY: {
        auto hdr=reinterpret_cast<NMHDR*>(l);
        if (hdr->hwndFrom!=items) return FALSE;
        auto row=at(ui::index(hdr));
        if (ui::notify(hdr,row?&row->line:nullptr)) return TRUE;
        if (syncing || busy) return FALSE;
        if (hdr->code==LVN_ITEMCHANGED) {
            auto& change=*reinterpret_cast<NMLISTVIEW*>(l);
            if ((change.uNewState&LVIS_SELECTED) && change.iItem>=0) {
                focused=change.iItem;
                details();
            }
        }
        if (hdr->code==NM_CLICK) {
            auto& click=*reinterpret_cast<NMITEMACTIVATE*>(l);
            if (click.iItem>=0 && click.ptAction.x<ui::px(32)) toggle(click.iItem);
            else if (click.iItem>=0 && click.iSubItem==2)
                PostMessageW(h,WM_CONTEXTMENU,(WPARAM)items,0);
        }
        if (hdr->code==LVN_KEYDOWN) {
            auto key=reinterpret_cast<NMLVKEYDOWN*>(l)->wVKey;
            if (key==VK_SPACE) toggle(focused);
            if (GetKeyState(VK_CONTROL)<0) {
                if (key=='A') checkAll(true);
                if (key=='C' && at(focused)) ui::copyText(rows[focused]->line.details());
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
        if (id==ID_GITHUB) ui::github();
        if (id==ID_TOGGLE) checkAll(ui::checkState!=1);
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
    return result<0?42:static_cast<int>(result);
}
} // namespace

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
