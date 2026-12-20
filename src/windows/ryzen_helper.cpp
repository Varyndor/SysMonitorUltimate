#include <windows.h>
#include <intrin.h>
#include <iostream>
#include <string>
#include <cmath>
#include <IPlatform.h>
#include <IDeviceManager.h>
#include <ICPUEx.h>
// Only local installed vendor SDK; no vendor DLL copied or tuning calls.
namespace {
void metric(const char* name,double value){
    if(std::isfinite(value)&&value>=0)std::cout<<name<<'\t'<<value<<'\n';
}
int family(){
    int regs[4]{};__cpuid(regs,1);unsigned value=static_cast<unsigned>(regs[0]);int f=(value>>8)&15;if(f==15)f+=((value>>20)&255);return f;
}
void freq(const EffectiveFreqData& f){
    if(f.uLength<=256&&f.dFreq)for(unsigned i=0;i<f.uLength;++i)if(f.dFreq[i]>0)metric(("CoreEffectiveMHz"+std::to_string(i)).c_str(),f.dFreq[i]);
}
void read(ICPUEx* cpu){
    CPUParameters p{};int result=cpu->GetCPUParameters(p);
    if(result==0){
        metric("Temperature",p.dTemperature);metric("AverageVoltage",p.dAvgCoreVoltage);metric("PeakVoltage",p.dPeakCoreVoltage);metric("SOCVoltage",p.dSocVoltage);metric("PeakMHz",p.dPeakSpeed);
        metric("PPT",p.fPPTValue);metric("PPTLimit",p.fPPTLimit);metric("TDC",p.fTDCValue_VDD);metric("TDCLimit",p.fTDCLimit_VDD);metric("EDC",p.fEDCValue_VDD);metric("EDCLimit",p.fEDCLimit_VDD);metric("CorePower",p.fVDDCR_VDD_Power);metric("SOCPower",p.fVDDCR_SOC_Power);metric("FabricMHz",p.fFCLKP0Freq);metric("TemperatureLimit",p.fcHTCLimit);freq(p.stFreqData);
    }else if(result==4||result==5){
        PMTable table{};result=cpu->GetPMTableData(table);
        if(result==0){
            metric("Temperature",table.dTemperature);metric("AverageVoltage",table.dAvgCoreVoltage);metric("PeakVoltage",table.dCPUVoltage);metric("SOCVoltage",table.dSocVoltage);metric("PeakMHz",table.dPeakSpeed);freq(table.stFreqData);
            if(family()>=0x19){const auto& m=table.stPMData.stPowerMonitorData;metric("PPT",m.fPPTValue);metric("PPTLimit",m.fPPTLimit);metric("TDC",m.fTDCValue);metric("TDCLimit",m.fTDCLimit);metric("EDC",m.fEDCValue);metric("EDCLimit",m.fEDCLimit);metric("CorePower",m.fVDDCR_CPU_POWER);metric("SOCPower",m.fVDDCR_SOC_POWER);metric("FabricMHz",m.fFCLKP0Freq);metric("MemoryMHz",m.fMEMCLKP0Freq);metric("TemperatureLimit",m.fcHTCLimit);}
        }
    }
    if(result!=0)std::cout<<"ERROR\t"<<result<<'\n';
    std::cout<<"END\n"<<std::flush;
}
}
int main(int argc,char** argv){
    wchar_t exePath[MAX_PATH]{};GetModuleFileNameW(nullptr,exePath,MAX_PATH);
    std::wstring directory=exePath;directory.resize(directory.find_last_of(L"\\"));
    SetCurrentDirectoryW(directory.c_str());
    HMODULE module=LoadLibraryExW((directory+L"\\Platform.dll").c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!module){std::cout<<"ERROR\tSDK_LOAD\nEND\n";return 1;}
    using Function=IPlatform&(*)();auto get=reinterpret_cast<Function>(GetProcAddress(module,"GetPlatform"));
    if(!get){FreeLibrary(module);std::cout<<"ERROR\tSDK_EXPORT\nEND\n";return 1;}
    IPlatform& platform=get();if(!platform.Init()){FreeLibrary(module);std::cout<<"ERROR\tSDK_INIT\nEND\n";return 1;}
    auto* cpu=static_cast<ICPUEx*>(platform.GetIDeviceManager().GetDevice(dtCPU,0));
    if(cpu){if(argc>1&&std::string_view(argv[1])=="--once")read(cpu);else{std::string command;while(std::getline(std::cin,command)){if(command=="quit")break;if(command=="sample")read(cpu);}}}
    else std::cout<<"ERROR\tCPU_DEVICE\nEND\n"<<std::flush;
    platform.UnInit();FreeLibrary(module);return cpu?0:1;
}


