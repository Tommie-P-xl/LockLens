#include "scan.h"
#include <winternl.h>
#include <restartmanager.h>
#include <tlhelp32.h>
#include <map>
#include <cwctype>
#pragma comment(lib, "rstrtmgr.lib")
#pragma comment(lib, "advapi32.lib")

wstring leaf(const wstring& path) {
    return path.substr(path.find_last_of(L"\\/") + 1);
}

wstring fullPath(wstring path) {
    const auto start = path.find_first_not_of(L" \t\r\n\"");
    if (start == wstring::npos) return {};
    path = path.substr(start, path.find_last_not_of(L" \t\r\n\"") - start + 1);
    std::replace(path.begin(), path.end(), L'/', L'\\');
    if (path.compare(0, 4, L"\\\\.\\") == 0) return {};
    wchar_t buf[32768];
    DWORD n = GetFullPathNameW(path.c_str(), _countof(buf), buf, nullptr);
    if (!n || n >= _countof(buf)) return {};
    path.assign(buf, n);
    while (path.size() > 3 && path.back() == L'\\' && path[path.size()-2] != L':')
        path.pop_back();
    return path;
}

wstring processPath(HANDLE process) {
    wchar_t buf[32768];
    DWORD size = _countof(buf);
    return QueryFullProcessImageNameW(process, 0, buf, &size) ? wstring(buf, size) : L"";
}

static FILETIME birth(HANDLE h) {
    FILETIME created{}, x, y, z;
    GetProcessTimes(h, &created, &x, &y, &z);
    return created;
}

static bool userSid(HANDLE h, BYTE* sid) {
    HANDLE raw = nullptr;
    if (!OpenProcessToken(h, TOKEN_QUERY, &raw)) return false;
    Handle token(raw);
    alignas(TOKEN_USER) BYTE data[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD n;
    return GetTokenInformation(token.h, TokenUser, data, sizeof(data), &n)
        && CopySid(SECURITY_MAX_SID_SIZE, sid, reinterpret_cast<TOKEN_USER*>(data)->User.Sid);
}

static bool canClose(HANDLE h, const wstring& image) {
    DWORD pid = GetProcessId(h), session, here;
    BOOL critical = TRUE;
    if (image.empty() || pid <= 4 || pid == GetCurrentProcessId() ||
        !ProcessIdToSessionId(pid, &session) || !session ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &here) || session != here ||
        !IsProcessCritical(h, &critical) || critical) return false;
    const auto name = leaf(image);
    for (auto p : {L"explorer.exe", L"winlogon.exe", L"csrss.exe", L"wininit.exe",
                   L"services.exe", L"svchost.exe", L"lsass.exe", L"smss.exe",
                   L"dwm.exe", L"fontdrvhost.exe", L"sihost.exe", L"taskhostw.exe",
                   L"StartMenuExperienceHost.exe", L"ShellExperienceHost.exe", L"LockLens.exe", L"LockLens-arm64.exe"})
        if (!_wcsicmp(name.c_str(), p)) return false;
    BYTE self[SECURITY_MAX_SID_SIZE], target[SECURITY_MAX_SID_SIZE];
    return userSid(GetCurrentProcess(), self) && userSid(h, target) && EqualSid(self, target);
}

using Pids = vector<DWORD>;

// Native file information class 47. Query only the selected object, never duplicate
// handles from another process. Some volumes do not implement this information class.
static bool nativeOwners(const wstring& path, Pids& ids) {
    using Query = NTSTATUS (NTAPI*)(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, FILE_INFORMATION_CLASS);
    static auto query = reinterpret_cast<Query>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationFile"));
    if (!query) return false;
    constexpr DWORD share = FILE_SHARE_DELETE | FILE_SHARE_READ | FILE_SHARE_WRITE;
    Handle file(CreateFileW(path.c_str(), 0, share, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!file) return false;
    // On x64 the ULONG count is padded to ULONG_PTR alignment before the PID array.
    thread_local vector<ULONG_PTR> buf(128);
    for (;;) {
        IO_STATUS_BLOCK io{};
        NTSTATUS s = query(file.h, &io, buf.data(), static_cast<ULONG>(buf.size()*sizeof(ULONG_PTR)),
                           static_cast<FILE_INFORMATION_CLASS>(47));
        if ((ULONG(s) == 0x80000005 || ULONG(s) == 0xC0000004 || ULONG(s) == 0xC0000023)
             && buf.size() < 65536) {
            buf.resize(buf.size()*2);
            continue;
        }
        DWORD count = static_cast<DWORD>(buf[0]);
        if (s != 0 || count >= buf.size()) return false;
        for (DWORD i = 1; i <= count; ++i) ids.push_back(static_cast<DWORD>(buf[i]));
        return true;
    }
}

static bool restartOwners(const wstring& path, Pids& ids) {
    DWORD session, reasons = 0;
    WCHAR key[CCH_RM_SESSION_KEY+1]{};
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS) return false;
    LPCWSTR p = path.c_str();
    DWORD status = RmRegisterResources(session, 1, &p, 0, nullptr, 0, nullptr);
    if (status == ERROR_SUCCESS) {
        vector<RM_PROCESS_INFO> list(16);
        for (int tries = 0; tries < 4; ++tries) {
            UINT count = static_cast<UINT>(list.size()), needed = 0;
            status = RmGetList(session, &needed, &count, list.data(), &reasons);
            if (status == ERROR_SUCCESS)
                for (UINT i = 0; i < count; ++i) ids.push_back(list[i].Process.dwProcessId);
            if (status != ERROR_MORE_DATA || needed > 65536) break;
            list.resize(needed + 8);
        }
    }
    RmEndSession(session);
    return status == ERROR_SUCCESS;
}

static bool ownersOf(const wstring& path, DWORD attrs, Pids& ids) {
    if (nativeOwners(path, ids)) return true;
    return !(attrs & FILE_ATTRIBUTE_DIRECTORY) && restartOwners(path, ids);
}

// Opening for DELETE tests sharing. No deletion disposition is ever set.
static DWORD probeDelete(const wstring& path) {
    Handle probe(CreateFileW(path.c_str(), DELETE, FILE_SHARE_DELETE | FILE_SHARE_READ |
        FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS |
        FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    return probe ? ERROR_SUCCESS : GetLastError();
}

void scan(Job& job) {
    auto& result = job.result;
    DWORD attrs = GetFileAttributesW(job.path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) { result.error = GetLastError(); return; }
    std::multimap<wstring,DWORD> loadedImages;
    if (job.deep && !job.cancel) {
        Handle processes(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
        PROCESSENTRY32W process{sizeof(process)};
        if (processes && Process32FirstW(processes.h,&process)) do {
            if (job.cancel) return;
            if (process.th32ProcessID<=4 || process.th32ProcessID==GetCurrentProcessId()) continue;
            Handle modules(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,process.th32ProcessID));
            MODULEENTRY32W module{sizeof(module)};
            if (modules && Module32FirstW(modules.h,&module)) do {
                wstring path=module.szExePath;
                if (!_wcsicmp(path.c_str(),job.path.c_str()) ||
                    ((attrs&FILE_ATTRIBUTE_DIRECTORY) && path.size()>job.path.size() &&
                     !_wcsnicmp(path.c_str(),job.path.c_str(),job.path.size()) &&
                     (job.path.back()==L'\\' || path[job.path.size()]==L'\\')))
                    loadedImages.emplace(std::move(path),process.th32ProcessID);
            } while (!job.cancel && Module32NextW(modules.h,&module));
        } while (Process32NextW(processes.h,&process));
    }
    std::map<DWORD, Owner> owners;
    Pids ids;
    std::sort(job.previouslyListed.begin(),job.previouslyListed.end());
    auto visit = [&](const wstring& path, DWORD attr, bool explicitPath=false) {
        ++job.count;
        if (attr & FILE_ATTRIBUTE_REPARSE_POINT) { ++result.skipped; return; }
        const DWORD probeError=probeDelete(path);
        const bool conflict=probeError==ERROR_SHARING_VIOLATION;
        if (job.conflictsOnly && !explicitPath && !probeError &&
            !std::binary_search(job.previouslyListed.begin(),job.previouslyListed.end(),path)) return;
        ids.clear();
        ++result.nativeQueries;
        const bool native=nativeOwners(path,ids);
        ids.erase(std::remove(ids.begin(), ids.end(), GetCurrentProcessId()), ids.end());
        bool restarted=false;
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY) && (!native || (conflict && ids.empty()) ||
            (job.deep && explicitPath))) {
            ++result.restartQueries;
            restarted=restartOwners(path,ids);
        }
        if (!native && !restarted) ++result.skipped;
        // A module observation supplies a viewing hint if the path APIs
        // could not attribute the use. It never authorizes process actions.
        bool mapped=false;
        if (ids.empty()) {
            auto range=loadedImages.equal_range(path);
            mapped=range.first!=range.second;
            for (auto it=range.first;it!=range.second;++it) ids.push_back(it->second);
        }
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        ids.erase(std::remove(ids.begin(), ids.end(), GetCurrentProcessId()), ids.end());
        if (ids.empty() && !probeError && (native || restarted)) return;
        auto source=mapped ? Ownership::MappedImage : native ? (restarted?Ownership::Mixed:Ownership::Native) :
            restarted?Ownership::RestartManager:Ownership::Unknown;
        if (ids.empty() && !native && !restarted && !probeError) source=Ownership::Unknown;
        const auto& usage=result.usage.emplace_back(Usage{path,ids,conflict,probeError,source});
        if (conflict) ++result.conflicts;
        vector<Owner> current;
        for (auto pid : ids) {
            auto& owner = owners[pid];
            if (!owner.hits) {
                owner.pid = pid;
                Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
                if (h) {
                    owner.created = birth(h.h);
                    owner.image = processPath(h.h);
                    owner.allowed = canClose(h.h, owner.image);
                }
            }
            if (!owner.hits || (conflict && !owner.conflict)) owner.example = path;
            owner.conflict |= conflict;
            ++owner.hits;
            if (job.found) {
                current.push_back(owner);
                if (mapped) current.back().allowed=false;
            }
        }
        if (job.found) job.found(usage,current);
    };
    if (job.cancel) return;
    if (!job.priorityPath.empty() && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        auto priorityAttributes=GetFileAttributesW(job.priorityPath.c_str());
        if (priorityAttributes!=INVALID_FILE_ATTRIBUTES && !(priorityAttributes&FILE_ATTRIBUTE_DIRECTORY))
            visit(job.priorityPath,priorityAttributes,true);
        else job.priorityPath.clear();
    }
    visit(job.path, attrs, true);
    vector<wstring> folders;
    if (!job.single && (attrs & FILE_ATTRIBUTE_DIRECTORY) && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT))
        folders.push_back(job.path);
    while (!folders.empty() && !job.cancel) {
        auto parent = std::move(folders.back());
        folders.pop_back();
        auto check = GetFileAttributesW(parent.c_str());
        if (check == INVALID_FILE_ATTRIBUTES || (check & FILE_ATTRIBUTE_REPARSE_POINT)) {
            ++result.skipped;
            continue;
        }
        if (parent.back() != L'\\') parent += L'\\';
        WIN32_FIND_DATAW data{};
        HANDLE search = FindFirstFileExW((parent+L"*").c_str(), FindExInfoBasic,
            &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (search == INVALID_HANDLE_VALUE) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND) ++result.skipped;
            continue;
        }
        do {
            if (job.cancel) break;
            if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
            wstring child = parent + data.cFileName;
            if (!job.priorityPath.empty() && child==job.priorityPath) continue;
            visit(child, data.dwFileAttributes);
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) folders.push_back(child);
        } while (FindNextFileW(search, &data));
        if (!job.cancel && GetLastError() != ERROR_NO_MORE_FILES) ++result.skipped;
        FindClose(search);
    }
    for (auto& item : owners) result.owners.push_back(std::move(item.second));
    std::stable_sort(result.owners.begin(), result.owners.end(),
        [](const Owner& a, const Owner& b) { return a.conflict > b.conflict; });
}

struct Windows { DWORD pid; HWND first = nullptr; };
static BOOL CALLBACK mainWindow(HWND hwnd, LPARAM param) {
    auto& w = *reinterpret_cast<Windows*>(param);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == w.pid && IsWindowVisible(hwnd) && !GetWindow(hwnd, GW_OWNER) &&
        !(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
        w.first = hwnd;
        return FALSE;
    }
    return TRUE;
}

Action closeOwner(const Owner& o, bool force) {
    if (!o.allowed) return Action::Denied;
    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE |
                         (force ? PROCESS_TERMINATE : 0), FALSE, o.pid));
    if (!h) return Action::Denied;
    FILETIME now = birth(h.h);
    if ((!now.dwLowDateTime && !now.dwHighDateTime) || CompareFileTime(&o.created, &now)
        || !canClose(h.h, processPath(h.h))) return Action::Changed;
    Pids ids;
    auto attrs = GetFileAttributesW(o.example.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !ownersOf(o.example, attrs, ids) || std::find(ids.begin(), ids.end(), o.pid) == ids.end()
        || WaitForSingleObject(h.h, 0) != WAIT_TIMEOUT) return Action::Changed;
    if (force) return TerminateProcess(h.h, 1) && WaitForSingleObject(h.h,2000)==WAIT_OBJECT_0 ?
        Action::Ended : Action::Denied;
    Windows w{o.pid};
    EnumWindows(mainWindow, reinterpret_cast<LPARAM>(&w));
    if (!w.first) return Action::NoWindow;
    DWORD pid = 0;
    GetWindowThreadProcessId(w.first, &pid);
    if (pid != o.pid) return Action::Changed;
    return PostMessageW(w.first, WM_CLOSE, 0, 0) ? Action::Sent : Action::Denied;
}
