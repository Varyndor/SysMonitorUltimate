#include <objbase.h>
#include "core/monitor.hpp"
#include "windows/collector.hpp"
#include "windows/sensors.hpp"
#include "windows/frames.hpp"
#include "core/history.hpp"
#include <iostream>
#include <sstream>
#include <windows.h>
#include <thread>
static void Print(std::wstring_view text){
    int n=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
    std::string bytes(n,'\0');WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),bytes.data(),n,nullptr,nullptr);
    std::cout<<bytes<<std::flush;
}
int wmain(int argc,wchar_t** argv){
    const HRESULT comHr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    const bool comOwned=SUCCEEDED(comHr);
    {
        if(argc==4&&std::wstring_view(argv[1])==L"--frame-report"){
            uint32_t target{};
            try{
                size_t used=0;
                const auto value=std::stoul(argv[3],&used);
                if(used!=std::wcslen(argv[3])||value>UINT32_MAX){Print(L"Geçersiz PID\n");return 2;}
                target=static_cast<uint32_t>(value);
            }catch(const std::exception&){Print(L"Geçersiz PID\n");return 2;}
            auto groups=sysmon::SummarizeFrameCsv(argv[2],target);
            for(auto& group:groups){Print(group.name+L"\n");for(auto& [key,value]:group.fields)Print(L"  "+key+L": "+value+L"\n");}
            if(groups.empty())return 2;
        }else if(argc>1&&std::wstring_view(argv[1])==L"--reports"){
            sysmon::SystemCollector collector; auto snapshot=collector.Collect(true);auto inv=sysmon::DiscoverInventory({});
            for(auto format:{L"JSON",L"HTML"}){std::filesystem::path path;if(!sysmon::ExportReport(snapshot,inv,format,path))return 3;Print(path.wstring()+L"\n");}
        }else if(argc>1&&std::wstring_view(argv[1])==L"--inventory"){
            auto data=sysmon::DiscoverInventory({});
            for(const auto& [page,groups]:data.pages)Print(page+L": "+std::to_wstring(groups.size())+L" groups\n");
            for(const auto& group:data.pages[L"Depolama"])if(group.name.find(L"NVMe SMART")!=group.name.npos){Print(group.name+L"\n");for(auto& [k,v]:group.fields)Print(L"  "+k+L": "+v+L"\n");}
        }else{
            sysmon::SystemCollector c;sysmon::AmdSensors sensors;
            for(int i=0;i<5;++i){
                auto s=c.Collect(i==0);sensors.Collect(s);
                Print(L"CPU "+sysmon::FormatMetric(s.cpu,L"%")+L" RAM "+sysmon::FormatMetric(s.ram,L"%")+L" GPU "+sysmon::FormatMetric(s.gpu,L"%")+L" disk "+sysmon::FormatMetric(s.disk,L"%")+L" processes "+std::to_wstring(s.processes?s.processes->size():0)+L" readings "+std::to_wstring(s.readings.size())+L" time "+sysmon::FormatNumber(s.reportMs)+L"ms\n");
                if(i==4)for(const auto& r:s.readings)if(r.entity==L"Sensörler"||r.entity==L"GPU")Print(r.label+L": "+sysmon::FormatMetric(r.value,r.unit)+L"\n");
                if(i>=2&&s.processes){const sysmon::Process* top=nullptr;double topRate=0;for(const auto& p:*s.processes){const double rate=p.netIn.value_or(0)+p.netOut.value_or(0);if(rate>topRate){topRate=rate;top=&p;}}if(top)Print(L"Top TCP process: "+top->name+L" ↓ "+sysmon::FormatRate(top->netIn)+L" ↑ "+sysmon::FormatRate(top->netOut)+L"\n");}
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }
        }
    }
    if(comOwned)CoUninitialize();return 0;
}
