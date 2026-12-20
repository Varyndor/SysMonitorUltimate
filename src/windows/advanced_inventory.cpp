#include "../core/monitor.hpp"
#include "smbios.hpp"
#include <winsock2.h>
#include <windows.h>
#include <objbase.h>
#include <intrin.h>
#include <wrl/client.h>
#include <powrprof.h>
#include <taskschd.h>
#include <comdef.h>
#include <netfw.h>
#include <wuapi.h>
#include <wlanapi.h>
#include <algorithm>
#include <vector>
#include <map>

namespace sysmon {
namespace {
using Microsoft::WRL::ComPtr;
std::wstring Yes(bool value){return value?L"Evet":L"Hayır";}
std::wstring Hex(unsigned long long value){wchar_t out[32]{};swprintf_s(out,L"0x%llX",value);return out;}
struct WlanBuffer {
    void* p{};
    ~WlanBuffer(){if(p)WlanFreeMemory(p);}
    explicit operator bool() const {return p!=nullptr;}
};
void CpuTopology(Inventory& inv){
    DWORD bytes=0;GetLogicalProcessorInformationEx(RelationAll,nullptr,&bytes);
    if(!bytes||bytes>16*1024*1024)return;
    std::vector<ULONG_PTR> aligned((bytes+sizeof(ULONG_PTR)-1)/sizeof(ULONG_PTR));
    auto* base=reinterpret_cast<std::byte*>(aligned.data());
    if(!GetLogicalProcessorInformationEx(RelationAll,reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(base),&bytes))return;
    unsigned cores=0,packages=0,nodes=0;std::map<unsigned,std::pair<unsigned,uint64_t>> caches;size_t offset=0;
    while(offset+sizeof(DWORD)*2<=bytes){
        auto* row=reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(base+offset);
        if(row->Size<sizeof(DWORD)*2||row->Size>bytes-offset)break;
        switch(row->Relationship){case RelationProcessorCore:++cores;break;case RelationProcessorPackage:++packages;break;case RelationNumaNode:++nodes;break;case RelationCache:{auto& cache=row->Cache;auto& total=caches[cache.Level];++total.first;total.second+=cache.CacheSize;break;}default:break;}
        offset+=row->Size;
        offset=(offset+7)&~static_cast<size_t>(7);
    }
    Group group{L"CPU fiziksel topolojisi",{{L"Paket",std::to_wstring(packages)},{L"Fiziksel çekirdek",std::to_wstring(cores)},{L"Mantıksal işlemci",std::to_wstring(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))},{L"İşlemci grubu",std::to_wstring(GetActiveProcessorGroupCount())},{L"NUMA düğümü",std::to_wstring(nodes)}}};
    for(const auto& [level,info]:caches)group.fields.emplace_back(L"L"+std::to_wstring(level)+L" toplam cache",FormatBytes(static_cast<double>(info.second))+L" · "+std::to_wstring(info.first)+L" blok");inv.pages[L"Donanım"].push_back(std::move(group));
    int cpu[4]{};__cpuid(cpu,0);int last=cpu[0];char vendor[13]{};memcpy(vendor,&cpu[1],4);memcpy(vendor+4,&cpu[3],4);memcpy(vendor+8,&cpu[2],4);
    Group caps{L"CPUID mimari özellikleri",{{L"Üretici",std::wstring(vendor,vendor+12)}}};
    if(last>=1){
        __cpuid(cpu,1);unsigned signature=static_cast<unsigned>(cpu[0]),family=(signature>>8)&15,model=(signature>>4)&15;if(family==6||family==15)model+=((signature>>16)&15)<<4;if(family==15)family+=(signature>>20)&255;
        caps.fields.emplace_back(L"Aile / Model / Stepping",Hex(family)+L" / "+Hex(model)+L" / "+std::to_wstring(signature&15));
        unsigned ecx=static_cast<unsigned>(cpu[2]),edx=static_cast<unsigned>(cpu[3]);bool avxOs=(ecx&(1u<<27))&&(ecx&(1u<<28))&&((_xgetbv(0)&6)==6);
        caps.fields.emplace_back(L"SSE / SSE2",Yes((edx&(1u<<25))&&(edx&(1u<<26))));caps.fields.emplace_back(L"SSE4.1 / SSE4.2",Yes((ecx&(1u<<19))&&(ecx&(1u<<20))));caps.fields.emplace_back(L"AES",Yes(ecx&(1u<<25)));caps.fields.emplace_back(L"AVX (OS ile kullanılabilir)",Yes(avxOs));caps.fields.emplace_back(L"FMA",Yes(avxOs&&(ecx&(1u<<12))));caps.fields.emplace_back(L"Hypervisor",Yes(ecx&(1u<<31)));
        if(last>=7){__cpuidex(cpu,7,0);auto ebx=static_cast<unsigned>(cpu[1]);caps.fields.emplace_back(L"AVX2 (OS ile kullanılabilir)",Yes(avxOs&&(ebx&(1u<<5))));caps.fields.emplace_back(L"BMI1 / BMI2",Yes((ebx&(1u<<3))&&(ebx&(1u<<8))));caps.fields.emplace_back(L"SHA",Yes(ebx&(1u<<29)));}
    }
    __cpuid(cpu,static_cast<int>(0x80000000u));if(static_cast<unsigned>(cpu[0])>=0x80000001u){__cpuid(cpu,static_cast<int>(0x80000001u));caps.fields.emplace_back(L"AMD SVM",Yes(static_cast<unsigned>(cpu[2])&(1u<<2)));caps.fields.emplace_back(L"NX",Yes(static_cast<unsigned>(cpu[3])&(1u<<20)));}
    inv.pages[L"Donanım"].push_back(std::move(caps));
}
void Displays(Inventory& inv){
    UINT32 paths=0,modes=0;LONG result=GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&paths,&modes);
    for(int attempt=0;attempt<3&&result==ERROR_SUCCESS;++attempt){
        if(paths>128||modes>512)return;std::vector<DISPLAYCONFIG_PATH_INFO> items(paths);std::vector<DISPLAYCONFIG_MODE_INFO> info(modes);result=QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&paths,items.data(),&modes,info.data(),nullptr);
        if(result==ERROR_INSUFFICIENT_BUFFER){result=GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&paths,&modes);continue;}if(result!=ERROR_SUCCESS)return;
        for(UINT32 i=0;i<paths;++i){
            const auto& p=items[i];DISPLAYCONFIG_TARGET_DEVICE_NAME target{};target.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;target.header.size=sizeof(target);target.header.adapterId=p.targetInfo.adapterId;target.header.id=p.targetInfo.id;DisplayConfigGetDeviceInfo(&target.header);
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};source.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;source.header.size=sizeof(source);source.header.adapterId=p.sourceInfo.adapterId;source.header.id=p.sourceInfo.id;DisplayConfigGetDeviceInfo(&source.header);
            std::wstring name=target.monitorFriendlyDeviceName[0]?target.monitorFriendlyDeviceName:L"Etkin ekran "+std::to_wstring(i+1);
            Group g{L"Ekran · "+name,{{L"Kaynak",source.viewGdiDeviceName},{L"Bağlantı teknolojisi",std::to_wstring(p.targetInfo.outputTechnology)}}};
            if(p.sourceInfo.modeInfoIdx<modes){auto& m=info[p.sourceInfo.modeInfoIdx];if(m.infoType==DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE)g.fields.emplace_back(L"Etkin çözünürlük",std::to_wstring(m.sourceMode.width)+L" × "+std::to_wstring(m.sourceMode.height));}
            auto r=p.targetInfo.refreshRate;if(r.Denominator)g.fields.emplace_back(L"Yenileme hızı",FormatNumber(static_cast<double>(r.Numerator)/r.Denominator,2)+L" Hz");
            DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO color{};color.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO;color.header.size=sizeof(color);color.header.adapterId=p.targetInfo.adapterId;color.header.id=p.targetInfo.id;
            if(DisplayConfigGetDeviceInfo(&color.header)==ERROR_SUCCESS){g.fields.emplace_back(L"Gelişmiş renk desteği",Yes(color.advancedColorSupported));g.fields.emplace_back(L"Gelişmiş renk etkin",Yes(color.advancedColorEnabled));g.fields.emplace_back(L"Renk bit derinliği",std::to_wstring(color.bitsPerColorChannel)+L" bit");}
            inv.pages[L"Aygıtlar"].insert(inv.pages[L"Aygıtlar"].begin(),std::move(g));
        }return;
    }
}
void PowerAndSecurity(Inventory& inv){
    Group p{L"Güç yönetimi",{}};SYSTEM_POWER_STATUS power{};
    if(GetSystemPowerStatus(&power)){p.fields.emplace_back(L"Güç kaynağı",power.ACLineStatus==1?L"Şebeke":power.ACLineStatus==0?L"Batarya":L"Bilinmiyor");if(power.BatteryLifePercent!=255)p.fields.emplace_back(L"Batarya",std::to_wstring(power.BatteryLifePercent)+L" %");}
    GUID* scheme=nullptr;if(PowerGetActiveScheme(nullptr,&scheme)==ERROR_SUCCESS&&scheme){DWORD bytes=0;if(PowerReadFriendlyName(nullptr,scheme,nullptr,nullptr,nullptr,&bytes)==ERROR_MORE_DATA&&bytes<=8192){std::vector<BYTE> name(bytes);if(PowerReadFriendlyName(nullptr,scheme,nullptr,nullptr,name.data(),&bytes)==ERROR_SUCCESS)p.fields.emplace_back(L"Etkin güç planı",reinterpret_cast<wchar_t*>(name.data()));}LocalFree(scheme);}
    SYSTEM_POWER_CAPABILITIES caps{};if(GetPwrCapabilities(&caps)){p.fields.emplace_back(L"Uyku (S3)",Yes(caps.SystemS3));p.fields.emplace_back(L"Hazırda bekletme (S4)",Yes(caps.SystemS4));p.fields.emplace_back(L"Sistem pili",Yes(caps.SystemBatteriesPresent));}
    if(!p.fields.empty())inv.pages[L"Windows"].insert(inv.pages[L"Windows"].begin(),std::move(p));
    Group secure{L"Önyükleme ve güvenlik",{}};FIRMWARE_TYPE firmware{};if(GetFirmwareType(&firmware))secure.fields.emplace_back(L"Ürün yazılımı modu",firmware==FirmwareTypeUefi?L"UEFI":firmware==FirmwareTypeBios?L"BIOS":L"Bilinmiyor");
    DWORD enabled{},size=sizeof(enabled);if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State",L"UEFISecureBootEnabled",RRF_RT_REG_DWORD,nullptr,&enabled,&size)==ERROR_SUCCESS)secure.fields.emplace_back(L"Secure Boot",Yes(enabled!=0));else secure.fields.emplace_back(L"Secure Boot",L"Veri erişilemiyor");
    ComPtr<INetFwPolicy2> firewall;if(SUCCEEDED(CoCreateInstance(__uuidof(NetFwPolicy2),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(firewall.GetAddressOf())))){for(auto [name,profile]:std::initializer_list<std::pair<const wchar_t*,NET_FW_PROFILE_TYPE2>>{{L"Etki alanı güvenlik duvarı",NET_FW_PROFILE2_DOMAIN},{L"Özel ağ güvenlik duvarı",NET_FW_PROFILE2_PRIVATE},{L"Genel ağ güvenlik duvarı",NET_FW_PROFILE2_PUBLIC}}){VARIANT_BOOL active{};if(SUCCEEDED(firewall->get_FirewallEnabled(profile,&active)))secure.fields.emplace_back(name,Yes(active==VARIANT_TRUE));}}
    inv.pages[L"Güvenlik"].insert(inv.pages[L"Güvenlik"].begin(),std::move(secure));
}
std::wstring Bstr(BSTR value){std::wstring text=value?std::wstring(value,SysStringLen(value)):L"";SysFreeString(value);return text;}
std::wstring DateText(DATE date){SYSTEMTIME st{};if(!VariantTimeToSystemTime(date,&st)||st.wYear<1900)return L"—";wchar_t buf[48]{};swprintf_s(buf,L"%04u-%02u-%02u %02u:%02u:%02u",st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond);return buf;}
void Tasks(Inventory& inv,std::stop_token stop){
    ComPtr<ITaskService> service;if(FAILED(CoCreateInstance(CLSID_TaskScheduler,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(service.GetAddressOf()))))return;
    VARIANT empty{};VariantInit(&empty);if(FAILED(service->Connect(empty,empty,empty,empty)))return;
    ComPtr<ITaskFolder> root;BSTR back=SysAllocString(L"\\");auto hr=service->GetFolder(back,root.GetAddressOf());SysFreeString(back);if(FAILED(hr)||!root)return;
    std::vector<ComPtr<ITaskFolder>> stack{root};size_t jobs=0,folders=0;const wchar_t* states[]={L"Bilinmiyor",L"Devre dışı",L"Kuyrukta",L"Hazır",L"Çalışıyor"};
    while(!stack.empty()&&jobs<1000&&folders<1000&&!stop.stop_requested()){
        auto folder=stack.back();stack.pop_back();++folders;ComPtr<IRegisteredTaskCollection> tasks;
        if(SUCCEEDED(folder->GetTasks(TASK_ENUM_HIDDEN,tasks.GetAddressOf()))){LONG count=0;tasks->get_Count(&count);
            for(LONG i=1;i<=count&&jobs<1000&&!stop.stop_requested();++i){VARIANT index{};index.vt=VT_I4;index.lVal=i;ComPtr<IRegisteredTask> task;if(FAILED(tasks->get_Item(index,task.GetAddressOf())))continue;
                BSTR name{},path{};task->get_Name(&name);task->get_Path(&path);Group g{L"Görev · "+Bstr(name),{{L"Yol",Bstr(path)}}};TASK_STATE state{};if(SUCCEEDED(task->get_State(&state))&&static_cast<unsigned>(state)<std::size(states))g.fields.emplace_back(L"Durum",states[state]);VARIANT_BOOL enabled{};if(SUCCEEDED(task->get_Enabled(&enabled)))g.fields.emplace_back(L"Etkin",Yes(enabled==VARIANT_TRUE));DATE timestamp{};if(SUCCEEDED(task->get_LastRunTime(&timestamp)))g.fields.emplace_back(L"Son çalışma",DateText(timestamp));if(SUCCEEDED(task->get_NextRunTime(&timestamp)))g.fields.emplace_back(L"Sonraki çalışma",DateText(timestamp));LONG code{};if(SUCCEEDED(task->get_LastTaskResult(&code)))g.fields.emplace_back(L"Son sonuç",Hex(static_cast<unsigned>(code)));inv.pages[L"Zamanlanmış görevler"].push_back(std::move(g));++jobs;}}
        ComPtr<ITaskFolderCollection> children;if(SUCCEEDED(folder->GetFolders(0,children.GetAddressOf()))){LONG count=0;children->get_Count(&count);for(LONG i=1;i<=count&&stack.size()<1000;++i){VARIANT index{};index.vt=VT_I4;index.lVal=i;ComPtr<ITaskFolder> sub;if(SUCCEEDED(children->get_Item(index,sub.GetAddressOf())))stack.push_back(std::move(sub));}}
    }
}
void Updates(Inventory& inv,std::stop_token stop){
    ComPtr<IUpdateSession> session;if(FAILED(CoCreateInstance(__uuidof(UpdateSession),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(session.GetAddressOf()))))return;
    ComPtr<IUpdateSearcher> search;if(FAILED(session->CreateUpdateSearcher(search.GetAddressOf())))return;LONG count=0;if(FAILED(search->GetTotalHistoryCount(&count))||count<=0)return;
    ComPtr<IUpdateHistoryEntryCollection> history;if(FAILED(search->QueryHistory(0,std::min<LONG>(count,100),history.GetAddressOf())))return;
    LONG rows=0;history->get_Count(&rows);for(LONG i=0;i<rows&&!stop.stop_requested();++i){ComPtr<IUpdateHistoryEntry> item;if(FAILED(history->get_Item(i,item.GetAddressOf())))continue;BSTR title{};item->get_Title(&title);Group g{Bstr(title),{}};DATE date{};if(SUCCEEDED(item->get_Date(&date)))g.fields.emplace_back(L"Tarih",DateText(date));OperationResultCode result;if(SUCCEEDED(item->get_ResultCode(&result)))g.fields.emplace_back(L"Sonuç kodu",std::to_wstring(result));LONG code{};if(SUCCEEDED(item->get_HResult(&code)))g.fields.emplace_back(L"HRESULT",Hex(static_cast<unsigned>(code)));inv.pages[L"Güncellemeler"].push_back(std::move(g));}
}
void Wireless(Inventory& inv){
    DWORD negotiated=0;HANDLE client{};if(WlanOpenHandle(2,nullptr,&negotiated,&client)!=ERROR_SUCCESS)return;
    PWLAN_INTERFACE_INFO_LIST rawInterfaces{};
    if(WlanEnumInterfaces(client,nullptr,&rawInterfaces)==ERROR_SUCCESS&&rawInterfaces){
        WlanBuffer interfaces;interfaces.p=rawInterfaces;
        auto* list=static_cast<PWLAN_INTERFACE_INFO_LIST>(interfaces.p);
        for(DWORD i=0;i<list->dwNumberOfItems;++i){
            auto& iface=list->InterfaceInfo[i];
            Group g{L"Wi-Fi · "+std::wstring(iface.strInterfaceDescription),{{L"Bağlantı durumu",std::to_wstring(iface.isState)}}};
            DWORD size{};WlanBuffer buffer;WLAN_OPCODE_VALUE_TYPE type{};
            if(WlanQueryInterface(client,&iface.InterfaceGuid,wlan_intf_opcode_current_connection,nullptr,&size,&buffer.p,&type)==ERROR_SUCCESS&&buffer){
                if(size>=sizeof(WLAN_CONNECTION_ATTRIBUTES)){
                    auto* a=static_cast<WLAN_CONNECTION_ATTRIBUTES*>(buffer.p);
                    auto& s=a->wlanAssociationAttributes;
                    int chars=MultiByteToWideChar(CP_UTF8,0,reinterpret_cast<const char*>(s.dot11Ssid.ucSSID),static_cast<int>(std::min<DWORD>(s.dot11Ssid.uSSIDLength,32)),nullptr,0);
                    if(chars>0){
                        std::wstring ssid(chars,L' ');
                        MultiByteToWideChar(CP_UTF8,0,reinterpret_cast<const char*>(s.dot11Ssid.ucSSID),static_cast<int>(std::min<DWORD>(s.dot11Ssid.uSSIDLength,32)),ssid.data(),chars);
                        g.fields.emplace_back(L"SSID",ssid);
                    }
                    g.fields.emplace_back(L"Sinyal",std::to_wstring(s.wlanSignalQuality)+L" %");
                    g.fields.emplace_back(L"Alma bağlantı hızı",FormatNumber(s.ulRxRate/1000.0)+L" Mbps");
                    g.fields.emplace_back(L"Gönderme bağlantı hızı",FormatNumber(s.ulTxRate/1000.0)+L" Mbps");
                }
            }
            inv.pages[L"Ağ"].push_back(std::move(g));
        }
    }
    WlanCloseHandle(client,nullptr);
}
}
void DiscoverAdvancedInventory(Inventory& inv,std::stop_token stop){
    CpuTopology(inv);DiscoverSmbios(inv);if(stop.stop_requested())return;Displays(inv);PowerAndSecurity(inv);Wireless(inv);if(stop.stop_requested())return;Tasks(inv,stop);if(stop.stop_requested())return;Updates(inv,stop);
}
}
