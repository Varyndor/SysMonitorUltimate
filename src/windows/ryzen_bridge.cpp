#include "ryzen_bridge.hpp"
#include "../core/history.hpp"
#include <windows.h>
#include <filesystem>
#include <sstream>
#include <string_view>

namespace sysmon {
namespace {
struct Handle {
    HANDLE value{};
    Handle()=default;
    explicit Handle(HANDLE h):value(h){}
    ~Handle(){Reset();}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    void Reset(HANDLE next=nullptr){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);value=next;}
    explicit operator bool()const{return value&&value!=INVALID_HANDLE_VALUE;}
};
std::wstring Widen(std::string_view text){
    if(text.empty())return {};
    UINT codePage=CP_UTF8;DWORD flags=MB_ERR_INVALID_CHARS;
    int count=MultiByteToWideChar(codePage,flags,text.data(),static_cast<int>(text.size()),nullptr,0);
    if(count<=0){codePage=CP_ACP;flags=0;count=MultiByteToWideChar(codePage,flags,text.data(),static_cast<int>(text.size()),nullptr,0);}
    if(count<=0)return {};
    std::wstring output(static_cast<size_t>(count),L'\0');
    MultiByteToWideChar(codePage,flags,text.data(),static_cast<int>(text.size()),output.data(),count);
    return output;
}
std::vector<Reading> Unavailable(std::wstring detail){
    return {{L"CPU · AMD Ryzen SDK",L"",{},std::move(detail),L"Sensörler"}};
}
bool CopyLocal(const std::filesystem::path& from,const std::filesystem::path& to){
    std::error_code ec;
    if(!std::filesystem::is_regular_file(from,ec)||ec)return false;
    const auto exists=std::filesystem::exists(to,ec);
    if(exists&&!ec){
        auto sourceTime=std::filesystem::last_write_time(from,ec);
        if(!ec&&sourceTime==std::filesystem::last_write_time(to,ec)&&!ec&&std::filesystem::file_size(from,ec)==std::filesystem::file_size(to,ec)&&!ec)return true;
    }
    ec.clear();std::filesystem::copy_file(from,to,std::filesystem::copy_options::overwrite_existing,ec);
    if(ec)return false;
    std::filesystem::last_write_time(to,std::filesystem::last_write_time(from,ec),ec);
    return true;
}
}
struct RyzenBridge::State {
    Handle child, input, output, exclusive;
    std::wstring issue;
    Clock::time_point retry{};
    void Close(){
        if(child){
            if(input){DWORD sent=0;WriteFile(input.value,"quit\n",5,&sent,nullptr);}
            input.Reset();
            if(WaitForSingleObject(child.value,750)==WAIT_TIMEOUT){TerminateProcess(child.value,1);WaitForSingleObject(child.value,1000);}
        }
        child.Reset();input.Reset();output.Reset();if(exclusive){ReleaseMutex(exclusive.value);exclusive.Reset();}
    }
    ~State(){Close();}
    bool Start(){
        exclusive.Reset(CreateMutexW(nullptr,FALSE,L"Local\\SysMonitorUltimate.RyzenTelemetry"));auto acquired=exclusive?WaitForSingleObject(exclusive.value,0):WAIT_FAILED;if(acquired!=WAIT_OBJECT_0&&acquired!=WAIT_ABANDONED){exclusive.Reset();issue=L"Başka bir SysMonitor Ryzen telemetri oturumu çalışıyor";return false;}
        wchar_t path[32768]{};
        DWORD count=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));
        if(!count||count>=std::size(path)){issue=L"Yardımcı dosya yolu okunamadı";return false;}
        std::filesystem::path executable(path);
        auto helper=executable.parent_path()/L"SysMonitorRyzenHelper.exe";
        wchar_t programFiles[MAX_PATH]{};
        if(!GetEnvironmentVariableW(L"ProgramFiles",programFiles,MAX_PATH)){issue=L"Program Files bulunamadı";return false;}
        auto sdk=std::filesystem::path(programFiles)/L"AMD/RyzenMasterSDK/bin";
        auto folder=DataPath()/L"RyzenBridge";
        std::error_code ec;std::filesystem::create_directories(folder,ec);
        if(ec||!CopyLocal(helper,folder/helper.filename())||
           !CopyLocal(sdk/L"Platform.dll",folder/L"Platform.dll")||
           !CopyLocal(sdk/L"Device.dll",folder/L"Device.dll")){
            issue=L"Yerel Ryzen SDK veya yardımcı uygulama bulunamadı";return false;
        }
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        HANDLE readOut{},writeOut{},readIn{},writeIn{};
        if(!CreatePipe(&readOut,&writeOut,&sa,0)){issue=L"SDK çıktı kanalı açılamadı";return false;}
        Handle parentOut(readOut),childOut(writeOut);
        if(!CreatePipe(&readIn,&writeIn,&sa,0)){issue=L"SDK girdi kanalı açılamadı";return false;}
        Handle childIn(readIn),parentIn(writeIn);
        if(!SetHandleInformation(parentOut.value,HANDLE_FLAG_INHERIT,0)||!SetHandleInformation(parentIn.value,HANDLE_FLAG_INHERIT,0)){issue=L"SDK kanal güvenliği hatası";return false;}
        STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=childIn.value;si.hStdOutput=childOut.value;si.hStdError=childOut.value;
        PROCESS_INFORMATION pi{};auto image=(folder/helper.filename()).wstring();auto command=L"\""+image+L"\"";
        if(!CreateProcessW(image.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,folder.c_str(),&si,&pi)){issue=L"SDK yardımcısı başlatılamadı: "+std::to_wstring(GetLastError());return false;}
        CloseHandle(pi.hThread);child.Reset(pi.hProcess);output.Reset(parentOut.value);parentOut.value=nullptr;input.Reset(parentIn.value);parentIn.value=nullptr;
        return true;
    }
};
RyzenBridge::RyzenBridge():state_(std::make_unique<State>()){}
RyzenBridge::~RyzenBridge()=default;
std::vector<Reading> RyzenBridge::Sample(std::stop_token stop){
    auto& s=*state_;
    if(!s.child){
        if(Clock::now()<s.retry)return Unavailable(s.issue);
        if(!s.Start()){s.Close();s.retry=Clock::now()+std::chrono::seconds(60);return Unavailable(s.issue);}
    }
    DWORD written=0;
    if(!WriteFile(s.input.value,"sample\n",7,&written,nullptr)||written!=7){s.issue=L"Ryzen SDK yardımcı bağlantısı kesildi";s.Close();s.retry=Clock::now()+std::chrono::seconds(60);return Unavailable(s.issue);}
    auto until=Clock::now()+std::chrono::milliseconds(1800);
    std::string bytes;
    while(!stop.stop_requested()&&Clock::now()<until&&bytes.size()<65536){
        DWORD available=0;
        if(!PeekNamedPipe(s.output.value,nullptr,0,nullptr,&available,nullptr))break;
        if(available){
            char block[4096];DWORD got=0;if(!ReadFile(s.output.value,block,std::min<DWORD>(available,sizeof(block)),&got,nullptr)||!got)break;
            bytes.append(block,got);if(bytes.find("END\n")!=std::string::npos||bytes.find("END\r\n")!=std::string::npos)break;
        }else{
            if(WaitForSingleObject(s.child.value,30)==WAIT_OBJECT_0)break;
        }
    }
    if(stop.stop_requested()){s.Close();return {};}
    if(bytes.find("END\n")==std::string::npos&&bytes.find("END\r\n")==std::string::npos){
        s.issue=L"Ryzen SDK yanıt zaman aşımı";s.Close();s.retry=Clock::now()+std::chrono::seconds(60);return Unavailable(s.issue);
    }
    const std::map<std::string,std::pair<std::wstring,std::wstring>> labels={
        {"Temperature",{L"CPU sıcaklığı",L"°C"}},{"AverageVoltage",{L"CPU ortalama çekirdek voltajı",L"V"}},{"PeakVoltage",{L"CPU zirve voltajı",L"V"}},{"SOCVoltage",{L"SoC voltajı",L"V"}},
        {"PeakMHz",{L"CPU zirve etkin frekans",L"MHz"}},{"PPT",{L"CPU PPT",L"W"}},{"PPTLimit",{L"CPU PPT limiti",L"W"}},{"TDC",{L"CPU TDC",L"A"}},{"TDCLimit",{L"CPU TDC limiti",L"A"}},
        {"EDC",{L"CPU EDC",L"A"}},{"EDCLimit",{L"CPU EDC limiti",L"A"}},{"CorePower",{L"CPU çekirdek gücü",L"W"}},{"SOCPower",{L"CPU SoC gücü",L"W"}},{"FabricMHz",{L"Infinity Fabric frekansı",L"MHz"}},{"MemoryMHz",{L"Bellek saat frekansı",L"MHz"}},{"TemperatureLimit",{L"CPU sıcaklık limiti",L"°C"}}
    };
    std::vector<Reading> result;std::istringstream lines(bytes);std::string line;
    while(std::getline(lines,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line=="END")break;
        auto tab=line.find('\t');if(tab==std::string::npos)continue;
        auto key=line.substr(0,tab),raw=line.substr(tab+1);
        if(key=="ERROR"){s.issue=L"Ryzen SDK: "+Widen(raw);continue;}
        Number v;try{size_t used=0;double n=std::stod(raw,&used);if(used==raw.size()&&std::isfinite(n)&&n>=0)v=n;}catch(...){}
        if(!v)continue;
        auto f=labels.find(key);
        if(f!=labels.end())result.push_back({f->second.first,f->second.second,v,L"AMD Ryzen Master SDK",L"Sensörler"});
        else if(key.starts_with("CoreEffectiveMHz"))result.push_back({L"CPU etkin çekirdek indeksi "+Widen(key.substr(16)),L"MHz",v,L"AMD Ryzen Master SDK",L"Sensörler"});
    }
    if(result.empty()){if(s.issue.empty())s.issue=L"Ryzen SDK geçerli metrik döndürmedi";s.Close();s.retry=Clock::now()+std::chrono::seconds(60);return Unavailable(s.issue);}
    s.issue.clear();return result;
}
}

