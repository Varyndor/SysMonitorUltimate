#include "../src/core/monitor.hpp"
#include "../src/core/history.hpp"
#include "../src/ui/localization.hpp"
#include "../src/ui/settings_store.hpp"
#include <iostream>
#include <stdexcept>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <windows.h>
#include "../src/windows/smbios.hpp"
#include "../src/windows/frames.hpp"
#include <filesystem>
#include <fstream>
using namespace sysmon;
static int checks=0;
void Check(bool condition,const char* label){if(!condition)throw std::runtime_error(label);++checks;}
struct ScopedEnv {
    std::wstring name,old;bool had{false};
    ScopedEnv(std::wstring n,const std::wstring& value):name(std::move(n)){
        std::wstring buffer(32768,L'\0');
        const auto length=GetEnvironmentVariableW(name.c_str(),buffer.data(),32768);
        had=length>0&&length<32768;
        if(had)old=buffer.substr(0,length);
        SetEnvironmentVariableW(name.c_str(),value.c_str());
    }
    ~ScopedEnv(){SetEnvironmentVariableW(name.c_str(),had?old.c_str():nullptr);}
};
int main(){
    try{
        Check(sysmon::ui::Localizer::IsEnglish(),"localization default language english (process start)");
        Check(DeltaRate(1200,1000,2)==100,"counter rate");
        Check(!DeltaRate(100,200,1),"counter reset");
        Check(!DeltaRate(5,4,0),"zero elapsed");
        Check(CpuPercent(10000000,0,1,12).value()>8&&CpuPercent(10000000,0,1,12).value()<9,"CPU normalize");
        auto a=ParseGpuEngine(L"pid_101_luid_0x00000000_0x00000001_phys_0_eng_0_engtype_3D",30);
        auto b=ParseGpuEngine(L"pid_102_luid_0x00000000_0x00000001_phys_0_eng_0_engtype_3D",40);
        auto c=ParseGpuEngine(L"pid_101_luid_0x00000000_0x00000001_phys_0_eng_1_engtype_3D",40);
        Check(a&&b&&c,"engine parser");
        Check(AggregateGpu({*a,*b}).begin()->second==70,"same physical engine");
        a->usage=40;Check(AggregateGpu({*a,*c}).begin()->second==40,"different physical engines");
        Check(AggregateProcessGpu({*a,*c})[101]==40,"process GPU max");
        Check(!ParseGpuEngine(L"bad",0),"invalid instance");
        Check(!ParseGpuEngine(L"pid_1junk_luid_0x0_0x1_phys_0_eng_0_engtype_3D",5),"invalid partial PID");
        auto linked=ParseGpuEngine(L"pid_101_luid_0x00000000_0x00000001_phys_1_eng_0_engtype_3D",40);
        Check(linked&&AggregateGpu({*a,*linked}).begin()->second==40,"distinct physical GPU engines");
        Check(!ParseGpuEngine(L"pid_1_luid_0x0_0x1_phys_0_eng_0_engtype_3D",-1),"invalid nonzero negative");
        const std::vector<Point> points{{0,2},{1,80},{2,-3},{3,4},{4,{}},{5,7},{6,9}};
        auto reduced=ReduceSeries(points,0,6,1);
        Check(std::ranges::any_of(reduced,[](auto& p){return p.value==80;}),"peak preserved");
        Check(std::ranges::any_of(reduced,[](auto& p){return p.value==-3;}),"minimum preserved");
        Check(std::ranges::any_of(reduced,[](auto& p){return !p.value;}),"gap preserved");
        Check(std::ranges::is_sorted(reduced,{},&Point::time),"timeline ordered");
        Check(ReduceSeries(points,0,0,1).empty(),"invalid range");
        const std::vector<uint8_t> bios{2,7,1,0,1,2,3,'M','S','I',0,'X','5','7','0',0,'1',0,0,127,4,2,0,0,0};
        auto parsed=ParseSmbios(bios);
        Check(parsed.size()==1,"SMBIOS parsed typed record");
        Check(std::ranges::any_of(parsed.front().fields,[](auto& f){return f.first==L"Ürün"&&f.second==L"X570";}),"SMBIOS string indexes");
        Check(ParseSmbios(std::span(bios).first(9)).empty(),"SMBIOS truncated strings");
        auto fixture=std::filesystem::temp_directory_path()/(L"SysMonitorFramesTest-"+std::to_wstring(GetCurrentProcessId())+L".csv");
        {std::ofstream file(fixture,std::ios::binary);file<<"\xEF\xBB\xBF"<<"Application,ProcessID,SwapChainAddress,msBetweenPresents,msBetweenDisplayChange,Dropped\nTest.exe,123,0x01,10,10,0\nTest.exe,123,0x01,10,10,0\nOther.exe,456,0x02,20,20,0\n";}
        auto frames=SummarizeFrameCsv(fixture,123);std::filesystem::remove(fixture);
        Check(frames.size()==1&&frames.front().name.find(L"Test.exe")!=std::wstring::npos,"PresentMon BOM and identity");
        Check(std::ranges::any_of(frames.front().fields,[](auto& f){return f.first==L"Uygulama FPS (ortalama)"&&f.second.find(L"100.0")!=std::wstring::npos;}),"PresentMon frame rate");
        Snapshot snapshot;
        snapshot.readings={{L"CPU PPT",L"W",32.5,L"AMD",L"Sensörler"},{L"CPU PPT limiti",L"W",1000.0,L"AMD",L"Sensörler"},{L"GPU A · GPU sıcaklığı",L"°C",41.0,L"AMD",L"Sensörler"},{L"GPU B · GPU sıcaklığı",L"°C",52.0,L"AMD",L"Sensörler"}};
        Check(MaxReadingValue(snapshot,L"CPU PPT",L"Sensörler",L"W")==32.5,"CPU PPT matches measurement only");
        Check(MaxReadingValue(snapshot,L"GPU sıcaklığı",L"Sensörler",L"°C")==52.0,"qualified reading maximum");
        // NiceScale
        {
            auto zero=ComputeNiceScale(0,false);
            Check(zero.max>0&&zero.steps==4,"nice scale zero");
            Check(ComputeNiceScale(0,true).max==1024.0,"nice scale binary zero");
            auto rate=ComputeNiceScale(153.2*1024.0,true);
            Check(rate.steps==4&&rate.max>=153.2*1024.0,"nice scale rate covers peak");
            Check(std::abs(rate.max-160.0*1024.0)<1e-6,"nice scale small rate 160 KiB/s");
            auto large=ComputeNiceScale(3.0*1024.0*1024.0*1024.0,true);
            Check(large.max>=3.0*1024.0*1024.0*1024.0&&std::abs(large.max/1073741824.0-3.2)<1e-6,"nice scale GiB");
            auto percent=ComputeNiceScale(100.0,false);
            Check(percent.max==100.0&&percent.steps==4,"nice scale percent axis");
        }
        // Alert hysteresis
        {
            AlertTracker tracker;std::vector<AlertEvent> log;std::map<std::wstring,double> limits{{L"CPU",90.0}};
            auto sample=[&](double value,double time){const std::pair<const wchar_t*,Number> rows[]={{L"CPU",Number(value)}};EvaluateAlerts(tracker,rows,limits,time,L"00:00",log);};
            sample(95,0);sample(95,5);sample(50,5.5);sample(95,6);sample(95,15.9);
            Check(log.empty(),"alert transient spike ignored");
            sample(95,16.1);Check(log.size()==1&&log.back().status==L"Eşik aşıldı","alert sustained threshold");
            sample(87,17);Check(log.size()==1&&tracker.active[L"CPU"],"alert hysteresis holds");
            sample(84,18);Check(log.size()==2&&log.back().status==L"Normal aralığa döndü","alert recovery");
            sample(50,19);Check(log.size()==2,"alert recovery emitted once");
        }
        // HistoryWriter, rollups/hourly and report exports in an isolated data directory.
        {
            namespace fs=std::filesystem;
            const auto tempRoot=fs::temp_directory_path()/(L"SysMonitorHistoryTest-"+std::to_wstring(GetCurrentProcessId()));
            std::error_code ec;fs::remove_all(tempRoot,ec);fs::create_directories(tempRoot,ec);
            ScopedEnv env(L"LOCALAPPDATA",tempRoot.c_str());
            {
                Snapshot sample;sample.time=1000.0;sample.serial=1;sample.cpu=42.5;sample.ram=61.0;sample.gpu=12.0;sample.disk=3.0;
                Reading sensor{L"CPU sıcaklığı",L"°C",55.5,L"AMD",L"Sensörler",1000.0};sample.readings.push_back(sensor);
                HistoryWriter writer;
                Check(writer.Status().find(L"SQLite")!=std::wstring::npos,"history writer initialized");
                writer.Record(sample);
                Check(fs::exists(tempRoot/L"SysMonitorUltimate"/L"history.sqlite"),"history database created");
                auto raw=writer.Restored(900);
                Check(raw.contains(L"CPU")&&!raw[L"CPU"].empty()&&raw[L"CPU"].back().value&&std::abs(*raw[L"CPU"].back().value-42.5)<1e-6,"history raw restore");
                auto rollups=writer.Restored(3600);
                Check(rollups.contains(L"CPU")&&!rollups[L"CPU"].empty()&&rollups[L"CPU"].front().value&&std::abs(*rollups[L"CPU"].front().value-42.5)<1e-6,"history rollup restore");
                auto hourly=writer.Restored(31536000);
                Check(hourly.contains(L"RAM")&&!hourly[L"RAM"].empty()&&hourly[L"RAM"].front().value&&std::abs(*hourly[L"RAM"].front().value-61.0)<1e-6,"history hourly restore");
                auto detail=writer.Restored(900,HistoryMetricKey(sensor));
                Check(detail.contains(HistoryMetricKey(sensor))&&!detail[HistoryMetricKey(sensor)].empty(),"history detail metric restore");
                sqlite3* faultDb{};
                Check(sqlite3_open16((tempRoot/L"SysMonitorUltimate"/L"history.sqlite").c_str(),&faultDb)==SQLITE_OK,"open history fault fixture");
                Check(sqlite3_exec(faultDb,"CREATE TRIGGER fail_history BEFORE INSERT ON samples BEGIN SELECT RAISE(ABORT,'test'); END;",nullptr,nullptr,nullptr)==SQLITE_OK,"inject history write failure");
                Reading retry{L"Retry sensor",L"W",12.0,L"Fixture",L"Sensörler",1001.0};
                Snapshot failed;failed.readings={retry};writer.Record(failed);
                Check(writer.Status()==L"Geçmiş yazım hatası","history write failure reported");
                Check(sqlite3_exec(faultDb,"DROP TRIGGER fail_history",nullptr,nullptr,nullptr)==SQLITE_OK,"remove history write failure");
                sqlite3_close(faultDb);
                writer.Record(failed);
                auto retried=writer.Restored(900,HistoryMetricKey(retry));
                Check(retried.contains(HistoryMetricKey(retry)),"failed sensor write retried with valid metric ID");
                Inventory inventory;inventory.pages[L"Test"]={{L"Cihaz \"A\"",{{L"Alan",L"Değer <b>"}}}};
                std::filesystem::path csvPath;
                Check(ExportSnapshot(sample,inventory,csvPath)&&fs::exists(csvPath),"csv export");
                auto readAll=[](const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(in)),{});};
                auto csv=readAll(csvPath);
                Check(csv.size()>3&&static_cast<unsigned char>(csv[0])==0xEF&&static_cast<unsigned char>(csv[1])==0xBB&&static_cast<unsigned char>(csv[2])==0xBF,"csv bom");
                Check(csv.find("category,device,metric,value,unit,source")!=std::string::npos,"csv header");
                {
                    Inventory formulaInv;formulaInv.pages[L"Test"].push_back({L"Grup",{{L"Alan",L"=SUM(1,1)"}}});
                    Snapshot formulaSnap;
                    std::filesystem::path formulaPath;
                    Check(ExportSnapshot(formulaSnap,formulaInv,formulaPath),"csv formula export");
                    auto formulaCsv=readAll(formulaPath);
                    Check(formulaCsv.find("\"'=SUM(1,1)\"")!=std::string::npos,"csv formula neutralized");
                }
                Snapshot special;special.readings={{L"Quote \" <b>&",L"",1.0,L"A\\B",L"<X>&",0}};
                special.readings.push_back({L"Wi-Fi · PrivateNetworkFixture · Sinyal",L"%",80,L"WLAN API",L"Ağ"});
                inventory.pages[L"Test"].push_back({L"Reliability · PrivateDeviceFixture",{{L"DeviceId",L"PrivateDeviceFixture"},{L"UUID",L"PrivateUuidFixture"},{L"UserName",L"PrivateUserFixture"}}});
                std::filesystem::path jsonPath,htmlPath;
                Check(ExportReport(special,inventory,L"JSON",jsonPath),"json export");
                Check(ExportReport(special,inventory,L"HTML",htmlPath),"html export");
                auto json=readAll(jsonPath);auto html=readAll(htmlPath);
                Check(json.find("Quote \\\" <b>&")!=std::string::npos,"json quote escape");
                Check(json.find("A\\\\B")!=std::string::npos,"json backslash escape");
                Check(html.find("&lt;X&gt;&amp;")!=std::string::npos,"html entity escape");
                Check(html.find("Quote &quot; &lt;b&gt;&amp;")!=std::string::npos,"html label escape");
                std::filesystem::path privateCsv;
                Check(ExportSnapshot(special,inventory,privateCsv),"privacy csv export");
                for(const auto& report:{json,html,readAll(privateCsv)})
                    Check(report.find("PrivateNetworkFixture")==std::string::npos&&report.find("PrivateDeviceFixture")==std::string::npos&&report.find("PrivateUuidFixture")==std::string::npos&&report.find("PrivateUserFixture")==std::string::npos,"report sensitive values filtered");
                sysmon::ui::Localizer::SetLanguage(L"en");
                std::filesystem::path englishHtml;
                Check(ExportReport(sample,inventory,L"HTML",englishHtml),"english html export");
                auto english=readAll(englishHtml);
                Check(english.find("System report")!=std::string::npos&&english.find("Live measurements")!=std::string::npos&&english.find("System inventory")!=std::string::npos,"english report labels");
                sysmon::ui::Localizer::SetLanguage(L"en");
                Check(writer.Clear()&&writer.Status().find(L"temizlendi")!=std::wstring::npos,"history clear");
                Check(writer.Restored(900).empty()&&writer.Restored(3600).empty()&&writer.Restored(31536000).empty(),"history cleared");
            }
            fs::remove_all(tempRoot,ec);
        }
        // Legacy history must retain raw and historical aggregate values during migration.
        {
            namespace fs=std::filesystem;
            const auto tempRoot=fs::temp_directory_path()/(L"SysMonitorMigrationTest-"+std::to_wstring(GetCurrentProcessId()));
            std::error_code ec;fs::create_directories(tempRoot/L"SysMonitorUltimate",ec);
            ScopedEnv env(L"LOCALAPPDATA",tempRoot.c_str());
            sqlite3* db{};
            Check(sqlite3_open16((tempRoot/L"SysMonitorUltimate"/L"history.sqlite").c_str(),&db)==SQLITE_OK,"open legacy fixture");
            const char* legacy="CREATE TABLE samples(t INTEGER NOT NULL,metric TEXT NOT NULL,value REAL,PRIMARY KEY(t,metric));"
                "CREATE TABLE rollups(bucket INTEGER NOT NULL,metric TEXT NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric));"
                "CREATE TABLE hourly(bucket INTEGER NOT NULL,metric TEXT NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric));"
                "INSERT INTO samples VALUES(strftime('%s','now')*1000,'CPU',42);"
                "INSERT INTO rollups VALUES((strftime('%s','now')-3600)*1000,'CPU',60,2,20,40);"
                "INSERT INTO hourly VALUES((strftime('%s','now')-86400)*1000,'RAM',100,2,40,60);";
            Check(sqlite3_exec(db,legacy,nullptr,nullptr,nullptr)==SQLITE_OK,"create legacy schema");sqlite3_close(db);
            {
                HistoryWriter writer;
                Check(writer.Restored(900).at(L"CPU").front().value==42,"migration retains raw data");
                Check(writer.Restored(7200).at(L"CPU").front().value==30,"migration retains minute aggregate");
                Check(writer.Restored(31536000).at(L"RAM").front().value==50,"migration retains hourly aggregate");
            }
            {HistoryWriter writer;Check(writer.Restored(31536000).at(L"RAM").front().value==50,"migration survives reopening");}
            fs::remove_all(tempRoot,ec);
        }
        // Localization
        {
            using sysmon::ui::Localizer;
            Check(Localizer::IsEnglish(),"localization default language english");
            Localizer::SetLanguage(L"en");
            Check(Localizer::T(L"Genel Bakış")==L"Overview","localization page title");
            Check(Localizer::T(L"Sensörler · CPU sıcaklığı")==L"Sensors · CPU temperature","localization composed label");
            Check(Localizer::T(L"Mantıksal işlemci 0")==L"Logical processor 0","localization logical processor label");
            Check(Localizer::T(L"İş parçacığı sayısı")==L"Thread count","localization thread label");
            Check(Localizer::T(L"15 saniye")==L"15 seconds","localization dynamic duration");
            Check(Localizer::T(L"ETW başlatılamadı · Windows hata 5 · sistem trace için yönetici yetkisi gerekebilir")==L"ETW could not start · Windows error 5 · administrator privileges may be required for system trace","localization dynamic status");
            Check(Localizer::T(L"PresentMon gerçek kare kaydı · 10 saniye")==L"PresentMon live frame capture · 10 seconds","localization frame status");
            Localizer::SetLanguage(L"tr");
            Check(Localizer::T(L"Working set")==L"Çalışma kümesi","turkish technical label fix");
            Check(Localizer::T(L"Reliability · Device")==L"Güvenilirlik · Device","turkish composed label fix");
            Localizer::SetLanguage(L"en");
            Check(Localizer::T(L"Tanıtıcı")==L"Handles"&&Localizer::T(L"GPU sıcak noktası")==L"GPU hotspot","localization process and sensor labels");
            Check(Localizer::T(L"ETW kayıt sürüyor · 128 MiB döngüsel dosya")==L"ETW capture running · 128 MiB circular file","localization trace status");
            Localizer::SetLanguage(L"tr");
        }
        // SettingsStore
        {
            using namespace sysmon::ui;
            auto parsedSettings=SettingsStore::Parse(LR"({"interval":500,"dark":false,"CPU":80.5,"RAM":70,"Disk":88,"compactTopmost":false,"x":120,"y":80,"width":1280,"height":800,"maximized":true})");
            Check(!parsedSettings.dark&&parsedSettings.interval==500&&std::abs(parsedSettings.cpuThreshold-80.5)<1e-9&&parsedSettings.ramThreshold==70&&parsedSettings.diskThreshold==88,"settings compact json parse");
            Check(!parsedSettings.compactTopmost&&parsedSettings.x==120&&parsedSettings.y==80&&parsedSettings.width==1280&&parsedSettings.height==800&&parsedSettings.maximized,"settings geometry parse");
            auto reordered=SettingsStore::Parse(LR"({"RAM":92.5,"interval":250,"dark":true})");
            Check(reordered.dark&&reordered.interval==250&&std::abs(reordered.ramThreshold-92.5)<1e-9&&reordered.cpuThreshold==90&&reordered.diskThreshold==95,"settings reordered json parse");
            auto invalid=SettingsStore::Parse(LR"({ "interval": 10, "CPU": 500, "RAM": -5, "Disk": "abc", "width": 10, "height": -20, "x": "bad" })");
            Check(invalid.interval==1000&&invalid.cpuThreshold==90&&invalid.ramThreshold==90&&invalid.diskThreshold==95,"settings invalid thresholds fallback");
            Check(invalid.width==1460&&invalid.height==920&&invalid.x==INT_MIN,"settings invalid geometry fallback");
            auto high=SettingsStore::Parse(LR"({"interval":999999,"CPU":101,"RAM":0.5,"Disk":100,"width":999999,"height":100})");
            Check(high.interval==1000&&high.cpuThreshold==90&&high.ramThreshold==90&&high.diskThreshold==100&&high.width==1460&&high.height==920,"settings out of range fallback");
            Check(SettingsStore::Defaults().language==L"en","settings default language english");
            auto extra=SettingsStore::Parse(LR"({"alertsNotify":false,"lang":"en"})");
            Check(!extra.alertsNotify&&extra.language==L"en","settings language and notification parse");
            auto badLang=SettingsStore::Parse(LR"({"lang":"de"})");
            Check(badLang.language==L"en","settings invalid language fallback");
            AppSettings original;original.dark=false;original.interval=1500;original.cpuThreshold=77.5;original.ramThreshold=82;original.diskThreshold=91;original.compactTopmost=false;original.alertsNotify=false;original.language=L"en";original.x=-1200;original.y=40;original.width=1280;original.height=860;original.maximized=true;
            auto roundtrip=SettingsStore::Parse(SettingsStore::Serialize(original));
            Check(roundtrip.dark==original.dark&&roundtrip.interval==original.interval&&std::abs(roundtrip.cpuThreshold-original.cpuThreshold)<1e-9&&roundtrip.ramThreshold==original.ramThreshold&&roundtrip.diskThreshold==original.diskThreshold&&roundtrip.compactTopmost==original.compactTopmost&&roundtrip.alertsNotify==original.alertsNotify&&roundtrip.language==original.language&&roundtrip.x==original.x&&roundtrip.y==original.y&&roundtrip.width==original.width&&roundtrip.height==original.height&&roundtrip.maximized==original.maximized,"settings serialize roundtrip");
        }
        // Monitor concurrency
        {
            namespace fs=std::filesystem;
            const auto tempRoot=fs::temp_directory_path()/(L"SysMonitorMonitorTest-"+std::to_wstring(GetCurrentProcessId()));
            std::error_code ec;fs::remove_all(tempRoot,ec);fs::create_directories(tempRoot,ec);
            {
                ScopedEnv env(L"LOCALAPPDATA",tempRoot.c_str());
                Monitor monitor;
                monitor.SetInterval(250);
                std::atomic<bool> stop{false};
                std::atomic<uint64_t> lastSerial{0};
                std::atomic<int> violations{0};
                std::vector<std::jthread> readers;
                for(int i=0;i<4;++i)
                    readers.emplace_back([&]{
                        uint64_t last=0;
                        while(!stop.load()){
                            auto snapshot=monitor.Latest();
                            if(!snapshot){++violations;continue;}
                            if(snapshot->serial<last)++violations;
                            last=snapshot->serial;
                            auto prev=lastSerial.load();
                            while(prev<snapshot->serial&&!lastSerial.compare_exchange_weak(prev,snapshot->serial)){}
                        }
                    });
                std::this_thread::sleep_for(std::chrono::seconds(2));
                stop.store(true);
                readers.clear();
                monitor.Stop();
                Check(violations.load()==0,"monitor snapshot serial monotonic under concurrency");
                Check(lastSerial.load()>=3,"monitor produced samples");
            }
            fs::remove_all(tempRoot,ec);
        }
        std::cout<<checks<<" core checks passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
