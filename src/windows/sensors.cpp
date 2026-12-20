#include "sensors.hpp"
#include "SDK/ADLXHelper/Windows/Cpp/ADLXHelper.h"
#include "SDK/Include/IPerformanceMonitoring3.h"
#include <windows.h>
#include <cmath>
namespace sysmon {
using namespace adlx;
struct AmdSensors::Impl {
    ADLXHelper helper;
    bool ready=false;
    IADLXPerformanceMonitoringServicesPtr service;
    IADLXGPUListPtr gpus;
    Impl(){
        if(ADLX_SUCCEEDED(helper.Initialize())&&helper.GetSystemServices()){
            if(ADLX_SUCCEEDED(helper.GetSystemServices()->GetPerformanceMonitoringServices(&service))&&ADLX_SUCCEEDED(helper.GetSystemServices()->GetGPUs(&gpus)))ready=true;
        }
    }
};
AmdSensors::AmdSensors():impl_(std::make_unique<Impl>()){}
AmdSensors::~AmdSensors()=default;
void AmdSensors::Collect(Snapshot& s){
    if(!impl_->ready||!impl_->gpus||!impl_->service){
        s.readings.push_back({L"AMD ADLX erişimi",L"",{},L"AMD ADLX (sürücü/SDK erişilemedi)",L"Sensörler"});return;
    }
    for(adlx_uint i=impl_->gpus->Begin();i!=impl_->gpus->End();++i){
        IADLXGPUPtr gpu;
        if(ADLX_FAILED(impl_->gpus->At(i,&gpu))||!gpu)continue;
        const char* raw=nullptr;gpu->Name(&raw);
        std::wstring name=L"AMD GPU "+std::to_wstring(i);
        if(raw){int chars=MultiByteToWideChar(CP_UTF8,0,raw,-1,nullptr,0);if(chars>1){name.resize(chars);MultiByteToWideChar(CP_UTF8,0,raw,-1,name.data(),chars);name.resize(chars-1);}}
        IADLXGPUMetricsSupportPtr support;IADLXGPUMetricsPtr metrics;
        const bool good=ADLX_SUCCEEDED(impl_->service->GetSupportedGPUMetrics(gpu,&support))&&ADLX_SUCCEEDED(impl_->service->GetCurrentGPUMetrics(gpu,&metrics))&&support&&metrics;
        if(!good){s.readings.push_back({name+L" · Sensör verileri",L"",{},L"AMD ADLX",L"Sensörler"});continue;}
        auto add=[&]<class T>(const wchar_t* label,const wchar_t* unit,auto available,auto query){
            adlx_bool supported=false;T value{};
            Number result;
            if(ADLX_SUCCEEDED((support.operator->()->*available)(&supported))&&supported&&ADLX_SUCCEEDED((metrics.operator->()->*query)(&value))&&std::isfinite(static_cast<double>(value)))result=static_cast<double>(value);
            s.readings.push_back({name+L" · "+label,unit,result,L"AMD ADLX",L"Sensörler"});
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
