#include "trace.hpp"
#include "history.hpp"
#include <evntcons.h>
#include <tdh.h>
#include <algorithm>
#include <map>
#include <unordered_map>
namespace sysmon {
namespace {
std::vector<std::byte> Properties(const std::wstring& name,const std::wstring& path){
    std::vector<std::byte> buffer(sizeof(EVENT_TRACE_PROPERTIES)+(name.size()+1+path.size()+1)*sizeof(wchar_t));
    auto* props=reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buffer.data());
    props->Wnode.BufferSize=static_cast<ULONG>(buffer.size());
    props->Wnode.Flags=WNODE_FLAG_TRACED_GUID;
    props->Wnode.ClientContext=1;
    props->LoggerNameOffset=sizeof(EVENT_TRACE_PROPERTIES);
    props->LogFileNameOffset=sizeof(EVENT_TRACE_PROPERTIES)+static_cast<ULONG>((name.size()+1)*sizeof(wchar_t));
    memcpy(buffer.data()+props->LoggerNameOffset,name.c_str(),(name.size()+1)*sizeof(wchar_t));
    memcpy(buffer.data()+props->LogFileNameOffset,path.c_str(),(path.size()+1)*sizeof(wchar_t));
    props->LogFileMode=EVENT_TRACE_SYSTEM_LOGGER_MODE|EVENT_TRACE_FILE_MODE_CIRCULAR;
    props->MaximumFileSize=128;
    props->BufferSize=64;
    props->MinimumBuffers=16;
    props->MaximumBuffers=64;
    props->FlushTimer=1;
    props->EnableFlags=EVENT_TRACE_FLAG_THREAD|EVENT_TRACE_FLAG_DISK_IO|EVENT_TRACE_FLAG_NETWORK_TCPIP;
    return buffer;
}
struct Flow {uint64_t sent{},received{};};
struct Totals{
    uint64_t count{},failed{},packets{},diskOps{};
    std::vector<uint64_t> byPid;
    std::unordered_map<uint32_t,Flow> network,disks;
    std::stop_token stop;
    Totals():byPid(1u<<20){}
};
ULONG WINAPI ContinueTrace(EVENT_TRACE_LOGFILEW* log){
    const auto* totals=static_cast<const Totals*>(log->Context);
    return totals&&!totals->stop.stop_requested();
}
constexpr GUID tcpProvider{0x9a280ac0,0xc8e0,0x11d1,{0x84,0xe2,0x00,0xc0,0x4f,0xb9,0x98,0xa2}};
constexpr GUID udpProvider{0xbf3a50c5,0xa9c9,0x4988,{0xa0,0x05,0x2d,0xf0,0xb7,0xc8,0x0f,0x80}};
constexpr GUID diskProvider{0x3d6fa8d4,0xfe05,0x11d0,{0x9d,0xda,0x00,0xc0,0x4f,0xd7,0xba,0x7c}};
std::optional<uint32_t> UIntProperty(EVENT_RECORD* event,const wchar_t* name){
    PROPERTY_DATA_DESCRIPTOR descriptor{};
    descriptor.PropertyName=reinterpret_cast<ULONGLONG>(name);descriptor.ArrayIndex=ULONG_MAX;
    ULONG length=0;
    if(TdhGetPropertySize(event,0,nullptr,1,&descriptor,&length)!=ERROR_SUCCESS||length!=sizeof(uint32_t))return {};
    uint32_t value=0;
    if(TdhGetProperty(event,0,nullptr,1,&descriptor,length,reinterpret_cast<PBYTE>(&value))!=ERROR_SUCCESS)return {};
    return value;
}
void WINAPI CountEvent(EVENT_RECORD* event){
    auto* totals=static_cast<Totals*>(event->UserContext);
    if(!totals)return;
    ++totals->count;
    const auto pid=event->EventHeader.ProcessId;
    if(pid<totals->byPid.size())++totals->byPid[pid];
    const auto& provider=event->EventHeader.ProviderId;
    const auto opcode=event->EventHeader.EventDescriptor.Opcode;
    if((IsEqualGUID(provider,tcpProvider)||IsEqualGUID(provider,udpProvider))&&(opcode==10||opcode==11||opcode==26||opcode==27)){
        auto pidProp=UIntProperty(event,L"PID"),size=UIntProperty(event,L"size");
        if(!pidProp||!size){++totals->failed;return;}
        auto& flow=totals->network[*pidProp];if(opcode==10||opcode==26)flow.sent+=*size;else flow.received+=*size;++totals->packets;
    }else if(IsEqualGUID(provider,diskProvider)&&(opcode==10||opcode==11)){
        auto disk=UIntProperty(event,L"DiskNumber"),size=UIntProperty(event,L"TransferSize");
        if(!disk||!size){++totals->failed;return;}
        auto& io=totals->disks[*disk];if(opcode==10)io.received+=*size;else io.sent+=*size;++totals->diskOps;
    }
}
Group FlowSummary(const std::unordered_map<uint32_t,Flow>& flows,bool network){
    std::vector<std::pair<uint32_t,Flow>> rows(flows.begin(),flows.end());
    std::ranges::sort(rows,[](const auto& a,const auto& b){return a.second.sent+a.second.received>b.second.sent+b.second.received;});
    Group result{network?L"İşlem bazında TCP/UDP paket baytları":L"Fiziksel disk G/Ç baytları",{}};
    for(size_t i=0;i<std::min<size_t>(rows.size(),40);++i){auto& [id,flow]=rows[i];result.fields.emplace_back((network?L"PID ":L"Disk ")+std::to_wstring(id),FormatBytes(static_cast<double>(flow.received))+L" ↓ · "+FormatBytes(static_cast<double>(flow.sent))+L" ↑");}
    if(result.fields.empty())result.fields.emplace_back(L"Veri",L"Kayıtta çözümlenmiş olay yok");
    return result;
}
}
TraceSession::~TraceSession(){Shutdown();}
void TraceSession::Shutdown(){
    Stop();
    if(analyzer_.joinable()){analyzer_.request_stop();analyzer_.join();}
}
bool TraceSession::Start(){
    std::scoped_lock lock(mutex_);if(handle_)return true;
    if(analyzing_){status_=L"Önceki kayıt çözümlemesi devam ediyor";return false;}if(analyzer_.joinable())analyzer_.join();
    std::error_code error;auto folder=DataPath()/L"traces";std::filesystem::create_directories(folder,error);if(error){status_=L"Trace dizini oluşturulamadı";return false;}
    auto stamp=std::to_wstring(GetTickCount64());session_=L"SysMonitorUltimate-"+std::to_wstring(GetCurrentProcessId())+L"-"+stamp;file_=folder/(session_+L".etl");
    auto buffer=Properties(session_,file_.wstring());
    auto* props=reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buffer.data());
    const ULONG result=StartTraceW(&handle_,session_.c_str(),props);
    if(result!=ERROR_SUCCESS){handle_=0;status_=L"ETW başlatılamadı · Windows hata "+std::to_wstring(result)+(result==ERROR_ACCESS_DENIED?L" · sistem trace için yönetici yetkisi gerekebilir":L"");return false;}
    summary_.clear();status_=L"ETW kayıt sürüyor · 128 MiB döngüsel dosya";return true;
}
void TraceSession::Stop(){
    std::wstring session;std::filesystem::path file;TRACEHANDLE handle{};
    {
        std::scoped_lock lock(mutex_);
        if(analyzing_&&analyzer_.joinable())analyzer_.request_stop();
        if(!handle_)return;
        session=session_;file=file_;handle=handle_;
        handle_=0;analyzing_=true;
        status_=L"Kayıt durduruluyor";
    }
    if(analyzer_.joinable())analyzer_.join();
    analyzer_=std::jthread([this,session,file,handle](std::stop_token stop){
        auto buffer=Properties(session,file.wstring());
        auto* props=reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buffer.data());
        const ULONG result=ControlTraceW(handle,session.c_str(),props,EVENT_TRACE_CONTROL_STOP);
        Group initial{L"Trace kaydı",{{L"Dosya",file.wstring()},{L"Kaybolan olay",std::to_wstring(props->EventsLost)},{L"Kaybolan tampon",std::to_wstring(props->LogBuffersLost)},{L"Yazılan tampon",std::to_wstring(props->BuffersWritten)}}};
        if(result!=ERROR_SUCCESS){
            std::scoped_lock g(mutex_);
            analyzing_=false;
            status_=L"ETW durdurma hata "+std::to_wstring(result);
            return;
        }
        {std::scoped_lock g(mutex_);status_=L"Kayıt tamamlandı, analiz ediliyor";}
        Totals totals;totals.stop=stop;ULONG read=ERROR_INVALID_HANDLE;
        if(!stop.stop_requested()){
            EVENT_TRACE_LOGFILEW log{};auto filename=file.wstring();log.LogFileName=filename.data();log.ProcessTraceMode=PROCESS_TRACE_MODE_EVENT_RECORD;log.EventRecordCallback=CountEvent;log.BufferCallback=ContinueTrace;log.Context=&totals;
            TRACEHANDLE stream=OpenTraceW(&log);
            if(stream!=INVALID_PROCESSTRACE_HANDLE){read=ProcessTrace(&stream,1,nullptr,nullptr);CloseTrace(stream);}
        }
        std::vector<std::pair<uint32_t,uint64_t>> rows;
        for(size_t pid=0;pid<totals.byPid.size();++pid)if(totals.byPid[pid])rows.emplace_back(static_cast<uint32_t>(pid),totals.byPid[pid]);
        std::ranges::sort(rows,[](auto&a,auto&b){return a.second>b.second;});
        Group events{L"ETW başlığındaki PID bazında olay sayısı",{{L"Toplam",std::to_wstring(totals.count)}}};for(size_t i=0;i<std::min<size_t>(rows.size(),25);++i)events.fields.emplace_back(L"PID "+std::to_wstring(rows[i].first),std::to_wstring(rows[i].second));
        initial.fields.emplace_back(L"Çözümlenen ağ paketi",std::to_wstring(totals.packets));
        initial.fields.emplace_back(L"Çözümlenen disk G/Ç",std::to_wstring(totals.diskOps));
        initial.fields.emplace_back(L"Şema çözümleme hatası",std::to_wstring(totals.failed));
        auto network=FlowSummary(totals.network,true),disk=FlowSummary(totals.disks,false);
        {
            std::scoped_lock g(mutex_);
            analyzing_=false;
            summary_={std::move(initial),std::move(network),std::move(disk),std::move(events)};
            status_=read==ERROR_SUCCESS?L"ETL veri analizi hazır":L"ETL analiz sonucu "+std::to_wstring(read);
        }
        std::error_code removeEc;
        std::filesystem::remove(file,removeEc);
        PruneOldFiles(DataPath()/L"traces",4,512ull*1024*1024);
    });
}
bool TraceSession::Active()const{std::scoped_lock l(mutex_);return handle_!=0;}
std::wstring TraceSession::Status()const{std::scoped_lock l(mutex_);return status_;}
std::vector<Group> TraceSession::Summary()const{std::scoped_lock l(mutex_);return summary_;}
}
