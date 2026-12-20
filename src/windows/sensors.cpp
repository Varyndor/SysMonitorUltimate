#include "sensors.hpp"
#include "SDK/ADLXHelper/Windows/Cpp/ADLXHelper.h"
#include "SDK/Include/IPerformanceMonitoring3.h"
#include <windows.h>
#include <cmath>
namespace sysmon {
using namespace adlx;
struct AmdSensors::Impl {
    struct PerGpu { IADLXGPUPtr gpu; IADLXGPUMetricsSupportPtr support; std::wstring name; };
    ADLXHelper helper;
    bool ready=false;
    IADLXPerformanceMonitoringServicesPtr service;
    IADLXGPUListPtr gpus;
    std::vector<PerGpu> cache;
    adlx_uint cachedCount{};
    Impl(){
        if(ADLX_SUCCEEDED(helper.Initialize())&&helper.GetSystemServices()){
            if(ADLX_SUCCEEDED(helper.GetSystemServices()->GetPerformanceMonitoringServices(&service))&&ADLX_SUCCEEDED(helper.GetSystemServices()->GetGPUs(&gpus)))ready=true;
        }
    }
    void BuildCache(){
        cache.clear();
        if(!gpus||!service){cachedCount=0;return;}
        cachedCount=gpus->End()-gpus->Begin();
        for(adlx_uint i=gpus->Begin();i!=gpus->End();++i){
            IADLXGPUPtr gpu;
            if(ADLX_FAILED(gpus->At(i,&gpu))||!gpu)continue;
            PerGpu entry;
            entry.gpu=gpu;
            const char* raw=nullptr;gpu->Name(&raw);
            entry.name=L"AMD GPU "+std::to_wstring(i);
            if(raw){int chars=MultiByteToWideChar(CP_UTF8,0,raw,-1,nullptr,0);if(chars>1){entry.name.resize(chars);MultiByteToWideChar(CP_UTF8,0,raw,-1,entry.name.data(),chars);entry.name.resize(chars-1);}}
            if(ADLX_SUCCEEDED(service->GetSupportedGPUMetrics(gpu,&entry.support))&&entry.support)cache.push_back(std::move(entry));
        }
    }
};
AmdSensors::AmdSensors():impl_(std::make_unique<Impl>()){}
AmdSensors::~AmdSensors()=default;
void AmdSensors::Collect(Snapshot& s){
    if(!impl_->ready||!impl_->gpus||!impl_->service){
        s.readings.push_back({L"AMD ADLX erişimi",L"",{},L"AMD ADLX (sürücü/SDK erişilemedi)",L"Sensörler"});return;
    }
    const auto count=impl_->gpus->End()-impl_->gpus->Begin();
    if(impl_->cache.empty()||impl_->cachedCount!=count)impl_->BuildCache();
    for(auto& entry:impl_->cache){
        IADLXGPUMetricsPtr metrics;
        if(ADLX_FAILED(impl_->service->GetCurrentGPUMetrics(entry.gpu,&metrics))||!metrics){
            s.readings.push_back({entry.name+L" · Sensör verileri",L"",{},L"AMD ADLX",L"Sensörler"});
            continue;
        }
        auto& support=entry.support;
        auto add=[&]<class T>(const wchar_t* label,const wchar_t* unit,auto available,auto query){
            adlx_bool supported=false;T value{};
            if(!ADLX_SUCCEEDED((support.operator->()->*available)(&supported))||!supported)return;
            if(!ADLX_SUCCEEDED((metrics.operator->()->*query)(&value)))return;
            if(!std::isfinite(static_cast<double>(value)))return;
            s.readings.push_back({entry.name+L" · "+label,unit,Number(static_cast<double>(value)),L"AMD ADLX",L"Sensörler"});
        };
        add.operator()<adlx_double>(L"GPU kullanımı",L"%",&IADLXGPUMetricsSupport::IsSupportedGPUUsage,&IADLXGPUMetrics::GPUUsage);
        add.operator()<adlx_int>(L"GPU saat hızı",L"MHz",&IADLXGPUMetricsSupport::IsSupportedGPUClockSpeed,&IADLXGPUMetrics::GPUClockSpeed);
        add.operator()<adlx_int>(L"VRAM saat hızı",L"MHz",&IADLXGPUMetricsSupport::IsSupportedGPUVRAMClockSpeed,&IADLXGPUMetrics::GPUVRAMClockSpeed);
        add.operator()<adlx_double>(L"GPU sıcaklığı",L"°C",&IADLXGPUMetricsSupport::IsSupportedGPUTemperature,&IADLXGPUMetrics::GPUTemperature);
        add.operator()<adlx_double>(L"GPU hotspot",L"°C",&IADLXGPUMetricsSupport::IsSupportedGPUHotspotTemperature,&IADLXGPUMetrics::GPUHotspotTemperature);
        add.operator()<adlx_double>(L"GPU güç",L"W",&IADLXGPUMetricsSupport::IsSupportedGPUPower,&IADLXGPUMetrics::GPUPower);
        add.operator()<adlx_double>(L"Kart toplam güç",L"W",&IADLXGPUMetricsSupport::IsSupportedGPUTotalBoardPower,&IADLXGPUMetrics::GPUTotalBoardPower);
        add.operator()<adlx_int>(L"Fan",L"RPM",&IADLXGPUMetricsSupport::IsSupportedGPUFanSpeed,&IADLXGPUMetrics::GPUFanSpeed);
        add.operator()<adlx_int>(L"VRAM",L"MB",&IADLXGPUMetricsSupport::IsSupportedGPUVRAM,&IADLXGPUMetrics::GPUVRAM);
        add.operator()<adlx_int>(L"Voltaj",L"mV",&IADLXGPUMetricsSupport::IsSupportedGPUVoltage,&IADLXGPUMetrics::GPUVoltage);
    }
}
}
