#include "deletion.h"
#include <cwctype>

bool isExplorerProcess(DWORD pid) {
    wchar_t windows[MAX_PATH];
    UINT size = GetWindowsDirectoryW(windows, MAX_PATH);
    if (!size || size >= MAX_PATH) return false;
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    return process && !_wcsicmp(processPath(process.h).c_str(), (wstring(windows)+L"\\explorer.exe").c_str());
}

bool inUseTitle(HWND h) {
    wchar_t title[180]{};
    GetWindowTextW(h, title, _countof(title));
    for (auto expected : {L"文件正在使用", L"文件夹正在使用", L"正在使用文件", L"正在使用文件夹",
            L"文件使用中", L"文件夹使用中", L"檔案正在使用中", L"資料夾正在使用中",
            L"正在使用檔案", L"正在使用資料夾", L"檔案使用中", L"資料夾使用中",
            L"File In Use", L"Folder In Use", L"Files In Use", L"File Is In Use",
            L"Folder Is In Use", L"Folders In Use", L"Item In Use", L"Items In Use"})
        if (!_wcsicmp(title, expected)) return true;
    return false;
}

namespace {
wstring normalized(wstring s) {
    s.erase(std::remove_if(s.begin(),s.end(),[](wchar_t c) {
        return c==0x200e || c==0x200f || (c>=0x202a && c<=0x202e) ||
            (c>=0x2066 && c<=0x2069);
    }),s.end());
    std::replace(s.begin(),s.end(),wchar_t(0xa0),L' ');
    return s;
}
wstring property(IUIAutomationElement* item, PROPERTYID id) {
    VARIANT value{};
    wstring result;
    if (SUCCEEDED(item->GetCurrentPropertyValue(id,&value)) && value.vt==VT_BSTR && value.bstrVal)
        result = normalized(value.bstrVal);
    VariantClear(&value);
    return result;
}
bool readId(const wstring& path, FILE_ID_INFO& id) {
    Handle file(CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr));
    FILE_ATTRIBUTE_TAG_INFO info{};
    return file && GetFileInformationByHandleEx(file.h,FileAttributeTagInfo,&info,sizeof(info)) &&
        !(info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        GetFileInformationByHandleEx(file.h,FileIdInfo,&id,sizeof(id));
}
bool sameName(const wstring& path, const wstring& shown) {
    if (!_wcsicmp(normalized(leaf(path)).c_str(),shown.c_str())) return true;
    SHFILEINFOW info{};
    return SHGetFileInfoW(path.c_str(),0,&info,sizeof(info),SHGFI_DISPLAYNAME) &&
        !_wcsicmp(normalized(info.szDisplayName).c_str(),shown.c_str());
}
bool begins(const wstring& s, const wchar_t* prefix) {
    return !_wcsnicmp(s.c_str(),prefix,wcslen(prefix));
}
bool numbered(const wstring& text, size_t i, bool english) {
    while (i<text.size() && text[i]==L' ') ++i;
    if (i>=text.size() || !iswdigit(text[i])) return false;
    while (i<text.size() && iswdigit(text[i])) ++i;
    while (i<text.size() && (text[i]==L',' || text[i]==L'.')) {
        ++i;
        for (int digit=0;digit<3;++digit,++i) if (i>=text.size() || !iswdigit(text[i])) return false;
        if (i<text.size() && iswdigit(text[i])) return false;
    }
    if (english && (i>=text.size() || text[i]!=L' ')) return false;
    auto rest=text.substr(i);
    if (english) {
        for (wstring unit:{L" item",L" items",L" file",L" files",L" folder",L" folders"}) {
            if (!begins(rest,unit.c_str())) continue;
            auto suffix=rest.substr(unit.size());
            if (suffix.empty() || begins(suffix,L" - ") || begins(suffix,L" from ")) return true;
        }
        return false;
    }
    rest.erase(std::remove(rest.begin(),rest.end(),L' '),rest.end());
    for (wstring unit : {L"个项目",L"個項目",L"个文件",L"個檔案",L"个文件夹",L"個資料夾"}) {
        if (rest==unit || begins(rest,(unit+L"-").c_str())) return true;
    }
    return false;
}
}

// The operation tile distinguishes Delete from Recycle, Move and Copy even
// when the foreground window has exactly the same File In Use title.
bool DeleteTask::permanent(const wstring& text) {
    auto s = normalized(text);
    if (begins(s,L"Deleting ")) return numbered(s,9,true);
    if (begins(s,L"Permanently deleting ")) return numbered(s,21,true);
    for (auto verb : {L"删除",L"刪除",L"永久删除",L"永久刪除"}) {
        wstring prefix = wstring(L"正在")+verb;
        if (begins(s,prefix.c_str()) && numbered(s,prefix.size(),false)) return true;
        if (!begins(s,L"正在从 ") && !begins(s,L"正在從 ")) continue;
        for (auto prefixWord:{L" 中",L" "}) {
            wstring delim=wstring(prefixWord)+verb;
            auto pos=s.rfind(delim);
            if (pos!=wstring::npos && numbered(s,pos+delim.size(),false)) return true;
        }
    }
    return false;
}

bool DeleteTask::findTile(ComPtr<IUIAutomationElement>& found) {
    DWORD actual = 0;
    if (!dialog || GetWindowThreadProcessId(dialog,&actual)!=thread || actual!=pid ||
        !IsWindowVisible(dialog) || !inUseTitle(dialog) || !isExplorerProcess(pid)) return false;
    ComPtr<IUIAutomationElement> root;
    ComPtr<IUIAutomationCondition> byClass;
    ComPtr<IUIAutomationElementArray> candidates;
    VARIANT cls{};
    cls.vt=VT_BSTR;
    cls.bstrVal=SysAllocString(L"OperationTileDialog");
    auto hr=automation->CreatePropertyCondition(UIA_ClassNamePropertyId,cls,&byClass);
    VariantClear(&cls);
    if (FAILED(hr)) return false;
    if (FAILED(automation->ElementFromHandle(dialog,&root)) || !root ||
        FAILED(root->FindAll(TreeScope_Descendants,byClass.Get(),&candidates)) || !candidates ||
        FAILED(candidates->get_Length(&tiles))) return false;
    for (int n=0;n<tiles;n++) {
        ComPtr<IUIAutomationElement> tile;
        if (FAILED(candidates->GetElement(n,&tile)) || !tile) return false;
        BOOL match=n==index;
        if (original.tile && FAILED(automation->CompareElements(original.tile.Get(),tile.Get(),&match)))
            return false;
        if (match) { found=tile; break; }
    }
    return true;
}

bool DeleteTask::read(Buttons& view) {
    if (!findTile(view.tile) || !view.tile) return false;
    view.summary=property(view.tile.Get(),UIA_NamePropertyId);
    if (!permanent(view.summary)) return false;
    ComPtr<IUIAutomationCondition> all;
    ComPtr<IUIAutomationElementArray> nodes;
    if (FAILED(automation->CreateTrueCondition(&all)) ||
        FAILED(view.tile->FindAll(TreeScope_Descendants,all.Get(),&nodes)) || !nodes) return false;
    int count = 0;
    if (FAILED(nodes->get_Length(&count)) || count>160) return false;
    for (int i=0;i<count;++i) {
        ComPtr<IUIAutomationElement> node;
        if (FAILED(nodes->GetElement(i,&node)) || !node) return false;
        auto id=property(node.Get(),UIA_AutomationIdPropertyId);
        if (id==L"eltItemName") {
            if (view.name) return false;
            view.name=node;
            view.item=property(node.Get(),UIA_NamePropertyId);
        } else if (id==L"eltInterruptRetryBtn") {
            if (view.retry) return false;
            view.retry=node;
        } else if (id==L"eltInterruptCancelBtn") {
            if (view.cancel) return false;
            view.cancel=node;
        } else if (id==L"eltInterruptDoForAll") {
            ComPtr<IUIAutomationTogglePattern> toggle;
            ToggleState value;
            view.applyAll=FAILED(node->GetCurrentPatternAs(UIA_TogglePatternId,IID_PPV_ARGS(&toggle))) ||
                !toggle || FAILED(toggle->get_CurrentToggleState(&value)) || value!=ToggleState_Off;
        }
    }
    return view.tile && permanent(view.summary) && !view.item.empty() && view.cancel && view.retry;
}

bool DeleteTask::attach(HWND h,int ordinal) {
    wchar_t cls[64]{};
    GetClassNameW(h,cls,_countof(cls));
    if (wcscmp(cls,L"OperationStatusWindow")) return false;
    dialog=h;
    index=ordinal;
    thread=GetWindowThreadProcessId(h,&pid);
    return thread && SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&automation))) && read(original);
}

size_t DeleteTask::itemCount() const {
    auto s=original.summary;
    auto verb=s.find_last_of(L"除");
    const auto start=s.find_first_of(L"0123456789",
        begins(s,L"Deleting ") || begins(s,L"Permanently deleting ") ? 0 : verb+1);
    if (start==wstring::npos) return 0;
    auto digits=s.substr(start,s.find_first_not_of(L"0123456789,.",start)-start);
    digits.erase(std::remove_if(digits.begin(),digits.end(),[](wchar_t c){return !iswdigit(c);}),digits.end());
    return _wcstoui64(digits.c_str(),nullptr,10);
}

bool DeleteTask::accepts(const Target& target) const {
    const auto& candidate=target.path;
    // Validate the source folder whenever Explorer names one.
    const auto& s = original.summary;
    wstring parent=candidate.substr(0,candidate.find_last_of(L"\\/"));
    if (parent.size()==2 && parent.back()==L':') parent+=L'\\';
    wstring source;
    if (begins(s,L"正在从 ") || begins(s,L"正在從 ")) {
        auto end=s.rfind(L' ',s.find_last_of(L'除'));
        if (end!=wstring::npos && end>4) source=s.substr(4,end-4);
    } else {
        auto pos=s.find(L" from ");
        if (pos==wstring::npos) pos=s.find(L" From ");
        if (pos!=wstring::npos) {
            auto start=pos+6;
            auto end=s.find(L" - ",start);
            while (end!=wstring::npos) {
                if (sameName(parent,s.substr(start,end-start))) return true;
                end=s.find(L" - ",end+3);
            }
            source=s.substr(start);
        }
    }
    return !source.empty() && sameName(parent,source);
}

bool DeleteTask::matches(const wstring& path) const {
    return sameName(path,original.item);
}

bool DeleteTask::same(const Buttons& view) {
    if (view.item!=original.item || view.summary!=original.summary) return false;
    auto matches=[&](IUIAutomationElement* before,IUIAutomationElement* now) {
        BOOL equal=FALSE;
        return SUCCEEDED(automation->CompareElements(before,now,&equal)) && equal;
    };
    return matches(original.tile.Get(),view.tile.Get()) && matches(original.name.Get(),view.name.Get()) &&
        matches(original.cancel.Get(),view.cancel.Get()) && matches(original.retry.Get(),view.retry.Get());
}

bool DeleteTask::current() {
    Buttons view;
    return read(view) && same(view) && !view.applyAll;
}

bool DeleteTask::cancel() {
    if (detached) return true;
    Buttons view;
    if (!read(view) || !same(view)) return false;
    BOOL enabled=FALSE;
    ComPtr<IUIAutomationInvokePattern> pattern;
    if (FAILED(view.cancel->get_CurrentIsEnabled(&enabled)) || !enabled ||
        FAILED(view.cancel->GetCurrentPatternAs(UIA_InvokePatternId,IID_PPV_ARGS(&pattern))) || !pattern ||
        FAILED(pattern->Invoke())) return false;
    // Wait until the original operation has stopped before releasing any locks.
    for (int n=0;n<30;++n) {
        if (!IsWindowVisible(dialog)) { detached=true; break; }
        ComPtr<IUIAutomationElement> remaining;
        if (findTile(remaining) && !remaining) { detached=true; break; }
        Sleep(50);
    }
    return detached;
}

bool Target::capture(const wstring& candidate) {
    if (candidate.size()<=3 || !path.empty() || candidate!=fullPath(candidate) ||
        candidate.compare(0,4,L"\\\\.\\")==0 || candidate.compare(0,4,L"\\\\?\\")==0) return false;
    // Exclude device names, alternate streams, wildcard patterns and share roots.
    bool unc=candidate.compare(0,2,L"\\\\")==0;
    if (candidate.find_first_of(L"*?:",unc?0:2)!=wstring::npos ||
        (!unc && (!iswalpha(candidate[0]) || candidate[1]!=L':' || candidate[2]!=L'\\'))) return false;
    if (unc) {
        auto host=candidate.find(L'\\',2);
        if (host==wstring::npos || host==2) return false;
        auto share=candidate.find(L'\\',host+1);
        if (share==wstring::npos || share==host+1 || share+1>=candidate.size()) return false;
    }
    auto attr=GetFileAttributesW(candidate.c_str());
    if (attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT) ||
        !readId(candidate,identity)) return false;
    folder=(attr&FILE_ATTRIBUTE_DIRECTORY)!=0;
    path=candidate;
    return true;
}

bool Target::unchanged() const {
    FILE_ID_INFO now{};
    return !path.empty() && readId(path,now) && !memcmp(&identity,&now,sizeof(now));
}

bool Target::overlaps(const Target& other) const {
    const auto& a=path.size()<other.path.size()?path:other.path;
    const auto& b=path.size()<other.path.size()?other.path:path;
    return !_wcsnicmp(a.c_str(),b.c_str(),a.size()) &&
        (a.size()==b.size() || b[a.size()]==L'\\');
}

bool Target::erase() const {
    if (!unchanged()) return false;
    if (!folder) {
        // Request disposition on the very handle whose identity we verify.
        Handle h(CreateFileW(path.c_str(),DELETE|FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
        FILE_ID_INFO now{};
        FILE_DISPOSITION_INFO disposition{TRUE};
        if (!h || !GetFileInformationByHandleEx(h.h,FileIdInfo,&now,sizeof(now)) ||
            memcmp(&identity,&now,sizeof(now)) ||
            !SetFileInformationByHandle(h.h,FileDispositionInfo,&disposition,sizeof(disposition)))
            return false;
    } else {
        // Shell receives one checked root only. No wildcards, recycling or undo.
        ComPtr<IShellItem> item;
        ComPtr<IFileOperation> operation;
        BOOL aborted=TRUE;
        if (FAILED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item))) ||
            FAILED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&operation))) ||
            FAILED(operation->SetOperationFlags(FOF_NO_UI|FOFX_EARLYFAILURE|FOF_NO_CONNECTED_ELEMENTS)) ||
            FAILED(operation->DeleteItem(item.Get(),nullptr)) || !unchanged() ||
            FAILED(operation->PerformOperations()) ||
            FAILED(operation->GetAnyOperationsAborted(&aborted)) || aborted) return false;
    }
    if (GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES) return false;
    DWORD error=GetLastError();
    return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND;
}
