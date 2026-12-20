#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>
#include <atomic>
#include <algorithm>
#include <memory>

using std::wstring;
using std::vector;

struct Handle {
    HANDLE h;
    explicit Handle(HANDLE v) : h(v) {}
    Handle(const Handle&) = delete;
    ~Handle() { if (*this) CloseHandle(h); }
    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
};

struct Owner {
    DWORD pid = 0;
    FILETIME created{};
    wstring image, example;
    unsigned hits = 0;
    bool conflict = false, allowed = false;
};
struct Usage {
    wstring path;
    vector<DWORD> pids;
    bool conflict;
};
struct Result {
    vector<Owner> owners;
    vector<Usage> usage;
    unsigned conflicts = 0;
    unsigned skipped = 0;
    DWORD error = 0;
};
struct Job {
    bool single=false;
    wstring path;
    std::atomic<bool> cancel{false};
    std::atomic<unsigned> count{0};
    Result result;
};
enum class Action { Sent, NoWindow, Ended, Changed, Denied };
wstring leaf(const wstring& path);
wstring fullPath(wstring path);
wstring processPath(HANDLE process);
void scan(Job& job);
Action closeOwner(const Owner& owner, bool force);
