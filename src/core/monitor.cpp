#include <objbase.h>
#include "monitor.hpp"
#include "../windows/collector.hpp"
#include "../windows/sensors.hpp"
#include "../windows/ryzen_bridge.hpp"
#ifdef SYSMON_OTHER_GPU
#include "../windows/other_gpu.hpp"
#endif
#include "history.hpp"
#include "seh_guard.hpp"
#include <algorithm>
#include <unordered_map>
namespace sysmon {
Monitor::Monitor() : latest_(std::make_shared<Snapshot>()),inventory_(std::make_shared<Inventory>()){
    worker_=std::jthread([this](std::stop_token stop){Run(stop);});
    inventoryWorker_=std::jthread([this](std::stop_token stop){Scan(stop);});
    inspector_=std::jthread([this](std::stop_token stop){Inspect(stop);});
    cpuSensorWorker_=std::jthread([this](std::stop_token stop){ReadCpuSensors(stop);});
}
Monitor::~Monitor(){Stop();}
void Monitor::Stop(){
    worker_.request_stop();inventoryWorker_.request_stop();inspector_.request_stop();cpuSensorWorker_.request_stop();cv_.notify_all();
    if(worker_.joinable())worker_.join();if(inventoryWorker_.joinable())inventoryWorker_.join();if(inspector_.joinable())inspector_.join();if(cpuSensorWorker_.joinable())cpuSensorWorker_.join();
}
std::shared_ptr<const Snapshot> Monitor::Latest()const{std::scoped_lock l(mutex_);return latest_;}
std::shared_ptr<const Inventory> Monitor::Hardware()const{std::scoped_lock l(mutex_);return inventory_;}
void Monitor::SetInterval(int ms){{std::scoped_lock l(mutex_);interval_=std::clamp(ms,250,5000);++generation_;}cv_.notify_all();}
int Monitor::Interval()const{std::scoped_lock l(mutex_);return interval_;}
void Monitor::SetPaused(bool value){{std::scoped_lock l(mutex_);if(paused_&&!value)resetBaselines_=true;paused_=value;++generation_;}cv_.notify_all();}
bool Monitor::Paused()const{std::scoped_lock l(mutex_);return paused_;}
void Monitor::RefreshInventory(){{std::scoped_lock l(mutex_);inventoryRequested_=true;inventoryRefreshing_=true;}cv_.notify_all();}
void Monitor::RequestEvents(int limit){{std::scoped_lock l(mutex_);eventLimit_=std::clamp(limit,60,600);inventoryRequested_=true;inventoryRefreshing_=true;}cv_.notify_all();}
bool Monitor::InventoryRefreshing()const{std::scoped_lock l(mutex_);return inventoryRefreshing_;}
void Monitor::ClearHistory(){{std::scoped_lock l(mutex_);clearHistory_=true;historyClearResult_.reset();}cv_.notify_all();}
std::optional<bool> Monitor::HistoryClearResult()const{std::scoped_lock l(mutex_);return historyClearResult_;}
void Monitor::SetHistoryWindow(int seconds){{std::scoped_lock l(mutex_);historyWindow_=std::clamp(seconds,30,31536000);historyDirty_=true;}cv_.notify_all();}
void Monitor::SetHistoryMetric(std::wstring key){{std::scoped_lock l(mutex_);historyMetric_=std::move(key);historyDirty_=true;}cv_.notify_all();}
double Monitor::Threshold(std::wstring_view metric)const{std::scoped_lock l(mutex_);auto it=thresholds_.find(std::wstring(metric));return it==thresholds_.end()?90:it->second;}
void Monitor::SetThreshold(std::wstring metric,double value){std::scoped_lock l(mutex_);if(value>0&&value<=100)thresholds_[std::move(metric)]=value;}
void Monitor::ResetHistory(){{std::scoped_lock l(mutex_);resetHistory_=true;}cv_.notify_all();}
void Monitor::ResetBaselines(){{std::scoped_lock l(mutex_);resetBaselines_=true;}cv_.notify_all();}
void Monitor::Run(std::stop_token stop){
    const HRESULT comHr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    const bool comOwned=SUCCEEDED(comHr);
    {
        SystemCollector collector;
        std::unique_ptr<AmdSensors> sensors;
        try{SehGuard([&]{sensors=std::make_unique<AmdSensors>();});}catch(const std::exception&){}
        bool amdUsable=static_cast<bool>(sensors);
#ifdef SYSMON_OTHER_GPU
        std::unique_ptr<AdditionalGpuSensors> otherGpu;
        try{SehGuard([&]{otherGpu=std::make_unique<AdditionalGpuSensors>();});}catch(const std::exception&){}
        bool otherGpuUsable=static_cast<bool>(otherGpu);
#endif
        HistoryWriter writer;
        auto history=writer.Restored();std::map<std::wstring,SensorStats> stats;std::unordered_map<std::wstring,double> sensorTime;uint64_t gen=UINT64_MAX;uint64_t historyRev=0;int window=900;std::wstring detail;double lastDetailTime=-1;auto lastRestore=Clock::now();AlertTracker tracker;std::vector<AlertEvent> alertLog;
        while(!stop.stop_requested()){
            bool reset=false,doCollect=false,doHistory=false,clearDb=false;int interval=1000,requested=900;std::wstring requestedDetail;std::map<std::wstring,double> thresholds;
            {
                std::unique_lock l(mutex_);
                cv_.wait(l,stop,[&]{return !paused_||historyDirty_||resetHistory_||clearHistory_;});
                if(stop.stop_requested())break;
                interval=interval_;requested=historyWindow_;requestedDetail=historyMetric_;thresholds=thresholds_;gen=generation_;doCollect=!paused_;
                if(doCollect){reset=resetBaselines_;resetBaselines_=false;}
                if(clearHistory_){clearHistory_=false;clearDb=true;}
                if(resetHistory_){history.clear();resetHistory_=false;doHistory=true;}
                if(historyDirty_){historyDirty_=false;doHistory=true;}
            }
            if(clearDb){
                const bool cleared=writer.Clear();
                if(cleared){history.clear();lastDetailTime=-1;doHistory=true;}
                std::scoped_lock l(mutex_);historyClearResult_=cleared;
            }
            auto start=Clock::now();
            if(requested!=window||requestedDetail!=detail||(doCollect&&requested>900&&start-lastRestore>std::chrono::minutes(1))){
                window=requested;detail=std::move(requestedDetail);lastDetailTime=-1;history=writer.Restored(window,detail);lastRestore=start;doHistory=true;
            }
            if(!doCollect){
                if(doHistory){
                    std::scoped_lock l(mutex_);
                    auto copy=std::make_shared<Snapshot>(*latest_);
                    copy->history=history;
                    copy->historyRevision=++historyRev;
                    latest_=std::move(copy);
                }
                continue;
            }
            try {
                if(reset)tracker.exceededSince.clear();
                auto snapshot=collector.Collect(reset);
                if(amdUsable)amdUsable=SehGuard([&]{sensors->Collect(snapshot);});
                if(!amdUsable)snapshot.error=L"Sensör sağlayıcısı çöktü · devre dışı";
#ifdef SYSMON_OTHER_GPU
                if(otherGpuUsable)otherGpuUsable=SehGuard([&]{otherGpu->Collect(snapshot);});
                if(!otherGpuUsable&&snapshot.error.empty())snapshot.error=L"GPU sensör sağlayıcısı çöktü · devre dışı";
#endif
                for(auto& r:snapshot.readings)r.sampledAt=snapshot.time;
                {std::scoped_lock l(mutex_);snapshot.readings.insert(snapshot.readings.end(),storageSensors_.begin(),storageSensors_.end());snapshot.readings.insert(snapshot.readings.end(),cpuSensors_.begin(),cpuSensors_.end());}
                for(auto& r:snapshot.readings)if(r.entity==L"Sensörler"&&r.value&&sensorTime[r.label]!=r.sampledAt){sensorTime[r.label]=r.sampledAt;auto& v=stats[r.label];if(!v.count)v.minimum=v.maximum=*r.value;v.minimum=std::min(v.minimum,*r.value);v.maximum=std::max(v.maximum,*r.value);v.sum+=*r.value;++v.count;}snapshot.sensorStats=stats;
                const std::pair<const wchar_t*,Number> rows[]={{L"CPU",snapshot.cpu},{L"RAM",snapshot.ram},{L"GPU",snapshot.gpu},{L"Disk",snapshot.disk},{L"İndirme",snapshot.download},{L"Yükleme",snapshot.upload},{L"Okuma",snapshot.read},{L"Yazma",snapshot.write}};
                for(auto& [key,value]:rows){
                    auto& series=history[key];if(reset&&!series.empty())series.push_back({snapshot.time-0.001,{}});
                    series.push_back({snapshot.time,value});
                    std::erase_if(series,[&](const Point&p){return p.time<snapshot.time-std::max(900,window);});
                    if(series.size()>8000)series.erase(series.begin(),series.begin()+static_cast<std::ptrdiff_t>(series.size()-8000));
                }
                if(!detail.empty())for(const auto& r:snapshot.readings)if(ReadingKey(r)==detail&&r.sampledAt!=lastDetailTime){lastDetailTime=r.sampledAt;auto& series=history[detail];series.push_back({r.sampledAt,r.value});if(series.size()>8000)series.erase(series.begin(),series.begin()+static_cast<std::ptrdiff_t>(series.size()-8000));break;}
                EvaluateAlerts(tracker,rows,thresholds,snapshot.time,FormatTime(),alertLog);
                snapshot.alerts=alertLog;
                writer.Record(snapshot);
                auto writerStatus=writer.Status();
                if(snapshot.error.empty())snapshot.error=std::move(writerStatus);
                if(!snapshot.providerIssues.empty()){
                    if(!snapshot.error.empty())snapshot.error+=L" · ";
                    snapshot.error+=L"Ölçüm sağlayıcısı eksik: "+std::to_wstring(snapshot.providerIssues.size())+L" sayaç";
                }
                snapshot.history=history;snapshot.historyRevision=++historyRev;
                snapshot.reportMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                std::scoped_lock l(mutex_);if(!paused_&&generation_==gen)latest_=std::make_shared<Snapshot>(std::move(snapshot));
            }catch(const std::exception&){std::scoped_lock l(mutex_);auto copy=std::make_shared<Snapshot>(*latest_);copy->error=L"Ölçüm sağlayıcısı hatası · yeniden deneniyor";latest_=copy;}
            std::unique_lock l(mutex_);
            cv_.wait_until(l,stop,start+std::chrono::milliseconds(interval),[&]{return paused_||generation_!=gen||resetHistory_||historyDirty_||clearHistory_;});
        }
#ifdef SYSMON_OTHER_GPU
        SehGuard([&]{otherGpu.reset();});
#endif
        SehGuard([&]{sensors.reset();});
    }
    if(comOwned)CoUninitialize();
}
void Monitor::RequestInspection(uint32_t pid,uint64_t created){
    {std::scoped_lock l(mutex_);inspectRequest_=std::pair(pid,created);inspection_.reset();}cv_.notify_all();
}
std::shared_ptr<const std::vector<Group>> Monitor::Inspection()const{std::scoped_lock l(mutex_);return inspection_;}
void Monitor::Inspect(std::stop_token stop){
    while(!stop.stop_requested()){
        std::pair<uint32_t,uint64_t> request;
        {std::unique_lock l(mutex_);cv_.wait(l,stop,[&]{return inspectRequest_.has_value();});if(stop.stop_requested())break;request=*inspectRequest_;inspectRequest_.reset();}
        auto result=std::make_shared<std::vector<Group>>(InspectProcess(request.first,request.second,stop));
        std::scoped_lock l(mutex_);if(!inspectRequest_&&!stop.stop_requested())inspection_=std::move(result);
    }
}
void Monitor::Scan(std::stop_token stop){
    while(!stop.stop_requested()){
        bool discovery=false;int eventLimit=60;
        {std::unique_lock l(mutex_);cv_.wait_for(l,stop,std::chrono::seconds(60),[&]{return inventoryRequested_;});if(stop.stop_requested())break;discovery=inventoryRequested_;inventoryRequested_=false;eventLimit=eventLimit_;}
        try{
            if(discovery){auto inventory=std::make_shared<Inventory>(DiscoverInventory(stop,eventLimit));std::scoped_lock l(mutex_);if(!stop.stop_requested()){inventory_=std::move(inventory);inventoryRefreshing_=false;}}
            auto sensors=DiscoverStorageSensors(stop);auto sampled=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();for(auto& r:sensors)r.sampledAt=sampled;
            std::scoped_lock l(mutex_);if(!stop.stop_requested())storageSensors_=std::move(sensors);
        }catch(...){auto inventory=std::make_shared<Inventory>();inventory->ready=true;inventory->pages[L"Donanım"].push_back({L"Envanter sorgusu",{{L"Durum",L"Sorgu hatası; yeniden yenileyebilirsiniz."}}});std::scoped_lock l(mutex_);if(!inventory_->ready){inventory_=inventory;}inventoryRefreshing_=false;}
    }
}
void Monitor::ReadCpuSensors(std::stop_token stop){
    RyzenBridge provider;
    while(!stop.stop_requested()){
        {std::unique_lock lock(mutex_);cv_.wait(lock,stop,[&]{return !paused_;});if(stop.stop_requested())break;}
        const auto start=Clock::now();
        auto sample=provider.Sample(stop);auto sampled=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();for(auto& r:sample)r.sampledAt=sampled;
        std::unique_lock lock(mutex_);
        if(!stop.stop_requested())cpuSensors_=std::move(sample);
        cv_.wait_until(lock,stop,start+std::chrono::seconds(1),[&]{return paused_;});
    }
}
}





