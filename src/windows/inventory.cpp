#include "../core/monitor.hpp"
#include "../ui/localization.hpp"
#include <windows.h>
#include <wbemidl.h>
#include <comdef.h>
#include <wrl/client.h>
#include <winevt.h>
#include <iphlpapi.h>
#include <ws2tcpip.h>
#include <winioctl.h>
#include <nvme.h>
#include <algorithm>
#include <vector>
#include <array>
#include <set>
#include <sstream>
namespace sysmon {
namespace {
using Microsoft::WRL::ComPtr;
std::wstring VariantText(const VARIANT& v) {
    if(v.vt==VT_EMPTY||v.vt==VT_NULL)return {};
    if(v.vt&VT_ARRAY){
        if(!v.parray)return {};
        LONG lo=0,hi=-1; if(FAILED(SafeArrayGetLBound(v.parray,1,&lo))||FAILED(SafeArrayGetUBound(v.parray,1,&hi)))return {};
        std::wstring text;auto type=v.vt&VT_TYPEMASK;
        for(LONG i=lo;i<=hi&&i-lo<64;++i){
            std::wstring one;
            if(type==VT_BSTR){BSTR s{};if(SUCCEEDED(SafeArrayGetElement(v.parray,&i,&s))&&s){one=s;SysFreeString(s);}}
            else if(type==VT_I4||type==VT_UI4){LONG l{};if(SUCCEEDED(SafeArrayGetElement(v.parray,&i,&l)))one=std::to_wstring(l);}
            else if(type==VT_I2||type==VT_UI2){SHORT s{};if(SUCCEEDED(SafeArrayGetElement(v.parray,&i,&s)))one=std::to_wstring(type==VT_UI2?static_cast<unsigned short>(s):s);}
            else if(type==VT_UI1){BYTE b{};if(SUCCEEDED(SafeArrayGetElement(v.parray,&i,&b)))one=std::to_wstring(b);}
            if(!one.empty()){if(!text.empty())text+=L", ";text+=one;}
        }return text;
    }
    VARIANT output{};VariantInit(&output);
    if(SUCCEEDED(VariantChangeType(&output,const_cast<VARIANT*>(&v),0,VT_BSTR))&&output.bstrVal){
        std::wstring result(output.bstrVal,SysStringLen(output.bstrVal));VariantClear(&output);return result;
    }
    VariantClear(&output);return {};
}
struct Apartment {
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    bool owned=SUCCEEDED(hr);
    ~Apartment(){if(owned)CoUninitialize();}
    bool Usable()const{return SUCCEEDED(hr)||hr==RPC_E_CHANGED_MODE;}
};
struct QuerySpec {
    const wchar_t* page;
    const wchar_t* heading;
    const wchar_t* klass;
    const wchar_t* name;
    std::vector<const wchar_t*> fields;
    const wchar_t* space=L"ROOT\\CIMV2";
    size_t max=400;
};
class Wmi {
public:
    Wmi(){locatorHr_=CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(locator_.GetAddressOf()));}
    std::vector<Group> Query(const QuerySpec& q,std::stop_token stop){
        std::vector<Group> result;if(stop.stop_requested())return result;
        if(!locator_)return failure(q,FAILED(locatorHr_)?locatorHr_:E_NOINTERFACE);
        auto key=std::wstring(q.space);auto& services=connections_[key];
        if(!services){
            BSTR ns=SysAllocString(q.space);
            HRESULT hr=locator_->ConnectServer(ns,nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,nullptr,nullptr,services.GetAddressOf());SysFreeString(ns);
            if(FAILED(hr)||!services){return failure(q,hr);}
            hr=CoSetProxyBlanket(services.Get(),RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE);
            if(FAILED(hr)){services.Reset();return failure(q,hr);}
        }
        std::wstring sql=L"SELECT ";for(size_t i=0;i<q.fields.size();++i){if(i)sql+=L",";sql+=q.fields[i];} sql+=L" FROM ";sql+=q.klass;
        ComPtr<IEnumWbemClassObject> e;BSTR language=SysAllocString(L"WQL"),statement=SysAllocString(sql.c_str());
        HRESULT hr=services->ExecQuery(language,statement,WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,nullptr,e.GetAddressOf());
        SysFreeString(language);SysFreeString(statement);
        if(FAILED(hr)||!e)return failure(q,hr);
        HRESULT lastHr=S_FALSE;
        for(size_t index=0;index<q.max&&!stop.stop_requested();++index){
            ComPtr<IWbemClassObject> object;ULONG returned=0;lastHr=e->Next(2500,1,object.GetAddressOf(),&returned);
            if(FAILED(lastHr)||returned==0)break;
            Group g;g.name=q.heading;
            for(auto* field:q.fields){
                VARIANT value{};VariantInit(&value);
                if(SUCCEEDED(object->Get(field,0,&value,nullptr,nullptr))){
                    auto text=VariantText(value);
                    if(!text.empty()){
                        if(std::wstring_view(field)==q.name)g.name+=L" · "+text;
                        g.fields.emplace_back(field,std::move(text));
                    }
                }
                VariantClear(&value);
            }
            if(!g.fields.empty())result.push_back(std::move(g));
        }
        if(result.empty()){
            if(stop.stop_requested())return result;
            if(FAILED(lastHr))return failure(q,lastHr);
            return {{q.heading,{{L"Durum",L"Bu sistemde raporlanan kayıt yok"},{L"Kaynak",q.klass}}}};
        }
        return result;
    }
private:
    static std::vector<Group> failure(const QuerySpec& q,HRESULT hr){
        wchar_t code[32]{};swprintf_s(code,L"0x%08X",static_cast<unsigned>(hr));
        return {{q.heading,{{L"Durum",L"Veri sunulmadı / erişim yok"},{L"Kaynak",q.klass},{L"Sonuç",code}}}};
    }
    ComPtr<IWbemLocator> locator_;
    HRESULT locatorHr_{};
    std::map<std::wstring,ComPtr<IWbemServices>> connections_;
};
void Applications(Inventory& inv,std::stop_token stop){
    const wchar_t* path=L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    std::map<std::wstring,Group> found;
    auto read=[](HKEY k,const wchar_t* name){
        DWORD size=0,type=0;if(RegQueryValueExW(k,name,nullptr,&type,nullptr,&size)!=ERROR_SUCCESS||size>65536||(type!=REG_SZ&&type!=REG_EXPAND_SZ))return std::wstring{};
        std::wstring b(size/sizeof(wchar_t)+1,L'\0');
        if(RegQueryValueExW(k,name,nullptr,&type,reinterpret_cast<BYTE*>(b.data()),&size)!=ERROR_SUCCESS)return std::wstring{};
        b.resize(wcslen(b.c_str()));return b;
    };
    for(HKEY hive:{HKEY_LOCAL_MACHINE,HKEY_CURRENT_USER})for(REGSAM view:{KEY_WOW64_64KEY,KEY_WOW64_32KEY}){
        HKEY key{};if(RegOpenKeyExW(hive,path,0,KEY_READ|view,&key)!=ERROR_SUCCESS)continue;
        for(DWORD i=0;i<1500&&!stop.stop_requested();++i){
            wchar_t sub[512]{};DWORD length=512;if(RegEnumKeyExW(key,i,sub,&length,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS)break;
            HKEY item{};if(RegOpenKeyExW(key,sub,0,KEY_READ|view,&item)!=ERROR_SUCCESS)continue;
            std::wstring name=read(item,L"DisplayName"),version=read(item,L"DisplayVersion");
            if(!name.empty())found[name+L"|"+version]={name,{{L"Sürüm",version},{L"Yayıncı",read(item,L"Publisher")},{L"Yükleme tarihi",read(item,L"InstallDate")},{L"Konum",read(item,L"InstallLocation")}}};
            RegCloseKey(item);
        }RegCloseKey(key);
    }
    auto& page=inv.pages[L"Yazılımlar"];for(auto& [key,g]:found)page.push_back(std::move(g));
}
void Volumes(Inventory& inv){
    DWORD mask=GetLogicalDrives();
    for(int i=0;i<26;++i)if(mask&(1u<<i)){
        wchar_t root[]={static_cast<wchar_t>(L'A'+i),L':',L'\\',L'\0'};
        if(GetDriveTypeW(root)!=DRIVE_FIXED)continue;
        ULARGE_INTEGER available{},total{},free{};
        if(!GetDiskFreeSpaceExW(root,&available,&total,&free))continue;
        wchar_t name[MAX_PATH]{},fs[64]{};
        GetVolumeInformationW(root,name,MAX_PATH,nullptr,nullptr,nullptr,fs,64);
        inv.pages[L"Depolama"].push_back({std::wstring(root)+L" "+name,{{L"Dosya sistemi",fs},{L"Kapasite",FormatBytes(static_cast<double>(total.QuadPart))},{L"Kullanılan",FormatBytes(static_cast<double>(total.QuadPart-free.QuadPart))},{L"Boş",FormatBytes(static_cast<double>(free.QuadPart))}}});
    }
}
std::wstring FormatEventMessage(EVT_HANDLE metadata,EVT_HANDLE event){
    if(!metadata||!event)return {};
    DWORD used=0;
    if(EvtFormatMessage(metadata,event,0,0,nullptr,EvtFormatMessageEvent,0,nullptr,&used)||used==0||used>64*1024)return {};
    std::vector<wchar_t> buffer(static_cast<size_t>(used)+1,L'\0');
    if(!EvtFormatMessage(metadata,event,0,0,nullptr,EvtFormatMessageEvent,used,buffer.data(),&used))return {};
    std::wstring clean;clean.reserve(used);bool space=false;
    for(size_t index=0;buffer[index];++index){
        wchar_t ch=buffer[index];
        if(ch==L'\r'||ch==L'\n'||ch==L'\t'||ch==L' '){space=!clean.empty();continue;}
        if(space){clean.push_back(L' ');space=false;}
        clean.push_back(ch);
    }
    if(clean.size()>1200){clean.resize(1200);clean+=L"…";}
    return clean;
}
void Events(Inventory& inv,std::stop_token stop,const wchar_t* channel,int limit){
    EVT_HANDLE query=EvtQuery(nullptr,channel,L"*[System[(Level=1 or Level=2 or Level=3)]]",EvtQueryChannelPath|EvtQueryReverseDirection);
    if(!query)return;
    LPCWSTR paths[]={L"Event/System/Provider/@Name",L"Event/System/EventID",L"Event/System/Level",L"Event/System/TimeCreated/@SystemTime"};
    EVT_HANDLE context=EvtCreateRenderContext(4,paths,EvtRenderContextValues);
    if(!context){EvtClose(query);return;}
    std::map<std::wstring,EVT_HANDLE> metadataCache,fallbackCache;
    for(int i=0;i<limit&&!stop.stop_requested();++i){
        EVT_HANDLE event{};DWORD count=0;if(!EvtNext(query,1,&event,250,0,&count)||!count)break;
        DWORD used=0,props=0;EvtRender(context,event,EvtRenderEventValues,0,nullptr,&used,&props);
        if(used&&used<1024*1024){
            std::vector<std::byte> bytes(used);
            if(EvtRender(context,event,EvtRenderEventValues,used,bytes.data(),&used,&props)&&props>=4){
                auto* v=reinterpret_cast<EVT_VARIANT*>(bytes.data());
                auto uintField=[](const EVT_VARIANT& x)->std::wstring{
                    switch(x.Type){
                    case EvtVarTypeUInt16:return std::to_wstring(x.UInt16Val);
                    case EvtVarTypeUInt32:return std::to_wstring(x.UInt32Val);
                    case EvtVarTypeUInt64:return std::to_wstring(x.UInt64Val);
                    case EvtVarTypeSByte:  return std::to_wstring(x.SByteVal);
                    case EvtVarTypeByte:   return std::to_wstring(x.ByteVal);
                    case EvtVarTypeInt16:  return std::to_wstring(x.Int16Val);
                    case EvtVarTypeInt32:  return std::to_wstring(x.Int32Val);
                    default:               return L"—";
                    }
                };
                std::wstring provider=v[0].Type==EvtVarTypeString&&v[0].StringVal?v[0].StringVal:L"Windows";
                Group g{provider,{{L"Kanal",channel},{L"Olay kimliği",uintField(v[1])},{L"Seviye",uintField(v[2])}}};
                if(v[3].Type==EvtVarTypeFileTime){
                    ULARGE_INTEGER n{};n.QuadPart=v[3].FileTimeVal;FILETIME f{n.LowPart,n.HighPart};SYSTEMTIME st{};if(FileTimeToSystemTime(&f,&st)){
                        wchar_t dt[64]{};swprintf_s(dt,L"%04u-%02u-%02u %02u:%02u:%02u UTC",st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond);g.fields.emplace_back(L"Zaman",dt);
                    }
                }
                const bool english=ui::Localizer::IsEnglish();
                auto cached=metadataCache.find(provider);
                EVT_HANDLE metadata=nullptr;
                if(cached==metadataCache.end()){
                    const LCID locale=english?MAKELCID(MAKELANGID(LANG_ENGLISH,SUBLANG_ENGLISH_US),SORT_DEFAULT):0;
                    metadata=EvtOpenPublisherMetadata(nullptr,provider.c_str(),nullptr,locale,0);
                    if(!metadata)metadata=EvtOpenPublisherMetadata(nullptr,provider.c_str(),channel,locale,0);
                    if(!metadata&&english)metadata=EvtOpenPublisherMetadata(nullptr,provider.c_str(),nullptr,0,0);
                    metadataCache.emplace(provider,metadata);
                }else metadata=cached->second;
                std::wstring message;
                if(metadata)message=FormatEventMessage(metadata,event);
                if(message.empty()&&english){
                    auto fallback=fallbackCache.find(provider);
                    EVT_HANDLE systemMetadata=nullptr;
                    if(fallback==fallbackCache.end()){
                        systemMetadata=EvtOpenPublisherMetadata(nullptr,provider.c_str(),nullptr,0,0);
                        if(systemMetadata&&systemMetadata!=metadata)fallbackCache.emplace(provider,systemMetadata);
                    }else systemMetadata=fallback->second;
                    if(systemMetadata&&systemMetadata!=metadata)message=FormatEventMessage(systemMetadata,event);
                }
                if(!message.empty())g.fields.emplace_back(L"Mesaj",std::move(message));
                inv.pages[L"Olaylar"].push_back(std::move(g));
            }
        }EvtClose(event);
    }
    std::set<EVT_HANDLE> opened;
    for(auto& [name,handle]:metadataCache)if(handle)opened.insert(handle);
    for(auto& [name,handle]:fallbackCache)if(handle)opened.insert(handle);
    for(auto handle:opened)EvtClose(handle);
    EvtClose(context);EvtClose(query);
}
void Nvme(Inventory& inv,std::stop_token stop){
    for(int n=0;n<16&&!stop.stop_requested();++n){
        auto path=L"\\\\.\\PhysicalDrive"+std::to_wstring(n);
        HANDLE h=CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        if(h==INVALID_HANDLE_VALUE)continue;
        constexpr DWORD dataSize=512;const DWORD offset=FIELD_OFFSET(STORAGE_PROPERTY_QUERY,AdditionalParameters);
        std::vector<std::byte> buffer(offset+sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA)+dataSize);
        auto* q=reinterpret_cast<STORAGE_PROPERTY_QUERY*>(buffer.data());q->PropertyId=StorageDeviceProtocolSpecificProperty;q->QueryType=PropertyStandardQuery;
        auto* data=reinterpret_cast<STORAGE_PROTOCOL_SPECIFIC_DATA*>(q->AdditionalParameters);
        data->ProtocolType=ProtocolTypeNvme;data->DataType=NVMeDataTypeLogPage;data->ProtocolDataRequestValue=NVME_LOG_PAGE_HEALTH_INFO;data->ProtocolDataOffset=sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA);data->ProtocolDataLength=dataSize;
        DWORD returned=0;
        if(DeviceIoControl(h,IOCTL_STORAGE_QUERY_PROPERTY,buffer.data(),static_cast<DWORD>(buffer.size()),buffer.data(),static_cast<DWORD>(buffer.size()),&returned,nullptr)&&returned>=FIELD_OFFSET(STORAGE_PROTOCOL_DATA_DESCRIPTOR,ProtocolSpecificData)+sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA)+dataSize){
            auto* response=reinterpret_cast<STORAGE_PROTOCOL_DATA_DESCRIPTOR*>(buffer.data());
            auto& proto=response->ProtocolSpecificData;
            size_t begin=FIELD_OFFSET(STORAGE_PROTOCOL_DATA_DESCRIPTOR,ProtocolSpecificData)+proto.ProtocolDataOffset;
            if(proto.ProtocolDataLength>=dataSize&&begin+dataSize<=returned){
                auto* raw=reinterpret_cast<const unsigned char*>(buffer.data()+begin);
                const unsigned kelvin=raw[1]|(unsigned(raw[2])<<8);
                auto low64=[&](size_t pos){uint64_t number=0;for(int j=7;j>=0;--j)number=(number<<8)|raw[pos+j];return number;};
                auto counter=[&](size_t pos){for(size_t j=8;j<16;++j)if(raw[pos+j])return std::wstring(L">64 bit");return std::to_wstring(low64(pos));};
                Group g{L"NVMe SMART · PhysicalDrive"+std::to_wstring(n),{{L"Kaynak",L"NVMe Health Log / Windows IOCTL"},{L"Kritik uyarı biti",std::to_wstring(raw[0])},{L"Sıcaklık",kelvin?FormatNumber(double(kelvin)-273.15)+L" °C":L"—"},{L"Kalan spare",std::to_wstring(raw[3])+L" %"},{L"Spare eşiği",std::to_wstring(raw[4])+L" %"},{L"Kullanılan ömür",std::to_wstring(raw[5])+L" %"},{L"Okunan data units",counter(32)},{L"Yazılan data units",counter(48)},{L"Host okuma komutları",counter(64)},{L"Host yazma komutları",counter(80)},{L"Controller busy dakika",counter(96)},{L"Güç döngüsü",counter(112)},{L"Çalışma saati",counter(128)},{L"Güvensiz kapanma",counter(144)},{L"Media hatası",counter(160)},{L"Hata logu girdisi",counter(176)}}};
                inv.pages[L"Depolama"].push_back(std::move(g));
            }
        }CloseHandle(h);
    }
}
}
std::vector<Reading> DiscoverStorageSensors(std::stop_token stop){
    Inventory data;Nvme(data,stop);std::vector<Reading> result;
    for(const auto& group:data.pages[L"Depolama"])for(const auto& [key,value]:group.fields){
        std::wstring unit;
        if(key==L"Sıcaklık")unit=L"°C";
        else if(key==L"Kalan spare"||key==L"Kullanılan ömür")unit=L"%";
        else if(key==L"Çalışma saati")unit=L"h";
        else if(key==L"Media hatası")unit=L"count";
        else continue;
        Number numeric;try{numeric=std::stod(value);}catch(...){}
        result.push_back({group.name+L" · "+key,unit,numeric,L"NVMe IOCTL · 60 sn",L"Sensörler"});
    }
    return result;
}
void DiscoverAdvancedInventory(Inventory& inventory,std::stop_token stop);
Inventory DiscoverInventory(std::stop_token stop,int eventLimit){
    Inventory inv;
    Apartment apartment;
    if(!apartment.Usable()){
        wchar_t code[32]{};swprintf_s(code,L"0x%08X",static_cast<unsigned>(apartment.hr));
        inv.pages[L"Donanım"].push_back({L"Envanter sorgusu",{{L"Durum",L"COM başlatılamadı"},{L"Sonuç",code}}});
        inv.ready=true;
        return inv;
    }
    const HRESULT security=CoInitializeSecurity(nullptr,-1,nullptr,nullptr,RPC_C_AUTHN_LEVEL_DEFAULT,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE,nullptr);
    if(FAILED(security)&&security!=RPC_E_TOO_LATE){
        wchar_t code[32]{};swprintf_s(code,L"0x%08X",static_cast<unsigned>(security));
        inv.pages[L"Donanım"].push_back({L"COM",{{L"Durum",L"Veri sunulmadı / erişim yok"},{L"Sonuç",code}}});
    }
    Wmi wmi;
    const QuerySpec specs[]={
        {L"Donanım",L"İşlemci",L"Win32_Processor",L"Name",{L"Name",L"Manufacturer",L"NumberOfCores",L"NumberOfLogicalProcessors",L"NumberOfEnabledCore",L"MaxClockSpeed",L"CurrentClockSpeed",L"L2CacheSize",L"L3CacheSize",L"L2CacheSpeed",L"L3CacheSpeed",L"SocketDesignation",L"Architecture",L"VirtualizationFirmwareEnabled",L"Revision",L"ProcessorId",L"Description",L"Family",L"Stepping",L"ExtClock",L"CurrentVoltage",L"LoadPercentage",L"Status",L"ThreadCount",L"UpgradeMethod",L"SecondLevelAddressTranslationExtensions",L"VMMonitorModeExtensions"}},
        {L"Donanım",L"Anakart",L"Win32_BaseBoard",L"Product",{L"Manufacturer",L"Product",L"Version",L"SerialNumber",L"Tag",L"SKU",L"HostingBoard"}},
        {L"Donanım",L"Kasa",L"Win32_SystemEnclosure",L"Manufacturer",{L"Manufacturer",L"Version",L"SerialNumber",L"SMBIOSAssetTag",L"ChassisTypes"}},
        {L"Donanım",L"Sistem ürünü",L"Win32_ComputerSystemProduct",L"Name",{L"Vendor",L"Name",L"Version",L"IdentifyingNumber",L"UUID"}},
        {L"Donanım",L"BIOS",L"Win32_BIOS",L"SMBIOSBIOSVersion",{L"Manufacturer",L"SMBIOSBIOSVersion",L"ReleaseDate",L"SMBIOSMajorVersion",L"SMBIOSMinorVersion",L"SerialNumber",L"SMBIOSPresent",L"BIOSVersion",L"CurrentLanguage",L"InstallableLanguages",L"EmbeddedControllerMajorVersion",L"EmbeddedControllerMinorVersion"}},
        {L"Donanım",L"Bellek modülü",L"Win32_PhysicalMemory",L"DeviceLocator",{L"DeviceLocator",L"BankLabel",L"Manufacturer",L"PartNumber",L"SerialNumber",L"Capacity",L"Speed",L"ConfiguredClockSpeed",L"SMBIOSMemoryType",L"DataWidth",L"TotalWidth",L"ConfiguredVoltage",L"FormFactor",L"TypeDetail",L"MinVoltage",L"MaxVoltage"}},
        {L"Donanım",L"Bellek dizisi",L"Win32_PhysicalMemoryArray",L"Location",{L"Use",L"Location",L"MemoryDevices",L"MemoryErrorCorrection",L"MaxCapacity",L"MaxCapacityEx"}},
        {L"Donanım",L"Önbellek",L"Win32_CacheMemory",L"DeviceID",{L"DeviceID",L"Purpose",L"Level",L"InstalledSize",L"MaxCacheSize",L"Associativity",L"ErrorCorrectType",L"CacheType",L"LineSize",L"BlockSize",L"NumberOfBlocks",L"Location",L"SupportedSRAM",L"CurrentSRAM",L"FlushTimer"}},
        {L"Donanım",L"Yuva",L"Win32_SystemSlot",L"SlotDesignation",{L"SlotDesignation",L"Status",L"CurrentUsage",L"ConnectorType",L"MaxDataWidth",L"SegmentGroupNumber",L"BusNumber",L"DeviceNumber",L"FunctionNumber",L"ThermalRating",L"VccMixedVoltageSupport",L"Shared",L"SupportsHotPlug",L"Manufacturer",L"PartNumber"}},
        {L"Donanım",L"Ekran kartı",L"Win32_VideoController",L"Name",{L"Name",L"DriverVersion",L"DriverDate",L"VideoProcessor",L"PNPDeviceID",L"CurrentHorizontalResolution",L"CurrentVerticalResolution",L"CurrentRefreshRate",L"AdapterRAM",L"Status",L"CurrentBitsPerPixel"}},
        {L"Depolama",L"Fiziksel disk",L"Win32_DiskDrive",L"Model",{L"Model",L"FirmwareRevision",L"InterfaceType",L"Size",L"MediaType",L"Status",L"BytesPerSector",L"Partitions",L"DeviceID",L"Manufacturer",L"SerialNumber",L"PNPDeviceID",L"Index",L"TotalHeads",L"TracksPerCylinder",L"SectorsPerTrack"}},
        {L"Depolama",L"Bölüm",L"Win32_DiskPartition",L"DeviceID",{L"DeviceID",L"DiskIndex",L"Size",L"StartingOffset",L"Type",L"Bootable",L"BootPartition"}},
        {L"Depolama",L"Mantıksal disk",L"Win32_LogicalDisk",L"DeviceID",{L"DeviceID",L"VolumeName",L"FileSystem",L"Size",L"FreeSpace",L"DriveType",L"VolumeSerialNumber"}},
        {L"Depolama",L"Storage",L"MSFT_PhysicalDisk",L"FriendlyName",{L"FriendlyName",L"MediaType",L"BusType",L"Size",L"HealthStatus",L"OperationalStatus",L"FirmwareVersion",L"DeviceId",L"SerialNumber",L"SpindleSpeed",L"Usage"},L"ROOT\\Microsoft\\Windows\\Storage"},
        {L"Depolama",L"Reliability",L"MSFT_StorageReliabilityCounter",L"DeviceId",{L"DeviceId",L"Temperature",L"Wear",L"PowerOnHours",L"ReadErrorsTotal",L"WriteErrorsTotal",L"ReadErrorsUncorrected",L"WriteErrorsUncorrected"},L"ROOT\\Microsoft\\Windows\\Storage"},
        {L"Windows",L"İşletim sistemi",L"Win32_OperatingSystem",L"Caption",{L"Caption",L"Version",L"BuildNumber",L"OSArchitecture",L"InstallDate",L"LastBootUpTime",L"TotalVisibleMemorySize",L"FreePhysicalMemory",L"Locale",L"CSName",L"SerialNumber",L"SystemDrive",L"WindowsDirectory",L"ServicePackMajorVersion",L"FreeVirtualMemory",L"TotalVirtualMemorySize"}},
        {L"Windows",L"Sistem",L"Win32_ComputerSystem",L"Model",{L"Manufacturer",L"Model",L"SystemType",L"NumberOfProcessors",L"NumberOfLogicalProcessors",L"TotalPhysicalMemory",L"HypervisorPresent",L"Domain",L"PartOfDomain",L"Workgroup",L"UserName",L"BootupState",L"ThermalState",L"PCSystemType",L"ChassisSKUNumber",L"SystemFamily",L"SystemSKUNumber"}},
        {L"Ağ",L"Adaptör",L"Win32_NetworkAdapterConfiguration",L"Description",{L"Description",L"IPAddress",L"IPSubnet",L"DefaultIPGateway",L"DNSServerSearchOrder",L"DHCPEnabled",L"IPEnabled",L"MACAddress",L"DHCPServer",L"DNSDomain",L"ServiceName",L"InterfaceIndex"}},
        {L"Aygıtlar",L"PnP",L"Win32_PnPEntity",L"Name",{L"Name",L"Manufacturer",L"PNPClass",L"Status",L"DeviceID",L"ConfigManagerErrorCode"},L"ROOT\\CIMV2",450},
        {L"Aygıtlar",L"Monitör",L"Win32_DesktopMonitor",L"Name",{L"Name",L"MonitorManufacturer",L"ScreenWidth",L"ScreenHeight",L"Status"}},
        {L"Aygıtlar",L"Ses",L"Win32_SoundDevice",L"Name",{L"Name",L"Manufacturer",L"Status"}},
        {L"Aygıtlar",L"USB denetleyicisi",L"Win32_USBController",L"Name",{L"Name",L"Manufacturer",L"PNPDeviceID",L"Status"}},
        {L"Aygıtlar",L"Yazıcı",L"Win32_Printer",L"Name",{L"Name",L"DriverName",L"PortName",L"Default",L"Shared",L"PrinterStatus",L"HorizontalResolution",L"VerticalResolution"}},
        {L"Aygıtlar",L"Klavye",L"Win32_Keyboard",L"Name",{L"Name",L"Description",L"Layout",L"NumberOfFunctionKeys",L"Status"}},
        {L"Aygıtlar",L"Fare",L"Win32_PointingDevice",L"Name",{L"Name",L"Manufacturer",L"NumberOfButtons",L"SampleRate",L"Resolution",L"Status"}},
        {L"Aygıtlar",L"Optik sürücü",L"Win32_CDROMDrive",L"Name",{L"Name",L"Manufacturer",L"Drive",L"MediaType",L"Status",L"Size",L"SerialNumber",L"PNPDeviceID"}},
        {L"Donanım",L"Fan (WMI)",L"Win32_Fan",L"Name",{L"Name",L"DeviceID",L"Status",L"ActiveCooling",L"DesiredSpeed",L"VariableSpeed",L"PNPDeviceID"}},
        {L"Donanım",L"Sıcaklık probu (WMI)",L"Win32_TemperatureProbe",L"Name",{L"Name",L"Description",L"CurrentReading",L"MinReadable",L"MaxReadable",L"NominalReading",L"Resolution",L"Tolerance",L"Status",L"PNPDeviceID"}},
        {L"Donanım",L"Voltaj probu (WMI)",L"Win32_VoltageProbe",L"Name",{L"Name",L"Description",L"CurrentReading",L"MinReadable",L"MaxReadable",L"NominalReading",L"Resolution",L"Tolerance",L"Status",L"PNPDeviceID"}},
        {L"Donanım",L"Akım probu (WMI)",L"Win32_CurrentProbe",L"Name",{L"Name",L"Description",L"CurrentReading",L"MinReadable",L"MaxReadable",L"NominalReading",L"Resolution",L"Tolerance",L"Status",L"PNPDeviceID"}},
        {L"Windows",L"Pil",L"Win32_Battery",L"Name",{L"Name",L"EstimatedChargeRemaining",L"BatteryStatus",L"DesignVoltage"}},
        {L"Windows",L"Güncelleme geçmişi",L"Win32_QuickFixEngineering",L"HotFixID",{L"HotFixID",L"Description",L"InstalledBy",L"InstalledOn",L"Caption"},L"ROOT\\CIMV2",200},
        {L"Servisler",L"Servis",L"Win32_Service",L"DisplayName",{L"DisplayName",L"Name",L"State",L"StartMode",L"ProcessId",L"PathName"},L"ROOT\\CIMV2",500},
        {L"Sürücüler",L"Sürücü",L"Win32_PnPSignedDriver",L"DeviceName",{L"DeviceName",L"DriverProviderName",L"DriverVersion",L"DriverDate",L"InfName",L"IsSigned"},L"ROOT\\CIMV2",500},
        {L"Yazılımlar",L"Başlangıç",L"Win32_StartupCommand",L"Name",{L"Name",L"Location",L"Command"}},
        {L"Güvenlik",L"TPM",L"Win32_Tpm",L"ManufacturerId",{L"ManufacturerId",L"ManufacturerVersion",L"SpecVersion",L"IsEnabled_InitialValue",L"IsActivated_InitialValue"},L"ROOT\\CIMV2\\Security\\MicrosoftTpm"},
        {L"Güvenlik",L"Antivirüs",L"AntiVirusProduct",L"displayName",{L"displayName",L"productState",L"timestamp"},L"ROOT\\SecurityCenter2"},
        {L"Güvenlik",L"Disk şifreleme",L"Win32_EncryptableVolume",L"DriveLetter",{L"DriveLetter",L"ProtectionStatus",L"VolumeType"},L"ROOT\\CIMV2\\Security\\MicrosoftVolumeEncryption"}
    };
    for(auto& spec:specs){if(stop.stop_requested())break;auto rows=wmi.Query(spec,stop);auto& dst=inv.pages[spec.page];for(auto& row:rows)dst.push_back(std::move(row));}
    if(!stop.stop_requested()){Volumes(inv);Nvme(inv,stop);Applications(inv,stop);DiscoverAdvancedInventory(inv,stop);Events(inv,stop,L"System",eventLimit);Events(inv,stop,L"Application",eventLimit);}
    inv.ready=true;return inv;
}
}


