#include "app.h"
#include <cstdio>

namespace {
std::string utf8(const wstring& text) {
    if (text.empty()) return {};
    int size=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
    std::string result(size,'\0');
    if (size) WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),result.data(),size,nullptr,nullptr);
    return result;
}

std::string json(const wstring& text) {
    std::string out="\"";
    for (unsigned char c:utf8(text)) {
        if (c=='"' || c=='\\') {out+='\\';out+=static_cast<char>(c);}
        else if (c<32) {
            constexpr char hex[]="0123456789abcdef";
            out+="\\u00";
            out+=hex[c/16];
            out+=hex[c%16];
        } else out+=static_cast<char>(c);
    }
    return out+'"';
}

const char* sourceName(Ownership source) {
    switch (source) {
    case Ownership::Native:return "native";
    case Ownership::RestartManager:return "restart_manager";
    case Ownership::Mixed:return "mixed";
    case Ownership::MappedImage:return "mapped_image";
    default:return "unknown";
    }
}

bool write(HANDLE output,const std::string& data) {
    size_t at=0;
    while (at<data.size()) {
        DWORD count=0;
        DWORD chunk=static_cast<DWORD>(std::min<size_t>(data.size()-at,65536));
        if (!WriteFile(output,data.data()+at,chunk,&count,nullptr) || !count) return false;
        at+=count;
    }
    return true;
}
}

int listPaths(const vector<wstring>& args) {
    HANDLE output=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!output || output==INVALID_HANDLE_VALUE) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        output=GetStdHandle(STD_OUTPUT_HANDLE);
    }
    if (!output || output==INVALID_HANDLE_VALUE) return 64;
    bool jsonOutput=false, fast=false, deep=false, diagnostic=false, positional=false;
    vector<wstring> paths;
    for (const auto& arg:args) {
        if (!positional && arg==L"--") positional=true;
        else if (!positional && arg==L"--json") jsonOutput=true;
        else if (!positional && arg==L"--conflicts-only") fast=true;
        else if (!positional && arg==L"--deep") deep=true;
        else if (!positional && arg==L"--diagnostics") diagnostic=true;
        else if (!positional && arg.rfind(L"--",0)==0) return 64;
        else paths.push_back(fullPath(arg));
    }
    if (paths.empty()) {
        write(output,"LockLens.exe --list [--json] [--conflicts-only] [--deep] [--diagnostics] [--] PATH [PATH...]\r\n");
        return 64;
    }
    int status=0;
    if (jsonOutput && !write(output,"{\"schema\":1,\"targets\":[")) return 64;
    bool first=true;
    for (const auto& path:paths) {
        Job job;
        job.path=path;
        job.conflictsOnly=fast;
        job.deep=deep;
        const auto start=GetTickCount64();
        ULONGLONG firstResult=0;
        bool sawResult=false;
        if (diagnostic) job.found=[&](const Usage&,const vector<Owner>&) {
            if (!sawResult) {firstResult=GetTickCount64()-start; sawResult=true;}
        };
        if (path.empty()) job.result.error=ERROR_INVALID_NAME;
        else scan(job);
        const auto elapsed=GetTickCount64()-start;
        const auto& result=job.result;
        if (result.conflicts && status<1) status=1;
        if (result.error || result.skipped || std::any_of(result.usage.begin(),result.usage.end(),[](const Usage& use){
            return use.source==Ownership::Unknown || (use.probeError && !use.conflict);
        })) status=2;

        std::string data=first?"":",";
        first=false;
        if (jsonOutput) {
            data+="{\"error\":"+std::to_string(result.error)+",\"skipped\":"+std::to_string(result.skipped)+
                ",\"checked\":"+std::to_string(job.count.load())+",\"conflicts\":"+std::to_string(result.conflicts);
            if (diagnostic) {
                data+=",\"elapsed_ms\":"+std::to_string(elapsed)+
                    ",\"first_result_ms\":"+(sawResult?std::to_string(firstResult):"null")+
                    ",\"native_queries\":"+std::to_string(result.nativeQueries)+
                    ",\"restart_manager_queries\":"+std::to_string(result.restartQueries);
            } else {
                data+=",\"target\":"+json(path)+",\"files\":[";
                bool firstFile=true;
                for (const auto& use:result.usage) {
                    if (!firstFile) data+=',';
                    firstFile=false;
                    data+="{\"path\":"+json(use.path)+",\"conflict\":"+(use.conflict?"true":"false")+
                        ",\"probe_error\":"+std::to_string(use.probeError)+",\"source\":\""+sourceName(use.source)+"\",\"owners\":[";
                    bool firstPid=true;
                    for (DWORD pid:use.pids) {
                        if (!firstPid) data+=',';
                        firstPid=false;
                        auto owner=std::find_if(result.owners.begin(),result.owners.end(),[&](const Owner& item){return item.pid==pid;});
                        data+="{\"pid\":"+std::to_string(pid)+",\"image\":"+json(owner==result.owners.end()?L"":owner->image)+"}";
                    }
                    data+="]}";
                }
                data+=']';
            }
            data+='}';
        } else {
            data=diagnostic?"":utf8(path)+"\r\n";
            data+="checked="+std::to_string(job.count.load())+" conflicts="+std::to_string(result.conflicts)+
                " skipped="+std::to_string(result.skipped)+" error="+std::to_string(result.error)+"\r\n";
            if (diagnostic) {
                data+="elapsed_ms="+std::to_string(elapsed)+" native_queries="+std::to_string(result.nativeQueries)+
                    " restart_manager_queries="+std::to_string(result.restartQueries)+"\r\n";
            } else for (const auto& use:result.usage) {
                data+=utf8(use.path)+"  "+(use.conflict?"CONFLICT":use.probeError?"UNKNOWN":"IN USE")+
                    "  ["+sourceName(use.source)+"]";
                for (auto pid:use.pids) data+="  PID "+std::to_string(pid);
                data+="\r\n";
            }
        }
        if (!write(output,data)) return 64;
    }
    if (jsonOutput && !write(output,"]}\r\n")) return 64;
    return status;
}
