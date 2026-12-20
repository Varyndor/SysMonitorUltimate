#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <psapi.h>
#include "../core/monitor.hpp"
#include <algorithm>
namespace sysmon {
namespace {
std::wstring Address(const void* address,int af,DWORD port,DWORD scope=0){
    wchar_t out[64]{};
    if(!InetNtopW(af,const_cast<void*>(address),out,64))return L"—";
    std::wstring result=out;
    if(scope&&af==AF_INET6)result+=L"%"+std::to_wstring(scope);
    if(af==AF_INET6)result=L"["+result+L"]";
    return result+L":"+std::to_wstring(ntohs(static_cast<u_short>(port)));
}
const wchar_t* TcpState(DWORD s){switch(s){
case MIB_TCP_STATE_CLOSED:return L"Closed";case MIB_TCP_STATE_LISTEN:return L"Listen";case MIB_TCP_STATE_SYN_SENT:return L"SYN sent";case MIB_TCP_STATE_SYN_RCVD:return L"SYN received";case MIB_TCP_STATE_ESTAB:return L"Established";case MIB_TCP_STATE_FIN_WAIT1:return L"FIN wait 1";case MIB_TCP_STATE_FIN_WAIT2:return L"FIN wait 2";case MIB_TCP_STATE_CLOSE_WAIT:return L"Close wait";case MIB_TCP_STATE_CLOSING:return L"Closing";case MIB_TCP_STATE_LAST_ACK:return L"Last ACK";case MIB_TCP_STATE_TIME_WAIT:return L"Time wait";default:return L"Other";}}
template<class Fetch>std::vector<std::byte> FetchTable(Fetch fetch){
    DWORD length=0; if(fetch(nullptr,&length)!=ERROR_INSUFFICIENT_BUFFER||!length||length>32*1024*1024)return {};
    for(int attempts=0;attempts<3;++attempts){std::vector<std::byte> storage(length);auto capacity=length;auto hr=fetch(storage.data(),&length);if(hr==NO_ERROR)return storage;if(hr!=ERROR_INSUFFICIENT_BUFFER||length<=capacity||length>32*1024*1024)break;}
    return {};
}
template<class Table>bool ValidTable(const std::vector<std::byte>& v,const Table* table){return v.size()>=FIELD_OFFSET(Table,table)&&table->dwNumEntries<=(v.size()-FIELD_OFFSET(Table,table))/sizeof(table->table[0]);}
struct Handle {HANDLE h;~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} explicit operator bool()const{return h&&h!=INVALID_HANDLE_VALUE;}};
uint64_t Ticks(FILETIME f){ULARGE_INTEGER v{};v.LowPart=f.dwLowDateTime;v.HighPart=f.dwHighDateTime;return v.QuadPart;}
std::wstring Time(FILETIME f){SYSTEMTIME s{};if(!FileTimeToSystemTime(&f,&s))return L"—";wchar_t out[64]{};swprintf_s(out,L"%04u-%02u-%02u %02u:%02u:%02u UTC",s.wYear,s.wMonth,s.wDay,s.wHour,s.wMinute,s.wSecond);return out;}
struct WinsockGuard {
    bool ready{};
    WinsockGuard(){WSADATA w{};ready=WSAStartup(MAKEWORD(2,2),&w)==0;}
    ~WinsockGuard(){if(ready)WSACleanup();}
    WinsockGuard(const WinsockGuard&)=delete;
    WinsockGuard& operator=(const WinsockGuard&)=delete;
};
bool EnsureWinsock(){static WinsockGuard guard;return guard.ready;}
}
std::vector<Connection> ReadConnections(){
    std::vector<Connection> rows;if(!EnsureWinsock())return rows;
    auto tcp4=FetchTable([](void* b,DWORD* s){return GetExtendedTcpTable(b,s,FALSE,AF_INET,TCP_TABLE_OWNER_PID_ALL,0);});
    if(!tcp4.empty()){auto* t=reinterpret_cast<MIB_TCPTABLE_OWNER_PID*>(tcp4.data());if(ValidTable(tcp4,t))for(DWORD i=0;i<t->dwNumEntries;++i){const auto&r=t->table[i];rows.push_back({L"TCP4",Address(&r.dwLocalAddr,AF_INET,r.dwLocalPort),Address(&r.dwRemoteAddr,AF_INET,r.dwRemotePort),TcpState(r.dwState),r.dwOwningPid});}}
    auto tcp6=FetchTable([](void* b,DWORD* s){return GetExtendedTcpTable(b,s,FALSE,AF_INET6,TCP_TABLE_OWNER_PID_ALL,0);});
    if(!tcp6.empty()){auto* t=reinterpret_cast<MIB_TCP6TABLE_OWNER_PID*>(tcp6.data());if(ValidTable(tcp6,t))for(DWORD i=0;i<t->dwNumEntries;++i){const auto&r=t->table[i];rows.push_back({L"TCP6",Address(r.ucLocalAddr,AF_INET6,r.dwLocalPort,r.dwLocalScopeId),Address(r.ucRemoteAddr,AF_INET6,r.dwRemotePort,r.dwRemoteScopeId),TcpState(r.dwState),r.dwOwningPid});}}
    auto udp4=FetchTable([](void* b,DWORD* s){return GetExtendedUdpTable(b,s,FALSE,AF_INET,UDP_TABLE_OWNER_PID,0);});
    if(!udp4.empty()){auto* t=reinterpret_cast<MIB_UDPTABLE_OWNER_PID*>(udp4.data());if(ValidTable(udp4,t))for(DWORD i=0;i<t->dwNumEntries;++i){const auto&r=t->table[i];rows.push_back({L"UDP4",Address(&r.dwLocalAddr,AF_INET,r.dwLocalPort),L"—",L"Endpoint",r.dwOwningPid});}}
    auto udp6=FetchTable([](void* b,DWORD* s){return GetExtendedUdpTable(b,s,FALSE,AF_INET6,UDP_TABLE_OWNER_PID,0);});
    if(!udp6.empty()){auto* t=reinterpret_cast<MIB_UDP6TABLE_OWNER_PID*>(udp6.data());if(ValidTable(udp6,t))for(DWORD i=0;i<t->dwNumEntries;++i){const auto&r=t->table[i];rows.push_back({L"UDP6",Address(r.ucLocalAddr,AF_INET6,r.dwLocalPort,r.dwLocalScopeId),L"—",L"Endpoint",r.dwOwningPid});}}
    return rows;
}
std::vector<Group> InspectProcess(uint32_t pid,uint64_t creation,std::stop_token stop){
    std::vector<Group> groups;
    Handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)};
    FILETIME c{},e{},k{},u{};
    if(!process||!GetProcessTimes(process.h,&c,&e,&k,&u)||!creation||Ticks(c)!=creation){return {{L"Süreç ayrıntısı",{{L"Durum",L"Süreç kapandı, PID değişti veya erişim reddedildi."}}}};}
    Group info{L"Süreç "+std::to_wstring(pid),{{L"Başlama",Time(c)},{L"Kernel CPU zamanı",FormatNumber(double(Ticks(k))/1e7)+L" s"},{L"User CPU zamanı",FormatNumber(double(Ticks(u))/1e7)+L" s"}}};
    std::wstring path(32768,L'\0');DWORD len=static_cast<DWORD>(path.size());if(QueryFullProcessImageNameW(process.h,0,path.data(),&len)){path.resize(len);info.fields.emplace_back(L"Dosya yolu",std::move(path));}
    PROCESS_MEMORY_COUNTERS_EX p{};p.cb=sizeof(p);if(GetProcessMemoryInfo(process.h,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p),sizeof(p))){info.fields.emplace_back(L"Working set",FormatBytes(double(p.WorkingSetSize)));info.fields.emplace_back(L"Private bytes",FormatBytes(double(p.PrivateUsage)));info.fields.emplace_back(L"Peak working set",FormatBytes(double(p.PeakWorkingSetSize)));info.fields.emplace_back(L"Page faults",std::to_wstring(p.PageFaultCount));}
    IO_COUNTERS io{};if(GetProcessIoCounters(process.h,&io)){info.fields.emplace_back(L"Toplam okuma transferi",FormatBytes(double(io.ReadTransferCount)));info.fields.emplace_back(L"Toplam yazma transferi",FormatBytes(double(io.WriteTransferCount)));info.fields.emplace_back(L"Diğer transfer",FormatBytes(double(io.OtherTransferCount)));info.fields.emplace_back(L"Okuma işlemleri",std::to_wstring(io.ReadOperationCount));info.fields.emplace_back(L"Yazma işlemleri",std::to_wstring(io.WriteOperationCount));}
    DWORD handles{};if(GetProcessHandleCount(process.h,&handles))info.fields.emplace_back(L"Handle",std::to_wstring(handles));groups.push_back(std::move(info));
    Group threads{L"İş parçacıkları",{}};Handle threadSnapshot{CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0)};THREADENTRY32 t{};t.dwSize=sizeof(t);
    if(threadSnapshot&&Thread32First(threadSnapshot.h,&t))do{if(stop.stop_requested())break;if(t.th32OwnerProcessID!=pid)continue;std::wstring details=L"Öncelik "+std::to_wstring(t.tpBasePri);Handle thread{OpenThread(THREAD_QUERY_LIMITED_INFORMATION,FALSE,t.th32ThreadID)};FILETIME tc{},te{},tk{},tu{};if(thread.h&&GetThreadTimes(thread.h,&tc,&te,&tk,&tu))details+=L" · CPU "+FormatNumber(double(Ticks(tk)+Ticks(tu))/1e7)+L" s";threads.fields.emplace_back(L"TID "+std::to_wstring(t.th32ThreadID),details);}while(Thread32Next(threadSnapshot.h,&t));
    if(threads.fields.empty())threads.fields.emplace_back(L"Durum",L"İş parçacığı ayrıntısı okunamadı");groups.push_back(std::move(threads));
    Group modules{L"Yüklü modüller",{}};Handle modulesSnapshot{CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid)};MODULEENTRY32W m{};m.dwSize=sizeof(m);
    if(modulesSnapshot&&Module32FirstW(modulesSnapshot.h,&m))do{if(stop.stop_requested())break;modules.fields.emplace_back(m.szModule,std::wstring(m.szExePath)+L" · "+FormatBytes(m.modBaseSize));}while(Module32NextW(modulesSnapshot.h,&m));
    if(modules.fields.empty())modules.fields.emplace_back(L"Durum",L"Modül listesine erişilemedi");groups.push_back(std::move(modules));
    return groups;
}
}
