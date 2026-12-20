#include <windows.h>
#include "ui/dashboard.hpp"
#include "core/history.hpp"
#include <fstream>
#include <appmodel.h>
#include <WindowsAppSDK-VersionInfo.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
extern "C" {
    HRESULT __stdcall WindowsAppRuntime_EnsureIsLoaded();
}
using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
struct App : ApplicationT<App, Markup::IXamlMetadataProvider> {
    App(){
        UnhandledException([](auto&&,UnhandledExceptionEventArgs const& args){
            std::ofstream log(sysmon::DataPath()/L"ui-errors.log",std::ios::app);
            log<<"WinUI unhandled exception: "<<std::hex<<static_cast<uint32_t>(args.Exception())<<" · "<<winrt::to_string(args.Message())<<"\n";
        });
    }
    Markup::IXamlType GetXamlType(Windows::UI::Xaml::Interop::TypeName const& type) { return provider.GetXamlType(type); }
    Markup::IXamlType GetXamlType(hstring const& type) { return provider.GetXamlType(type); }
    com_array<Markup::XmlnsDefinition> GetXmlnsDefinitions() { return provider.GetXmlnsDefinitions(); }
    void OnLaunched(LaunchActivatedEventArgs const&) {
        Resources().MergedDictionaries().Append(XamlControlsResources());
        window = Window();
        dashboard = std::make_unique<sysmon::ui::Dashboard>(window);
        dashboard->Open();
    }
    Window window{nullptr};
    std::unique_ptr<sysmon::ui::Dashboard> dashboard;
    XamlTypeInfo::XamlControlsXamlMetaDataProvider provider;
};
int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR commandLine, _In_ int) {
    const bool verify=std::wstring_view(commandLine)==L"--verify";
    try {
        init_apartment(apartment_type::single_threaded);
        check_hresult(WindowsAppRuntime_EnsureIsLoaded());
        if(verify){
            sysmon::Monitor monitor;
            auto deadline=sysmon::Clock::now()+std::chrono::seconds(15);
            std::shared_ptr<const sysmon::Snapshot> snapshot;
            std::shared_ptr<const sysmon::Inventory> inventory;
            do{
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                snapshot=monitor.Latest();inventory=monitor.Hardware();
            }while(sysmon::Clock::now()<deadline&&(!inventory->ready||!snapshot->cpu||!snapshot->ram||snapshot->serial<3));
            std::ofstream result(sysmon::DataPath()/L"release-verification.txt");
            result<<"runtime=loaded\nserial="<<snapshot->serial<<"\nprocesses="<<(snapshot->processes?snapshot->processes->size():0)<<"\nreadings="<<snapshot->readings.size()<<"\ninventory_ready="<<inventory->ready<<"\ncollection_ms="<<snapshot->reportMs<<"\n";
            for(auto& r:snapshot->readings){
                if(r.value&&r.entity==L"Sensörler"&&r.label.find(L"CPU sıcaklığı")!=r.label.npos)result<<"cpu_temperature="<<*r.value<<"\n";
            }
            if(snapshot->cpu)result<<"cpu_percent="<<*snapshot->cpu<<"\n";
            if(snapshot->ram)result<<"ram_percent="<<*snapshot->ram<<"\n";
            result.flush();
            monitor.Stop();
            return snapshot->cpu&&snapshot->ram&&inventory->ready&&snapshot->serial>=3&&result?0:2;
        }
        Application::Start([](auto&&) { make<App>(); });

        return 0;
    } catch(hresult_error const& e) {
        if(!verify)MessageBoxW(nullptr, e.message().c_str(), L"SysMonitor Ultimate", MB_ICONERROR);
        return static_cast<int>(e.code());
    }
}



