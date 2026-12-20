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
#include <wlanapi.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <set>
#include <unordered_map>
#include <utility>
#include <cstring>
#include <string>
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
bool StatusValid(DWORD status){return status==PDH_CSTATUS_VALID_DATA;}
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
std::wstring WidenSsid(const unsigned char* data,size_t length){
    if(!data||!length)return {};
    UINT cp=CP_UTF8;int count=MultiByteToWideChar(cp,0,reinterpret_cast<const char*>(data),static_cast<int>(length),nullptr,0);
    if(count<=0){cp=CP_ACP;count=MultiByteToWideChar(cp,0,reinterpret_cast<const char*>(data),static_cast<int>(length),nullptr,0);}
    if(count<=0)return {};
    std::wstring output(static_cast<size_t>(count),L'\0');
    MultiByteToWideChar(cp,0,reinterpret_cast<const char*>(data),static_cast<int>(length),output.data(),count);
    return output;
}
void AddWifiReadings(Snapshot& s){
    DWORD negotiated=0;HANDLE client=nullptr;
    if(WlanOpenHandle(2,nullptr,&negotiated,&client)!=ERROR_SUCCESS)return;
    PWLAN_INTERFACE_INFO_LIST interfaces=nullptr;
    if(WlanEnumInterfaces(client,nullptr,&interfaces)==ERROR_SUCCESS&&interfaces){
        for(DWORD i=0;i<interfaces->dwNumberOfItems;++i){
            const auto& iface=interfaces->InterfaceInfo[i];
            if(iface.isState!=wlan_interface_state_connected)continue;
            DWORD size=0;void* raw=nullptr;WLAN_OPCODE_VALUE_TYPE type{};
            if(WlanQueryInterface(client,&iface.InterfaceGuid,wlan_intf_opcode_current_connection,nullptr,&size,&raw,&type)==ERROR_SUCCESS&&raw){
                if(size>=sizeof(WLAN_CONNECTION_ATTRIBUTES)){
                    const auto* connection=static_cast<const WLAN_CONNECTION_ATTRIBUTES*>(raw);
                    const auto& a=connection->wlanAssociationAttributes;
                    auto ssid=WidenSsid(a.dot11Ssid.ucSSID,std::min<DWORD>(a.dot11Ssid.uSSIDLength,32));
                    if(ssid.empty())ssid=iface.strInterfaceDescription;
                    const std::wstring prefix=L"Wi-Fi · "+ssid;
                    Add(s,prefix+L" · Sinyal",L"%",static_cast<double>(a.wlanSignalQuality),L"WLAN API",L"Ağ");
                    Add(s,prefix+L" · Alma bağlantı hızı",L"Mbps",static_cast<double>(a.ulRxRate)/1000.0,L"WLAN API",L"Ağ");
                    Add(s,prefix+L" · Gönderme bağlantı hızı",L"Mbps",static_cast<double>(a.ulTxRate)/1000.0,L"WLAN API",L"Ağ");
                    DWORD channelSize=0;void* channelRaw=nullptr;WLAN_OPCODE_VALUE_TYPE channelType{};
                    if(WlanQueryInterface(client,&iface.InterfaceGuid,wlan_intf_opcode_channel_number,nullptr,&channelSize,&channelRaw,&channelType)==ERROR_SUCCESS&&channelRaw){
                        if(channelSize>=sizeof(ULONG)){
                            const auto channel=*static_cast<const ULONG*>(channelRaw);
                            Add(s,prefix+L" · Kanal",L"count",static_cast<double>(channel),L"WLAN API",L"Ağ");
                        }
                        WlanFreeMemory(channelRaw);
                    }
                }
                WlanFreeMemory(raw);
            }
        }
        WlanFreeMemory(interfaces);
    }
    WlanCloseHandle(client,nullptr);
}
void AddBatteryReadings(Snapshot& s){
    SYSTEM_POWER_STATUS power{};
    if(!GetSystemPowerStatus(&power))return;
    if(power.BatteryFlag==255||(power.BatteryFlag&128))return;
    if(power.BatteryLifePercent!=255)Add(s,L"Pil · Şarj",L"%",static_cast<double>(power.BatteryLifePercent),L"Win32 · Güç durumu",L"Sensörler");
    if(power.BatteryLifeTime!=0xFFFFFFFF)Add(s,L"Pil · Kalan süre",L"dk",static_cast<double>(power.BatteryLifeTime)/60.0,L"Win32 · Güç durumu",L"Sensörler");
}
}
Pdh::Pdh(){if(PdhOpenQueryW(nullptr,0,&query_)!=ERROR_SUCCESS)query_=nullptr;}
Pdh::~Pdh(){if(query_)PdhCloseQuery(query_);}
void Pdh::Add(std::wstring alias,std::wstring path){
    if(!query_){issues_.push_back({std::move(alias),std::move(path),ERROR_INVALID_HANDLE});return;}
    PDH_HCOUNTER h{};
    const DWORD hr=static_cast<DWORD>(PdhAddEnglishCounterW(query_,path.c_str(),0,&h));
    if(hr==ERROR_SUCCESS)counters_.emplace(std::move(alias),h);
    else issues_.push_back({std::move(alias),std::move(path),hr});
}
void Pdh::AddOptional(std::wstring alias,std::wstring path){
    if(!query_)return;
    PDH_HCOUNTER h{};
    if(PdhAddEnglishCounterW(query_,path.c_str(),0,&h)==ERROR_SUCCESS)counters_.emplace(std::move(alias),h);
}
void Pdh::Collect(){
    if(!query_){collected_=false;lastCollectError_=ERROR_INVALID_HANDLE;return;}
    lastCollectError_=static_cast<DWORD>(PdhCollectQueryData(query_));
    collected_=(lastCollectError_==ERROR_SUCCESS);
}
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
    pdh_.AddOptional(L"pagefile",L"\\Paging File(_Total)\\% Usage");
    pdh_.AddOptional(L"thermal",L"\\Thermal Zone Information(*)\\Temperature");
    pdh_.AddOptional(L"c1",L"\\Processor Information(_Total)\\% C1 Time");
    pdh_.AddOptional(L"c2",L"\\Processor Information(_Total)\\% C2 Time");
    pdh_.AddOptional(L"c3",L"\\Processor Information(_Total)\\% C3 Time");
    pdh_.AddOptional(L"queueLength",L"\\System\\Processor Queue Length");
    pdh_.AddOptional(L"tcpRetrans",L"\\TCPv4\\Segments Retransmitted/sec");
    pdh_.AddOptional(L"tcpSegments",L"\\TCPv4\\Segments/sec");
    pdh_.AddOptional(L"tcpConnections",L"\\TCPv4\\Connections Established");
}
void SystemCollector::Cpu(Snapshot& s,double seconds){
    FILETIME idle{},kernel{},user{};
    if(GetSystemTimes(&idle,&kernel,&user)){
        auto i=FileTime(idle),t=FileTime(kernel)+FileTime(user);
        if(baseline_ && seconds>0 && t>previousTotal_&&i>=previousIdle_ && i-previousIdle_<=t-previousTotal_)s.cpu=100.0*(static_cast<double>((t-previousTotal_)-(i-previousIdle_)))/static_cast<double>(t-previousTotal_);
        previousIdle_=i;previousTotal_=t;
    }
    if(GetActiveProcessorGroupCount()>1){
        if(auto busy=pdh_.Value(L"busy");busy&&*busy>=0.0&&*busy<=100.0)s.cpu=busy;
    }
    for(auto& [name,v]:pdh_.Array(L"core"))if(name.find(L"_Total")==name.npos)Add(s,L"Mantıksal işlemci "+name,L"%",std::clamp(v,0.0,100.0),L"PDH",L"CPU");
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
        Add(s,L"İşlem sayısı",L"count",p.ProcessCount,L"PSAPI",L"RAM");Add(s,L"İş parçacığı sayısı",L"count",p.ThreadCount,L"PSAPI",L"RAM");
        Add(s,L"Handle sayısı",L"count",p.HandleCount,L"PSAPI",L"RAM");
    }
    Add(s,L"Sayfa hatası / sn",L"/sn",pdh_.Value(L"pagefaults"),L"PDH",L"RAM");
    Add(s,L"Belleğe alınan sayfa / sn",L"/sn",pdh_.Value(L"pagesin"),L"PDH",L"RAM");
    Add(s,L"Diskten yazılan sayfa / sn",L"/sn",pdh_.Value(L"pagesout"),L"PDH",L"RAM");
    auto a=pdh_.Value(L"standby1"),b=pdh_.Value(L"standby2"),c=pdh_.Value(L"standby3");
    Add(s,L"Bekleme önbelleği",L"B",a&&b&&c?Number(*a+*b+*c):Number{},L"PDH",L"RAM");
    Add(s,L"Değiştirilmiş sayfalar",L"B",pdh_.Value(L"modified"),L"PDH",L"RAM");
}
void SystemCollector::RefreshAdapters(){
    adapters_.clear();
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return;
    for(UINT n=0;;++n){
        Microsoft::WRL::ComPtr<IDXGIAdapter1> a;
        if(factory->EnumAdapters1(n,a.GetAddressOf())==DXGI_ERROR_NOT_FOUND)break;
        if(!a)break;
        DXGI_ADAPTER_DESC1 d{};
        if(FAILED(a->GetDesc1(&d))||(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))continue;
        adapters_.push_back({std::wstring(d.Description),LuidKey(d.AdapterLuid),d.DedicatedVideoMemory});
    }
    adaptersAt_=Clock::now();
}
void SystemCollector::Gpu(Snapshot& s){
    std::vector<GpuEngine> engines;
    for(auto& [name,v]:pdh_.Array(L"gpu"))if(auto e=ParseGpuEngine(name,v))engines.push_back(*e);
    auto loads=AggregateGpu(engines);processGpu_=AggregateProcessGpu(engines);
    if(adapters_.empty()||Clock::now()-adaptersAt_>std::chrono::seconds(30))RefreshAdapters();
    std::map<std::wstring,std::wstring> adapterName;
    for(const auto& adapter:adapters_)adapterName[adapter.key]=adapter.name;
    std::map<std::wstring,double> motor;std::map<std::wstring,std::wstring> label;
    for(auto& e:engines){motor[e.key]+=e.usage;label[e.key]=e.kind;}
    std::map<std::pair<std::wstring,std::wstring>,double> engineTypes;
    for(auto const& [k,v]:motor){
        auto bar=k.find(L'|');auto adapterKey=k.substr(0,bar==k.npos?k.size():bar);
        auto& load=engineTypes[{adapterKey,label[k]}];load=std::max(load,std::clamp(v,0.0,100.0));
    }
    for(const auto& [key,load]:engineTypes){
        const auto& [adapterKey,kind]=key;
        auto friendly=adapterName.find(adapterKey);
        auto name=friendly!=adapterName.end()?friendly->second:adapterKey;
        Add(s,name+L" · "+kind,L"%",load,L"PDH",L"GPU");
    }
    std::unordered_map<std::wstring,double> vramByKey,sharedByKey;
    for(const auto& [name,v]:pdh_.Array(L"vram"))vramByKey[AdapterKey(name)]=v;
    for(const auto& [name,v]:pdh_.Array(L"shared"))sharedByKey[AdapterKey(name)]=v;
    for(const auto& adapter:adapters_){
        auto found=loads.find(adapter.key);
        if(found!=loads.end()&&(!s.gpu||found->second>*s.gpu))s.gpu=found->second;
        Add(s,adapter.name+L" · Yük",L"%",found==loads.end()?Number{}:Number(found->second),L"PDH",L"GPU");
        Add(s,adapter.name+L" · VRAM kapasitesi",L"B",static_cast<double>(adapter.vram),L"DXGI",L"GPU");
        if(auto it=vramByKey.find(adapter.key);it!=vramByKey.end())Add(s,adapter.name+L" · VRAM kullanımı",L"B",it->second,L"PDH",L"GPU");
        if(auto it=sharedByKey.find(adapter.key);it!=sharedByKey.end())Add(s,adapter.name+L" · Paylaşılan bellek",L"B",it->second,L"PDH",L"GPU");
    }
}
void SystemCollector::Disk(Snapshot& s){
    for(auto& [name,v]:pdh_.Array(L"diskidle"))if(name!=L"_Total"){
        const double active=std::clamp(100-v,0.0,100.0);
        Add(s,name+L" · Etkinlik",L"%",active,L"PDH",L"Disk");
        if(!s.disk||active>*s.disk)s.disk=active;
    }
    auto data=[&](const wchar_t* counter,const wchar_t* label,const wchar_t* unit,double factor,Number* total){
        auto arr=pdh_.Array(counter);
        bool sawTotal=false;
        for(auto& [name,v]:arr){
            if(name==L"_Total"){sawTotal=true;if(total)*total=v*factor;continue;}
            Add(s,name+L" · "+label,unit,v*factor,L"PDH",L"Disk");
        }
        if(total&&!sawTotal){
            std::erase_if(arr,[](auto const& row){return row.first==L"_Total";});
            *total=Sum(arr);
        }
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
        if(havePhysical&&!r.InterfaceAndOperStatusFlags.HardwareInterface)continue;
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
void SystemCollector::SampleProcessNetwork(double seconds){
    processNet_.clear();
    std::map<std::string,TcpFlowState> next;
    std::map<uint32_t,std::pair<uint64_t,uint64_t>> deltas;
    DWORD size=0;
    if(GetExtendedTcpTable(nullptr,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_ALL,0)==ERROR_INSUFFICIENT_BUFFER&&size>=sizeof(MIB_TCPTABLE_OWNER_PID)&&size<8u*1024*1024){
        std::vector<std::byte> buffer(size);
        auto* table=reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(buffer.data());
        if(GetExtendedTcpTable(table,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_ALL,0)==NO_ERROR&&
           table->dwNumEntries<=(buffer.size()-FIELD_OFFSET(MIB_TCPTABLE_OWNER_PID,table))/sizeof(table->table[0])){
            for(DWORD i=0;i<table->dwNumEntries;++i){
                const auto& r=table->table[i];
                if(r.dwState==MIB_TCP_STATE_LISTEN||r.dwState==MIB_TCP_STATE_DELETE_TCB)continue;
                std::string key(17,'\0');
                key[0]='4';
                std::memcpy(key.data()+1,&r.dwLocalAddr,4);
                std::memcpy(key.data()+5,&r.dwLocalPort,4);
                std::memcpy(key.data()+9,&r.dwRemoteAddr,4);
                std::memcpy(key.data()+13,&r.dwRemotePort,4);
                MIB_TCPROW row{};
                row.dwState=r.dwState;row.dwLocalAddr=r.dwLocalAddr;row.dwLocalPort=r.dwLocalPort;row.dwRemoteAddr=r.dwRemoteAddr;row.dwRemotePort=r.dwRemotePort;
                auto previous=tcpFlows_.find(key);
                if(previous==tcpFlows_.end()){
                    TCP_ESTATS_DATA_RW_v0 rw{};rw.EnableCollection=TRUE;
                    SetPerTcpConnectionEStats(&row,TcpConnectionEstatsData,reinterpret_cast<PUCHAR>(&rw),0,sizeof(rw),0);
                }
                TCP_ESTATS_DATA_ROD_v0 rod{};
                if(GetPerTcpConnectionEStats(&row,TcpConnectionEstatsData,nullptr,0,0,nullptr,0,0,reinterpret_cast<PUCHAR>(&rod),0,sizeof(rod))!=NO_ERROR)continue;
                TcpFlowState current{rod.DataBytesIn,rod.DataBytesOut};
                if(previous!=tcpFlows_.end()&&seconds>0){
                    if(current.in>=previous->second.in)deltas[r.dwOwningPid].first+=current.in-previous->second.in;
                    if(current.out>=previous->second.out)deltas[r.dwOwningPid].second+=current.out-previous->second.out;
                }
                next[key]=current;
            }
        }
    }
    DWORD size6=0;
    if(GetExtendedTcpTable(nullptr,&size6,FALSE,AF_INET6,TCP_TABLE_OWNER_PID_ALL,0)==ERROR_INSUFFICIENT_BUFFER&&size6>=sizeof(MIB_TCP6TABLE_OWNER_PID)&&size6<8u*1024*1024){
        std::vector<std::byte> buffer(size6);
        auto* table=reinterpret_cast<MIB_TCP6TABLE_OWNER_PID*>(buffer.data());
        if(GetExtendedTcpTable(table,&size6,FALSE,AF_INET6,TCP_TABLE_OWNER_PID_ALL,0)==NO_ERROR&&
           table->dwNumEntries<=(buffer.size()-FIELD_OFFSET(MIB_TCP6TABLE_OWNER_PID,table))/sizeof(table->table[0])){
            for(DWORD i=0;i<table->dwNumEntries;++i){
                const auto& r=table->table[i];
                if(r.dwState==MIB_TCP_STATE_LISTEN||r.dwState==MIB_TCP_STATE_DELETE_TCB)continue;
                std::string key(49,'\0');
                key[0]='6';
                size_t pos=1;
                std::memcpy(key.data()+pos,r.ucLocalAddr,16);pos+=16;
                std::memcpy(key.data()+pos,&r.dwLocalScopeId,4);pos+=4;
                std::memcpy(key.data()+pos,&r.dwLocalPort,4);pos+=4;
                std::memcpy(key.data()+pos,r.ucRemoteAddr,16);pos+=16;
                std::memcpy(key.data()+pos,&r.dwRemoteScopeId,4);pos+=4;
                std::memcpy(key.data()+pos,&r.dwRemotePort,4);
                MIB_TCP6ROW row{};
                row.State=static_cast<MIB_TCP_STATE>(r.dwState);
                std::memcpy(&row.LocalAddr,r.ucLocalAddr,16);row.dwLocalScopeId=r.dwLocalScopeId;row.dwLocalPort=r.dwLocalPort;
                std::memcpy(&row.RemoteAddr,r.ucRemoteAddr,16);row.dwRemoteScopeId=r.dwRemoteScopeId;row.dwRemotePort=r.dwRemotePort;
                auto previous=tcpFlows_.find(key);
                if(previous==tcpFlows_.end()){
                    TCP_ESTATS_DATA_RW_v0 rw{};rw.EnableCollection=TRUE;
                    SetPerTcp6ConnectionEStats(&row,TcpConnectionEstatsData,reinterpret_cast<PUCHAR>(&rw),0,sizeof(rw),0);
                }
                TCP_ESTATS_DATA_ROD_v0 rod{};
                if(GetPerTcp6ConnectionEStats(&row,TcpConnectionEstatsData,nullptr,0,0,nullptr,0,0,reinterpret_cast<PUCHAR>(&rod),0,sizeof(rod))!=NO_ERROR)continue;
                TcpFlowState current{rod.DataBytesIn,rod.DataBytesOut};
                if(previous!=tcpFlows_.end()&&seconds>0){
                    if(current.in>=previous->second.in)deltas[r.dwOwningPid].first+=current.in-previous->second.in;
                    if(current.out>=previous->second.out)deltas[r.dwOwningPid].second+=current.out-previous->second.out;
                }
                next[key]=current;
            }
        }
    }
    tcpFlows_=std::move(next);
    if(seconds>0){
        for(const auto& [pid,pair]:deltas)
            processNet_[pid]={Number(static_cast<double>(pair.first)/seconds),Number(static_cast<double>(pair.second)/seconds)};
    }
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
    auto image=std::make_unique_for_overwrite<wchar_t[]>(32768);
    if(Process32FirstW(snapshot.h,&entry))do{
        if(entry.th32ProcessID==0)continue;
        Process row;row.pid=entry.th32ProcessID;row.parent=entry.th32ParentProcessID;row.name=entry.szExeFile;row.threads=entry.cntThreads;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,row.pid));
        if(process){
            FILETIME create{},exit{},kernel{},user{};
            const bool times=GetProcessTimes(process.h,&create,&exit,&kernel,&user)!=FALSE;
            if(times)row.created=FileTime(create);
            auto previous=proc_.find(row.pid);if(previous!=proc_.end()&&row.created&&previous->second.created==row.created&&!previous->second.path.empty())row.path=previous->second.path;else{DWORD chars=32768;if(QueryFullProcessImageNameW(process.h,0,image.get(),&chars))row.path.assign(image.get(),chars);}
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
    proc_=std::move(next);processBefore_=now;
    for(auto& row:rows){
        auto git=processGpu_.find(row.pid);if(git!=processGpu_.end())row.gpu=git->second;
        auto nit=processNet_.find(row.pid);if(nit!=processNet_.end()){row.netIn=nit->second.first;row.netOut=nit->second.second;}
    }
    auto sharedProcesses=std::make_shared<std::vector<Process>>(std::move(rows));
    lastProcesses_=sharedProcesses;s.processes=sharedProcesses;
    auto sharedConnections=std::make_shared<std::vector<Connection>>(ReadConnections());
    lastConnections_=sharedConnections;s.connections=sharedConnections;
}
Snapshot SystemCollector::Collect(bool reset){
    auto now=Clock::now();Snapshot s;
    s.serial=++serial_;s.time=std::chrono::duration<double>(now.time_since_epoch()).count();s.uptime=GetTickCount64()/1000;
    if(reset){baseline_=false;proc_.clear();net_.clear();processBefore_={};lastProcesses_.reset();tcpFlows_.clear();tcpBefore_=Clock::time_point{};}
    double duration=std::chrono::duration<double>(now-before_).count();
    pdh_.Collect();
    if(!firstPdhSample_){firstPdhSample_=true;pdh_.Collect();}
    const double netSeconds=tcpBefore_==Clock::time_point{}?0.0:std::chrono::duration<double>(now-tcpBefore_).count();
    SampleProcessNetwork(netSeconds);tcpBefore_=now;
    Cpu(s,duration);Memory(s);Disk(s);Network(s,duration);Gpu(s);Processes(s);
    AddBatteryReadings(s);AddWifiReadings(s);
    auto optional=[&](const wchar_t* alias,const wchar_t* label,const wchar_t* unit,const wchar_t* entity){if(auto v=pdh_.Value(alias))Add(s,label,unit,v,L"PDH",entity);};
    optional(L"pagefile",L"Sayfa dosyası kullanımı",L"%",L"RAM");
    optional(L"queueLength",L"İşlemci kuyruğu",L"count",L"CPU");
    optional(L"c1",L"C1 zamanı",L"%",L"CPU");
    optional(L"c2",L"C2 zamanı",L"%",L"CPU");
    optional(L"c3",L"C3 zamanı",L"%",L"CPU");
    optional(L"tcpRetrans",L"TCP yeniden iletim / sn",L"count",L"Ağ");
    optional(L"tcpSegments",L"TCP segment / sn",L"count",L"Ağ");
    optional(L"tcpConnections",L"TCP bağlantıları",L"count",L"Ağ");
    for(const auto& [name,v]:pdh_.Array(L"thermal")){
        if(!std::isfinite(v)||v<=0)continue;
        const double celsius=v-273.15;
        if(celsius<-40||celsius>200)continue;
        Add(s,L"Termal bölge · "+name,L"°C",celsius,L"PDH · Termal Bölge",L"Sensörler");
    }
    for(const auto& issue:pdh_.Issues())
        s.providerIssues.push_back(issue.alias+L" · hata "+std::to_wstring(issue.error));
    if(auto e=pdh_.LastCollectError();e!=ERROR_SUCCESS)
        s.providerIssues.push_back(L"PdhCollectQueryData · hata "+std::to_wstring(e));
    before_=now;baseline_=true;s.reportMs=std::chrono::duration<double,std::milli>(Clock::now()-now).count();return s;
}
}





