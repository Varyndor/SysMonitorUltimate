#include "other_gpu.hpp"
#include <windows.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <nvml.h>
#include <igcl_api.h>
#include <filesystem>
#include <algorithm>
#include <type_traits>

namespace sysmon {
namespace {
template<class T>T Resolve(HMODULE module,const char* name){return module?reinterpret_cast<T>(GetProcAddress(module,name)):nullptr;}
bool HasVendor(UINT vendor){
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
    for(UINT i=0;;++i){
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;if(factory->EnumAdapters1(i,&adapter)==DXGI_ERROR_NOT_FOUND)break;if(!adapter)break;
        DXGI_ADAPTER_DESC1 desc{};if(SUCCEEDED(adapter->GetDesc1(&desc))&&!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&desc.VendorId==vendor)return true;
    }return false;
}
std::wstring Widen(const char* text){
    if(!text||!*text)return {};int n=MultiByteToWideChar(CP_UTF8,0,text,-1,nullptr,0);if(n<2)return {};
    std::wstring w(n,L'\0');MultiByteToWideChar(CP_UTF8,0,text,-1,w.data(),n);w.resize(n-1);return w;
}
void Sensor(Snapshot& s,const std::wstring& prefix,std::wstring_view label,std::wstring_view unit,Number value,std::wstring_view provider){s.readings.push_back({prefix+L" · "+std::wstring(label),std::wstring(unit),value,std::wstring(provider),L"Sensörler"});}
Number IntelValue(const ctl_oc_telemetry_item_t& item,ctl_units_t expected){
    if(!item.bSupported||item.units!=expected)return {};
    double value{};switch(item.type){
    case CTL_DATA_TYPE_INT8:value=item.value.data8;break;case CTL_DATA_TYPE_UINT8:value=item.value.datau8;break;case CTL_DATA_TYPE_INT16:value=item.value.data16;break;case CTL_DATA_TYPE_UINT16:value=item.value.datau16;break;
    case CTL_DATA_TYPE_INT32:value=item.value.data32;break;case CTL_DATA_TYPE_UINT32:value=item.value.datau32;break;case CTL_DATA_TYPE_INT64:value=static_cast<double>(item.value.data64);break;case CTL_DATA_TYPE_UINT64:value=static_cast<double>(item.value.datau64);break;case CTL_DATA_TYPE_FLOAT:value=item.value.datafloat;break;case CTL_DATA_TYPE_DOUBLE:value=item.value.datadouble;break;default:return {};
    }return std::isfinite(value)?Number(value):Number{};
}
struct NvmlApi {
    decltype(&nvmlInit_v2) init{};
    decltype(&nvmlShutdown) shutdown{};
    decltype(&nvmlDeviceGetCount_v2) count{};
    decltype(&nvmlDeviceGetHandleByIndex_v2) getHandle{};
    decltype(&nvmlDeviceGetName) getName{};
    decltype(&nvmlDeviceGetTemperature) getTemperature{};
    decltype(&nvmlDeviceGetPowerUsage) getPower{};
    decltype(&nvmlDeviceGetClockInfo) getClock{};
    decltype(&nvmlDeviceGetFanSpeed) getFan{};
    decltype(&nvmlDeviceGetUtilizationRates) getUtilization{};
    decltype(&nvmlDeviceGetMemoryInfo) getMemory{};
    bool Load(HMODULE module){
        auto resolve=[&](auto& slot,const char* name){
            slot=Resolve<std::remove_reference_t<decltype(slot)>>(module,name);return slot!=nullptr;};
        return resolve(init,"nvmlInit_v2")&&resolve(shutdown,"nvmlShutdown")
            &&resolve(count,"nvmlDeviceGetCount_v2")&&resolve(getHandle,"nvmlDeviceGetHandleByIndex_v2")
            &&resolve(getName,"nvmlDeviceGetName")&&resolve(getTemperature,"nvmlDeviceGetTemperature")
            &&resolve(getPower,"nvmlDeviceGetPowerUsage")&&resolve(getClock,"nvmlDeviceGetClockInfo")
            &&resolve(getFan,"nvmlDeviceGetFanSpeed")&&resolve(getUtilization,"nvmlDeviceGetUtilizationRates")
            &&resolve(getMemory,"nvmlDeviceGetMemoryInfo");
    }
};
}
struct AdditionalGpuSensors::State {
    HMODULE nv{},intel{};bool nvPresent=false,intelPresent=false,nvReady=false;
    NvmlApi nvApi;
    decltype(&ctlGetDeviceProperties) intelProps{};
    decltype(&ctlPowerTelemetryGet) intelTelemetry{};
    ctl_api_handle_t intelApi{};
    std::vector<nvmlDevice_t> nvDevices;
    std::vector<ctl_device_adapter_handle_t> intelDevices;
    struct Previous {Number time,energy,cardEnergy,activity;};
    std::map<ctl_device_adapter_handle_t,Previous> previous;
    State(){
        nvPresent=HasVendor(0x10de);intelPresent=HasVendor(0x8086);
        if(nvPresent){
            nv=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            if(!nv){wchar_t pf[MAX_PATH]{};if(GetEnvironmentVariableW(L"ProgramFiles",pf,MAX_PATH)){auto path=std::filesystem::path(pf)/L"NVIDIA Corporation/NVSMI/nvml.dll";nv=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);}}
            if(nvApi.Load(nv)&&nvApi.init()==NVML_SUCCESS){nvReady=true;unsigned n=0;if(nvApi.count(&n)==NVML_SUCCESS)for(unsigned i=0;i<std::min(n,64u);++i){nvmlDevice_t device{};if(nvApi.getHandle(i,&device)==NVML_SUCCESS)nvDevices.push_back(device);}}
        }
        if(intelPresent){
            intel=LoadLibraryExW(L"ControlLib.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto init=Resolve<decltype(&ctlInit)>(intel,"ctlInit");auto enumerate=Resolve<decltype(&ctlEnumerateDevices)>(intel,"ctlEnumerateDevices");
            intelProps=Resolve<decltype(&ctlGetDeviceProperties)>(intel,"ctlGetDeviceProperties");
            intelTelemetry=Resolve<decltype(&ctlPowerTelemetryGet)>(intel,"ctlPowerTelemetryGet");
            if(init&&enumerate){ctl_init_args_t args{};args.Size=sizeof(args);args.AppVersion=CTL_IMPL_VERSION;args.flags=CTL_INIT_FLAG_USE_LEVEL_ZERO;
                if(init(&args,&intelApi)==CTL_RESULT_SUCCESS){uint32_t n=0;if(enumerate(intelApi,&n,nullptr)==CTL_RESULT_SUCCESS&&n&&n<=64){intelDevices.resize(n);if(enumerate(intelApi,&n,intelDevices.data())==CTL_RESULT_SUCCESS)intelDevices.resize(n);else intelDevices.clear();}}
            }
        }
    }
    ~State(){
        if(nvReady&&nvApi.shutdown)nvApi.shutdown();
        if(intelApi){auto close=Resolve<decltype(&ctlClose)>(intel,"ctlClose");if(close)close(intelApi);}
        if(nv)FreeLibrary(nv);if(intel)FreeLibrary(intel);
    }
};
AdditionalGpuSensors::AdditionalGpuSensors():state_(std::make_unique<State>()){}
AdditionalGpuSensors::~AdditionalGpuSensors()=default;
void AdditionalGpuSensors::Collect(Snapshot& s){
    auto& p=*state_;
    if(p.nvPresent&&p.nvDevices.empty())Sensor(s,L"NVIDIA",L"NVML erişimi",L"",{},L"NVML / sürücü erişilemedi");
    for(auto d:p.nvDevices){
        char raw[96]{};std::wstring label=L"NVIDIA GPU";if(p.nvApi.getName&&p.nvApi.getName(d,raw,sizeof(raw))==NVML_SUCCESS)label=Widen(raw);
        auto add=[&](std::wstring_view metric,std::wstring_view unit,Number value){Sensor(s,label,metric,unit,value,L"NVIDIA NVML");};
        unsigned int v=0;
        add(L"GPU sıcaklığı",L"°C",p.nvApi.getTemperature&&p.nvApi.getTemperature(d,NVML_TEMPERATURE_GPU,&v)==NVML_SUCCESS?Number(v):Number{});
        add(L"GPU güç",L"W",p.nvApi.getPower&&p.nvApi.getPower(d,&v)==NVML_SUCCESS?Number(static_cast<double>(v)/1000):Number{});
        add(L"GPU saat hızı",L"MHz",p.nvApi.getClock&&p.nvApi.getClock(d,NVML_CLOCK_GRAPHICS,&v)==NVML_SUCCESS?Number(v):Number{});add(L"VRAM saat hızı",L"MHz",p.nvApi.getClock&&p.nvApi.getClock(d,NVML_CLOCK_MEM,&v)==NVML_SUCCESS?Number(v):Number{});
        add(L"Fan hızı",L"%",p.nvApi.getFan&&p.nvApi.getFan(d,&v)==NVML_SUCCESS?Number(v):Number{});
        nvmlUtilization_t load{};bool valid=p.nvApi.getUtilization&&p.nvApi.getUtilization(d,&load)==NVML_SUCCESS;add(L"GPU kullanımı",L"%",valid?Number(load.gpu):Number{});add(L"Bellek motoru",L"%",valid?Number(load.memory):Number{});
        nvmlMemory_t memory{};valid=p.nvApi.getMemory&&p.nvApi.getMemory(d,&memory)==NVML_SUCCESS;add(L"VRAM kullanımı",L"B",valid?Number(static_cast<double>(memory.used)):Number{});add(L"VRAM kapasitesi",L"B",valid?Number(static_cast<double>(memory.total)):Number{});
    }
    if(p.intelPresent&&p.intelDevices.empty())Sensor(s,L"Intel",L"IGCL erişimi",L"",{},L"IGCL / sürücü erişilemedi");
    auto props=p.intelProps;
    auto telemetry=p.intelTelemetry;
    for(auto d:p.intelDevices){
        ctl_device_adapter_properties_t properties{};properties.Size=sizeof(properties);LUID id{};properties.pDeviceID=&id;properties.device_id_size=sizeof(id);
        if(!props||props(d,&properties)!=CTL_RESULT_SUCCESS||properties.device_type!=CTL_DEVICE_TYPE_GRAPHICS)continue;
        auto name=Widen(properties.name);if(name.empty())name=L"Intel GPU";
        auto add=[&](std::wstring_view metric,std::wstring_view unit,Number value){Sensor(s,name,metric,unit,value,L"Intel IGCL");};
        ctl_power_telemetry_t t{};t.Size=sizeof(t);t.Version=0;
        if(!telemetry||telemetry(d,&t)!=CTL_RESULT_SUCCESS){add(L"Sensör okuma",L"",{});continue;}
        add(L"GPU sıcaklığı",L"°C",IntelValue(t.gpuCurrentTemperature,CTL_UNITS_TEMPERATURE_CELSIUS));
        add(L"VRAM sıcaklığı",L"°C",IntelValue(t.vramCurrentTemperature,CTL_UNITS_TEMPERATURE_CELSIUS));
        add(L"GPU saat hızı",L"MHz",IntelValue(t.gpuCurrentClockFrequency,CTL_UNITS_FREQUENCY_MHZ));
        add(L"Fan",L"RPM",IntelValue(t.fanSpeed[0],CTL_UNITS_ANGULAR_SPEED_RPM));
        auto time=IntelValue(t.timeStamp,CTL_UNITS_TIME_SECONDS),energy=IntelValue(t.gpuEnergyCounter,CTL_UNITS_ENERGY_JOULES),card=IntelValue(t.totalCardEnergyCounter,CTL_UNITS_ENERGY_JOULES),activity=IntelValue(t.globalActivityCounter,CTL_UNITS_TIME_SECONDS);
        auto& before=p.previous[d];auto delta=[&](Number current,Number previous)->Number{if(!time||!before.time||*time<=*before.time||!current||!previous||*current<*previous)return {};return (*current-*previous)/(*time-*before.time);};
        add(L"GPU güç",L"W",delta(energy,before.energy));add(L"Kart toplam güç",L"W",delta(card,before.cardEnergy));auto activityRate=delta(activity,before.activity);add(L"GPU kullanımı",L"%",activityRate?Number(std::clamp(*activityRate*100,0.0,100.0)):Number{});before={time,energy,card,activity};
    }
}
}
