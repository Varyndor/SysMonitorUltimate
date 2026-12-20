#include "history.hpp"
#include "../ui/localization.hpp"
#include <windows.h>
#include <fstream>
#include <array>
#include <iomanip>
#include <limits>
namespace sysmon {
namespace {
std::string Utf8(std::wstring_view s){
    if(s.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
    std::string result(n,'\0');WideCharToMultiByte(CP_UTF8,0,s.data(),static_cast<int>(s.size()),result.data(),n,nullptr,nullptr);return result;
}
int64_t Stamp(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
std::vector<std::pair<std::wstring,Number>> Series(const Snapshot& s) {
    return {{L"CPU",s.cpu},{L"RAM",s.ram},{L"GPU",s.gpu},{L"Disk",s.disk},{L"İndirme",s.download},{L"Yükleme",s.upload},{L"Okuma",s.read},{L"Yazma",s.write}};
}
std::string Quote(std::wstring_view text){
    std::string value=Utf8(text),result="\"";
    for(char c:value){if(c=='"')result+='"';result+=c;}result+='"';return result;
}
}
std::wstring HistoryMetricKey(const Reading& r){return r.entity+L" · "+r.label;}
std::filesystem::path DataPath(){
    wchar_t b[32768]{};DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",b,32768);
    auto path= n&&n<32768?std::filesystem::path(b)/L"SysMonitorUltimate":std::filesystem::temp_directory_path()/L"SysMonitorUltimate";
    std::error_code error;std::filesystem::create_directories(path,error);return path;
}
HistoryWriter::HistoryWriter(){
    auto path=DataPath()/L"history.sqlite";
    if(sqlite3_open16(path.c_str(),&db_)!=SQLITE_OK){status_=L"Geçmiş veritabanı açılamadı";return;}
    sqlite3_busy_timeout(db_,1000);
    const char* schema="PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; CREATE TABLE IF NOT EXISTS samples (t INTEGER NOT NULL, metric TEXT NOT NULL, value REAL, PRIMARY KEY(t,metric)); CREATE INDEX IF NOT EXISTS samples_metric_time ON samples(metric,t); CREATE TABLE IF NOT EXISTS rollups(bucket INTEGER NOT NULL,metric TEXT NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric)); CREATE INDEX IF NOT EXISTS rollup_metric_time ON rollups(metric,bucket); CREATE TABLE IF NOT EXISTS hourly(bucket INTEGER NOT NULL,metric TEXT NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric)); CREATE INDEX IF NOT EXISTS hourly_metric_time ON hourly(metric,bucket); PRAGMA max_page_count=524288;";
    if(sqlite3_exec(db_,schema,nullptr,nullptr,nullptr)!=SQLITE_OK){status_=L"Geçmiş şeması erişilemedi";return;}
    if(sqlite3_prepare_v2(db_,"INSERT OR REPLACE INTO samples(t,metric,value) VALUES(?,?,?)",-1,&statement_,nullptr)!=SQLITE_OK){status_=L"Geçmiş hazırlığı başarısız";return;}
    if(sqlite3_prepare_v2(db_,"INSERT INTO rollups(bucket,metric,sum,count,lo,hi) VALUES(?,?,?,1,?,?) ON CONFLICT(bucket,metric) DO UPDATE SET sum=sum+excluded.sum,count=count+1,lo=MIN(lo,excluded.lo),hi=MAX(hi,excluded.hi)",-1,&rollup_,nullptr)!=SQLITE_OK){status_=L"SQLite · ham kayıt; özet desteklenmedi";return;}
    sqlite3_prepare_v2(db_,"INSERT INTO hourly(bucket,metric,sum,count,lo,hi) VALUES(?,?,?,1,?,?) ON CONFLICT(bucket,metric) DO UPDATE SET sum=sum+excluded.sum,count=count+1,lo=MIN(lo,excluded.lo),hi=MAX(hi,excluded.hi)",-1,&hourly_,nullptr);
    status_=L"SQLite · 24 saat ham / 30 gün özet / 365 gün saatlik";
}
HistoryWriter::~HistoryWriter(){if(statement_)sqlite3_finalize(statement_);if(rollup_)sqlite3_finalize(rollup_);if(hourly_)sqlite3_finalize(hourly_);if(db_)sqlite3_close(db_);}
void HistoryWriter::Record(const Snapshot& s){
    if(!statement_)return;
    auto now=Stamp();if(sqlite3_exec(db_,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK){status_=L"Geçmiş yazımı bekliyor";return;}
    bool success=true;
    auto series=Series(s);for(auto& r:s.readings){auto key=HistoryMetricKey(r);auto old=lastSensorSample_.find(key);if(old==lastSensorSample_.end()||r.sampledAt-old->second>=5){series.emplace_back(key,r.value);lastSensorSample_[key]=r.sampledAt;}}
    for(auto& [name,value]:series){
        sqlite3_bind_int64(statement_,1,now);
        auto metric=Utf8(name);sqlite3_bind_text(statement_,2,metric.c_str(),static_cast<int>(metric.size()),SQLITE_TRANSIENT);
        if(value)sqlite3_bind_double(statement_,3,*value);else sqlite3_bind_null(statement_,3);
        if(sqlite3_step(statement_)!=SQLITE_DONE)success=false;
        sqlite3_reset(statement_);sqlite3_clear_bindings(statement_);
        if(value&&rollup_){sqlite3_bind_int64(rollup_,1,(now/60000)*60000);sqlite3_bind_text(rollup_,2,metric.c_str(),static_cast<int>(metric.size()),SQLITE_TRANSIENT);sqlite3_bind_double(rollup_,3,*value);sqlite3_bind_double(rollup_,4,*value);sqlite3_bind_double(rollup_,5,*value);if(sqlite3_step(rollup_)!=SQLITE_DONE)success=false;sqlite3_reset(rollup_);sqlite3_clear_bindings(rollup_);}
        if(value&&hourly_){sqlite3_bind_int64(hourly_,1,(now/3600000)*3600000);sqlite3_bind_text(hourly_,2,metric.c_str(),static_cast<int>(metric.size()),SQLITE_TRANSIENT);sqlite3_bind_double(hourly_,3,*value);sqlite3_bind_double(hourly_,4,*value);sqlite3_bind_double(hourly_,5,*value);if(sqlite3_step(hourly_)!=SQLITE_DONE)success=false;sqlite3_reset(hourly_);sqlite3_clear_bindings(hourly_);}
    }
    if(sqlite3_exec(db_,success?"COMMIT":"ROLLBACK",nullptr,nullptr,nullptr)!=SQLITE_OK)success=false;
    status_=success?(rollup_?L"SQLite · yerel ölçüm geçmişi":L"SQLite · 24 saat ham"):L"Geçmiş yazım hatası";
    if(++count_%120==1)sqlite3_exec(db_,"DELETE FROM samples WHERE t < ((CAST(strftime('%s','now') AS INTEGER)-86400)*1000); DELETE FROM rollups WHERE bucket < ((CAST(strftime('%s','now') AS INTEGER)-2592000)*1000); DELETE FROM hourly WHERE bucket < ((CAST(strftime('%s','now') AS INTEGER)-31536000)*1000)",nullptr,nullptr,nullptr);
}
bool HistoryWriter::Clear(){
    if(!db_){status_=L"Geçmiş veritabanı açık değil";return false;}
    if(sqlite3_exec(db_,"BEGIN IMMEDIATE; DELETE FROM samples; DELETE FROM rollups; DELETE FROM hourly; COMMIT;",nullptr,nullptr,nullptr)!=SQLITE_OK){
        sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);status_=L"Geçmiş temizlenemedi";return false;
    }
    sqlite3_exec(db_,"PRAGMA wal_checkpoint(TRUNCATE)",nullptr,nullptr,nullptr);
    sqlite3_exec(db_,"VACUUM",nullptr,nullptr,nullptr);
    lastSensorSample_.clear();count_=0;status_=L"SQLite · geçmiş temizlendi";return true;
}
std::map<std::wstring,std::vector<Point>> HistoryWriter::Restored(int seconds,std::wstring_view detail)const{
    std::map<std::wstring,std::vector<Point>> result;if(!db_)return result;
    sqlite3_stmt* q{};auto now=Stamp();const bool aggregated=seconds>900;
    std::string sql;
    if(aggregated){
        sql="SELECT MIN(bucket),metric,SUM(sum)/SUM(count),MIN(lo),MAX(hi) FROM ";
        sql+=seconds>2592000?"hourly":"rollups";
        sql+=" WHERE bucket>=? AND (metric IN ('CPU','RAM','GPU','Disk','İndirme','Yükleme','Okuma','Yazma') OR metric=?) GROUP BY bucket/?,metric ORDER BY MIN(bucket)";
    }else sql="SELECT t,metric,value FROM samples WHERE t>=? AND (metric IN ('CPU','RAM','GPU','Disk','İndirme','Yükleme','Okuma','Yazma') OR metric=?) ORDER BY t";
    if(sqlite3_prepare_v2(db_,sql.c_str(),-1,&q,nullptr)!=SQLITE_OK)return result;
    sqlite3_bind_int64(q,1,now-static_cast<int64_t>(seconds)*1000);
    auto key=Utf8(detail);sqlite3_bind_text(q,2,key.c_str(),static_cast<int>(key.size()),SQLITE_TRANSIENT);
    const int64_t bucket=std::max<int64_t>(seconds>2592000?3600000:60000,static_cast<int64_t>(seconds)/600*1000);
    if(aggregated)sqlite3_bind_int64(q,3,bucket);
    double current=std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    while(sqlite3_step(q)==SQLITE_ROW){
        auto* name=static_cast<const wchar_t*>(sqlite3_column_text16(q,1));if(!name)continue;
        auto t=sqlite3_column_int64(q,0);double at=current-static_cast<double>(now-t)/1000.0;
        auto& points=result[name];
        if(!points.empty()&&at-points.back().time>(aggregated?double(bucket)/1000*1.6:15.0))points.push_back({points.back().time+0.001,{}});
        Number value;if(sqlite3_column_type(q,2)!=SQLITE_NULL)value=sqlite3_column_double(q,2);
        points.push_back({at,value});
        if(aggregated){points.push_back({at+0.001,sqlite3_column_double(q,3)});points.push_back({at+0.002,sqlite3_column_double(q,4)});}
    }sqlite3_finalize(q);return result;
}
bool ExportSnapshot(const Snapshot& s,const Inventory& inventory,std::filesystem::path& path){
    auto directory=DataPath()/L"exports";std::error_code error;std::filesystem::create_directories(directory,error);
    path=directory/(L"SysMonitor-"+std::to_wstring(Stamp())+L".csv");
    std::ofstream stream(path,std::ios::binary);if(!stream)return false;
    stream<<"\xEF\xBB\xBF"<<"category,device,metric,value,unit,source\n";
    auto tr=[](std::wstring_view text){return ui::Localizer::T(text);};
    for(const auto& [name,value]:Series(s))stream<<"Live,,"
      <<Quote(tr(name))<<","<<Quote(value?FormatNumber(*value):L"")<<",,Runtime\n";
    for(const auto& r:s.readings)stream<<Quote(tr(r.entity))<<",,"<<Quote(tr(r.label))<<","<<Quote(r.value?FormatNumber(*r.value):L"")<<","<<Quote(r.unit)<<","<<Quote(r.source)<<"\n";
    for(const auto& [page,groups]:inventory.pages)for(const auto& group:groups)for(const auto& [label,value]:group.fields){
        if(label==L"Command"||label==L"PathName"||label==L"DeviceID"||label==L"PNPDeviceID"||label==L"IPAddress")continue;
        stream<<Quote(tr(page))<<","<<Quote(tr(group.name))<<","<<Quote(tr(label))<<","<<Quote(tr(value))<<",,Inventory\n";
    }
    return static_cast<bool>(stream);
}
bool ExportReport(const Snapshot& snapshot,const Inventory& inventory,std::wstring_view format,std::filesystem::path& path){
    const bool json=format==L"JSON"||format==L"json";
    if(!json&&format!=L"HTML"&&format!=L"html")return false;
    auto directory=DataPath()/L"exports";std::error_code error;std::filesystem::create_directories(directory,error);
    path=directory/(L"SysMonitor-"+std::to_wstring(Stamp())+(json?L".json":L".html"));
    std::ofstream out(path,std::ios::binary);if(!out)return false;
    auto escape=[&](std::wstring_view input){
        std::string result;for(unsigned char c:Utf8(input)){
            if(json){
                if(c=='"'||c=='\\'){result+='\\';result+=static_cast<char>(c);}
                else if(c<32){constexpr char hex[]="0123456789abcdef";result+="\\u00";result+=hex[c>>4];result+=hex[c&15];}
                else result+=static_cast<char>(c);
            }else{
                switch(c){case '&':result+="&amp;";break;case '<':result+="&lt;";break;case '>':result+="&gt;";break;case '"':result+="&quot;";break;default:result+=static_cast<char>(c);}
            }
        }return result;
    };
    auto tr=[](std::wstring_view text){return ui::Localizer::T(text);};
    if(json){
        out<<"{\n  \"timestamp_ms\":"<<Stamp()<<",\n  \"readings\":[\n";bool first=true;
        for(auto& r:snapshot.readings){
            if(!first)out<<",\n";first=false;
            out<<"    {\"category\":\""<<escape(tr(r.entity))<<"\",\"metric\":\""<<escape(tr(r.label))<<"\",\"unit\":\""<<escape(r.unit)<<"\",\"source\":\""<<escape(r.source)<<"\",\"value\":";
            if(r.value&&std::isfinite(*r.value))out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<*r.value;else out<<"null";out<<"}";
        }
        out<<"\n  ],\n  \"inventory\":[\n";
    }else{
        out<<"<!doctype html><html lang=\""<<(ui::Localizer::Language()==L"en"?"en":"tr")<<"\"><meta charset=\"utf-8\"><title>SysMonitor Ultimate</title><style>body{font:14px Segoe UI,sans-serif;background:#f2f4f9;color:#151e33;max-width:1100px;margin:40px auto;padding:20px}section{background:white;padding:18px;margin:18px 0;border-radius:14px}table{width:100%;border-collapse:collapse;table-layout:fixed}td,th{padding:8px;text-align:left;border-bottom:1px solid #e2e7f1;overflow-wrap:anywhere}th{color:#505c79}h1,h2,h3{margin:10px 0}h1{font-size:30px}</style><h1>SysMonitor Ultimate</h1><p>"<<escape(FormatTime())<<" &middot; "<<escape(tr(L"Sistem raporu"))<<"</p><section><h2>"<<escape(tr(L"Canlı ölçümler"))<<"</h2><table><thead><tr><th>"<<escape(tr(L"Kategori"))<<"</th><th>"<<escape(tr(L"Metrik"))<<"</th><th>"<<escape(tr(L"Değer"))<<"</th><th>"<<escape(tr(L"Kaynak"))<<"</th></tr></thead><tbody>";
        for(auto& r:snapshot.readings)out<<"<tr><td>"<<escape(tr(r.entity))<<"</td><td>"<<escape(tr(r.label))<<"</td><td>"<<escape(tr(FormatMetric(r.value,r.unit)))<<"</td><td>"<<escape(r.source)<<"</td></tr>";
        out<<"</tbody></table></section><h2>"<<escape(tr(L"Sistem envanteri"))<<"</h2>";
    }
    bool firstGroup=true;
    for(auto& [page,groups]:inventory.pages)for(auto& group:groups){
        if(json){if(!firstGroup)out<<",\n";firstGroup=false;out<<"    {\"category\":\""<<escape(tr(page))<<"\",\"device\":\""<<escape(tr(group.name))<<"\",\"fields\":{";}
        else out<<"<section><h3>"<<escape(tr(page))<< " &middot; "<<escape(tr(group.name))<<"</h3><table>";
        bool firstField=true;
        for(auto& [label,value]:group.fields){
            if(label==L"Command"||label==L"PathName"||label==L"DeviceID"||label==L"PNPDeviceID"||label==L"IPAddress")continue;
            if(json){if(!firstField)out<<",";firstField=false;out<<"\""<<escape(tr(label))<<"\":\""<<escape(tr(value))<<"\"";}
            else out<<"<tr><td>"<<escape(tr(label))<<"</td><td>"<<escape(tr(value))<<"</td></tr>";
        }
        out<<(json?"}}":"</table></section>");
    }
    out<<(json?"\n  ]\n}\n":"</html>");
    return static_cast<bool>(out);
}

}



