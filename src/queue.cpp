#include "appearance.h"
#include "deletion.h"
#include <thread>
#include <set>
#include <deque>
#include <map>
#include <mutex>
#include <condition_variable>
#include <cwctype>
#include <stdexcept>
#include <iterator>

namespace {
constexpr UINT addOperation=WM_APP+60;
constexpr UINT drainPending=WM_APP+61;
constexpr UINT actionDone=WM_APP+63;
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
    std::mutex previewLock;
    vector<FileLine> preview;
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
    bool ready=false, preview=false;
    wstring error;
};
using Entry=std::shared_ptr<Row>;
using Entries=vector<Entry>;
Entries rows, visible;
bool conflictsOnly=false, fullScan=false;
wstring searchText;
struct Scanner {
    std::mutex lock;
    std::condition_variable wake;
    std::deque<std::shared_ptr<Work>> pending;
    bool quitting=false;

    void run() {
        for (;;) {
            std::shared_ptr<Work> work;
            {
                std::unique_lock<std::mutex> guard(lock);
                wake.wait(guard,[&]{return quitting || !pending.empty();});
                if (quitting) return;
                work=std::move(pending.front());
                pending.pop_front();
            }
            try { if (!work->job.cancel) scan(work->job); }
            catch (...) { work->job.result.error=ERROR_NOT_ENOUGH_MEMORY; }
            work->finished=true;
        }
    }
};
auto scanner=std::make_shared<Scanner>();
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
    return !entry->line.restricted && !result.error && !result.skipped;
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
    return i>=0 && i<static_cast<int>(visible.size())?visible[i]:nullptr;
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
    for (auto& row:visible) if (row->line.checked && eligible(row))
        for (size_t i=0;i<row->chosen.size();++i)
            if (row->chosen[i]) ids.insert(keyOf(row->line.owners[i]));
    return ids;
}
bool covered(const Entry& row,const std::set<ProcessKey>& ids) {
    for (const auto& owner:row->line.owners)
        if (!owner.allowed || !ids.count(keyOf(owner))) return false;
    return true;
}
bool matchesFilter(const Entry& row) {
    if (conflictsOnly && !row->line.conflict) return false;
    if (searchText.empty()) return true;
    const auto& line=row->line;
    auto match=[](const wstring& value) {
        return std::search(value.begin(),value.end(),searchText.begin(),searchText.end(),
            [](wchar_t a,wchar_t b){return towlower(a)==towlower(b);})!=value.end();
    };
    return match(line.path) || match(line.cells[0]) || match(line.cells[2]) || match(line.cells[3]);
}
void actions() {
    auto ids=selectedProcesses();
    size_t checked=0, conflicts=0;
    bool ready=true, canDelete=true;
    size_t hiddenChecked=0;
    for (auto& row:rows) if (row->line.checked && !matchesFilter(row)) ++hiddenChecked;
    for (auto& row:visible) {
        conflicts+=row->line.conflict;
        if (!row->line.checked) continue;
        ++checked;
        if (!eligible(row)) { ready=false; continue; }
        if (!covered(row,ids)) canDelete=false;
    }
    label(ID_INFO,tr(L"已选  ",L"Selected  ")+number(checked)+L" / "+number(visible.size())+
        tr(L"      删除冲突  ",L"      Conflicts  ")+number(conflicts)+(hiddenChecked?tr(L"  隐藏已选 ",L"  Hidden checked ")+number(hiddenChecked):L""));
    ui::checkState=!checked?0:checked==visible.size()?1:2;
    label(ID_TOGGLE,ui::checkState==1?tr(L"取消全选",L"Clear selection"):tr(L"全选",L"Select all"));
    InvalidateRect(GetDlgItem(panel,ID_TOGGLE),nullptr,FALSE);
    enable(ID_ABORT,!busy && checked);
    enable(ID_CLOSE,!busy && ready && !ids.empty());
    enable(ID_NORMAL,!busy && ready && !ids.empty());
    enable(ID_FIND,!busy);
    enable(ID_CONFLICTS,!busy);
    enable(ID_NEXT,!busy && conflicts);
    enable(ID_FULL,!busy);
    enable(ID_REFRESH,!busy);
    enable(ID_TOGGLE,!busy && !visible.empty());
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
    else if (!row->ready) hint=tr(L"扫描中，结果陆续显示。完成后可处理。",L"Scanning. Actions are available when the scan finishes.");
    else if (row->work->job.result.error==ERROR_FILE_INVALID) hint=tr(L"文件已被移动或替换",L"File moved or replaced");
    else if (row->work->job.result.error) hint=tr(L"无法检查路径，系统错误 ",L"Windows error ")+number(row->work->job.result.error);
    else if (row->work->job.result.skipped) hint=tr(L"只读，跳过项目或目录树 ",L"View only. Skipped items or trees ")+number(row->work->job.result.skipped);
    else if (!row->target.identified) hint=reason(PathIssue::Identity);
    else if (!batch.verified) hint=reason(PathIssue::Name);
    else if (line.conflict && line.owners.empty()) hint=tr(L"系统报告共享冲突，未找到占用进程",L"Windows reported a sharing conflict. Owner unavailable.");
    else if (line.probeError && !line.conflict) hint=tr(L"无法测试删除访问，系统错误 ",L"Delete access unavailable. Windows error ")+number(line.probeError);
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
    visible.clear();
    std::copy_if(rows.begin(),rows.end(),std::back_inserter(visible),matchesFilter);
    auto pos=std::find(visible.begin(),visible.end(),focus);
    focused=visible.empty()?-1:pos==visible.end()?0:static_cast<int>(pos-visible.begin());
    ListView_SetItemCountEx(items,static_cast<int>(visible.size()),LVSICF_NOSCROLL|LVSICF_NOINVALIDATEALL);
    ui::fitStatusColumn();
    if (focused>=0)
        ListView_SetItemState(items,focused,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    InvalidateRect(items,nullptr,FALSE);
    syncing=false;
    details();
    actions();
}
void scanEntries(const Entries& entries) {
    std::map<Source*,std::shared_ptr<Work>> jobs;
    for (auto& row:entries) {
        if (!row->source) row->source=std::make_shared<Source>(row->target);
        auto& source=*row->source;
        auto& line=row->line;
        if (line.cells[0].empty()) line.describe(row->target.path,row->batch->task.original.item);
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
            job->job.conflictsOnly=!manual && !fullScan;
            job->job.deep=fullScan;
            const auto& name=row->batch->task.original.item;
            if (source.root.folder && source.root.identified && !name.empty() &&
                name.find_first_of(L"\\/:*?\"<>|")==wstring::npos &&
                name.back()!=L'.' && name.back()!=L' ')
                job->job.priorityPath=source.root.path+L"\\"+name;
            auto raw=job.get();
            job->job.found=[raw](const Usage& use,const vector<Owner>& owners) {
                FileLine result;
                result.conflict=use.conflict;
                result.probeError=use.probeError;
                result.source=use.source;
                result.owners=owners;
                result.describe(use.path);
                std::lock_guard<std::mutex> guard(raw->previewLock);
                raw->preview.push_back(std::move(result));
            };
        }
        if (row->target.path!=source.root.path) job->job.previouslyListed.push_back(row->target.path);
        row->work=job;
    }
    if (jobs.empty()) return;
    {
        std::lock_guard<std::mutex> guard(scanner->lock);
        auto& pending=scanner->pending;
        pending.erase(std::remove_if(pending.begin(),pending.end(),[](const auto& work){
            return work->job.cancel.load();
        }),pending.end());
        for (auto& pair:jobs) pending.push_back(pair.second);
    }
    scanner->wake.notify_one();
    SetTimer(panel,1,100,nullptr);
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
        vector<bool> choices;
        for (const auto& owner:line.owners) {
            bool pick=owner.allowed && owner.conflict && line.owners.size()==1;
            for (size_t i=0;i<row->chosen.size();++i) if (keyOf(row->line.owners[i])==keyOf(owner)) {
                pick=owner.allowed && row->chosen[i]; break;
            }
            choices.push_back(pick);
        }
        row->line=std::move(line);
        row->chosen=std::move(choices);
        row->preview=false;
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
        if (row->preview) {
            Target identified;
            if (identified.inspect(line.path)) row->target=std::move(identified);
        }
        finish(row,std::move(line));
    }
    // A previously locked sibling may have been released by ending a shared
    // process. Keep its exact path and identity available for the next action.
    for (auto& pair:old) {
        auto row=pair.second;
        if ((row->preview && !row->line.checked) ||
            (source.initial && source.root.folder && next.size()>start && row->target.path==source.root.path)) continue;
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
                auto pos=std::find(visible.begin(),visible.end(),row);
                if (pos!=visible.end()) ListView_RedrawItems(items,
                    static_cast<int>(pos-visible.begin()),static_cast<int>(pos-visible.begin()));
            }
        }
    }
    if (!waiting) KillTimer(panel,1);
    bool addedPreview=false;
    std::set<Work*> visited;
    std::map<Work*,std::set<wstring>> displayed;
    for (const auto& row:rows) if (row->work && !row->ready)
        displayed[row->work.get()].insert(row->target.path);
    Entries previews;
    for (const auto& row:rows) {
        auto work=row->work;
        if (row->ready || !work || finished.count(work.get()) || !visited.insert(work.get()).second) continue;
        vector<FileLine> found;
        {
            std::lock_guard<std::mutex> guard(work->previewLock);
            found.swap(work->preview);
        }
        for (auto& line:found) {
            if (row->source->dismissed.count(line.path) || !displayed[work.get()].insert(line.path).second) continue;
            auto entry=std::make_shared<Row>();
            entry->batch=row->batch;
            entry->source=row->source;
            entry->work=work;
            entry->target.path=line.path;
            entry->line=std::move(line);
            entry->preview=true;
            previews.push_back(std::move(entry));
            addedPreview=true;
        }
    }
    rows.insert(rows.end(),previews.begin(),previews.end());
    if (finished.empty()) {
        if (addedPreview) rebuild(focus,false);
        return;
    }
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
        line.describe(row->target.path);
        if (!eligible(row) && !line.restricted) line.cells[4]=tr(L"仅供查看",L"View only");
        if (!row->error.empty()) line.cells[4]=tr(L"请检查",L"Check");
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
            if (!t.detached && t.dialog==dialog && t.pid==task.pid && t.thread==task.thread &&
                t.runtimeIds[0]==task.runtimeIds[0] && t.original.item==task.original.item &&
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
Review lastReview;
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
        SetDlgItemTextW(h,IDCANCEL,r.yes.empty()?tr(L"关闭",L"Close"):tr(L"返回",L"Back"));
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

bool confirm(const Entries& picked,bool erase,bool normal) {
    Review r;
    r.title=erase?tr(L"确认永久删除所选项目？",L"Delete checked items permanently?"):
                  tr(L"确认仅结束所选进程？",L"End checked processes only?");
    r.yes=erase?tr(L"确认永久删除",L"Delete permanently"):tr(L"确认结束进程",L"End processes");
    r.warning=erase?tr(L"未保存的工作可能丢失。只删除列出的文件和空文件夹，不经过回收站。",
                       L"Unsaved work may be lost. Only listed files and empty folders will be deleted. No Recycle Bin."):
                    tr(L"未保存的工作可能丢失。所选项目将保留，可稍后自行删除。",
                       L"Unsaved work may be lost. Items will be kept for manual deletion.");
    if (normal) {
        r.title=tr(L"请求正常关闭所选进程？",L"Ask selected apps to close?");
        r.yes=tr(L"请求关闭",L"Request close");
        r.warning=tr(L"会先停止对应的 Explorer 删除任务。文件会保留，请留意程序的保存提示。",
            L"The original Explorer delete task will stop. Files are kept. Watch for save prompts.");
    }
    auto ids=selectedProcesses();
    r.content=tr(L"项目数  ",L"Items  ")+number(picked.size())+tr(L"    进程数  ",L"    Processes  ")+number(ids.size())+L"\r\n";
    for (auto& other:rows) {
        if ((other->line.checked && matchesFilter(other)) || !other->ready) continue;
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


struct Outcome {
    std::set<Batch*> detached;
    vector<std::pair<Entry,wstring>> items;
    bool refresh=false;
    std::atomic<bool> finished{false};
};
std::shared_ptr<Outcome> outcome;

void execute(Entries picked,const std::set<ProcessKey>& ids,int command,
             const std::shared_ptr<Outcome>& report) {
    bool cancel=command==ID_ABORT, erase=command==ID_FORCE, normal=command==ID_NORMAL;
    std::map<Batch*,DeleteTask> groups;
    bool verified=true;
    for (auto& row:picked) {
        auto& task=row->batch->task;
        auto [slot,inserted]=groups.try_emplace(row->batch.get());
        if (inserted) {
            if (cancel && !IsWindowVisible(task.dialog)) slot->second.detached=true;
            else if (!task.reopen(slot->second)) { verified=false; break; }
        }
        if (!cancel && !unchanged(row)) { verified=false; break; }
    }
    wstring taskError;
    if (!verified) taskError=tr(L"原任务或文件已变化",L"Original task or file changed");
    else {
        for (auto& group:groups) {
            if (!group.second.cancel()) {
                taskError=tr(L"无法确认原任务已停止",L"Could not verify Explorer stopped");
                break;
            }
            report->detached.insert(group.first);
        }
    }
    if (!taskError.empty()) {
        for (auto& row:picked) report->items.emplace_back(row,taskError);
        return;
    }
    if (erase) std::stable_sort(picked.begin(),picked.end(),[](const Entry& a,const Entry& b) {
        return a->target.path.size()>b->target.path.size();
    });
    std::map<ProcessKey,Action> attempted;
    for (auto& row:picked) {
        wstring error;
        bool hadSelectedOwner=false;
        if (!cancel) {
            if (!unchanged(row)) error=tr(L"目标已变化",L"Target changed");
            for (const auto& owner:row->line.owners) {
                if (!error.empty()) break;
                auto key=keyOf(owner);
                if (!ids.count(key)) continue;
                hadSelectedOwner=true;
                auto [where,first]=attempted.emplace(key,Action::Denied);
                if (first) where->second=closeOwner(owner,!normal);
                if (where->second==Action::NoWindow)
                    error=tr(L"进程没有可关闭的窗口",L"No app window to close");
                else if (where->second!=Action::Ended && where->second!=Action::Sent)
                    error=tr(L"进程已变化或无法关闭",L"Process changed or could not be closed");
                else report->refresh=true;
            }
            if (!erase && !hadSelectedOwner && error.empty())
                error=tr(L"未选中此文件的占用进程",L"No process chosen for this file");
            if (erase && error.empty()) {
                Job check;
                check.path=row->target.path;
                check.single=true;
                scan(check);
                if (check.result.error || check.result.skipped || !check.result.usage.empty())
                    error=tr(L"仍有占用或无法完成复查",L"Still in use or could not recheck");
                else if (!unchanged(row)) error=tr(L"目标已变化",L"Target changed");
                else if (!row->target.erase()) error=row->target.folder?
                    tr(L"文件夹非空或无法删除",L"Folder not empty or unavailable"):
                    tr(L"删除未完成",L"Could not delete");
            }
        }
        report->items.emplace_back(row,std::move(error));
    }
}

void finishAction(int command) {
    auto report=std::move(outcome);
    busy=false;
    const bool normal=command==ID_NORMAL;
    const wchar_t* success=command==ID_ABORT?tr(L"已取消",L"Cancelled"):
        command==ID_FORCE?tr(L"已永久删除",L"Deleted"):
        normal?tr(L"已请求关闭",L"Close requested"):tr(L"已结束所选进程",L"Selected processes ended");
    Review review{tr(L"处理结果",L"Action results"),L"",L"",L""};
    if (normal) review.warning=tr(L"请在程序中处理保存提示，然后按 F5 复查。",L"Respond to save prompts, then press F5 to check again.");
    size_t succeeded=0;
    std::set<Row*> removed;
    for (auto group:report->detached) group->task.detached=true;
    for (auto& item:report->items) {
        auto& row=item.first;
        row->error=item.second;
        review.content+=(row->error.empty()?wstring(success):row->error)+L"  ";
        review.content+=(row->target.path.empty()?row->line.cells[0]:row->target.path)+L"\r\n";
        if (!row->error.empty()) continue;
        ++succeeded;
        if (!normal) {
            row->source->dismissed.insert(row->target.path);
            removed.insert(row.get());
        }
    }
    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Entry& row){
        return removed.count(row.get())!=0;
    }),rows.end());
    std::set<Work*> live;
    for (auto& row:rows) live.insert(row->work.get());
    for (auto& item:report->items) if (item.first->work && !live.count(item.first->work.get()))
        item.first->work->job.cancel=true;

    const auto summary=wstring(success)+L" "+number(succeeded)+L" / "+number(report->items.size());
    rebuild(at(focused),false);
    label(ID_HINT,summary);
    lastReview=review;
    enable(ID_RESULTS,true);
    if (report->refresh && !normal && !rows.empty()) scanEntries(rows);
    if (rows.empty() && incoming.empty()) {
        if (command!=ID_ABORT) DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_CONFIRM),panel,reviewProc,(LPARAM)&review);
        EndDialog(panel,0);
        return;
    }
    PostMessageW(panel,drainPending,0,0);
}

void perform(int command) {
    Entries picked;
    for (auto& entry:visible) if (entry->line.checked) picked.push_back(entry);
    if (picked.empty()) return;
    auto ids=selectedProcesses();
    const bool cancel=command==ID_ABORT, erase=command==ID_FORCE;
    if (!cancel) {
        if (!erase && ids.empty()) return;
        std::set<wstring> seen,duplicate;
        for (auto& row:rows) if (!seen.insert(row->target.path).second) duplicate.insert(row->target.path);
        for (const auto& row:picked) {
            if (!eligible(row) || (erase && !covered(row,ids))) return;
            if (erase && duplicate.count(row->target.path)) {
                label(ID_HINT,tr(L"项目路径重叠。请先取消重复项目。",L"Overlapping paths. Cancel duplicates first."));
                return;
            }
        }
    }
    busy=true;
    actions();
    if (!cancel && !confirm(picked,erase,command==ID_NORMAL)) {
        busy=false;
        actions();
        PostMessageW(panel,drainPending,0,0);
        return;
    }
    const HWND hwnd=panel;
    auto report=outcome=std::make_shared<Outcome>();
    auto affected=picked;
    label(ID_HINT,tr(L"正在处理所选项目…",L"Processing checked items…"));
    try {
        std::thread([hwnd,picked=std::move(picked),ids=std::move(ids),report,command] {
            const auto apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            try {
                if (FAILED(apartment)) throw std::runtime_error("COM initialization");
                execute(picked,ids,command,report);
            } catch (...) {
                std::set<Row*> done;
                for (auto& item:report->items) done.insert(item.first.get());
                for (auto& row:picked) if (!done.count(row.get()))
                    report->items.emplace_back(row,tr(L"操作中断，请刷新确认",L"Operation interrupted. Rescan to verify."));
            }
            if (SUCCEEDED(apartment)) CoUninitialize();
            report->finished=true;
            PostMessageW(hwnd,actionDone,command,0);
        }).detach();
    } catch (...) {
        for (auto& row:affected) report->items.emplace_back(row,tr(L"无法启动处理",L"Could not start action"));
        finishAction(command);
    }
}

void init(HWND h) {
    panel=h;
    SetWindowTextW(h,manual?L"LockLens · Review":queueTitle);
    SendMessageW(h,WM_SETICON,ICON_BIG,(LPARAM)LoadIconW(instance,MAKEINTRESOURCEW(ID_ICON)));
    items=GetDlgItem(h,ID_LIST);
    label(ID_ABORT,tr(L"取消删除",L"Cancel delete"));
    label(ID_CLOSE,tr(L"强制结束",L"Force quit"));
    label(ID_NORMAL,tr(L"正常关闭",L"Close app"));
    label(ID_CONFLICTS,tr(L"全部状态",L"All statuses"));
    label(ID_NEXT,tr(L"下个冲突",L"Next"));
    label(ID_FULL,tr(L"深度扫描",L"Deep scan"));
    label(ID_REFRESH,tr(L"刷新",L"Rescan"));
    label(ID_RESULTS,tr(L"处理结果",L"Results"));
    enable(ID_RESULTS,false);
    label(ID_FIND_LABEL,tr(L"搜索文件 / PID",L"Find file / PID"));
    ui::init(h,items,true);
    std::thread([worker=scanner]{worker->run();}).detach();
    scanEntries(rows);
    rebuild(nullptr);
    PostMessageW(h,drainPending,0,0);
}
void checkAll(bool checked) {
    for (auto& row:visible) row->line.checked=checked;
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
            for (auto& other:visible) {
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
        for(int id:{ID_LIST,ID_TOGGLE,ID_CLOSE,ID_FORCE,ID_ABORT,ID_GITHUB,ID_FIND,ID_FULL,ID_NORMAL,ID_RESULTS,ID_REFRESH})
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
    case WM_CTLCOLOREDIT: {
        SetTextColor((HDC)w,ui::color.text);
        SetBkColor((HDC)w,ui::color.card);
        return (INT_PTR)ui::surface;
    }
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
                if (key=='C' && at(focused)) ui::copyText(visible[focused]->line.details());
            }
        }
        return FALSE;
    }
    case actionDone: if (outcome && outcome->finished) finishAction(static_cast<int>(w)); return TRUE;
    case WM_TIMER: if (!busy) pollResults(); return TRUE;
    case WM_COMMAND: {
        if (busy) return TRUE;
        int id=LOWORD(w);
        if (id==IDCANCEL) { PostMessageW(h,WM_CLOSE,0,0); return TRUE; }
        if (!IsWindowEnabled(GetDlgItem(h,id))) return TRUE;
        if (id==ID_GITHUB) ui::github();
        if (id==ID_TOGGLE) checkAll(ui::checkState!=1);
        if (id==ID_FIND && HIWORD(w)==EN_CHANGE) {
            wchar_t query[256]{};
            GetDlgItemTextW(h,ID_FIND,query,_countof(query));
            searchText=query;
            rebuild(at(focused),false);
        }
        if (id==ID_CONFLICTS) {
            conflictsOnly=!conflictsOnly;
            label(ID_CONFLICTS,conflictsOnly?tr(L"仅看冲突",L"Conflicts only"):tr(L"全部状态",L"All statuses"));
            rebuild(at(focused),false);
        }
        if (id==ID_NEXT && !visible.empty()) {
            for (size_t offset=1;offset<=visible.size();++offset) {
                int i=static_cast<int>((focused+offset)%visible.size());
                if (!visible[i]->line.conflict) continue;
                ListView_SetItemState(items,i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
                ListView_EnsureVisible(items,i,FALSE);
                SetFocus(items);
                break;
            }
        }
        if (id==ID_FULL) {fullScan=true;rescan();}
        if (id==ID_REFRESH) rescan();
        if (id==ID_RESULTS && !lastReview.content.empty()) {
            busy=true;
            DialogBoxParamW(instance,MAKEINTRESOURCEW(ID_CONFIRM),h,reviewProc,(LPARAM)&lastReview);
            busy=false;
            PostMessageW(h,drainPending,0,0);
        }
        if (id==ID_ABORT || id==ID_CLOSE || id==ID_FORCE || id==ID_NORMAL) perform(id);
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
    {
        std::lock_guard<std::mutex> guard(scanner->lock);
        scanner->quitting=true;
    }
    scanner->wake.notify_one();
    visible.clear();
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
