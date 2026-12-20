#include <winsock2.h>
#include <ws2tcpip.h>
#include "collector.hpp"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <psapi.h>
#include <tlhelp32.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <set>
#include <utility>
namespace sysmon {
namespace {
uint64_t FileTime(FILETIME value) {
    ULARGE_INTEGER n{}; n.LowPart=value.dwLowDateTime; n.HighPart=value.dwHighDateTime; return n.QuadPart;
}
struct Handle {
    HANDLE h{INVALID_HANDLE_VALUE};
    explicit Handle(HANDLE value):h(value){}
    ~Handle(){if(h && h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    explicit operator bool() const {return h && h!=INVALID_HANDLE_VALUE;}
};
bool StatusValid(DWORD status){return status==PDH_CSTATUS_VALID_DATA||status==PDH_CSTATUS_NEW_DATA;}
void Add(Snapshot& s,std::wstring label,std::wstring unit,Number v,std::wstring source,std::wstring entity){
    s.readings.push_back({std::move(label),std::move(unit),v,std::move(source),std::move(entity)});
}
Number Sum(const std::vector<std::pair<std::wstring,double>>& values){
    if(values.empty())return {};
    double total=0;
    for(auto& [name,v]:values)total+=v;
    return total;
}
std::wstring LuidKey(LUID luid) {
    wchar_t b[64]{};
    swprintf_s(b,L"luid_0x%08x_0x%08x",static_cast<unsigned>(luid.HighPart),static_cast<unsigned>(luid.LowPart));return b;
}
std::wstring AdapterKey(std::wstring_view instance){
    auto pos=instance.find(L"luid_");if(pos==instance.npos)return {};
    auto end=instance.find(L"_phys_",pos);
    if(end==instance.npos)end=instance.find(L"_",pos+5+10+1+10);
    auto key=std::wstring(instance.substr(pos,end==instance.npos?instance.size()-pos:end-pos));for(auto& ch:key)ch=static_cast<wchar_t>(towlower(ch));return key;
}
}
Pdh::Pdh(){if(PdhOpenQueryW(nullptr,0,&query_)!=ERROR_SUCCESS)query_=nullptr;}
Pdh::~Pdh(){if(query_)PdhCloseQuery(query_);}
void Pdh::Add(std::wstring alias,std::wstring path){
    if(!query_)return;
    PDH_HCOUNTER h{};
    if(PdhAddEnglishCounterW(query_,path.c_str(),0,&h)==ERROR_SUCCESS)counters_.emplace(std::move(alias),h);
}
void Pdh::Collect(){collected_=query_&&PdhCollectQueryData(query_)==ERROR_SUCCESS;}
Number Pdh::Value(const std::wstring& alias)const{
    auto i=counters_.find(alias);if(i==counters_.end()||!collected_)return {};
    PDH_FMT_COUNTERVALUE v{};
    if(PdhGetFormattedCounterValue(i->second,PDH_FMT_DOUBLE|PDH_FMT_NOCAP100,nullptr,&v)!=ERROR_SUCCESS||!StatusValid(v.CStatus)||!std::isfinite(v.doubleValue))return {};
    return v.doubleValue;
}
std::vector<std::pair<std::wstring,double>> Pdh::Array(const std::wstring& alias)const{
    std::vector<std::pair<std::wstring,double>> out;
    auto i=counters_.find(alias);if(i==counters_.end()||!collected_)return out;
    DWORD bytes=0,count=0;auto status=PdhGetFormattedCounterArrayW(i->second,PDH_FMT_DOUBLE|PDH_FMT_NOCAP100,&bytes,&count,nullptr);
    if(status!=PDH_MORE_DATA||bytes>32*1024*1024||!bytes)return out;
    for(int retry=0;retry<3;++retry){
        std::vector<std::byte> buffer(bytes);
        auto* items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
        DWORD size=bytes;
        status=PdhGetFormattedCounterArrayW(i->second,PDH_FMT_DOUBLE|PDH_FMT_NOCAP100,&size,&count,items);
        if(status==PDH_MORE_DATA && size>bytes && size<32*1024*1024){bytes=size;continue;}
        if(status!=ERROR_SUCCESS||count>buffer.size()/sizeof(*items))return out;
        for(DWORD n=0;n<count;++n){
            const auto& item=items[n];
            if(item.szName&&StatusValid(item.FmtValue.CStatus)&&std::isfinite(item.FmtValue.doubleValue))out.emplace_back(item.szName,item.FmtValue.doubleValue);
        }
        return out;
    }
    return out;
}
SystemCollector::SystemCollector(){
    pdh_.Add(L"busy",L"\\Processor Information(_Total)\\% Processor Time");
    pdh_.Add(L"core",L"\\Processor Information(*)\\% Processor Time");
    pdh_.Add(L"freq",L"\\Processor Information(*)\\Processor Frequency");
    pdh_.Add(L"utility",L"\\Processor Information(_Total)\\% Processor Utility");
    pdh_.Add(L"dpc",L"\\Processor Information(_Total)\\% DPC Time");
    pdh_.Add(L"interrupt",L"\\Processor Information(_Total)\\Interrupts/sec");
    pdh_.Add(L"context",L"\\System\\Context Switches/sec");
    pdh_.Add(L"pagefaults",L"\\Memory\\Page Faults/sec");
    pdh_.Add(L"pagesin",L"\\Memory\\Pages Input/sec");
    pdh_.Add(L"pagesout",L"\\Memory\\Pages Output/sec");
    pdh_.Add(L"standby1",L"\\Memory\\Standby Cache Core Bytes");
    pdh_.Add(L"standby2",L"\\Memory\\Standby Cache Normal Priority Bytes");
    pdh_.Add(L"standby3",L"\\Memory\\Standby Cache Reserve Bytes");
    pdh_.Add(L"modified",L"\\Memory\\Modified Page List Bytes");
    pdh_.Add(L"gpu",L"\\GPU Engine(*)\\Utilization Percentage");
    pdh_.Add(L"vram",L"\\GPU Adapter Memory(*)\\Dedicated Usage");
    pdh_.Add(L"shared",L"\\GPU Adapter Memory(*)\\Shared Usage");
    pdh_.Add(L"diskidle",L"\\PhysicalDisk(*)\\% Idle Time");
    pdh_.Add(L"diskread",L"\\PhysicalDisk(*)\\Disk Read Bytes/sec");
    pdh_.Add(L"diskwrite",L"\\PhysicalDisk(*)\\Disk Write Bytes/sec");
    pdh_.Add(L"readiops",L"\\PhysicalDisk(*)\\Disk Reads/sec");
    pdh_.Add(L"writeiops",L"\\PhysicalDisk(*)\\Disk Writes/sec");
    pdh_.Add(L"readlatency",L"\\PhysicalDisk(*)\\Avg. Disk sec/Read");
    pdh_.Add(L"writelatency",L"\\PhysicalDisk(*)\\Avg. Disk sec/Write");
    pdh_.Add(L"queue",L"\\PhysicalDisk(*)\\Current Disk Queue Length");
    pdh_.Collect();
}
void SystemCollector::Cpu(Snapshot& s,double seconds){
    FILETIME idle{},kernel{},user{};
    if(GetSystemTimes(&idle,&kernel,&user)){
        auto i=FileTime(idle),t=FileTime(kernel)+FileTime(user);
        if(baseline_ && seconds>0 && t>previousTotal_&&i>=previousIdle_ && i-previousIdle_<=t-previousTotal_)s.cpu=100.0*(static_cast<double>((t-previousTotal_)-(i-previousIdle_)))/static_cast<double>(t-previousTotal_);
        previousIdle_=i;previousTotal_=t;
    }
    if(GetActiveProcessorGroupCount()>1)s.cpu=pdh_.Value(L"busy");
    for(auto& [name,v]:pdh_.Array(L"core"))if(name.find(L"_Total")==name.npos)Add(s,L"İzlek "+name,L"%",std::clamp(v,0.0,100.0),L"PDH",L"CPU");
    for(auto& [name,v]:pdh_.Array(L"freq"))if(name.find(L"_Total")==name.npos)Add(s,L"Frekans "+name,L"MHz",v,L"PDH",L"CPU");
    Add(s,L"İşlemci kullanım etkinliği",L"%",pdh_.Value(L"utility"),L"PDH",L"CPU");
    Add(s,L"DPC zamanı",L"%",pdh_.Value(L"dpc"),L"PDH",L"CPU");
    Add(s,L"Kesmeler / sn",L"count",pdh_.Value(L"interrupt"),L"PDH",L"CPU");
    Add(s,L"Bağlam değişimleri / sn",L"count",pdh_.Value(L"context"),L"PDH",L"CPU");
}
void SystemCollector::Memory(Snapshot& s){
    MEMORYSTATUSEX m{};m.dwLength=sizeof(m);
    if(GlobalMemoryStatusEx(&m)){s.ramTotal=m.ullTotalPhys;s.ramAvailable=m.ullAvailPhys;if(m.ullTotalPhys)s.ram=100.0*(static_cast<double>(m.ullTotalPhys-m.ullAvailPhys)/static_cast<double>(m.ullTotalPhys));}
    PERFORMANCE_INFORMATION p{};p.cb=sizeof(p);
    if(GetPerformanceInfo(&p,sizeof(p))){
        s.commitTotal=static_cast<uint64_t>(p.CommitTotal)*p.PageSize;s.commitLimit=static_cast<uint64_t>(p.CommitLimit)*p.PageSize;
        s.cache=static_cast<uint64_t>(p.SystemCache)*p.PageSize;s.kernelPaged=static_cast<uint64_t>(p.KernelPaged)*p.PageSize;s.kernelNonpaged=static_cast<uint64_t>(p.KernelNonpaged)*p.PageSize;
        Add(s,L"İşlem sayısı",L"count",p.ProcessCount,L"PSAPI",L"RAM");Add(s,L"İzlek sayısı",L"count",p.ThreadCount,L"PSAPI",L"RAM");
        Add(s,L"Handle sayısı",L"count",p.HandleCount,L"PSAPI",L"RAM");
    }
    Add(s,L"Sayfa hatası / sn",L"/sn",pdh_.Value(L"pagefaults"),L"PDH",L"RAM");
    Add(s,L"Belleğe alınan sayfa / sn",L"/sn",pdh_.Value(L"pagesin"),L"PDH",L"RAM");
    Add(s,L"Diskten yazılan sayfa / sn",L"/sn",pdh_.Value(L"pagesout"),L"PDH",L"RAM");
    auto a=pdh_.Value(L"standby1"),b=pdh_.Value(L"standby2"),c=pdh_.Value(L"standby3");
    Add(s,L"Bekleme önbelleği",L"B",a&&b&&c?Number(*a+*b+*c):Number{},L"PDH",L"RAM");
    Add(s,L"Değiştirilmiş sayfalar",L"B",pdh_.Value(L"modified"),L"PDH",L"RAM");
}
void SystemCollector::Gpu(Snapshot& s){
    std::vector<GpuEngine> engines;
    for(auto& [name,v]:pdh_.Array(L"gpu"))if(auto e=ParseGpuEngine(name,v))engines.push_back(*e);
    auto loads=AggregateGpu(engines);auto proc=AggregateProcessGpu(engines);const auto vram=pdh_.Array(L"vram"),shared=pdh_.Array(L"shared");
    
    std::map<std::wstring,double> motor;std::map<std::wstring,std::wstring> label;
    for(auto& e:engines){motor[e.key]+=e.usage;label[e.key]=e.kind;}
    for(auto const& [k,v]:motor)Add(s,label[k]+L" · "+k,L"%",std::clamp(v,0.0,100.0),L"PDH",L"GPU");
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))){
        for(UINT n=0;;++n){
            Microsoft::WRL::ComPtr<IDXGIAdapter1> a;
            if(factory->EnumAdapters1(n,a.GetAddressOf())==DXGI_ERROR_NOT_FOUND)break;
            if(!a)break;DXGI_ADAPTER_DESC1 d{};
            if(FAILED(a->GetDesc1(&d))||(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))continue;
            auto key=LuidKey(d.AdapterLuid);
            auto found=loads.find(key);if(found!=loads.end()&&(!s.gpu||found->second>*s.gpu))s.gpu=found->second;
            Add(s,std::wstring(d.Description)+L" · Yük",L"%",found==loads.end()?Number{}:Number(found->second),L"PDH",L"GPU");
            Add(s,std::wstring(d.Description)+L" · VRAM kapasitesi",L"B",static_cast<double>(d.DedicatedVideoMemory),L"DXGI",L"GPU");
            for(const auto& [name,v]:vram)if(AdapterKey(name)==key)Add(s,std::wstring(d.Description)+L" · VRAM kullanımı",L"B",v,L"PDH",L"GPU");
            for(const auto& [name,v]:shared)if(AdapterKey(name)==key)Add(s,std::wstring(d.Description)+L" · Paylaşılan bellek",L"B",v,L"PDH",L"GPU");
        }
    }
    for(auto& p:s.processes){auto it=proc.find(p.pid);if(it!=proc.end())p.gpu=it->second;}
}
void SystemCollector::Disk(Snapshot& s){
    for(auto& [name,v]:pdh_.Array(L"diskidle"))if(name!=L"_Total"){
        const double active=std::clamp(100-v,0.0,100.0);
        Add(s,name+L" · Etkinlik",L"%",active,L"PDH",L"Disk");
        if(!s.disk||active>*s.disk)s.disk=active;
    }
    auto data=[&](const wchar_t* counter,const wchar_t* label,const wchar_t* unit,double factor,Number* total){
        auto arr=pdh_.Array(counter);
        for(auto& [name,v]:arr){
            if(name==L"_Total"){if(total)*total=v*factor;continue;}
            Add(s,name+L" · "+label,unit,v*factor,L"PDH",L"Disk");
        }
        if(total&& !*total){std::erase_if(arr,[](auto const& row){return row.first==L"_Total";});*total=Sum(arr);}
    };
    data(L"diskread",L"Okuma",L"B/s",1,&s.read);data(L"diskwrite",L"Yazma",L"B/s",1,&s.write);
    data(L"readiops",L"Okuma IOPS",L"count",1,nullptr);data(L"writeiops",L"Yazma IOPS",L"count",1,nullptr);
    data(L"readlatency",L"Okuma gecikmesi",L"ms",1000,nullptr);data(L"writelatency",L"Yazma gecikmesi",L"ms",1000,nullptr);
    data(L"queue",L"Kuyruk",L"count",1,nullptr);
}
void SystemCollector::Network(Snapshot& s,double seconds){
    PMIB_IF_TABLE2 table{};
    if(GetIfTable2(&table)!=NO_ERROR||!table)return;
    std::map<uint64_t,PreviousNetwork> next;
    double down=0,up=0,primaryTraffic=-1;bool valid=false,havePhysical=false;
    for(ULONG i=0;i<table->NumEntries;++i){auto& row=table->Table[i];if(row.OperStatus==IfOperStatusUp&&row.InterfaceAndOperStatusFlags.HardwareInterface&&row.Type!=IF_TYPE_SOFTWARE_LOOPBACK)havePhysical=true;}
    for(ULONG i=0;i<table->NumEntries;++i){
        const auto& r=table->Table[i];if(r.Type==IF_TYPE_SOFTWARE_LOOPBACK||r.OperStatus!=IfOperStatusUp)continue;
        auto id=r.InterfaceLuid.Value;next[id]={r.InOctets,r.OutOctets};
        Number rx,tx;auto it=net_.find(id);
        if(baseline_&&it!=net_.end()){rx=DeltaRate(r.InOctets,it->second.in,seconds);tx=DeltaRate(r.OutOctets,it->second.out,seconds);}
        if(rx&&tx&&(!havePhysical||r.InterfaceAndOperStatusFlags.HardwareInterface)){down+=*rx;up+=*tx;valid=true;}
        std::wstring alias=r.Alias;
        if(!havePhysical||r.InterfaceAndOperStatusFlags.HardwareInterface){double traffic=rx.value_or(0)+tx.value_or(0);if(traffic>primaryTraffic){primaryTraffic=traffic;s.primaryNetwork=alias;s.primaryNetworkMbps=static_cast<double>(r.ReceiveLinkSpeed)/1000000;}}
        Add(s,alias+L" · İndirme",L"B/s",rx,L"IP Helper",L"Ağ");
        Add(s,alias+L" · Yükleme",L"B/s",tx,L"IP Helper",L"Ağ");
        Add(s,alias+L" · Link RX",L"Mbps",static_cast<double>(r.ReceiveLinkSpeed)/1000000,L"IP Helper",L"Ağ");
        Add(s,alias+L" · Toplam gelen",L"B",static_cast<double>(r.InOctets),L"IP Helper",L"Ağ");
        Add(s,alias+L" · Toplam giden",L"B",static_cast<double>(r.OutOctets),L"IP Helper",L"Ağ");
        Add(s,alias+L" · Paket hataları",L"count",static_cast<double>(r.InErrors+r.OutErrors),L"IP Helper",L"Ağ");
    }
    FreeMibTable(table);net_=std::move(next);if(valid){s.download=down;s.upload=up;}
}
std::vector<Connection> ReadConnections();
void SystemCollector::Processes(Snapshot& s){
    const auto now=Clock::now();
    const auto elapsed=std::chrono::duration<double>(now-processBefore_).count();
    if(processBefore_!=Clock::time_point{}&&elapsed<1.5){s.processes=lastProcesses_;s.connections=lastConnections_;return;}
    std::vector<Process> rows;std::map<uint32_t,PreviousProcess> next;
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));if(!snapshot)return;
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);
    const unsigned count=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if(Process32FirstW(snapshot.h,&entry))do{
        if(entry.th32ProcessID==0)continue;
        Process row;row.pid=entry.th32ProcessID;row.parent=entry.th32ParentProcessID;row.name=entry.szExeFile;row.threads=entry.cntThreads;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,row.pid));
        if(process){
            FILETIME create{},exit{},kernel{},user{};
            const bool times=GetProcessTimes(process.h,&create,&exit,&kernel,&user)!=FALSE;
            if(times)row.created=FileTime(create);
            auto previous=proc_.find(row.pid);if(previous!=proc_.end()&&row.created&&previous->second.created==row.created&&!previous->second.path.empty())row.path=previous->second.path;else{wchar_t image[32768]{};DWORD chars=32768;if(QueryFullProcessImageNameW(process.h,0,image,&chars))row.path.assign(image,chars);}
            PROCESS_MEMORY_COUNTERS_EX p{};p.cb=sizeof(p);
            if(GetProcessMemoryInfo(process.h,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p),sizeof(p))){row.memory=p.WorkingSetSize;row.privateBytes=p.PrivateUsage;}
            DWORD handles{};if(GetProcessHandleCount(process.h,&handles))row.handles=handles;
            IO_COUNTERS io{};const bool hasIo=GetProcessIoCounters(process.h,&io)!=FALSE;
            if(times){
                const auto cpu=FileTime(kernel)+FileTime(user);
                auto it=proc_.find(row.pid);
                if(it!=proc_.end()&&it->second.created==row.created){
                    row.cpu=CpuPercent(cpu,it->second.cpu,elapsed,count);
                    if(hasIo&&it->second.hasIo){row.readRate=DeltaRate(io.ReadTransferCount,it->second.read,elapsed);row.writeRate=DeltaRate(io.WriteTransferCount,it->second.write,elapsed);}
                }
                next[row.pid]={row.created,cpu,io.ReadTransferCount,io.WriteTransferCount,hasIo,row.path};
            }
        }
        rows.push_back(std::move(row));
    }while(Process32NextW(snapshot.h,&entry));
    proc_=std::move(next);processBefore_=now;lastProcesses_=rows;s.processes=std::move(rows);
    lastConnections_=ReadConnections();s.connections=lastConnections_;
}
Snapshot SystemCollector::Collect(bool reset){
    auto now=Clock::now();Snapshot s;
    s.serial=++serial_;s.time=std::chrono::duration<double>(now.time_since_epoch()).count();s.uptime=GetTickCount64()/1000;
    if(reset){baseline_=false;proc_.clear();net_.clear();processBefore_={};lastProcesses_.clear();}
    double duration=std::chrono::duration<double>(now-before_).count();
    pdh_.Collect();Cpu(s,duration);Memory(s);Disk(s);Network(s,duration);Processes(s);Gpu(s);
    before_=now;baseline_=true;s.reportMs=std::chrono::duration<double,std::milli>(Clock::now()-now).count();return s;
}
}





