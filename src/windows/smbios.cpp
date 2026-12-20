#include "smbios.hpp"
#include <windows.h>
#include <cwchar>

namespace sysmon {
namespace {
struct Record {
    std::span<const uint8_t> bytes;
    std::vector<std::wstring> strings;

    template<class T> std::optional<T> Number(size_t offset)const {
        if(offset>bytes.size()||sizeof(T)>bytes.size()-offset)return {};
        T value=0;
        for(size_t i=0;i<sizeof(T);++i)value|=static_cast<T>(static_cast<uint64_t>(bytes[offset+i])<<(8*i));
        return value;
    }
    std::wstring String(size_t offset)const {
        auto n=Number<uint8_t>(offset);
        return n&&*n>0&&*n<=strings.size()?strings[*n-1]:L"";
    }
};
std::wstring Hex(uint64_t n){
    wchar_t b[32]{};swprintf_s(b,L"0x%llX",static_cast<unsigned long long>(n));return b;
}
std::wstring Widen(std::span<const uint8_t> s){
    if(s.empty())return {};
    auto data=reinterpret_cast<const char*>(s.data());auto length=static_cast<int>(s.size());
    UINT page=CP_UTF8;int size=MultiByteToWideChar(page,MB_ERR_INVALID_CHARS,data,length,nullptr,0);
    if(!size){page=CP_ACP;size=MultiByteToWideChar(page,0,data,length,nullptr,0);}
    std::wstring result(size,L' ');
    if(size)MultiByteToWideChar(page,0,data,length,result.data(),size);
    return result;
}
std::wstring Kind(uint8_t type){
    switch(type){
        case 0:return L"BIOS";
        case 1:return L"Sistem";
        case 2:return L"Anakart";
        case 3:return L"Kasa";
        case 4:return L"İşlemci soketi";
        case 7:return L"Önbellek";
        case 9:return L"Genişleme yuvası";
        case 16:return L"Bellek dizisi";
        case 17:return L"Bellek yuvası";
        case 19:return L"Bellek adres dizisi";
        case 20:return L"Bellek aygıtı adres aralığı";
        default:return {};
    }
}
std::wstring MemoryType(uint8_t n){
    switch(n){case 0x12:return L"DDR";case 0x13:return L"DDR2";case 0x18:return L"DDR3";case 0x1a:return L"DDR4";case 0x1b:return L"LPDDR";case 0x1c:return L"LPDDR2";case 0x1d:return L"LPDDR3";case 0x1e:return L"LPDDR4";case 0x22:return L"DDR5";case 0x23:return L"LPDDR5";default:return Hex(n);}
}
Group ToGroup(uint8_t type,const Record& record){
    Group group{L"SMBIOS · "+Kind(type),{{L"Tür",std::to_wstring(type)},{L"Handle",Hex(record.Number<uint16_t>(2).value_or(0))},{L"Kaynak",L"GetSystemFirmwareTable · DMTF SMBIOS"}}};
    auto add=[&](const wchar_t* key,std::wstring value){if(!value.empty())group.fields.emplace_back(key,std::move(value));};
    auto str=[&](const wchar_t* key,size_t offset){add(key,record.String(offset));};
    auto num=[&](const wchar_t* key,size_t offset,auto tag,std::wstring_view unit=L""){using T=decltype(tag);if(auto value=record.Number<T>(offset))add(key,std::to_wstring(*value)+std::wstring(unit));};
    auto hex=[&](const wchar_t* key,size_t offset,auto tag){using T=decltype(tag);if(auto value=record.Number<T>(offset))add(key,Hex(*value));};
    switch(type){
        case 0:str(L"Üretici",4);str(L"Sürüm",5);str(L"Tarih",8);break;
        case 1:case 2:str(L"Üretici",4);str(L"Ürün",5);str(L"Sürüm",6);break;
        case 3:str(L"Üretici",4);str(L"Sürüm",6);if(auto form=record.Number<uint8_t>(5))add(L"Kasa türü",Hex(*form&0x7f));break;
        case 4:str(L"Soket",4);str(L"Üretici",7);str(L"Sürüm",16);num(L"Maksimum hız",20,uint16_t{},L" MHz");num(L"Ürün yazılımı hız bilgisi",22,uint16_t{},L" MHz");break;
        case 7:str(L"Soket",4);hex(L"Önbellek yapılandırması",5,uint16_t{});hex(L"Kurulu önbellek boyut kodu",9,uint16_t{});break;
        case 9:str(L"Yuva",4);hex(L"Yuva türü",5,uint8_t{});hex(L"Veri yolu genişliği kodu",6,uint8_t{});if(auto use=record.Number<uint8_t>(7))add(L"Kullanım durumu",*use==3?L"Boş":*use==4?L"Kullanımda":Hex(*use));if(auto address=record.Number<uint8_t>(16);address&&*address!=0xff)add(L"PCI aygıt/fonksiyon",std::to_wstring(*address>>3)+L"/"+std::to_wstring(*address&7));num(L"PCI bus",15,uint8_t{});break;
        case 16:{
            hex(L"Konum",4,uint8_t{});hex(L"ECC kodu",6,uint8_t{});num(L"Bellek yuvası sayısı",13,uint16_t{});
            if(auto capacity=record.Number<uint32_t>(7)){if(*capacity==0x80000000){if(auto extended=record.Number<uint64_t>(15))add(L"Maksimum kapasite",FormatBytes(static_cast<double>(*extended)));}else add(L"Maksimum kapasite",FormatBytes(static_cast<double>(*capacity)*1024.0));}break;
        }
        case 17:{
            str(L"Yuva",16);str(L"Bank",17);str(L"Üretici",23);str(L"Parça numarası",26);hex(L"Bellek dizisi handle",4,uint16_t{});
            if(auto capacity=record.Number<uint16_t>(12)){
                if(*capacity==0)add(L"Kapasite",L"Boş yuva");
                else if(*capacity==0xffff)add(L"Kapasite",L"Bilinmiyor");
                else if(*capacity==0x7fff){if(auto extended=record.Number<uint32_t>(28))add(L"Kapasite",FormatBytes(static_cast<double>(*extended&0x7fffffff)*1048576.0));}
                else add(L"Kapasite",FormatBytes(static_cast<double>(*capacity&0x7fff)*((*capacity&0x8000)?1024.0:1048576.0)));
            }
            if(auto kind=record.Number<uint8_t>(18))add(L"Bellek tipi",MemoryType(*kind));
            if(auto n=record.Number<uint16_t>(8);n&&*n!=0xffff)num(L"Toplam veri genişliği",8,uint16_t{},L" bit");
            if(auto n=record.Number<uint16_t>(10);n&&*n!=0xffff)num(L"Veri genişliği",10,uint16_t{},L" bit");
            if(auto n=record.Number<uint8_t>(27);n&&(*n&15))add(L"Rank",std::to_wstring(*n&15));
            auto speed=[&](const wchar_t* key,size_t normal,size_t extended){if(auto n=record.Number<uint16_t>(normal);n&&*n){if(*n==0xffff)num(key,extended,uint32_t{},L" MT/s");else num(key,normal,uint16_t{},L" MT/s");}};
            speed(L"Nominal hız",21,84);speed(L"Yapılandırılmış hız",32,88);
            if(auto voltage=record.Number<uint16_t>(38);voltage&&*voltage)add(L"Yapılandırılmış voltaj",FormatNumber(*voltage/1000.0,3)+L" V");break;
        }
        case 19:case 20:{
            auto start=record.Number<uint32_t>(4),end=record.Number<uint32_t>(8);
            if(start&&end){if(*start==0xffffffff&&*end==0xffffffff){hex(L"Başlangıç bayt adresi",type==19?15:19,uint64_t{});hex(L"Bitiş bayt adresi",type==19?23:27,uint64_t{});}else if(*start!=0xffffffff&&*end!=0xffffffff){add(L"Başlangıç bayt adresi",Hex(static_cast<uint64_t>(*start)*1024));add(L"Bitiş bayt adresi",Hex(static_cast<uint64_t>(*end)*1024+1023));}}
            hex(L"İlgili handle",12,uint16_t{});break;
        }
    }
    return group;
}
}
std::vector<Group> ParseSmbios(std::span<const uint8_t> table){
    std::vector<Group> groups;
    for(size_t offset=0;offset+4<=table.size();){
        uint8_t type=table[offset],length=table[offset+1];
        if(length<4||length>table.size()-offset)break;
        size_t end=offset+length;
        while(end+1<table.size()&&(table[end]!=0||table[end+1]!=0))++end;
        if(end+1>=table.size())break;
        Record record{table.subspan(offset,length),{}};
        size_t start=offset+length;
        while(start<end){size_t stop=start;while(stop<end&&table[stop])++stop;record.strings.push_back(Widen(table.subspan(start,stop-start)));start=stop+1;}
        if(type==127)break;
        if(!Kind(type).empty())groups.push_back(ToGroup(type,record));
        offset=end+2;
    }
    return groups;
}
void DiscoverSmbios(Inventory& inventory){
    constexpr DWORD rsmb=0x52534d42;
    UINT size=GetSystemFirmwareTable(rsmb,0,nullptr,0);
    if(size<8||size>16*1024*1024)return;
    std::vector<uint8_t> data(size);
    if(GetSystemFirmwareTable(rsmb,0,data.data(),size)!=size)return;
    uint32_t length=static_cast<uint32_t>(data[4])|(static_cast<uint32_t>(data[5])<<8)|(static_cast<uint32_t>(data[6])<<16)|(static_cast<uint32_t>(data[7])<<24);
    if(length>size-8)return;
    auto records=ParseSmbios(std::span(data).subspan(8,length));
    auto& groups=inventory.pages[L"Donanım"];
    groups.push_back({L"SMBIOS firmware tablosu",{{L"Sürüm",std::to_wstring(data[1])+L"."+std::to_wstring(data[2])},{L"Tablo boyutu",FormatBytes(length)},{L"Çözümlenen kayıt",std::to_wstring(records.size())}}});
    for(auto& record:records)groups.push_back(std::move(record));
}
}
