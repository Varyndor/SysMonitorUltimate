#include "smbios.hpp"
#include <windows.h>
#include <cwchar>
#include <iterator>
#include <string>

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
std::wstring BytesHex(const Record& record,size_t offset,size_t count){
    if(offset>record.bytes.size()||count>record.bytes.size()-offset)return {};
    std::wstring result;
    for(size_t i=0;i<count;++i){
        wchar_t b[4]{};swprintf_s(b,L"%02X",record.bytes[offset+i]);
        if(i)result+=L' ';
        result+=b;
    }
    return result;
}
std::wstring UuidHex(const Record& record,size_t offset){
    if(offset+16>record.bytes.size())return {};
    const auto* b=record.bytes.data()+offset;
    bool allZero=true,allFf=true;
    for(size_t i=0;i<16;++i){if(b[i])allZero=false;if(b[i]!=0xFF)allFf=false;}
    if(allZero||allFf)return {};
    wchar_t out[40]{};
    swprintf_s(out,L"%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
        b[3],b[2],b[1],b[0],b[5],b[4],b[7],b[6],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
    return out;
}
std::wstring AsciiBytes(const Record& record,size_t offset,size_t count){
    if(offset>record.bytes.size()||count>record.bytes.size()-offset)return {};
    std::wstring result;
    for(size_t i=0;i<count;++i){
        const auto c=record.bytes[offset+i];
        if(c>=0x20&&c<0x7f)result.push_back(static_cast<wchar_t>(c));
    }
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
        case 8:return L"Port bağlantısı";
        case 9:return L"Genişleme yuvası";
        case 11:return L"OEM dizeleri";
        case 13:return L"BIOS dili";
        case 15:return L"Sistem olay günlüğü";
        case 16:return L"Bellek dizisi";
        case 17:return L"Bellek yuvası";
        case 18:return L"32-bit bellek hatası";
        case 19:return L"Bellek adres dizisi";
        case 20:return L"Bellek aygıtı adres aralığı";
        case 21:return L"Dahili işaretçi cihazı";
        case 22:return L"Taşınabilir pil";
        case 26:return L"Voltaj probu";
        case 27:return L"Soğutma cihazı";
        case 28:return L"Sıcaklık probu";
        case 32:return L"Sistem önyükleme bilgisi";
        case 33:return L"64-bit bellek hatası";
        case 34:return L"Yönetim cihazı";
        case 38:return L"IPMI cihazı";
        case 39:return L"Güç kaynağı";
        case 41:return L"Dahili cihaz";
        case 43:return L"TPM cihazı";
        default:return {};
    }
}
std::wstring MemoryType(uint8_t n){
    switch(n){case 0x12:return L"DDR";case 0x13:return L"DDR2";case 0x18:return L"DDR3";case 0x1a:return L"DDR4";case 0x1b:return L"LPDDR";case 0x1c:return L"LPDDR2";case 0x1d:return L"LPDDR3";case 0x1e:return L"LPDDR4";case 0x1f:return L"Logical non-volatile device";case 0x20:return L"HBM";case 0x21:return L"HBM2";case 0x22:return L"DDR5";case 0x23:return L"LPDDR5";case 0x24:return L"HBM3";default:return Hex(n);}
}
std::wstring MemoryFormFactor(uint8_t n){
    switch(n){case 0x01:return L"Diğer";case 0x02:return L"Bilinmiyor";case 0x03:return L"SIMM";case 0x04:return L"SIP";case 0x05:return L"Chip";case 0x06:return L"DIP";case 0x07:return L"ZIP";case 0x08:return L"Proprietary Card";case 0x09:return L"DIMM";case 0x0A:return L"TSOP";case 0x0B:return L"PGA";case 0x0C:return L"RIMM";case 0x0D:return L"SODIMM";case 0x0E:return L"SRIMM";case 0x0F:return L"FB-DIMM";case 0x10:return L"Die";case 0x11:return L"CAMM";case 0x12:return L"DIMM (DDR5)";default:return Hex(n);}
}
std::wstring MemoryUse(uint8_t n){
    switch(n){case 1:return L"Sistem belleği";case 2:return L"Video belleği";case 3:return L"Flash bellek";case 4:return L"Uçucu olmayan RAM";case 5:return L"Önbellek";default:return Hex(n);}
}
std::wstring ProbeState(uint8_t v){
    switch(v){case 1:return L"Diğer";case 2:return L"Bilinmiyor";case 3:return L"Güvenli";case 4:return L"Uyarı";case 5:return L"Kritik";case 6:return L"Kurtarılamaz";default:return Hex(v);}
}
std::wstring ProbeStatus(uint8_t v){
    return ProbeState(static_cast<uint8_t>((v>>5)&7));
}
std::wstring CoolingType(uint8_t v){
    switch(v&0x1F){
        case 1:return L"Diğer";case 2:return L"Bilinmiyor";case 3:return L"Fan";case 4:return L"Santrifüj fan";
        case 5:return L"Çip fanı";case 6:return L"Kabin fanı";case 7:return L"Güç kaynağı fanı";
        case 8:return L"Isı borusu";case 9:return L"Entegre soğutma";case 16:return L"Aktif soğutma";
        case 17:return L"Pasif soğutma";default:return Hex(v&0x1F);
    }
}
Group ToGroup(uint8_t type,const Record& record){
    Group group{L"SMBIOS · "+Kind(type),{{L"Tür",std::to_wstring(type)},{L"Handle",Hex(record.Number<uint16_t>(2).value_or(0))},{L"Kaynak",L"GetSystemFirmwareTable · DMTF SMBIOS"}}};
    auto add=[&](const wchar_t* key,std::wstring value){if(!value.empty())group.fields.emplace_back(key,std::move(value));};
    auto str=[&](const wchar_t* key,size_t offset){add(key,record.String(offset));};
    auto num=[&](const wchar_t* key,size_t offset,auto tag,std::wstring_view unit=L""){using T=decltype(tag);if(auto value=record.Number<T>(offset))add(key,std::to_wstring(*value)+std::wstring(unit));};
    auto hex=[&](const wchar_t* key,size_t offset,auto tag){using T=decltype(tag);if(auto value=record.Number<T>(offset))add(key,Hex(*value));};
    auto size16=[&](uint16_t v)->std::wstring{if(!v)return {};return FormatBytes(static_cast<double>(v&0x7FFF)*((v&0x8000)?65536.0:1024.0));};
    switch(type){
        case 0:{
            str(L"Üretici",4);str(L"Sürüm",5);str(L"Tarih",8);
            if(auto seg=record.Number<uint16_t>(6);seg&&*seg)add(L"Başlangıç segmenti",Hex(*seg));
            if(auto rom=record.Number<uint8_t>(9)){
                if(*rom==0xFF){if(auto ext=record.Number<uint16_t>(0x18);ext&&*ext)add(L"ROM boyutu",FormatBytes(static_cast<double>(*ext)*1048576.0));}
                else add(L"ROM boyutu",FormatBytes(static_cast<double>(*rom+1)*65536.0));
            }
            if(auto major=record.Number<uint8_t>(0x14);major&&*major!=0xFF){
                if(auto minor=record.Number<uint8_t>(0x15);minor&&*minor!=0xFF)add(L"Sistem BIOS sürümü",std::to_wstring(*major)+L"."+std::to_wstring(*minor));
            }
            if(auto ecMajor=record.Number<uint8_t>(0x16);ecMajor&&*ecMajor!=0xFF){
                if(auto ecMinor=record.Number<uint8_t>(0x17);ecMinor&&*ecMinor!=0xFF)add(L"EC ürün yazılımı",std::to_wstring(*ecMajor)+L"."+std::to_wstring(*ecMinor));
            }
            break;
        }
        case 1:{
            str(L"Üretici",4);str(L"Ürün",5);str(L"Sürüm",6);str(L"SerialNumber",7);
            auto uuid=UuidHex(record,8);if(!uuid.empty())add(L"UUID",std::move(uuid));
            hex(L"Uyandırma türü",0x10,uint8_t{});
            str(L"SKU",0x11);str(L"Aile",0x12);break;
        }
        case 2:{
            str(L"Üretici",4);str(L"Ürün",5);str(L"Sürüm",6);str(L"SerialNumber",7);str(L"AssetTag",8);
            hex(L"Özellik bayrakları",9,uint8_t{});
            str(L"Kasa konumu",0x0A);
            hex(L"Kart türü",0x0D,uint8_t{});break;
        }
        case 3:{
            str(L"Üretici",4);str(L"Sürüm",6);str(L"SerialNumber",7);str(L"AssetTag",8);
            if(auto form=record.Number<uint8_t>(5))add(L"Kasa türü",Hex(*form&0x7F));
            if(auto state=record.Number<uint8_t>(9))add(L"Önyükleme durumu",ProbeState(*state));
            if(auto state=record.Number<uint8_t>(0x0A))add(L"Güç kaynağı durumu",ProbeState(*state));
            if(auto state=record.Number<uint8_t>(0x0B))add(L"Termal durum",ProbeState(*state));
            hex(L"Güvenlik durumu",0x0C,uint8_t{});
            num(L"Yükseklik",0x11,uint8_t{});
            break;
        }
        case 4:{
            str(L"Soket",4);str(L"Üretici",7);str(L"Sürüm",0x10);
            hex(L"İşlemci türü",5,uint8_t{});hex(L"Aile",6,uint8_t{});
            auto id=BytesHex(record,8,8);if(!id.empty())add(L"İşlemci kimliği",std::move(id));
            hex(L"Voltaj",0x11,uint8_t{});
            num(L"Dış saat",0x12,uint16_t{},L" MHz");
            num(L"Maksimum hız",0x14,uint16_t{},L" MHz");
            num(L"Geçerli hız",0x16,uint16_t{},L" MHz");
            hex(L"Durum",0x18,uint8_t{});
            hex(L"Yükseltme",0x19,uint8_t{});
            hex(L"L1 önbellek",0x1A,uint16_t{});hex(L"L2 önbellek",0x1C,uint16_t{});hex(L"L3 önbellek",0x1E,uint16_t{});
            str(L"SerialNumber",0x20);str(L"AssetTag",0x21);str(L"Parça numarası",0x22);
            auto countField=[&](const wchar_t* key,size_t byteOffset,size_t wordOffset){
                if(auto value=record.Number<uint8_t>(byteOffset);value&&*value!=0xFF){add(key,std::to_wstring(*value));return;}
                if(auto word=record.Number<uint16_t>(wordOffset);word&&*word)add(key,std::to_wstring(*word));
            };
            countField(L"Çekirdek sayısı",0x23,0x2A);
            countField(L"Etkin çekirdek sayısı",0x24,0x2C);
            countField(L"İş parçacığı sayısı",0x25,0x2E);
            break;
        }
        case 7:{
            str(L"Soket",4);
            hex(L"Önbellek yapılandırması",5,uint16_t{});
            if(auto v=record.Number<uint16_t>(7))add(L"Maksimum önbellek boyutu",size16(*v));
            if(auto v=record.Number<uint16_t>(9))add(L"Kurulu önbellek boyutu",size16(*v));
            hex(L"Desteklenen SRAM türü",0x0B,uint16_t{});hex(L"Geçerli SRAM türü",0x0D,uint16_t{});
            num(L"Önbellek hızı",0x0F,uint8_t{},L" ns");hex(L"Hata düzeltme türü",0x10,uint8_t{});
            hex(L"Sistem önbellek türü",0x11,uint8_t{});hex(L"İlişkilendirme",0x12,uint8_t{});
            break;
        }
        case 8:{
            str(L"İç referans",4);hex(L"İç bağlayıcı türü",5,uint8_t{});
            str(L"Dış referans",6);hex(L"Dış bağlayıcı türü",7,uint8_t{});hex(L"Port türü",8,uint8_t{});
            break;
        }
        case 9:{
            str(L"Yuva",4);hex(L"Yuva türü",5,uint8_t{});hex(L"Veri yolu genişliği kodu",6,uint8_t{});
            if(auto use=record.Number<uint8_t>(7))add(L"Kullanım durumu",*use==3?L"Boş":*use==4?L"Kullanımda":Hex(*use));
            hex(L"Yuva uzunluğu",8,uint8_t{});hex(L"Yuva kimliği",9,uint16_t{});
            hex(L"Yuva özellikleri",0x0B,uint8_t{});hex(L"Yuva özellikleri 2",0x0C,uint8_t{});
            num(L"Segment grubu",0x0D,uint16_t{});num(L"PCI bus",0x0F,uint8_t{});
            if(auto address=record.Number<uint8_t>(0x10);address&&*address!=0xff)add(L"PCI aygıt/fonksiyon",std::to_wstring(*address>>3)+L"/"+std::to_wstring(*address&7));
            break;
        }
        case 11:{
            for(size_t i=0;i<record.strings.size();++i){
                if(!record.strings[i].empty())add((L"OEM dizesi "+std::to_wstring(i+1)).c_str(),record.strings[i]);
            }
            break;
        }
        case 13:{
            str(L"Geçerli dil",5);num(L"Kurulabilir dil sayısı",6,uint8_t{});hex(L"Bayraklar",7,uint8_t{});break;
        }
        case 15:{
            num(L"Günlük alanı uzunluğu",4,uint32_t{});num(L"Başlık başlangıcı",8,uint32_t{});
            num(L"Veri başlangıcı",0x0C,uint32_t{});hex(L"Erişim yöntemi",0x10,uint8_t{});
            hex(L"Günlük durumu",0x11,uint8_t{});hex(L"Değişiklik belirteci",0x12,uint32_t{});
            hex(L"Erişim adresi",0x16,uint32_t{});hex(L"Başlık biçimi",0x1A,uint8_t{});
            num(L"Desteklenen olay türleri",0x1B,uint8_t{});break;
        }
        case 16:{
            if(auto use=record.Number<uint8_t>(5))add(L"Kullanım amacı",MemoryUse(*use));
            hex(L"ECC kodu",6,uint8_t{});
            hex(L"Konum",4,uint8_t{});num(L"Bellek yuvası sayısı",13,uint16_t{});
            if(auto capacity=record.Number<uint32_t>(7)){if(*capacity==0x80000000){if(auto extended=record.Number<uint64_t>(15))add(L"Maksimum kapasite",FormatBytes(static_cast<double>(*extended)));}else if(*capacity)add(L"Maksimum kapasite",FormatBytes(static_cast<double>(*capacity)*1024.0));}
            hex(L"Bellek hata bilgisi handle",0x0B,uint16_t{});
            break;
        }
        case 17:{
            str(L"Yuva",16);str(L"Bank",17);str(L"Üretici",23);str(L"Parça numarası",26);hex(L"Bellek dizisi handle",4,uint16_t{});
            str(L"SerialNumber",0x18);str(L"AssetTag",0x19);str(L"Ürün yazılımı sürümü",0x2B);
            if(auto capacity=record.Number<uint16_t>(12)){
                if(*capacity==0)add(L"Kapasite",L"Boş yuva");
                else if(*capacity==0xffff)add(L"Kapasite",L"Bilinmiyor");
                else if(*capacity==0x7fff){if(auto extended=record.Number<uint32_t>(28))add(L"Kapasite",FormatBytes(static_cast<double>(*extended&0x7fffffff)*1048576.0));}
                else add(L"Kapasite",FormatBytes(static_cast<double>(*capacity&0x7fff)*((*capacity&0x8000)?1024.0:1048576.0)));
            }
            if(auto kind=record.Number<uint8_t>(18))add(L"Bellek tipi",MemoryType(*kind));
            if(auto ff=record.Number<uint8_t>(14))add(L"Form faktörü",MemoryFormFactor(*ff));
            if(auto td=record.Number<uint16_t>(19);td&&*td)add(L"Tip ayrıntısı",Hex(*td));
            if(auto n=record.Number<uint16_t>(8);n&&*n!=0xffff)num(L"Toplam veri genişliği",8,uint16_t{},L" bit");
            if(auto n=record.Number<uint16_t>(10);n&&*n!=0xffff)num(L"Veri genişliği",10,uint16_t{},L" bit");
            if(auto n=record.Number<uint8_t>(27);n&&(*n&15))add(L"Rank",std::to_wstring(*n&15));
            auto speed=[&](const wchar_t* key,size_t normal,size_t extended){if(auto n=record.Number<uint16_t>(normal);n&&*n){if(*n==0xffff)num(key,extended,uint32_t{},L" MT/s");else num(key,normal,uint16_t{},L" MT/s");}};
            speed(L"Nominal hız",21,84);speed(L"Yapılandırılmış hız",32,88);
            if(auto voltage=record.Number<uint16_t>(38);voltage&&*voltage)add(L"Yapılandırılmış voltaj",FormatNumber(*voltage/1000.0,3)+L" V");
            if(auto voltage=record.Number<uint16_t>(34);voltage&&*voltage)add(L"Minimum voltaj",FormatNumber(*voltage/1000.0,3)+L" V");
            if(auto voltage=record.Number<uint16_t>(36);voltage&&*voltage)add(L"Maksimum voltaj",FormatNumber(*voltage/1000.0,3)+L" V");
            if(auto tech=record.Number<uint8_t>(0x28);tech&&*tech)add(L"Bellek teknolojisi",Hex(*tech));
            hex(L"Modül üretici kimliği",0x2C,uint16_t{});hex(L"Modül ürün kimliği",0x2E,uint16_t{});
            auto byteSize=[&](const wchar_t* key,size_t offset){if(auto v=record.Number<uint64_t>(offset);v&&*v)add(key,FormatBytes(static_cast<double>(*v)));};
            byteSize(L"Kalıcı olmayan boyut",0x34);byteSize(L"Uçucu boyut",0x3C);byteSize(L"Önbellek boyutu",0x44);byteSize(L"Mantıksal boyut",0x4C);
            break;
        }
        case 18:{
            hex(L"Hata türü",4,uint8_t{});hex(L"Hata ayrıntı düzeyi",5,uint8_t{});hex(L"Hata işlemi",6,uint8_t{});
            hex(L"Satıcı sendromu",7,uint32_t{});hex(L"Bellek dizisi hata adresi",0x0B,uint32_t{});
            hex(L"Aygıt hata adresi",0x0F,uint32_t{});hex(L"Hata çözünürlüğü",0x13,uint32_t{});break;
        }
        case 19:case 20:{
            auto start=record.Number<uint32_t>(4),end=record.Number<uint32_t>(8);
            if(start&&end){if(*start==0xffffffff&&*end==0xffffffff){hex(L"Başlangıç bayt adresi",type==19?15:19,uint64_t{});hex(L"Bitiş bayt adresi",type==19?23:27,uint64_t{});}else if(*start!=0xffffffff&&*end!=0xffffffff){add(L"Başlangıç bayt adresi",Hex(static_cast<uint64_t>(*start)*1024));add(L"Bitiş bayt adresi",Hex(static_cast<uint64_t>(*end)*1024+1023));}}
            if(type==19){
                hex(L"İlgili handle",12,uint16_t{});num(L"Bölüm genişliği",14,uint8_t{});
            }else{
                hex(L"İlgili handle",12,uint16_t{});hex(L"Bellek dizisi handle",14,uint16_t{});
                num(L"Bölüm satır konumu",0x10,uint8_t{});num(L"Serpiştirme konumu",0x11,uint8_t{});num(L"Serpiştirme derinliği",0x12,uint8_t{});
            }
            break;
        }
        case 21:{
            hex(L"Cihaz türü",4,uint8_t{});hex(L"Arayüz",5,uint8_t{});num(L"Düğme sayısı",6,uint8_t{});break;
        }
        case 22:{
            str(L"Konum",4);str(L"Üretici",5);str(L"Üretim tarihi",6);str(L"SerialNumber",7);str(L"Cihaz adı",8);
            hex(L"Cihaz kimyası",9,uint8_t{});num(L"Tasarım kapasitesi",0x0A,uint16_t{},L" mWh");
            num(L"Tasarım voltajı",0x0C,uint16_t{},L" mV");str(L"SBDS sürümü",0x0E);
            num(L"Maksimum hata",0x0F,uint8_t{},L" %");hex(L"SBDS seri numarası",0x10,uint16_t{});
            hex(L"SBDS üretim tarihi",0x12,uint16_t{});str(L"SBDS kimyası",0x14);
            num(L"Tasarım kapasitesi çarpanı",0x15,uint8_t{});hex(L"OEM verisi",0x16,uint32_t{});break;
        }
        case 26:{
            str(L"Açıklama",4);add(L"Konum ve durum",Hex(record.Number<uint8_t>(5).value_or(0))+L" · "+ProbeStatus(record.Number<uint8_t>(5).value_or(0)));
            auto mv=[&](const wchar_t* key,size_t offset){if(auto v=record.Number<uint16_t>(offset);v&&*v!=0x8000)add(key,std::to_wstring(*v)+L" mV");};
            mv(L"Maksimum değer",6);mv(L"Minimum değer",8);mv(L"Çözünürlük",0x0A);mv(L"Tolerans",0x0C);num(L"Doğruluk",0x0E,uint16_t{},L" ×0.01 %");hex(L"OEM verisi",0x10,uint32_t{});mv(L"Nominal değer",0x14);break;
        }
        case 27:{
            hex(L"Sıcaklık probu handle",4,uint16_t{});
            if(auto v=record.Number<uint8_t>(6))add(L"Cihaz türü ve durum",CoolingType(*v)+L" · "+ProbeStatus(*v));
            num(L"Soğutma grubu",7,uint8_t{});hex(L"OEM verisi",8,uint32_t{});num(L"Nominal hız",0x0C,uint16_t{},L" rpm");str(L"Açıklama",0x0E);break;
        }
        case 28:{
            str(L"Açıklama",4);
            if(auto v=record.Number<uint8_t>(5))add(L"Konum ve durum",Hex(static_cast<unsigned>(*v)&0x1Fu)+L" · "+ProbeStatus(*v));
            auto temp=[&](const wchar_t* key,size_t offset){if(auto v=record.Number<uint16_t>(offset);v&&*v!=0x8000)add(key,FormatNumber(static_cast<double>(*v)/10.0,1)+L" °C");};
            temp(L"Maksimum değer",6);temp(L"Minimum değer",8);temp(L"Çözünürlük",0x0A);temp(L"Tolerans",0x0C);num(L"Doğruluk",0x0E,uint16_t{},L" ×0.01 %");hex(L"OEM verisi",0x10,uint32_t{});temp(L"Nominal değer",0x14);break;
        }
        case 32:{
            if(auto status=record.Number<uint8_t>(0x0A)){
                static const wchar_t* names[]={L"Hata yok",L"Önyüklenebilir ortam yok",L"Normal işletim sistemi yüklenmedi",L"Ürün yazılımı başarısız",L"Donanım cihazı sorunu",L"İşletim sistemi yükleyicisi hatası",L"Ürün yazılımı doğrulaması başarısız",L"Kurtarma modu",L"Önyükleme sonrası güç hatası",L"Önyükleme sırasında güç hatası"};
                add(L"Önyükleme durumu",*status<std::size(names)?std::wstring(names[*status]):L"Üreticiye özel "+Hex(*status));
            }
            break;
        }
        case 33:{
            hex(L"Hata türü",4,uint8_t{});hex(L"Hata ayrıntı düzeyi",5,uint8_t{});hex(L"Hata işlemi",6,uint8_t{});
            hex(L"Satıcı sendromu",7,uint32_t{});hex(L"Bellek dizisi hata adresi",0x0B,uint64_t{});
            hex(L"Aygıt hata adresi",0x13,uint64_t{});hex(L"Hata çözünürlüğü",0x1B,uint32_t{});break;
        }
        case 34:{
            str(L"Açıklama",4);hex(L"Yönetim cihazı türü",5,uint8_t{});hex(L"Adres",6,uint32_t{});hex(L"Adres türü",0x0A,uint8_t{});break;
        }
        case 38:{
            hex(L"Arayüz türü",4,uint8_t{});hex(L"Belirtim revizyonu",5,uint8_t{});hex(L"I2C köle adresi",6,uint8_t{});
            hex(L"NV depolama adresi",7,uint8_t{});hex(L"Temel adres",8,uint64_t{});break;
        }
        case 39:{
            num(L"Güç birimi grubu",4,uint8_t{});
            str(L"Konum",5);str(L"Cihaz adı",6);str(L"Üretici",7);str(L"SerialNumber",8);str(L"AssetTag",9);str(L"Model/parça numarası",0x0A);str(L"Revizyon düzeyi",0x0B);
            num(L"Maksimum güç",0x0C,uint16_t{},L" W");hex(L"Özellikler",0x0E,uint16_t{});
            hex(L"Giriş voltajı probu",0x10,uint16_t{});hex(L"Soğutma cihazı handle",0x12,uint16_t{});hex(L"Giriş akımı probu",0x14,uint16_t{});break;
        }
        case 41:{
            str(L"Referans tanımı",4);
            if(auto t=record.Number<uint8_t>(5))add(L"Cihaz türü",Hex(*t&0x7F)+( *t&0x80 ? std::wstring(L" · gömülü") : std::wstring()));
            num(L"Cihaz örneği",6,uint8_t{});
            hex(L"Segment grubu",7,uint16_t{});num(L"PCI bus",9,uint8_t{});
            if(auto address=record.Number<uint8_t>(0x0A))add(L"PCI aygıt/fonksiyon",std::to_wstring(*address>>3)+L"/"+std::to_wstring(*address&7));
            break;
        }
        case 43:{
            auto vendor=AsciiBytes(record,4,4);if(!vendor.empty())add(L"Satıcı kimliği",std::move(vendor));
            if(auto major=record.Number<uint8_t>(8);major&&*major)add(L"Belirtim sürümü",std::to_wstring(*major)+L"."+std::to_wstring(record.Number<uint8_t>(9).value_or(0)));
            hex(L"Ürün yazılımı sürümü 1",0x0A,uint32_t{});hex(L"Ürün yazılımı sürümü 2",0x0E,uint32_t{});
            str(L"Açıklama",0x12);hex(L"Özellikler",0x13,uint64_t{});hex(L"OEM verisi",0x1B,uint32_t{});break;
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
