#pragma once
#include "app.h"
#include <map>
#include <numeric>

// A row is one path. PID is a grouping key, never the identity of a file.
struct FileLine {
    wstring path, cells[5];
    vector<Owner> owners;
    bool conflict=false, checked=false, restricted=false;
    DWORD probeError=0;
    Ownership source=Ownership::Native;
    int current=-1;
    void describe(const wstring& value, const wstring& fallback=L"") {
        path=value;
        cells[0]=path.empty()?fallback:leaf(path);
        auto sep=path.find_last_of(L"\\/");
        cells[1]=sep==wstring::npos?L"—":path.substr(0,sep==2?3:sep);
        cells[2]=cells[3]=L"";
        for (auto& owner:owners) {
            if (!cells[2].empty()) { cells[2]+=L", "; cells[3]+=L", "; }
            cells[2]+=owner.image.empty()?tr(L"未知进程",L"Unknown"):leaf(owner.image);
            cells[3]+=std::to_wstring(owner.pid);
        }
        if (owners.empty()) cells[2]=cells[3]=L"—";
        if (owners.size()==1) current=0;
        restricted=(!owners.empty() && std::none_of(owners.begin(),owners.end(),[](const Owner& o){return o.allowed;})) ||
            (conflict && owners.empty()) || (probeError && !conflict) || source==Ownership::Unknown;
        cells[4]=conflict && owners.empty()?tr(L"冲突 · 未知",L"Unknown owner"):
            (probeError && !conflict) || source==Ownership::Unknown?tr(L"无法判断",L"Unknown"):
            conflict?tr(L"删除冲突",L"Conflict"):restricted?tr(L"受保护",L"Protected"):
            owners.empty()?tr(L"未见占用",L"No lock"):tr(L"正在使用",L"In use");
    }
    wstring details() const {
        wstring text=path;
        if (probeError) text+=tr(L"\r\n删除访问测试错误 ",L"\r\nDelete access check error ")+std::to_wstring(probeError);
        if (!owners.empty()) text+=tr(L"\r\n检测来源  ",L"\r\nDetection source  ")+
            wstring(source==Ownership::MappedImage?tr(L"加载模块",L"Loaded modules"):
                    source==Ownership::Mixed?L"Windows + Restart Manager":
                    source==Ownership::RestartManager?L"Restart Manager":L"Windows");
        for (const auto& o:owners) {
            text+=L"\r\nPID "+std::to_wstring(o.pid)+L"   "+o.image;
            if (!o.allowed) text+=tr(L"  (受保护)",L"  (protected)");
        }
        return text;
    }
};

inline vector<FileLine> byFile(const Result& result) {
    std::map<DWORD,const Owner*> names;
    for (const auto& o:result.owners) names[o.pid]=&o;
    vector<FileLine> lines;
    for (const auto& use:result.usage) {
        auto& line=lines.emplace_back();
        line.conflict=use.conflict;
        line.probeError=use.probeError;
        line.source=use.source;
        for (DWORD pid:use.pids) {
            auto& o=line.owners.emplace_back(*names.at(pid));
            // Recheck the selected path, even when this PID held other files.
            o.example=use.path;
            o.conflict=use.conflict;
            if (use.source==Ownership::MappedImage) o.allowed=false;
        }
        line.describe(use.path);
    }
    return lines;
}

// Sort by file name within a group. A file shared by multiple processes
// connects their groups, without making duplicate selectable rows.
template<class T,class GetLine>
void groupFiles(vector<T>& entries,GetLine get) {
    std::stable_sort(entries.begin(),entries.end(),[&](const T& a,const T& b){
        const auto& x=get(a); const auto& y=get(b);
        int cmp=_wcsicmp(x.cells[0].c_str(),y.cells[0].c_str());
        return cmp?cmp<0:x.path<y.path;
    });
    vector<size_t> parent(entries.size());
    std::iota(parent.begin(),parent.end(),size_t{0});
    auto root=[&](size_t i) {
        while (parent[i]!=i) { parent[i]=parent[parent[i]]; i=parent[i]; }
        return i;
    };
    std::map<DWORD,size_t> first;
    for (size_t i=0;i<entries.size();++i) {
        for (const auto& o:get(entries[i]).owners) {
            auto a=root(first.emplace(o.pid,i).first->second), b=root(i);
            parent[std::max(a,b)]=std::min(a,b);
        }
    }
    vector<size_t> order(entries.size());
    std::iota(order.begin(),order.end(),size_t{0});
    for (size_t i=0;i<entries.size();++i) parent[i]=root(i);
    std::stable_sort(order.begin(),order.end(),[&](size_t i,size_t j){return parent[i]<parent[j];});
    vector<T> sorted;
    sorted.reserve(entries.size());
    for (auto index:order) sorted.push_back(std::move(entries[index]));
    entries.swap(sorted);
}
