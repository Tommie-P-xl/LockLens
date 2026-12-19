#include "../src/scan.h"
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
    wstring key = L"LockLensTest-" + std::to_wstring(GetCurrentProcessId());
    DWORD session;
    CHECK(ProcessIdToSessionId(GetCurrentProcessId(), &session));
    fs::path base = fs::temp_directory_path() / key;
    CHECK(fs::create_directory(base));
    fs::path dir = base / L"测试 space";
    CHECK(fs::create_directory(dir));
    fs::path file = dir / L"demo.txt";
    { Handle f(CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr)); CHECK(f); }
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
    for (int test = 0; test < 3; ++test) {
        auto target = test == 1 ? dir : file;
        wstring title = key+std::to_wstring(test) + (test == 0 ? L"-shared" : L"");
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
        CHECK(it != owners.end() && it->conflict && it->example == target.wstring());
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
    fs::remove(file);
    fs::remove(dir);
    fs::remove(base);
    puts(session ? "PASS: multiple users, file, directory, recursion, cancel, stale PID, released handle, graceful and forced close."
                 : "PASS: detection and session-0 protection. Interactive close tests skipped.");
}
