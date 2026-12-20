#pragma once
#include "app.h"
#include <UIAutomation.h>
#include <array>

bool isExplorerProcess(DWORD pid);
bool inUseTitle(HWND hwnd);

// A target survives the cancellation of its parent Explorer operation.
struct Target {
    wstring path;
    FILE_ID_INFO identity{};
    bool folder = false, identified = false;
    bool inspect(const wstring& candidate);
    bool capture(const wstring& candidate);
    bool unchanged() const;
    bool erase() const;
    bool overlaps(const Target& other) const;
};

enum class PathIssue { None, MissingSelection, Source, Identity, Count, Name, Ambiguous, Unavailable };
struct Resolution {
    vector<Target> targets;
    PathIssue issue=PathIssue::None;
    bool matched=false;
    bool verified() const { return issue==PathIssue::None && matched; }
};

// Bind only to Explorer's interrupted delete tile. Retrying a whole tile is
// unsafe when the user checks a subset, so only cancellation is exposed.
struct DeleteTask {
    struct Buttons {
        ComPtr<IUIAutomationElement> tile, retry, cancel, name;
        wstring summary, item, description;
        bool applyAll = false;
    };
    HWND dialog = nullptr;
    DWORD pid = 0, thread = 0;
    Buttons original;
    std::array<vector<int>,4> runtimeIds;
    ComPtr<IUIAutomation> automation;
    bool detached = false;
    int index=0, tiles=0;
    bool attach(HWND h, int ordinal=0);
    bool reopen(DeleteTask& worker) const;
    size_t itemCount() const;
    bool accepts(const Target& candidate) const;
    Resolution resolve(const vector<wstring>& selection) const;
    bool matches(const wstring& path) const;
    bool current();
    bool cancel();
    static bool permanent(const wstring& summary);
private:
    wstring sourceName() const;
    bool read(Buttons& view);
    bool findTile(ComPtr<IUIAutomationElement>& found);
    bool same(const Buttons& view);
};
