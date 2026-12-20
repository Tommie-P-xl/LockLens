#pragma once
#define ID_ICON 1
#define ID_PANEL 100
#define ID_TITLE 101
#define ID_GUIDE 102
#define ID_PATH 103
#define ID_FILE 104
#define ID_DIR 105
#define ID_SCAN 106
#define ID_LIST 107
#define ID_INFO 108
#define ID_IMAGE 109
#define ID_MATCH 110
#define ID_CLOSE 111
#define ID_FORCE 112
#define ID_HINT 113
#define ID_COLUMNS 114
#define ID_EMPTY 115
#define ID_ABORT 116
#define ID_QUEUE 117
#define ID_PROCESSES 118
#define ID_ALL 119
#define ID_NONE 120
#define ID_SELECTED 121
#define ID_CONFIRM 122
#define ID_REVIEW 123
#define ID_USAGE 124
#ifndef RC_INVOKED
#include "scan.h"
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
inline bool chinese = true;
inline const wchar_t* tr(const wchar_t* zh, const wchar_t* en) { return chinese ? zh : en; }
inline HINSTANCE instance = nullptr;
inline wstring exePath;
inline int themeOverride = -1;
inline bool darkMode() {
    if (themeOverride >= 0) return themeOverride != 0;
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}
int runTray(bool silent);
int runQueue(HWND source, HWND explorer);
int reviewDeletion(const vector<wstring>& paths);
void showUsage(HWND owner, const Result& result);
vector<wstring> selectedPaths(HWND explorer);
wstring selectedPath(HWND explorer);
#endif
