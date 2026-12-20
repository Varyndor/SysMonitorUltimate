#include "monitor.hpp"
#include "../ui/localization.hpp"
#include <algorithm>
#include <array>
#include <format>
#include <cwchar>
#include <cwctype>
#include <limits>
#include <sstream>
#include <iomanip>
#include <windows.h>
namespace sysmon {
AxisScale ComputeNiceScale(double peak, bool binaryBytes) noexcept {
    if (!std::isfinite(peak) || peak <= 0.0) {
        return {binaryBytes ? 1024.0 : 1.0, 4};
    }
    constexpr double kSteps[] = {1.0, 1.2, 1.6, 2.0, 2.4, 3.2, 4.0, 6.0, 8.0, 10.0};
    auto roundUp = [&](double target) {
        const double exponent = std::pow(10.0, std::floor(std::log10(target)));
        const double fraction = target / exponent;
        for (double step : kSteps) {
            if (fraction <= step + 1e-9) {
                return step * exponent;
            }
        }
        return 10.0 * exponent;
    };
    if (binaryBytes) {
        double unit = 1.0;
        while (peak / unit >= 1024.0 && unit < 1125899906842624.0) {
            unit *= 1024.0;
        }
        const double target = std::max(peak / unit, 1.0);
        return {std::max(roundUp(target), 1.0) * unit, 4};
    }
    return {roundUp(peak), 4};
}
void EvaluateAlerts(
    AlertTracker& tracker,
    std::span<const std::pair<const wchar_t*, Number>> samples,
    const std::map<std::wstring, double>& thresholds,
    double timestamp,
    std::wstring_view timeText,
    std::vector<AlertEvent>& log) {
    for (const auto& [key, value] : samples) {
        const auto rule = thresholds.find(key);
        if (rule == thresholds.end() || !value || !std::isfinite(*value)) {
            tracker.exceededSince.erase(key);
            continue;
        }
        if (*value >= rule->second) {
            if (!tracker.exceededSince.contains(key)) {
                tracker.exceededSince[key] = timestamp;
            }
            if (!tracker.active[key] && timestamp - tracker.exceededSince[key] >= 10.0) {
                tracker.active[key] = true;
                log.push_back({key, L"Eşik aşıldı", std::wstring(timeText), *value, rule->second});
            }
        } else {
            tracker.exceededSince.erase(key);
            if (tracker.active[key] && *value < rule->second - 5.0) {
                tracker.active[key] = false;
                log.push_back({key, L"Normal aralığa döndü", std::wstring(timeText), *value, rule->second});
            }
        }
    }
    if (log.size() > 200) {
        log.erase(log.begin(), log.begin() + static_cast<std::ptrdiff_t>(log.size() - 200));
    }
}
Number MaxReadingValue(const Snapshot& snapshot,std::wstring_view label,std::wstring_view entity,std::wstring_view unit){
    Number output;
    const std::wstring qualified=L" · "+std::wstring(label);
    for(const auto& reading:snapshot.readings){
        if((!entity.empty()&&reading.entity!=entity)||(!unit.empty()&&reading.unit!=unit))continue;
        if(reading.label!=label&&!reading.label.ends_with(qualified))continue;
        if(reading.value&&std::isfinite(*reading.value)&&(!output||*reading.value>*output))output=reading.value;
    }
    return output;
}
std::vector<Point> ReduceSeries(const std::vector<Point>& points,double start,double end,size_t pixels){
    std::vector<Point> result;
    if(!pixels||!std::isfinite(start)||!std::isfinite(end)||end<=start)return result;
    struct Bucket {size_t pixel{},first{},low{},high{},last{};bool active{};};
    Bucket b;
    auto flush=[&]{
        if(!b.active)return;
        std::array<size_t,4> indices{b.first,b.low,b.high,b.last};std::sort(indices.begin(),indices.end());
        size_t lastIndex=SIZE_MAX;for(auto i:indices)if(i!=lastIndex){result.push_back(points[i]);lastIndex=i;}
        b.active=false;
    };
    for(size_t i=0;i<points.size();++i){
        auto& p=points[i];if(!std::isfinite(p.time)||p.time<start||p.time>end)continue;
        if(!p.value||!std::isfinite(*p.value)){flush();result.push_back({p.time,{}});continue;}
        size_t pixel=std::min(pixels-1,static_cast<size_t>((p.time-start)/(end-start)*pixels));
        if(!b.active||pixel!=b.pixel){flush();b={pixel,i,i,i,i,true};}
        else{if(*p.value<*points[b.low].value)b.low=i;if(*p.value>*points[b.high].value)b.high=i;b.last=i;}
    }
    flush();return result;
}
Number DeltaRate(uint64_t now, uint64_t before, double seconds) noexcept {
    if(now<before || !std::isfinite(seconds) || seconds<=0.0) return {};
    return static_cast<double>(now-before)/seconds;
}
Number CpuPercent(uint64_t now, uint64_t before, double seconds, unsigned logical) noexcept {
    if(!logical) return {};
    auto rate=DeltaRate(now,before,seconds);
    if(!rate) return {};
    return std::clamp(*rate/(100000.0*logical),0.0,100.0);
}
std::optional<GpuEngine> ParseGpuEngine(std::wstring_view name, double value) {
    if(!std::isfinite(value)||value<0) return {};
    const auto luid=name.find(L"_luid_");
    const auto phys=name.find(L"_phys_",luid);
    const auto eng=name.find(L"_eng_",phys);
    const auto type=name.find(L"_engtype_",eng);
    if(!name.starts_with(L"pid_") || luid==name.npos || phys==name.npos || eng==name.npos || type==name.npos) return {};
    try {
        const auto pidText=std::wstring(name.substr(4,luid-4));
        size_t used=0;
        const auto raw=std::stoul(pidText,&used);
        if(used!=pidText.size()||pidText.empty()||pidText.find_first_not_of(L"0123456789")!=pidText.npos||raw>UINT32_MAX) return {};
        auto kind=std::wstring(name.substr(type+9));
        const auto suffix=kind.find(L'#');
        if(suffix!=kind.npos)kind.resize(suffix);
        auto adapter=std::wstring(name.substr(luid+1,phys-luid-1));for(auto& ch:adapter)ch=static_cast<wchar_t>(towlower(ch));
        auto engine=std::wstring(name.substr(eng+5,type-eng-5));
        auto kindKey=kind;for(auto& ch:kindKey)ch=static_cast<wchar_t>(towlower(ch));
        auto physical=std::wstring(name.substr(phys+6,eng-phys-6));
        if(physical.empty()||engine.empty()||kind.empty())return {};
        auto key=adapter+L"|"+physical+L"|"+engine+L"|"+kindKey;
        return GpuEngine{std::move(key),std::move(adapter),std::move(kind),static_cast<uint32_t>(raw),value};
    } catch(...) { return {}; }
}
std::map<std::wstring,double> AggregateGpu(const std::vector<GpuEngine>& engines) {
    std::map<std::pair<uint32_t,std::wstring>,double> byProcess;
    for(const auto& e:engines)byProcess[{e.pid,e.key}]+=e.usage;
    std::map<std::wstring,double> byEngine;
    for(const auto& [k,v]:byProcess)byEngine[k.second]+=v;
    std::map<std::wstring,double> output;
    for(const auto& e:engines){
        auto it=byEngine.find(e.key);
        if(it==byEngine.end())continue;
        output[e.adapter]=std::max(output[e.adapter],std::clamp(it->second,0.0,100.0));
    }
    return output;
}
std::map<uint32_t,double> AggregateProcessGpu(const std::vector<GpuEngine>& engines){
    std::map<std::pair<uint32_t,std::wstring>,double> byMotor;
    for(const auto& e:engines) byMotor[{e.pid,e.key}]+=e.usage;
    std::map<uint32_t,double> out;
    for(const auto& [id,v]:byMotor) out[id.first]=std::max(out[id.first],std::clamp(v,0.0,100.0));
    return out;
}
std::wstring FormatNumber(double v,int precision){
    if(!std::isfinite(v))return L"—";
    wchar_t buffer[64]{};
    swprintf_s(buffer,L"%.*f",precision,v);
    return buffer;
}
std::wstring FormatBytes(double v){
    if(!std::isfinite(v)||v<0) return L"—";
    const wchar_t* units[]={L"B",L"KiB",L"MiB",L"GiB",L"TiB",L"PiB"};
    int i=0; while(v>=1024.0 && i<5){v/=1024.0;++i;}
    return FormatNumber(v,i==0?0:1)+L" "+units[i];
}
std::wstring FormatRate(Number v){return v?FormatBytes(*v)+L"/s":L"—";}
std::wstring FormatMetric(Number v,std::wstring_view unit){
    if(!v) return L"—";
    if(unit==L"B") return FormatBytes(*v);
    if(unit==L"B/s") return FormatRate(v);
    if(unit==L"%") return FormatNumber(*v,1)+L"%";
    if(unit==L"Mbps"){const int p=std::abs(*v-std::round(*v))<1e-6?0:1;return FormatNumber(*v,p)+L" Mbps";}
    const int precision=(unit==L"RPM"||unit==L"MHz"||unit==L"count")?0:(unit==L"V"?3:1);
    return FormatNumber(*v,precision)+L" "+std::wstring(unit);
}
std::wstring FormatDuration(uint64_t s){
    const auto days=s/86400; s%=86400;
    std::wstring prefix=days?std::to_wstring(days)+ui::Localizer::T(L"g")+L" ":L"";
    wchar_t out[24]{}; swprintf_s(out,L"%02llu:%02llu:%02llu",s/3600,s/60%60,s%60);return prefix+out;
}
std::wstring FormatTime(){
    SYSTEMTIME t{}; GetLocalTime(&t); wchar_t b[24]{}; swprintf_s(b,L"%02u:%02u:%02u",t.wHour,t.wMinute,t.wSecond); return b;
}
}


