#include "frames.hpp"
#include "../core/history.hpp"
#include <windows.h>
#include <evntrace.h>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <algorithm>
#include <sstream>
#include <cctype>
#include <cstdint>
#include <memory>

namespace sysmon {
namespace {
std::vector<std::string> CsvRow(std::string_view line){
    std::vector<std::string> fields;std::string value;bool quoted=false;
    for(size_t i=0;i<line.size();++i){char ch=line[i];if(ch=='"'){if(quoted&&i+1<line.size()&&line[i+1]=='"'){value.push_back(ch);++i;}else quoted=!quoted;}else if(ch==','&&!quoted){fields.push_back(std::move(value));value.clear();}else if(ch!='\r')value.push_back(ch);}
    fields.push_back(std::move(value));return fields;
}
Number Num(const std::string& value){try{size_t used=0;double n=std::stod(value,&used);if(used==value.size()&&std::isfinite(n)&&n>=0)return n;}catch(...){}return {};}
std::wstring Widen(const std::string& s){if(s.empty())return {};int n=MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0);std::wstring out(n,L' ');if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),out.data(),n);return out;}
struct FrameGroup {std::vector<double> present,displayed;uint64_t dropped{},rows{};std::string name;};
Number Mean(const std::vector<double>& s){return s.empty()?Number{}:Number(std::accumulate(s.begin(),s.end(),0.0)/s.size());}
Number Fps(const std::vector<double>& s){auto mean=Mean(s);return mean&&*mean>0?Number(1000.0/ *mean):Number{};}
Number Peak99(std::vector<double> s){
    if(s.empty())return {};
    std::ranges::sort(s);
    const double position=0.99*static_cast<double>(s.size()-1);
    const auto low=static_cast<size_t>(position);
    const auto high=std::min(low+1,s.size()-1);
    const double fraction=position-static_cast<double>(low);
    return s[low]+(s[high]-s[low])*fraction;
}
Number Low1(std::vector<double> s){if(s.empty())return {};std::ranges::sort(s,std::greater<>());s.resize(std::max<size_t>(1,(s.size()+99)/100));return Fps(s);}
std::string LowerAscii(std::string text){for(char& c:text)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return text;}
}
std::vector<Group> SummarizeFrameCsv(const std::filesystem::path& file,uint32_t target){
    std::ifstream stream(file);std::string line;if(!std::getline(stream,line))return {};
    if(line.starts_with("\xEF\xBB\xBF"))line.erase(0,3);
    auto header=CsvRow(line);std::map<std::string,size_t> fields;for(size_t n=0;n<header.size();++n)fields[LowerAscii(header[n])]=n;
    if(!fields.contains("processid")||!fields.contains("swapchainaddress")||!fields.contains("msbetweenpresents"))return {};
    std::map<std::string,FrameGroup> chains;
    size_t totalRows=0;
    while(std::getline(stream,line)){
        if(++totalRows>5'000'000)break;
        auto row=CsvRow(line);auto get=[&](const char* name)->std::string{auto it=fields.find(LowerAscii(name));return it!=fields.end()&&it->second<row.size()?row[it->second]:std::string{};};
        auto pid=Num(get("ProcessID"));if(!pid||*pid>UINT32_MAX||*pid!=static_cast<double>(target))continue;
        auto& chain=chains[get("SwapChainAddress")];auto application=get("Application");if(!application.empty())chain.name=std::move(application);++chain.rows;
        auto present=Num(get("MsBetweenPresents")),display=Num(get("MsBetweenDisplayChange"));if(present&&*present>0)chain.present.push_back(*present);auto dropped=LowerAscii(get("Dropped"));if(dropped=="1"||dropped=="true")++chain.dropped;else if(display&&*display>0)chain.displayed.push_back(*display);
    }
    std::vector<Group> result;
    bool first=true;std::vector<std::pair<std::string,FrameGroup*>> ranked;for(auto& [key,group]:chains)ranked.emplace_back(key,&group);std::ranges::sort(ranked,[](auto& a,auto& b){return a.second->rows>b.second->rows;});
    for(auto& [key,chain]:ranked){
        Group group{(first?L"Ana swap chain · ":L"Swap chain · ")+(chain->name.empty()?L"PID "+std::to_wstring(target):Widen(chain->name)),{{L"PID",std::to_wstring(target)},{L"Adres",Widen(key)},{L"Kare sayısı",std::to_wstring(chain->rows)},{L"Uygulama FPS (ortalama)",FormatMetric(Fps(chain->present),L"FPS")},{L"Ekranda gösterim FPS (ortalama)",FormatMetric(Fps(chain->displayed),L"FPS")},{L"Ortalama present aralığı",FormatMetric(Mean(chain->present),L"ms")},{L"P99 present aralığı",FormatMetric(Peak99(chain->present),L"ms")},{L"En yavaş %1 ort. FPS",FormatMetric(Low1(chain->present),L"FPS")},{L"Düşen kare",std::to_wstring(chain->dropped)},{L"Kaynak",L"Intel PresentMon 2.6.1 · v1 sütunları"},{L"CSV",file.wstring()}}};
        result.push_back(std::move(group));first=false;
    }
    return result;
}
namespace {
void StopTrace(const std::wstring& name){
    std::vector<std::byte> b(sizeof(EVENT_TRACE_PROPERTIES)+(name.size()+1)*sizeof(wchar_t)+4096);
    auto* p=reinterpret_cast<EVENT_TRACE_PROPERTIES*>(b.data());p->Wnode.BufferSize=static_cast<ULONG>(b.size());p->LoggerNameOffset=sizeof(EVENT_TRACE_PROPERTIES);ControlTraceW(0,name.c_str(),p,EVENT_TRACE_CONTROL_STOP);
}
}
FrameCapture::~FrameCapture(){Stop();}
bool FrameCapture::Start(uint32_t pid,uint64_t created,int seconds){
    if(running_.exchange(true))return false;
    if(worker_.joinable())worker_.join();
    uint64_t runId{};
    {std::scoped_lock lock(mutex_);status_=L"Kare analizi başlatılıyor";result_.clear();runId=++runId_;}
    worker_=std::jthread([this,pid,created,seconds,runId](std::stop_token stop){Run(pid,created,std::clamp(seconds,5,60),runId,stop);});return true;
}
void FrameCapture::Cancel(){
    worker_.request_stop();
}
void FrameCapture::Stop(){Cancel();if(worker_.joinable())worker_.join();}
std::wstring FrameCapture::Status()const{std::scoped_lock lock(mutex_);return status_;}
std::vector<Group> FrameCapture::Summary()const{std::scoped_lock lock(mutex_);return result_;}
void FrameCapture::Run(uint32_t pid,uint64_t created,int seconds,uint64_t runId,std::stop_token stop){
    auto finish=[this,runId](std::wstring status,std::vector<Group> groups={}){std::scoped_lock lock(mutex_);if(runId_!=runId)return;status_=std::move(status);result_=std::move(groups);running_.store(false);};
    HANDLE target=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);FILETIME start{},exit{},kernel{},user{};
    if(!target||!GetProcessTimes(target,&start,&exit,&kernel,&user)){if(target)CloseHandle(target);finish(L"Seçili işlem erişilemiyor");return;}
    ULARGE_INTEGER raw{};raw.HighPart=start.dwHighDateTime;raw.LowPart=start.dwLowDateTime;if(created!=raw.QuadPart){CloseHandle(target);finish(L"İşlem kimliği değişti");return;}
    std::wstring exePath(32768,L'\0');
    const DWORD pathLength=GetModuleFileNameW(nullptr,exePath.data(),static_cast<DWORD>(exePath.size()));
    if(!pathLength||pathLength>=exePath.size()){CloseHandle(target);finish(L"Uygulama yolu okunamadı");return;}
    exePath.resize(pathLength);
    auto folder=std::filesystem::path(exePath).parent_path();auto exe=folder/L"PresentMon.exe";
    std::error_code existsEc;
    if(!std::filesystem::is_regular_file(exe,existsEc)||existsEc){CloseHandle(target);finish(L"PresentMon bileşeni bulunamadı");return;}
    auto output=DataPath()/L"frames";std::error_code ec;std::filesystem::create_directories(output,ec);
    auto label=L"SysMonitorFrames-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());auto file=output/(label+L".csv");
    auto command=L"\""+exe.wstring()+L"\" --v1_metrics --no_console_stats --process_id "+std::to_wstring(pid)+L" --timed "+std::to_wstring(seconds)+L" --terminate_after_timed --session_name "+label+L" --output_file \""+file.wstring()+L"\"";
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,folder.c_str(),&si,&pi)){CloseHandle(target);finish(L"PresentMon başlatılamadı");return;}
    CloseHandle(pi.hThread);{std::scoped_lock l(mutex_);status_=L"PresentMon gerçek kare kaydı · "+std::to_wstring(seconds)+L" saniye";}
    const auto until=Clock::now()+std::chrono::seconds(seconds+15);
    while(!stop.stop_requested()&&Clock::now()<until&&WaitForSingleObject(pi.hProcess,100)==WAIT_TIMEOUT){if(WaitForSingleObject(target,0)==WAIT_OBJECT_0)break;}
    bool aborted=WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT;
    if(aborted){StopTrace(label);if(WaitForSingleObject(pi.hProcess,2000)==WAIT_TIMEOUT){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,1000);}}
    DWORD code{};GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);CloseHandle(target);
    auto result=SummarizeFrameCsv(file,pid);
    std::error_code removeEc;std::filesystem::remove(file,removeEc);
    PruneOldFiles(output,4,64ull*1024*1024);
    if(!result.empty())finish(aborted?L"Kısmi kare analizi hazır":L"Kare analizi hazır",std::move(result));
    else finish(stop.stop_requested()?L"Kayıt iptal edildi":L"Seçilen süreçten kare kaydı alınamadı · çıkış "+std::to_wstring(code));
}
}
