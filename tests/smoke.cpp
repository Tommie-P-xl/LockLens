#include "../src/deletion.h"
#include "../src/files.h"
#include <cstdio>
#include <filesystem>
namespace fs = std::filesystem;
static HANDLE held;
static LRESULT CALLBACK window(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_APP+1) { CloseHandle(held); held = nullptr; return 1; }
    if (msg == WM_CLOSE) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, msg, w, l);
}
static int helper(const wchar_t* path, const wchar_t* ready) {
    DWORD share = wcsstr(ready,L"-shared") ? FILE_SHARE_READ : 0;
    held = CreateFileW(path, GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (held == INVALID_HANDLE_VALUE) return 2;
    Handle nested(nullptr), compatible(nullptr);
    if (wcsstr(ready,L"-tree")) {
        auto directory=fs::path(path).parent_path() / L"nested";
        nested.h=CreateFileW((directory/L"demo.txt").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
        compatible.h=CreateFileW((directory/L"open.txt").c_str(),GENERIC_READ,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
        if (!nested || !compatible) return 4;
    }
    WNDCLASSW cls{};
    cls.lpszClassName = L"LockLensFixture";
    cls.lpfnWndProc = window;
    cls.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&cls);
    HWND hwnd = CreateWindowW(cls.lpszClassName, ready, WS_POPUP, -200, -200, 1, 1,
        nullptr, nullptr, cls.hInstance, nullptr);
    if (!hwnd) return 3;
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    Handle e(OpenEventW(EVENT_MODIFY_STATE, FALSE, ready));
    SetEvent(e.h);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)>0) DispatchMessageW(&msg);
    return 0;
}

#define CHECK(x) do { if (!(x)) { printf("Failed at line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int wmain(int argc, wchar_t** argv) {
    if (argc == 3) return helper(argv[1],argv[2]);
    Result grouped;
    for (DWORD id:{1,2,3}) {
        auto& owner=grouped.owners.emplace_back();
        owner.pid=id;
        owner.image=L"test.exe";
    }
    grouped.usage={{L"C:\\A\\delta.txt",{1,3},true},{L"C:\\B\\beta.txt",{2},true},
                   {L"C:\\A\\alpha.txt",{1},false},{L"C:\\B\\delta.txt",{3},true}};
    auto lines=byFile(grouped);
    lines[0].checked=true;
    groupFiles(lines,[](const FileLine& line)->const FileLine& {return line;});
    CHECK(lines.size()==4 && lines[0].cells[0]==L"alpha.txt" && lines[3].cells[0]==L"beta.txt");
    CHECK(lines[1].checked && lines[1].owners.size()==2 && lines[1].owners[0].example==grouped.usage[0].path);
    CHECK(lines[2].cells[1]==L"C:\\B" && !lines[2].checked && !lines[0].conflict);
    puts("PASS: file grouping, multi-process path, same names, preserved check state and per-file identity.");
    CHECK(DeleteTask::permanent(L"正在从 示例 中删除 1 个项目 - 已中断 - 已完成 0%"));
    CHECK(DeleteTask::permanent(L"正在删除 2 个项目"));
    CHECK(DeleteTask::permanent(L"Deleting 1 item from Files - Interrupted - 0% complete"));
    CHECK(DeleteTask::permanent(L"Deleting 1,200 items from Files"));
    CHECK(DeleteTask::permanent(L"Permanently deleting 1 item"));
    CHECK(DeleteTask::permanent(L"Permanently deleting 2 files from Data"));
    CHECK(DeleteTask::permanent(L"Deleting 1 folder from Desktop"));
    CHECK(DeleteTask::permanent(L"正在从 示例 中永久删除 2 个项目 - 已中断"));
    CHECK(DeleteTask::permanent(L"正在從 測試 永久刪除 3 個項目"));
    CHECK(DeleteTask::permanent(L"正在永久删除1个文件夹"));
    CHECK(!DeleteTask::permanent(L"Deleting 1 itemized list"));
    CHECK(!DeleteTask::permanent(L"Deleting 1,2 items from Files"));
    CHECK(!DeleteTask::permanent(L"Recycling 2 files from Permanently deleting 2 files"));
    CHECK(!DeleteTask::permanent(L"正在从 文档 中移动 2 个项目"));
    CHECK(!DeleteTask::permanent(L"正在从 永久删除 2 个项目 中回收 1 个项目"));
    CHECK(!DeleteTask::permanent(L"Recycling 1 item from Downloads"));
    CHECK(!DeleteTask::permanent(L"Moving 1 item from Deleting 1 item"));
    CHECK(!DeleteTask::permanent(L"正在从 示例 中回收 1 个项目 - 已中断"));
    CHECK(!DeleteTask::permanent(L"正在从 中删除 1 个项目 中回收 1 个项目"));
    CHECK(!DeleteTask::permanent(L"正在复制 10 个项目"));
    CHECK(!DeleteTask::permanent(L"File In Use"));
    wstring key = L"LockLensTest-" + std::to_wstring(GetCurrentProcessId());
    CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    struct Uninit { ~Uninit(){ CoUninitialize(); } } uninit;
    struct Location { const KNOWNFOLDERID* id; const wchar_t *en,*zh,*tw; };
    const Location folders[]={
        {&FOLDERID_Desktop,L"Desktop",L"桌面",L"桌面"},
        {&FOLDERID_Downloads,L"Downloads",L"下载",L"下載"},
        {&FOLDERID_Documents,L"Documents",L"文档",L"文件"},
        {&FOLDERID_Pictures,L"Pictures",L"图片",L"圖片"},
        {&FOLDERID_Music,L"Music",L"音乐",L"音樂"},
        {&FOLDERID_Videos,L"Videos",L"视频",L"影片"}
    };
    for (const auto& location:folders) {
        PWSTR root=nullptr;
        CHECK(SUCCEEDED(SHGetKnownFolderPath(*location.id,KF_FLAG_DONT_VERIFY,nullptr,&root)) && root);
        // Compare paths only. Never create files in a user's special folders.
        Target example;
        example.path=(fs::path(root)/key).wstring();
        CoTaskMemFree(root);
        DeleteTask task;
        task.original.summary=wstring(L"正在从 ")+location.zh+L" 中删除 6 个项目 - 已中断 - 已完成 0%";
        CHECK(task.accepts(example));
        task.original.summary=wstring(L"正在從 ")+location.tw+L" 中刪除 6 個項目";
        CHECK(task.accepts(example));
        task.original.summary=wstring(L"Deleting 6 items from ")+location.en+L" - Interrupted";
        CHECK(task.accepts(example));
        task.original.summary=L"正在从 不同来源 中删除 6 个项目";
        CHECK(!task.accepts(example));
    }
    puts("PASS: localized known folders, including current redirected paths.");
    DWORD session;
    CHECK(ProcessIdToSessionId(GetCurrentProcessId(), &session));
    fs::path base = fs::temp_directory_path() / key;
    CHECK(fs::create_directory(base));
    fs::path dir = base / L"测试 space";
    CHECK(fs::create_directory(dir));
    fs::path file = dir / L"demo.txt";
    { Handle f(CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr)); CHECK(f); }
    DeleteTask original, unrelated, folder;
    original.original.item=L"demo.txt";
    original.original.summary=L"正在从 测试 space 中删除 1 个项目 - 已中断";
    unrelated.original.item=L"demo.txt";
    unrelated.original.summary=L"Deleting 1 item from Unrelated - Interrupted";
    folder.original.item=L"demo.txt";
    folder.original.summary=L"Deleting 2 items from "+key+L" - Interrupted";
    Target checked, parent;
    Target invalid;
    CHECK(!invalid.capture(L"C:\\") && !invalid.capture(L"\\\\example\\share"));
    CHECK(!invalid.capture(file.wstring()+L":stream") && !invalid.capture(L"*.txt"));
    CHECK(checked.capture(file.wstring()) && parent.capture(dir.wstring()));
    CHECK(!unrelated.accepts(checked));
    CHECK(original.accepts(checked) && folder.accepts(parent));
    auto normal=original.resolve({checked.path});
    CHECK(normal.verified() && normal.targets.size()==1);
    auto wrongSource=unrelated.resolve({checked.path});
    CHECK(!wrongSource.verified() && wrongSource.issue==PathIssue::Source &&
        wrongSource.targets.size()==1 && wrongSource.targets[0].path==checked.path);
    // Even if the observed name matches after scanning, a bad source stays read-only.
    wrongSource.matched=true;
    CHECK(!wrongSource.verified());
    auto missing=original.resolve({});
    CHECK(!missing.verified() && missing.issue==PathIssue::MissingSelection && missing.targets.empty());
    auto excess=original.resolve({checked.path,checked.path});
    CHECK(!excess.verified() && excess.issue==PathIssue::Count);
    auto nestedTarget=folder.resolve({parent.path});
    CHECK(!nestedTarget.verified() && nestedTarget.issue==PathIssue::None && nestedTarget.targets.size()==1);
    DeleteTask otherName=original;
    otherName.original.item=L"different.txt";
    auto different=otherName.resolve({checked.path});
    CHECK(!different.verified() && different.targets.empty() && different.issue==PathIssue::Name);
    Target fake;
    fake.path=(base/L"Desktop"/key).wstring();
    DeleteTask desktop;
    desktop.original.summary=L"正在从 桌面 中删除 6 个项目 - 已中断 - 已完成 0%";
    CHECK(!desktop.accepts(fake));
    for (auto invalidItem:{L"..",L".",L"folder\\file",L"../file",L"*.txt",L"C:\\",L"file:stream"}) {
        desktop.original.item=invalidItem;
        auto unsafe=desktop.resolve({});
        CHECK(!unsafe.verified() && unsafe.targets.empty());
    }
    puts("PASS: missing selection, mismatched paths, nested match, read-only results and invalid hints.");
    DeleteTask variant;
    variant.original.summary=L"正在从 测试 space 中永久删除 2 个项目 - 已中断";
    CHECK(variant.accepts(checked) && variant.itemCount()==2);
    variant.original.summary=L"正在從 测试 space 刪除 3 個項目";
    CHECK(variant.accepts(checked) && variant.itemCount()==3);
    variant.original.summary=L"Permanently deleting 3 files from 测试 space - Interrupted";
    CHECK(variant.accepts(checked) && variant.itemCount()==3);
    CHECK(original.itemCount()==1 && folder.itemCount()==2);
    unrelated.original.summary=L"正在从 文档 - 2026 中删除 1,023 个项目 - 已完成 12%";
    CHECK(unrelated.itemCount()==1023);
    unrelated.original.summary=L"Deleting 12 items from Downloads 2026 - Interrupted";
    CHECK(unrelated.itemCount()==12);
    CHECK(checked.unchanged() && parent.overlaps(checked));
    CHECK(original.matches(file.wstring()) && !original.current() && !original.cancel());
    fs::path moved=dir / L"other.txt";
    fs::rename(file,moved);
    { Handle f(CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr)); CHECK(f); }
    CHECK(!checked.unchanged() && !checked.erase() && fs::exists(file));
    fs::remove(moved);
    puts("PASS: delete vs recycle, source verification, folder match, changed file identity, stale task.");
    Job absent;
    absent.path = (base / L"missing").wstring();
    scan(absent);
    CHECK(absent.result.error == ERROR_FILE_NOT_FOUND);
    Job cancelled;
    cancelled.path = base.wstring();
    cancelled.cancel = true;
    scan(cancelled);
    CHECK(cancelled.count <= 1);
    Job self;
    self.path = file.wstring();
    {
        Handle f(CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr));
        CHECK(f);
        scan(self);
        for (auto& o : self.result.owners) CHECK(o.pid != GetCurrentProcessId());
    }
    auto nested=dir/L"nested";
    CHECK(fs::create_directory(nested));
    for (auto name:{L"demo.txt",L"open.txt"}) {
        Handle f(CreateFileW((nested/name).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr));
        CHECK(f);
    }
    for (int test = 0; test < 4; ++test) {
        auto target = test == 1 ? dir : file;
        wstring title = key+std::to_wstring(test) + (test == 0 ? L"-shared" : test==3 ? L"-tree" : L"");
        Handle ready(CreateEventW(nullptr, TRUE, FALSE, title.c_str()));
        wstring cmd = L"\"" + processPath(GetCurrentProcess()) + L"\" \"" + target.wstring() + L"\" " + title;
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        CHECK(CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
        Handle proc(pi.hProcess), thread(pi.hThread);
        struct Cleanup {
            HANDLE h;
            ~Cleanup() { if (h && WaitForSingleObject(h, 0)==WAIT_TIMEOUT) TerminateProcess(h, 2); }
        } stop{proc.h};
        CHECK(WaitForSingleObject(ready.h, 5000) == WAIT_OBJECT_0);
        Handle second(nullptr);
        Cleanup stopSecond{nullptr};
        DWORD secondPid = 0;
        if (test == 0) {
            ResetEvent(ready.h);
            PROCESS_INFORMATION pi2{};
            wstring other = L"\"" + processPath(GetCurrentProcess()) + L"\" \"" + file.wstring() + L"\" " + title;
            CHECK(CreateProcessW(nullptr, other.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi2));
            second.h = pi2.hProcess;
            stopSecond.h = second.h;
            secondPid = pi2.dwProcessId;
            CloseHandle(pi2.hThread);
            CHECK(WaitForSingleObject(ready.h, 5000) == WAIT_OBJECT_0);
        }
        Job job;
        job.path = test == 0 ? fullPath(L"\"" + file.wstring() + L"\"") : base.wstring();
        scan(job);
        auto& owners = job.result.owners;
        auto it = std::find_if(owners.begin(), owners.end(), [&](auto& o){return o.pid == pi.dwProcessId;});
        CHECK(it != owners.end() && it->conflict && (test==3 || it->example == target.wstring()));
        if (test==0) {
            CHECK(job.result.conflicts==1 && job.result.usage.size()==1);
            auto& ids=job.result.usage.front().pids;
            CHECK(std::count(ids.begin(),ids.end(),pi.dwProcessId)==1);
            CHECK(std::count(ids.begin(),ids.end(),secondPid)==1);
        }
        if (test==3) {
            CHECK(it->hits==3 && job.result.conflicts==2);
            for (auto path:{file,nested/L"demo.txt",nested/L"open.txt"}) {
                auto& usage=job.result.usage;
                auto entry=std::find_if(usage.begin(),usage.end(),[&](auto& use){ return path==use.path; });
                CHECK(entry!=usage.end() && entry->conflict==(path.filename()!=L"open.txt"));
                CHECK(std::count(entry->pids.begin(),entry->pids.end(),pi.dwProcessId)==1);
            }
            puts("PASS: one process, two locked paths with the same name and one delete-shared file.");
        }
        if (!session) {
            // A service-hosted CI worker must never be allowed to terminate session 0.
            CHECK(!it->allowed && closeOwner(*it, true) == Action::Denied);
            CHECK(TerminateProcess(proc.h, 0) && WaitForSingleObject(proc.h, 5000) == WAIT_OBJECT_0);
            if (second) CHECK(TerminateProcess(second.h, 0) && WaitForSingleObject(second.h, 5000) == WAIT_OBJECT_0);
            continue;
        }
        CHECK(it->allowed);
        if (test == 0) {
            auto other = std::find_if(owners.begin(), owners.end(), [&](auto& o){return o.pid == secondPid;});
            CHECK(other != owners.end() && other->conflict);
            CHECK(closeOwner(*other, false) == Action::Sent);
            CHECK(WaitForSingleObject(second.h, 5000) == WAIT_OBJECT_0);
        }
        auto wrong = *it;
        wrong.created.dwLowDateTime ^= 1;
        CHECK(closeOwner(wrong, true) == Action::Changed);
        wrong.allowed = false;
        CHECK(closeOwner(wrong, true) == Action::Denied);
        if (test == 2) {
            HWND h = FindWindowW(L"LockLensFixture", title.c_str());
            CHECK(h && SendMessageW(h, WM_APP+1, 0, 0));
            CHECK(closeOwner(*it, true) == Action::Changed);
            CHECK(PostMessageW(h, WM_CLOSE, 0, 0));
        } else {
            CHECK(closeOwner(*it, test == 1) == (test == 1 ? Action::Ended : Action::Sent));
        }
        CHECK(WaitForSingleObject(proc.h, 5000) == WAIT_OBJECT_0);
        Job again;
        again.path = target.wstring();
        scan(again);
        for (auto& owner : again.result.owners) CHECK(owner.pid != pi.dwProcessId);
        CHECK(fs::exists(file));
    }
    fs::remove(nested/L"demo.txt");
    fs::remove(nested/L"open.txt");
    fs::remove(nested);
    auto sibling=dir / L"keep.txt";
    { Handle f(CreateFileW(sibling.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr)); CHECK(f); }
    Target fresh, kept;
    CHECK(fresh.capture(file.wstring()) && kept.capture(sibling.wstring()));
    CHECK(!fresh.overlaps(kept) && parent.overlaps(kept));
    CHECK(!parent.erase() && fresh.unchanged() && kept.unchanged());
    CHECK(fresh.erase() && !fs::exists(file) && kept.unchanged());
    CHECK(!fresh.erase() && kept.unchanged());
    fs::remove(sibling);
    CHECK(parent.erase() && !fs::exists(dir));
    fs::remove(base);
    puts(session ? "PASS: multiple users, file, directory, recursion, cancel, stale PID, released handle, graceful and forced close."
                 : "PASS: detection and session-0 protection. Interactive close tests skipped.");
}
