#include "history.hpp"
#include "../ui/localization.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <limits>
#include <unordered_map>
#include <vector>
namespace sysmon {
namespace {
constexpr double kSensorSampleSeconds=30.0;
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
    std::string value=Utf8(text);
    const auto first=value.find_first_not_of(" \t\r\n");
    if((first!=std::string::npos&&std::string_view("=+-@").find(value[first])!=std::string_view::npos)||
       (!value.empty()&&(value[0]=='\t'||value[0]=='\r'||value[0]=='\n')))value.insert(value.begin(),'\'');
    std::ranges::replace(value,'\n',' ');
    std::ranges::replace(value,'\r',' ');
    std::string result="\"";
    for(char c:value){if(c=='"')result+='"';result+=c;}
    result+='"';return result;
}
bool SensitiveField(std::wstring_view label){
    if(label.starts_with(L"OEM dizesi "))return true;
    static constexpr std::wstring_view kBlocked[]={
        L"Command",L"PathName",L"DeviceID",L"PNPDeviceID",
        L"IPAddress",L"IPSubnet",L"DefaultIPGateway",L"DNSServerSearchOrder",
        L"Mesaj",L"Message",L"SerialNumber",L"AssetTag",L"SMBIOSSerialNumber",
        L"PhysicalAddress",L"MACAddress",L"UUID",L"IdentifyingNumber",L"SMBIOSAssetTag",
        L"VolumeSerialNumber",L"ProcessorId",L"CSName",L"UserName",L"Domain",L"Workgroup",
        L"DHCPServer",L"DNSDomain",L"SSID",L"InstalledBy",L"PortName",L"Yol",L"Tag",L"SBDS seri numarası"};
    return std::ranges::any_of(kBlocked,[&](std::wstring_view field){
        return CompareStringOrdinal(label.data(),static_cast<int>(label.size()),field.data(),static_cast<int>(field.size()),TRUE)==CSTR_EQUAL;
    });
}
std::wstring ExportGroupName(const Group& group){
    for(const auto& [label,value]:group.fields){
        if(SensitiveField(label)&&!value.empty()&&group.name.ends_with(L" · "+value))
            return group.name.substr(0,group.name.size()-value.size()-3);
    }
    return group.name;
}
std::wstring ExportReadingLabel(const Reading& reading){
    // Wi-Fi readings contain the current SSID between the prefix and metric name.
    if(reading.entity==L"Ağ"&&reading.label.starts_with(L"Wi-Fi · ")){
        const auto metric=reading.label.rfind(L" · ");
        if(metric>6&&metric!=std::wstring::npos)return L"Wi-Fi"+reading.label.substr(metric);
    }
    return reading.label;
}
std::filesystem::path UniqueExportPath(const std::filesystem::path& directory,std::wstring_view extension){
    auto base=directory/(L"SysMonitor-"+std::to_wstring(Stamp()));
    auto candidate=base;candidate+=std::wstring(extension);
    std::error_code ec;int suffix=1;
    while(std::filesystem::exists(candidate,ec)&&!ec){
        candidate=base;candidate+=L"-"+std::to_wstring(suffix++);candidate+=std::wstring(extension);
    }
    return candidate;
}
int64_t MetricId(sqlite3_stmt* select,sqlite3_stmt* insert,std::unordered_map<std::wstring,int64_t>& cache,std::wstring_view name){
    const std::wstring key(name);
    if(auto it=cache.find(key);it!=cache.end())return it->second;
    auto utf8=Utf8(name);
    int64_t id=-1;
    sqlite3_bind_text(select,1,utf8.c_str(),static_cast<int>(utf8.size()),SQLITE_TRANSIENT);
    if(sqlite3_step(select)==SQLITE_ROW)id=sqlite3_column_int64(select,0);
    sqlite3_reset(select);sqlite3_clear_bindings(select);
    if(id<0){
        sqlite3_bind_text(insert,1,utf8.c_str(),static_cast<int>(utf8.size()),SQLITE_TRANSIENT);
        sqlite3_step(insert);
        sqlite3_reset(insert);sqlite3_clear_bindings(insert);
        sqlite3_bind_text(select,1,utf8.c_str(),static_cast<int>(utf8.size()),SQLITE_TRANSIENT);
        if(sqlite3_step(select)==SQLITE_ROW)id=sqlite3_column_int64(select,0);
        sqlite3_reset(select);sqlite3_clear_bindings(select);
    }
    if(id>=0)cache.emplace(key,id);
    return id;
}
}
void PruneOldFiles(const std::filesystem::path& directory,size_t keepNewest,uint64_t maxTotalBytes){
    std::error_code ec;
    if(!std::filesystem::is_directory(directory,ec)||ec)return;
    struct Entry{std::filesystem::path path;std::filesystem::file_time_type time;uint64_t size;};
    std::vector<Entry> entries;
    for(const auto& e:std::filesystem::directory_iterator(directory,ec)){
        if(ec)break;
        std::error_code fileEc;
        if(!e.is_regular_file(fileEc)||fileEc)continue;
        auto size=e.file_size(fileEc);if(fileEc)continue;
        auto time=e.last_write_time(fileEc);if(fileEc)continue;
        entries.push_back({e.path(),time,size});
    }
    std::ranges::sort(entries,[](const Entry& a,const Entry& b){return a.time>b.time;});
    uint64_t total=0;
    for(size_t i=0;i<entries.size();++i){
        total+=entries[i].size;
        if(i<keepNewest&&total<=maxTotalBytes)continue;
        std::error_code removeEc;std::filesystem::remove(entries[i].path,removeEc);
    }
}
std::wstring HistoryMetricKey(const Reading& r){return ReadingKey(r);}
std::filesystem::path DataPath(){
    const DWORD capacity=GetEnvironmentVariableW(L"LOCALAPPDATA",nullptr,0);
    std::wstring buffer(capacity,L'\0');
    const DWORD n=capacity?GetEnvironmentVariableW(L"LOCALAPPDATA",buffer.data(),capacity):0;
    auto path= n&&n<capacity?std::filesystem::path(std::wstring_view(buffer.data(),n))/L"SysMonitorUltimate":std::filesystem::temp_directory_path()/L"SysMonitorUltimate";
    std::error_code error;std::filesystem::create_directories(path,error);return path;
}
HistoryWriter::HistoryWriter(){
    auto path=DataPath()/L"history.sqlite";
    if(sqlite3_open16(path.c_str(),&db_)!=SQLITE_OK){status_=L"Geçmiş veritabanı açılamadı";return;}
    sqlite3_busy_timeout(db_,1000);
    const auto exec=[&](const char* sql){return sqlite3_exec(db_,sql,nullptr,nullptr,nullptr)==SQLITE_OK;};
    if(!exec("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA auto_vacuum=INCREMENTAL; BEGIN IMMEDIATE;")){
        status_=L"Geçmiş şeması erişilemedi";return;
    }
    int userVersion=-1;
    if(sqlite3_stmt* v=nullptr;sqlite3_prepare_v2(db_,"PRAGMA user_version",-1,&v,nullptr)==SQLITE_OK){
        if(sqlite3_step(v)==SQLITE_ROW)userVersion=sqlite3_column_int(v,0);
        sqlite3_finalize(v);
    }
    bool migrated=false;
    if(userVersion==0){
        bool legacy=false;
        if(sqlite3_stmt* q=nullptr;sqlite3_prepare_v2(db_,"SELECT 1 FROM pragma_table_info('samples') WHERE name='metric'",-1,&q,nullptr)==SQLITE_OK){
            legacy=sqlite3_step(q)==SQLITE_ROW;
            sqlite3_finalize(q);
        }
        if(legacy){
            const char* migrate=
                "CREATE TABLE IF NOT EXISTS metrics(id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL UNIQUE);"
                "CREATE TABLE samples_new(t INTEGER NOT NULL, metric_id INTEGER NOT NULL, value REAL, PRIMARY KEY(t,metric_id)) WITHOUT ROWID;"
                "INSERT OR IGNORE INTO metrics(name) SELECT DISTINCT metric FROM samples;"
                "INSERT OR REPLACE INTO samples_new(t,metric_id,value) SELECT s.t, m.id, s.value FROM samples s JOIN metrics m ON m.name = s.metric;"
                "DROP TABLE samples;"
                "ALTER TABLE samples_new RENAME TO samples;"
                "CREATE TABLE IF NOT EXISTS rollups(bucket INTEGER NOT NULL,metric TEXT NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric));"
                "CREATE TABLE IF NOT EXISTS hourly(bucket INTEGER NOT NULL,metric TEXT NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric));"
                "INSERT OR IGNORE INTO metrics(name) SELECT DISTINCT metric FROM rollups;"
                "INSERT OR IGNORE INTO metrics(name) SELECT DISTINCT metric FROM hourly;"
                "CREATE TABLE rollups_new(bucket INTEGER NOT NULL,metric_id INTEGER NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric_id)) WITHOUT ROWID;"
                "CREATE TABLE hourly_new(bucket INTEGER NOT NULL,metric_id INTEGER NOT NULL,sum REAL NOT NULL,count INTEGER NOT NULL,lo REAL NOT NULL,hi REAL NOT NULL,PRIMARY KEY(bucket,metric_id)) WITHOUT ROWID;"
                "INSERT INTO rollups_new SELECT r.bucket,m.id,r.sum,r.count,r.lo,r.hi FROM rollups r JOIN metrics m ON m.name=r.metric;"
                "INSERT INTO hourly_new SELECT r.bucket,m.id,r.sum,r.count,r.lo,r.hi FROM hourly r JOIN metrics m ON m.name=r.metric;"
                "DROP TABLE rollups; ALTER TABLE rollups_new RENAME TO rollups;"
                "DROP TABLE hourly; ALTER TABLE hourly_new RENAME TO hourly;";
            if(!exec(migrate)){
                sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);
                status_=L"Geçmiş şeması yükseltilemedi";return;
            }
            migrated=true;
        }
    }else if(userVersion!=1){
        exec("ROLLBACK");status_=L"Geçmiş şeması erişilemedi";return;
    }
    const char* schema=
        "CREATE TABLE IF NOT EXISTS metrics(id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL UNIQUE);"
        "CREATE TABLE IF NOT EXISTS samples(t INTEGER NOT NULL, metric_id INTEGER NOT NULL, value REAL, PRIMARY KEY(t,metric_id)) WITHOUT ROWID;"
        "CREATE TABLE IF NOT EXISTS rollups(bucket INTEGER NOT NULL, metric_id INTEGER NOT NULL, sum REAL NOT NULL, count INTEGER NOT NULL, lo REAL NOT NULL, hi REAL NOT NULL, PRIMARY KEY(bucket,metric_id)) WITHOUT ROWID;"
        "CREATE TABLE IF NOT EXISTS hourly(bucket INTEGER NOT NULL, metric_id INTEGER NOT NULL, sum REAL NOT NULL, count INTEGER NOT NULL, lo REAL NOT NULL, hi REAL NOT NULL, PRIMARY KEY(bucket,metric_id)) WITHOUT ROWID;"
        "PRAGMA user_version=1; COMMIT;";
    if(!exec(schema)){exec("ROLLBACK");status_=L"Geçmiş şeması erişilemedi";return;}
    if(migrated)exec("PRAGMA auto_vacuum=INCREMENTAL; VACUUM;");
    exec("PRAGMA max_page_count=524288;");
    if(sqlite3_prepare_v2(db_,"INSERT OR IGNORE INTO samples(t,metric_id,value) VALUES(?,?,?)",-1,&statement_,nullptr)!=SQLITE_OK){status_=L"Geçmiş hazırlığı başarısız";return;}
    if(sqlite3_prepare_v2(db_,"SELECT id FROM metrics WHERE name=?",-1,&metricId_,nullptr)!=SQLITE_OK){status_=L"Geçmiş hazırlığı başarısız";return;}
    if(sqlite3_prepare_v2(db_,"INSERT OR IGNORE INTO metrics(name) VALUES(?)",-1,&metricInsert_,nullptr)!=SQLITE_OK){status_=L"Geçmiş hazırlığı başarısız";return;}
    if(sqlite3_prepare_v2(db_,"INSERT INTO rollups(bucket,metric_id,sum,count,lo,hi) VALUES(?,?,?,1,?,?) ON CONFLICT(bucket,metric_id) DO UPDATE SET sum=sum+excluded.sum,count=count+1,lo=MIN(lo,excluded.lo),hi=MAX(hi,excluded.hi)",-1,&rollup_,nullptr)!=SQLITE_OK){status_=L"SQLite · ham kayıt; özet desteklenmedi";return;}
    sqlite3_prepare_v2(db_,"INSERT INTO hourly(bucket,metric_id,sum,count,lo,hi) VALUES(?,?,?,1,?,?) ON CONFLICT(bucket,metric_id) DO UPDATE SET sum=sum+excluded.sum,count=count+1,lo=MIN(lo,excluded.lo),hi=MAX(hi,excluded.hi)",-1,&hourly_,nullptr);
    status_=L"SQLite · 24 saat ham / 30 gün özet / 365 gün saatlik";
}
HistoryWriter::~HistoryWriter(){for(auto* stmt:{statement_,rollup_,hourly_,metricId_,metricInsert_})if(stmt)sqlite3_finalize(stmt);if(db_)sqlite3_close(db_);}
void HistoryWriter::Record(const Snapshot& s){
    if(!statement_||!metricId_||!metricInsert_)return;
    auto now=Stamp();if(sqlite3_exec(db_,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK){status_=L"Geçmiş yazımı bekliyor";return;}
    bool success=true;
    std::unordered_map<std::wstring,double> sampled;
    auto series=Series(s);for(const auto& r:s.readings){const auto key=ReadingKey(r);auto old=lastSensorSample_.find(key);if((old==lastSensorSample_.end()||r.sampledAt-old->second>=kSensorSampleSeconds)&&sampled.emplace(key,r.sampledAt).second){series.emplace_back(key,r.value);}}
    for(auto& [name,value]:series){
        const auto id=MetricId(metricId_,metricInsert_,metricIds_,name);
        if(id<0){success=false;continue;}
        sqlite3_bind_int64(statement_,1,now);
        sqlite3_bind_int64(statement_,2,id);
        if(value&&!std::isfinite(*value))value.reset();
        if(value)sqlite3_bind_double(statement_,3,*value);else sqlite3_bind_null(statement_,3);
        if(sqlite3_step(statement_)!=SQLITE_DONE)success=false;
        const bool inserted=sqlite3_changes(db_)>0;
        sqlite3_reset(statement_);sqlite3_clear_bindings(statement_);
        if(!inserted)continue;
        if(value&&rollup_){sqlite3_bind_int64(rollup_,1,(now/60000)*60000);sqlite3_bind_int64(rollup_,2,id);sqlite3_bind_double(rollup_,3,*value);sqlite3_bind_double(rollup_,4,*value);sqlite3_bind_double(rollup_,5,*value);if(sqlite3_step(rollup_)!=SQLITE_DONE)success=false;sqlite3_reset(rollup_);sqlite3_clear_bindings(rollup_);}
        if(value&&hourly_){sqlite3_bind_int64(hourly_,1,(now/3600000)*3600000);sqlite3_bind_int64(hourly_,2,id);sqlite3_bind_double(hourly_,3,*value);sqlite3_bind_double(hourly_,4,*value);sqlite3_bind_double(hourly_,5,*value);if(sqlite3_step(hourly_)!=SQLITE_DONE)success=false;sqlite3_reset(hourly_);sqlite3_clear_bindings(hourly_);}
    }
    if(success)success=sqlite3_exec(db_,"COMMIT",nullptr,nullptr,nullptr)==SQLITE_OK;
    if(!success){
        sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);
        metricIds_.clear();
    }else for(const auto& [key,time]:sampled)lastSensorSample_[key]=time;
    status_=success?(rollup_?L"SQLite · yerel ölçüm geçmişi":L"SQLite · 24 saat ham"):L"Geçmiş yazım hatası";
    if(++count_%120==1)sqlite3_exec(db_,"DELETE FROM samples WHERE t < ((CAST(strftime('%s','now') AS INTEGER)-86400)*1000); DELETE FROM rollups WHERE bucket < ((CAST(strftime('%s','now') AS INTEGER)-2592000)*1000); DELETE FROM hourly WHERE bucket < ((CAST(strftime('%s','now') AS INTEGER)-31536000)*1000); PRAGMA incremental_vacuum(2000);",nullptr,nullptr,nullptr);
}
bool HistoryWriter::Clear(){
    if(!db_){status_=L"Geçmiş veritabanı açık değil";return false;}
    if(sqlite3_exec(db_,"BEGIN IMMEDIATE; DELETE FROM samples; DELETE FROM rollups; DELETE FROM hourly; COMMIT;",nullptr,nullptr,nullptr)!=SQLITE_OK){
        sqlite3_exec(db_,"ROLLBACK",nullptr,nullptr,nullptr);status_=L"Geçmiş temizlenemedi";return false;
    }
    sqlite3_exec(db_,"PRAGMA wal_checkpoint(TRUNCATE)",nullptr,nullptr,nullptr);
    sqlite3_exec(db_,"PRAGMA incremental_vacuum",nullptr,nullptr,nullptr);
    lastSensorSample_.clear();count_=0;status_=L"SQLite · geçmiş temizlendi";return true;
}
std::map<std::wstring,std::vector<Point>> HistoryWriter::Restored(int seconds,std::wstring_view detail)const{
    std::map<std::wstring,std::vector<Point>> result;if(!db_)return result;
    sqlite3_stmt* q{};auto now=Stamp();const bool aggregated=seconds>900;
    std::string sql;
    if(aggregated){
        sql="SELECT MIN(r.bucket),m.name,SUM(r.sum)/SUM(r.count),MIN(r.lo),MAX(r.hi) FROM ";
        sql+=seconds>2592000?"hourly":"rollups";
        sql+=" r JOIN metrics m ON m.id=r.metric_id WHERE r.bucket>=? AND (m.name IN ('CPU','RAM','GPU','Disk','İndirme','Yükleme','Okuma','Yazma') OR m.name=?) GROUP BY r.bucket/?,r.metric_id ORDER BY MIN(r.bucket)";
    }else sql="SELECT s.t,m.name,s.value FROM samples s JOIN metrics m ON m.id=s.metric_id WHERE s.t>=? AND (m.name IN ('CPU','RAM','GPU','Disk','İndirme','Yükleme','Okuma','Yazma') OR m.name=?) ORDER BY s.t";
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
        const double gap=aggregated?double(bucket)/1000*1.6:(std::wstring_view(name).find(L" · ")!=std::wstring_view::npos?95.0:15.0);
        if(!points.empty()&&at-points.back().time>gap)points.push_back({points.back().time+0.001,{}});
        Number value;if(sqlite3_column_type(q,2)!=SQLITE_NULL)value=sqlite3_column_double(q,2);
        points.push_back({at,value});
        if(aggregated){points.push_back({at+0.001,sqlite3_column_double(q,3)});points.push_back({at+0.002,sqlite3_column_double(q,4)});}
    }sqlite3_finalize(q);return result;
}
bool ExportSnapshot(const Snapshot& s,const Inventory& inventory,std::filesystem::path& path){
    auto directory=DataPath()/L"exports";std::error_code error;std::filesystem::create_directories(directory,error);
    path=UniqueExportPath(directory,L".csv");
    std::ofstream stream(path,std::ios::binary);if(!stream)return false;
    stream<<"\xEF\xBB\xBF"<<"category,device,metric,value,unit,source\n";
    auto tr=[](std::wstring_view text){return ui::Localizer::T(text);};
    for(const auto& [name,value]:Series(s))stream<<"Live,,"
      <<Quote(tr(name))<<","<<Quote(value?FormatNumber(*value):L"")<<",,Runtime\n";
    for(const auto& r:s.readings)stream<<Quote(tr(r.entity))<<",,"<<Quote(tr(ExportReadingLabel(r)))<<","<<Quote(r.value?FormatNumber(*r.value):L"")<<","<<Quote(r.unit)<<","<<Quote(r.source)<<"\n";
    for(const auto& [page,groups]:inventory.pages)for(const auto& group:groups)for(const auto& [label,value]:group.fields){
        if(SensitiveField(label))continue;
        stream<<Quote(tr(page))<<","<<Quote(tr(ExportGroupName(group)))<<","<<Quote(tr(label))<<","<<Quote(tr(value))<<",,Inventory\n";
    }
    stream.flush();const bool ok=static_cast<bool>(stream);stream.close();
    PruneOldFiles(directory,20,64ull*1024*1024);
    return ok;
}
bool ExportReport(const Snapshot& snapshot,const Inventory& inventory,std::wstring_view format,std::filesystem::path& path){
    const bool json=format==L"JSON"||format==L"json";
    if(!json&&format!=L"HTML"&&format!=L"html")return false;
    auto directory=DataPath()/L"exports";std::error_code error;std::filesystem::create_directories(directory,error);
    path=UniqueExportPath(directory,json?L".json":L".html");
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
            out<<"    {\"category\":\""<<escape(tr(r.entity))<<"\",\"metric\":\""<<escape(tr(ExportReadingLabel(r)))<<"\",\"unit\":\""<<escape(r.unit)<<"\",\"source\":\""<<escape(r.source)<<"\",\"value\":";
            if(r.value&&std::isfinite(*r.value))out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<*r.value;else out<<"null";out<<"}";
        }
        out<<"\n  ],\n  \"inventory\":[\n";
    }else{
        out<<"<!doctype html><html lang=\""<<(ui::Localizer::IsEnglish()?"en":"tr")<<"\"><meta charset=\"utf-8\"><title>SysMonitor Ultimate</title><style>body{font:14px Segoe UI,sans-serif;background:#f2f4f9;color:#151e33;max-width:1100px;margin:40px auto;padding:20px}section{background:white;padding:18px;margin:18px 0;border-radius:14px}table{width:100%;border-collapse:collapse;table-layout:fixed}td,th{padding:8px;text-align:left;border-bottom:1px solid #e2e7f1;overflow-wrap:anywhere}th{color:#505c79}h1,h2,h3{margin:10px 0}h1{font-size:30px}</style><h1>SysMonitor Ultimate</h1><p>"<<escape(FormatTime())<<" &middot; "<<escape(tr(L"Sistem raporu"))<<"</p><section><h2>"<<escape(tr(L"Canlı ölçümler"))<<"</h2><table><thead><tr><th>"<<escape(tr(L"Kategori"))<<"</th><th>"<<escape(tr(L"Metrik"))<<"</th><th>"<<escape(tr(L"Değer"))<<"</th><th>"<<escape(tr(L"Kaynak"))<<"</th></tr></thead><tbody>";
        for(auto& r:snapshot.readings)out<<"<tr><td>"<<escape(tr(r.entity))<<"</td><td>"<<escape(tr(ExportReadingLabel(r)))<<"</td><td>"<<escape(tr(FormatMetric(r.value,r.unit)))<<"</td><td>"<<escape(r.source)<<"</td></tr>";
        out<<"</tbody></table></section><h2>"<<escape(tr(L"Sistem envanteri"))<<"</h2>";
    }
    bool firstGroup=true;
    for(auto& [page,groups]:inventory.pages)for(auto& group:groups){
        if(json){if(!firstGroup)out<<",\n";firstGroup=false;out<<"    {\"category\":\""<<escape(tr(page))<<"\",\"device\":\""<<escape(tr(ExportGroupName(group)))<<"\",\"fields\":{";}
        else out<<"<section><h3>"<<escape(tr(page))<< " &middot; "<<escape(tr(ExportGroupName(group)))<<"</h3><table>";
        bool firstField=true;
        for(auto& [label,value]:group.fields){
            if(SensitiveField(label))continue;
            if(json){if(!firstField)out<<",";firstField=false;out<<"\""<<escape(tr(label))<<"\":\""<<escape(tr(value))<<"\"";}
            else out<<"<tr><td>"<<escape(tr(label))<<"</td><td>"<<escape(tr(value))<<"</td></tr>";
        }
        out<<(json?"}}":"</table></section>");
    }
    out<<(json?"\n  ]\n}\n":"</html>");
    out.flush();const bool ok=static_cast<bool>(out);out.close();
    PruneOldFiles(directory,20,64ull*1024*1024);
    return ok;
}

}
