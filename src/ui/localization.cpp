#include "localization.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace sysmon::ui {
namespace {
std::wstring currentLanguage = L"en";

const std::unordered_map<std::wstring_view, std::wstring_view>& EnglishDictionary() {
    static const std::unordered_map<std::wstring_view, std::wstring_view> dictionary = {
        // Shell and navigation
        {L"İZLEME", L"MONITOR"}, {L"SİSTEM", L"SYSTEM"}, {L"ANALİZ", L"ANALYSIS"},
        {L"Genel Bakış", L"Overview"}, {L"Depolama", L"Storage"}, {L"Ağ", L"Network"},
        {L"Sensörler", L"Sensors"}, {L"İşlemler", L"Processes"}, {L"Donanım", L"Hardware"},
        {L"Aygıtlar", L"Devices"}, {L"Servisler", L"Services"}, {L"Sürücüler", L"Drivers"},
        {L"Yazılımlar", L"Software"}, {L"Zamanlanmış görevler", L"Scheduled tasks"},
        {L"Güncellemeler", L"Updates"}, {L"Güvenlik", L"Security"}, {L"Bağlantılar", L"Connections"},
        {L"Olaylar", L"Events"}, {L"Alarmlar", L"Alerts"}, {L"Geçmiş", L"History"},
        {L"Kare analizi", L"Frame analysis"}, {L"Tanılama", L"Diagnostics"}, {L"Ayarlar", L"Settings"},
        {L"İşlem Ayrıntısı", L"Process details"}, {L"İşlem ayrıntısı", L"Process details"},
        {L"Başlatılıyor", L"Starting"}, {L"Canlı", L"Live"}, {L"Duraklatıldı", L"Paused"},
        {L"Duraklat", L"Pause"}, {L"Devam", L"Resume"}, {L"Açık", L"Light"}, {L"Koyu", L"Dark"},
        {L"Mini", L"Mini"}, {L"Büyüt", L"Expand"}, {L"Tepsi", L"Tray"}, {L"Raporla", L"Report"},
        {L"1 saniye", L"1 second"}, {L"2 saniye", L"2 seconds"}, {L"5 saniye", L"5 seconds"},
        {L"250 ms", L"250 ms"}, {L"500 ms", L"500 ms"}, {L"Göster", L"Show"}, {L"Kapat", L"Close"},
        {L"Windows sağlayıcıları başlatılıyor", L"Starting Windows providers"},
        {L"Görünüm yenilenemedi", L"View could not be refreshed"},
        {L"Rapor yazıldı", L"Report written"}, {L"Rapor yazılamadı", L"Report could not be written"},
        // Overview
        {L"Sistem genel bakışı", L"System overview"}, {L"Donanım bilgileri okunuyor", L"Reading hardware information"},
        {L"Çalışma süresi", L"Uptime"}, {L"İşlem sayısı", L"Process count"}, {L"İşlem", L"Process"},
        {L"Toplama süresi", L"Collection time"}, {L"Ölçüm süresi", L"Collection time"},
        {L"İşlemci", L"Processor"}, {L"Bellek", L"Memory"}, {L"Ekran kartı", L"Graphics card"},
        {L"Kaynak performansı", L"Resource performance"}, {L"Kaynak kullanımı · %", L"Resource usage · %"},
        {L"30 sn", L"30 s"}, {L"60 sn", L"60 s"}, {L"5 dk", L"5 min"}, {L"1 dk", L"1 min"},
        {L"Donanım telemetrisi", L"Hardware telemetry"}, {L"Sensörler  →", L"Sensors  →"},
        {L"Grafik işlemcisi", L"Graphics processor"}, {L"GPU hotspot", L"GPU hotspot"},
        {L"GPU sıcak noktası", L"GPU hotspot"}, {L"En sıcak NVMe", L"Hottest NVMe"},
        {L"CPU paket gücü", L"CPU package power"}, {L"GPU gücü", L"GPU power"},
        {L"NVMe durumları okunuyor", L"Reading NVMe status"},
        {L"CPU etkin zirve frekansı", L"CPU effective peak frequency"}, {L"GPU frekansı", L"GPU frequency"},
        {L"CPU çekirdek voltajı", L"CPU core voltage"}, {L"GPU fan hızı", L"GPU fan speed"},
        {L"En yoğun işlemler", L"Top processes"}, {L"Anlık CPU kullanımına göre", L"By current CPU usage"},
        {L"İşlemler  →", L"Processes  →"}, {L"Ağ trafiği", L"Network traffic"}, {L"Ağ  →", L"Network  →"},
        {L"İndirme", L"Download"}, {L"Yükleme", L"Upload"}, {L"Okuma", L"Read"}, {L"Yazma", L"Write"},
        {L"↓ İndirme", L"↓ Download"}, {L"↑ Yükleme", L"↑ Upload"},
        {L"Etkin ağ bağdaştırıcıları", L"Active network adapters"},
        {L"Mantıksal işlemci yükü", L"Logical processor load"}, {L"CPU  →", L"CPU  →"},
        {L"Mantıksal işlemciler", L"Logical processors"}, {L"Bellek dağılımı", L"Memory distribution"},
        {L"RAM  →", L"RAM  →"}, {L"Kullanılabilir", L"Available"}, {L"Önbellek", L"Cache"},
        {L"Cache", L"Cache"}, {L"Ölçüm hazırlanıyor", L"Preparing measurement"},
        {L"Etkin bağdaştırıcılar · toplam trafik", L"Active adapters · total traffic"},
        {L"60 sn zirve", L"60s peak"}, {L"Veri toplanıyor", L"Collecting data"},
        {L"Şimdi", L"Now"}, {L"sn", L"s"}, {L"g", L"d"}, {L"sa", L"h"}, {L"dk", L"min"},
        {L"NVMe sağlık verisi bekleniyor", L"Waiting for NVMe health data"},
        {L"İşlemci bilgileri okunuyor", L"Reading processor information"},
        {L"Bellek bilgisi okunuyor", L"Reading memory information"},
        {L"Fiziksel GPU motorları", L"Physical GPU engines"},
        {L"Fiziksel disk aktarımı", L"Physical disk I/O"},
        {L"Etkin fiziksel bağdaştırıcılar", L"Active physical adapters"},
        {L"izlek", L"threads"}, {L"gün", L"days"},
        {L"Şebeke", L"AC power"}, {L"Batarya", L"Battery"}, {L"Bilinmiyor", L"Unknown"},
        {L"Durum", L"Status"}, {L"Kaynak", L"Source"}, {L"Sonuç", L"Result"},
        // Performance pages
        {L"Çekirdekler, izlekler, frekans ve performans sayaçları", L"Cores, threads, frequency and performance counters"},
        {L"Toplam CPU kullanımı", L"Total CPU usage"}, {L"Paket sıcaklığı", L"Package temperature"},
        {L"Paket gücü (PPT)", L"Package power (PPT)"}, {L"İşlemci kullanımı", L"Processor usage"},
        {L"Fiziksel bellek, commit, önbellek ve çekirdek bellek kullanımı", L"Physical memory, commit, cache and kernel memory usage"},
        {L"RAM kullanım oranı", L"RAM usage"}, {L"Toplam kapasite", L"Total capacity"}, {L"Kullanılan", L"Used"},
        {L"Kullanılan commit", L"Commit used"}, {L"Commit sınırı", L"Commit limit"},
        {L"Sistem cache", L"System cache"}, {L"Sistem önbelleği", L"System cache"},
        {L"Paged kernel", L"Paged kernel"}, {L"Nonpaged kernel", L"Nonpaged kernel"},
        {L"Sayfalanmış çekirdek", L"Paged kernel"}, {L"Sayfalanmamış çekirdek", L"Nonpaged kernel"},
        {L"Bellek kullanımı", L"Memory usage"},
        {L"DXGI adaptörleri, fiziksel GPU motorları, VRAM", L"DXGI adapters, physical GPU engines, VRAM"},
        {L"En yoğun motor", L"Busiest engine"}, {L"GPU sıcaklığı", L"GPU temperature"},
        {L"GPU gücü", L"GPU power"}, {L"GPU kullanımı", L"GPU usage"},
        {L"Fiziksel disk başına etkinlik, IOPS, gecikme ve sağlık", L"Per physical disk activity, IOPS, latency and health"},
        {L"En yoğun disk", L"Busiest disk"}, {L"Toplam okuma", L"Total read"}, {L"Toplam yazma", L"Total write"},
        {L"Disk etkinliği", L"Disk activity"}, {L"Disk aktarımı", L"Disk transfer"},
        {L"Bağdaştırıcı başına trafik, paketler ve bağlantı kapasitesi", L"Per adapter traffic, packets and link capacity"},
        {L"İndirme hızı", L"Download rate"}, {L"Yükleme hızı", L"Upload rate"},
        {L"Çift yönlü trafik", L"Bidirectional traffic"},
        {L"AMD ADLX ve desteklenen yerel performans sensörleri", L"AMD ADLX and supported native performance sensors"},
        {L"Sensör", L"Sensor"}, {L"Anlık", L"Instant"}, {L"Minimum", L"Minimum"},
        {L"Maksimum", L"Maximum"}, {L"Ortalama", L"Average"}, {L"Metrik", L"Metric"}, {L"Değer", L"Value"},
        {L"Ara veya filtrele", L"Search or filter"}, {L"Envanteri yenile", L"Refresh inventory"},
        {L"Önceki", L"Previous"}, {L"Sonraki", L"Next"},
        // Processes and connections
        {L"Toplam sistem kapasitesine göre CPU, bellek, GPU ve G/Ç aktarımı", L"CPU, memory, GPU and I/O transfer relative to total system capacity"},
        {L"Özel bellek", L"Private memory"}, {L"G/Ç aktarımı", L"I/O transfer"}, {L"G/Ç aktarım", L"I/O transfer"},
        {L"İzlek", L"Threads"}, {L"Handle", L"Handle"}, {L"Tanıtıcı", L"Handles"},
        {L"İşlem ayrıntısını aç", L"Open process details"}, {L"Dosya konumunu aç", L"Open file location"},
        {L"Dosya yolu bilinmiyor", L"File path unknown"},
        {L"Kare analizine gönder", L"Send to frame analysis"},
        {L"PID ve dosya yolunu kopyala", L"Copy PID and file path"},
        {L"PID ve dosya yolu panoya kopyalandı", L"PID and file path copied to clipboard"},
        {L"Canlı bağlantılar", L"Live connections"},
        {L"IPv4 ve IPv6 TCP/UDP uç noktaları, durum ve bağlantının sahibi süreç", L"IPv4 and IPv6 TCP/UDP endpoints, state and owning process"},
        {L"Protokol", L"Protocol"}, {L"Yerel adres", L"Local address"}, {L"Uzak adres", L"Remote address"},
        {L"Süreç", L"Process"}, {L"Gerçek işlem zamanları, bellek, modüller ve izlekler", L"Process times, memory, modules and threads"},
        {L"İşlemlere dön", L"Back to processes"}, {L"PID: ", L"PID: "},
        {L"Seçilen hedef", L"Selected target"},
        // Alerts, diagnostics, history, settings
        {L"10 saniye sürekli eşik aşımı; 5 puanlık toparlanma histerezisi", L"Alert fires after 10 seconds above threshold; 5-point recovery hysteresis"},
        {L"Henüz eşik olayı yok. CPU, RAM ve disk için 10 saniyelik eşik denetimi etkin.", L"No threshold events yet. 10-second threshold monitoring is active for CPU, RAM and disk."},
        {L"ETW Tanılama", L"ETW Diagnostics"},
        {L"Windows sistem günlükçüsü · süreç/izlek, disk ve ağ olayları", L"Windows system logger · process/thread, disk and network events"},
        {L"Kayıt başlat", L"Start capture"}, {L"Kayıt durdur", L"Stop capture"},
        {L"PresentMon · DirectX, Vulkan ve sunum zincirleri", L"PresentMon · DirectX, Vulkan and presentation chains"},
        {L"Ölçülecek işlemi seç", L"Select process to measure"}, {L"10 saniye", L"10 seconds"},
        {L"30 saniye", L"30 seconds"}, {L"60 saniye", L"60 seconds"}, {L"Kare kaydını başlat", L"Start frame capture"},
        {L"İptal", L"Cancel"},
        {L"Uygulama FPS, gösterim FPS, P99 kare süresi, en yavaş %1 ve düşen kareler.", L"Application FPS, display FPS, P99 frame time, slowest 1% and dropped frames."},
        {L"Kare analizi başlatılıyor", L"Starting frame analysis"},
        {L"Seçili işlem erişilemiyor", L"Selected process is inaccessible"},
        {L"İşlem kimliği değişti", L"Process identity changed"},
        {L"PresentMon bileşeni bulunamadı", L"PresentMon component not found"},
        {L"PresentMon başlatılamadı", L"PresentMon could not be started"},
        {L"Kare analizi hazır", L"Frame analysis ready"},
        {L"Kısmi kare analizi hazır", L"Partial frame analysis ready"},
        {L"Kayıt iptal edildi", L"Capture cancelled"},
        {L"SQLite · 24 saat ham veri · 30 gün dakikalık özet · 365 gün saatlik özet", L"SQLite · 24h raw data · 30d minute rollups · 365d hourly rollups"},
        {L"Ayrıntılı bir metrik seç", L"Select a detailed metric"},
        {L"Canlı geçmişi sıfırla", L"Reset live history"}, {L"Seçilen metrik", L"Selected metric"},
        {L"Sistem kullanımı", L"System usage"}, {L"Ağ aktarımı", L"Network transfer"},
        {L"Depolama aktarımı", L"Storage transfer"},
        {L"İzleme ve yerel veri ayarları", L"Monitoring and local data settings"},
        {L"Görünüm", L"Appearance"}, {L"Açık temaya geç", L"Switch to light theme"},
        {L"Koyu temaya geç", L"Switch to dark theme"},
        {L"Örnekleme aralığı üst çubuktaki listeden değiştirilir.", L"Sampling interval is changed from the list in the top bar."},
        {L"Veri dizini", L"Data directory"}, {L"Veri klasörünü aç", L"Open data folder"},
        {L"SQLite veritabanını temizle", L"Clear SQLite database"},
        {L"SQLite geçmiş veritabanındaki tüm kayıtlar kalıcı olarak silinecek. Devam edilsin mi?", L"All records in the SQLite history database will be permanently deleted. Continue?"},
        {L"Sistem raporu oluştur", L"Generate system report"},
        {L"Donanım envanterini yeniden oku", L"Reload hardware inventory"},
        {L"Mini modda her zaman üstte tut", L"Always keep on top in mini mode"},
        {L"Alarmlarda sistem bildirimi göster", L"Show a system notification for alerts"},
        {L"Dil", L"Language"}, {L"Teknolojiler", L"Technologies"},
        {L"Windows, WMI ve yerel donanım sağlayıcıları", L"Windows, WMI and native hardware providers"},
        {L"Tümü", L"All"}, {L"Kritik", L"Critical"}, {L"Hata", L"Error"}, {L"Uyarı", L"Warning"},
        {L"Daha fazla yükle", L"Load more"}, {L"Tüm zamanlar", L"All times"},
        {L"Son 1 saat", L"Last hour"}, {L"Son 24 saat", L"Last 24 hours"}, {L"Son 7 gün", L"Last 7 days"},
        {L"Zaman aralığı", L"Time range"}, {L"Kanal başına", L"Per channel"}, {L"olay", L"events"},
        {L"Bu sağlayıcı erişilebilir veri bildirmedi.", L"This provider reported no accessible data."},
        {L"Donanım ve Windows envanteri arka planda hazırlanıyor", L"Hardware and Windows inventory is being prepared in the background"},
        {L"İşlem ayrıntıları okunuyor", L"Reading process details"},
        {L"Saat", L"Time"}, {L"Eşik", L"Threshold"}, {L"SysMonitor alarmı", L"SysMonitor alert"},
        {L"Eşik aşıldı", L"Threshold exceeded"}, {L"Normal aralığa döndü", L"Returned to normal range"},
        {L"Geçmiş veritabanı temizleniyor…", L"Clearing history database…"},
        {L"SQLite geçmiş veritabanı temizlendi", L"SQLite history database cleared"},
        {L"SQLite geçmiş veritabanı", L"SQLite history database"},
        {L"SQLite geçmiş veritabanı · henüz oluşturulmadı", L"SQLite history database · not created yet"},
        {L"Örnek ", L"Sample "}, {L"Toplama", L"Collection"}, {L"işlem", L"processes"},
        {L"Envanter okunuyor", L"Reading inventory"}, {L"Bu sayfada arama yok", L"No search on this page"},
        {L"1 yıl", L"1 year"}, {L"kayıt", L"records"}, {L"bağlanabilir uç nokta", L"connectable endpoints"},
        // Collector and sensor labels
        {L"İşlemci kullanım etkinliği", L"Processor utility"}, {L"DPC zamanı", L"DPC time"},
        {L"Kesmeler / sn", L"Interrupts / s"}, {L"Bağlam değişimleri / sn", L"Context switches / s"},
        {L"İzlek sayısı", L"Thread count"}, {L"Handle sayısı", L"Handle count"},
        {L"Sayfa hatası / sn", L"Page faults / s"}, {L"Belleğe alınan sayfa / sn", L"Pages input / s"},
        {L"Diskten yazılan sayfa / sn", L"Pages output / s"}, {L"Bekleme önbelleği", L"Standby cache"},
        {L"Değiştirilmiş sayfalar", L"Modified pages"}, {L"Yük", L"Load"},
        {L"VRAM kapasitesi", L"VRAM capacity"}, {L"VRAM kullanımı", L"VRAM usage"},
        {L"Paylaşılan bellek", L"Shared memory"}, {L"Etkinlik", L"Activity"},
        {L"Okuma IOPS", L"Read IOPS"}, {L"Yazma IOPS", L"Write IOPS"},
        {L"Okuma gecikmesi", L"Read latency"}, {L"Yazma gecikmesi", L"Write latency"},
        {L"Kuyruk", L"Queue"}, {L"Link RX", L"Link RX"}, {L"Toplam gelen", L"Total received"},
        {L"Toplam giden", L"Total sent"}, {L"Paket hataları", L"Packet errors"},
        {L"CPU sıcaklığı", L"CPU temperature"}, {L"CPU ortalama çekirdek voltajı", L"CPU average core voltage"},
        {L"CPU zirve voltajı", L"CPU peak voltage"}, {L"SoC voltajı", L"SoC voltage"},
        {L"CPU PPT", L"CPU PPT"}, {L"CPU PPT limiti", L"CPU PPT limit"}, {L"CPU TDC", L"CPU TDC"},
        {L"CPU TDC limiti", L"CPU TDC limit"}, {L"CPU EDC", L"CPU EDC"}, {L"CPU EDC limiti", L"CPU EDC limit"},
        {L"CPU zirve etkin frekans", L"CPU effective peak clock"},
        {L"Bellek saat frekansı", L"Memory clock frequency"}, {L"CPU çekirdek gücü", L"CPU core power"},
        {L"CPU SoC gücü", L"CPU SoC power"}, {L"CPU sıcaklık limiti", L"CPU temperature limit"},
        {L"Infinity Fabric frekansı", L"Infinity Fabric frequency"},
        {L"GPU güç", L"GPU power"}, {L"GPU saat hızı", L"GPU clock speed"},
        {L"VRAM saat hızı", L"VRAM clock speed"}, {L"Fan hızı", L"Fan speed"},
        {L"Kart toplam güç", L"Total board power"}, {L"Voltaj", L"Voltage"}, {L"VRAM sıcaklığı", L"VRAM temperature"},
        {L"Fan", L"Fan"}, {L"Bellek motoru", L"Memory engine"},
        {L"AMD ADLX erişimi", L"AMD ADLX access"},
        {L"AMD ADLX (sürücü/SDK erişilemedi)", L"AMD ADLX (driver/SDK unavailable)"},
        {L"Sensör verileri", L"Sensor data"}, {L"NVML erişimi", L"NVML access"},
        {L"NVML / sürücü erişilemedi", L"NVML / driver unavailable"},
        {L"IGCL erişimi", L"IGCL access"}, {L"IGCL / sürücü erişilemedi", L"IGCL / driver unavailable"},
        {L"NVIDIA GPU", L"NVIDIA GPU"}, {L"Intel GPU", L"Intel GPU"}, {L"Sensör okuma", L"Sensor read"},
        // Process inspection
        {L"Süreç ayrıntısı", L"Process details"},
        {L"Süreç kapandı, PID değişti veya erişim reddedildi.", L"Process exited, PID changed or access was denied."},
        {L"Başlama", L"Start"}, {L"Kernel CPU zamanı", L"Kernel CPU time"},
        {L"User CPU zamanı", L"User CPU time"}, {L"Dosya yolu", L"File path"},
        {L"Toplam okuma transferi", L"Total read transfer"}, {L"Toplam yazma transferi", L"Total write transfer"},
        {L"Diğer transfer", L"Other transfer"}, {L"Okuma işlemleri", L"Read operations"},
        {L"Yazma işlemleri", L"Write operations"}, {L"İzlekler", L"Threads"},
        {L"Öncelik ", L"Priority "}, {L"İzlek detayı okunamadı", L"Thread details could not be read"},
        {L"Yüklü modüller", L"Loaded modules"}, {L"Modül listesine erişilemedi", L"Module list could not be accessed"},
        // Frame capture
        {L"Ana swap chain", L"Primary swap chain"}, {L"Düşen kare", L"Dropped frames"},
        {L"Ekranda gösterim FPS (ortalama)", L"Displayed FPS (average)"},
        {L"En yavaş %1 ort. FPS", L"Slowest 1% avg. FPS"},
        {L"Intel PresentMon 2.6.1 · v1 sütunları", L"Intel PresentMon 2.6.1 · v1 columns"},
        {L"Kare sayısı", L"Frame count"}, {L"Ortalama present aralığı", L"Average present interval"},
        {L"P99 present aralığı", L"P99 present interval"}, {L"Adres", L"Address"},
        {L"Uygulama FPS (ortalama)", L"Application FPS (average)"},
        // ETW trace
        {L"Trace kaydı", L"Trace capture"}, {L"Dosya", L"File"}, {L"Toplam", L"Total"},
        {L"Kaybolan olay", L"Lost events"},
        {L"Kaybolan tampon", L"Lost buffers"}, {L"Yazılan tampon", L"Buffers written"},
        {L"Çözümlenen ağ paketi", L"Decoded network packets"}, {L"Çözümlenen disk G/Ç", L"Decoded disk I/O"},
        {L"Şema çözümleme hatası", L"Schema decode errors"},
        {L"ETW başlığındaki PID bazında olay sayısı", L"Event count by PID in ETW header"},
        {L"Fiziksel disk G/Ç baytları", L"Physical disk I/O bytes"},
        {L"İşlem bazında TCP/UDP paket baytları", L"TCP/UDP packet bytes by process"},
        {L"Veri", L"Data"}, {L"Kayıtta çözümlenmiş olay yok", L"No events decoded in capture"},
        {L"Önceki kayıt çözümlemesi devam ediyor", L"Previous capture analysis is still running"},
        {L"Trace dizini oluşturulamadı", L"Could not create trace directory"},
        {L"Tanılama oturumu hazır", L"Diagnostics session ready"},
        {L"ETW kayıt sürüyor · 128 MiB döngüsel dosya", L"ETW capture running · 128 MiB circular file"},
        {L"ETW durdurma hatası", L"ETW stop error"}, {L"Kayıt tamamlandı, analiz ediliyor", L"Capture completed, analysing"},
        {L"ETL veri analizi hazır", L"ETL data analysis ready"},
        {L"sistem trace için yönetici yetkisi gerekebilir", L"administrator privileges may be required for system trace"},
        // History status strings
        {L"Geçmiş veritabanı açılamadı", L"History database could not be opened"},
        {L"Geçmiş şeması erişilemedi", L"History schema could not be accessed"},
        {L"Geçmiş hazırlığı başarısız", L"History preparation failed"},
        {L"SQLite · ham kayıt; özet desteklenmedi", L"SQLite · raw records; rollups unavailable"},
        {L"SQLite · 24 saat ham / 30 gün özet / 365 gün saatlik", L"SQLite · 24h raw / 30d minute rollups / 365d hourly rollups"},
        {L"Geçmiş yazımı bekliyor", L"Waiting to write history"}, {L"Geçmiş yazım hatası", L"History write error"},
        {L"SQLite · 24 saat ham", L"SQLite · 24h raw"}, {L"SQLite · yerel ölçüm geçmişi", L"SQLite · local measurement history"},
        {L"Geçmiş veritabanı açık değil", L"History database is not open"},
        {L"Geçmiş temizlenemedi", L"History could not be cleared"},
        {L"SQLite · geçmiş temizlendi", L"SQLite · history cleared"},
        {L"Ölçüm sağlayıcısı hatası · yeniden deneniyor", L"Measurement provider error · retrying"},
        {L"Envanter sorgusu", L"Inventory query"},
        {L"Sorgu hatası; yeniden yenileyebilirsiniz.", L"Query error; you can refresh again."},
        // Inventory and applications
        {L"Sürüm", L"Version"}, {L"Yayıncı", L"Publisher"}, {L"Yükleme tarihi", L"Install date"},
        {L"Konum", L"Location"}, {L"Dosya sistemi", L"File system"}, {L"Kapasite", L"Capacity"},
        {L"Boş", L"Free"}, {L"Kullanılan", L"Used"}, {L"Olay kimliği", L"Event ID"},
        {L"Seviye", L"Level"}, {L"NVMe SMART · PhysicalDrive", L"NVMe SMART · PhysicalDrive"},
        {L"NVMe IOCTL · 60 sn", L"NVMe IOCTL · 60 s"}, {L"Kritik uyarı biti", L"Critical warning bits"},
        {L"Sıcaklık", L"Temperature"}, {L"Kalan spare", L"Remaining spare"}, {L"Spare eşiği", L"Spare threshold"},
        {L"Kullanılan ömür", L"Percentage used"}, {L"Okunan data units", L"Data units read"},
        {L"Yazılan data units", L"Data units written"}, {L"Host okuma komutları", L"Host read commands"},
        {L"Host yazma komutları", L"Host write commands"}, {L"Controller busy dakika", L"Controller busy minutes"},
        {L"Güç döngüsü", L"Power cycles"}, {L"Çalışma saati", L"Power-on hours"},
        {L"Güvensiz kapanma", L"Unsafe shutdowns"}, {L"Media hatası", L"Media errors"},
        {L"Hata logu girdisi", L"Error log entries"},
        {L"Bu sistemde raporlanan kayıt yok", L"No records reported on this system"},
        {L"Veri sunulmadı / erişim yok", L"Data not provided / access denied"},
        {L"Kanal", L"Channel"}, {L"Zaman", L"Time"}, {L"Mesaj", L"Message"},
        {L"CPU · AMD Ryzen SDK", L"CPU · AMD Ryzen SDK"},
        {L"Ryzen SDK yardımcı bağlantısı kesildi", L"Ryzen SDK helper connection lost"},
        {L"Ryzen SDK yanıt zaman aşımı", L"Ryzen SDK response timeout"},
        {L"Ryzen SDK: ", L"Ryzen SDK: "},
        {L"Ryzen SDK geçerli metrik döndürmedi", L"Ryzen SDK returned no valid metrics"},
        {L"Başka bir SysMonitor Ryzen telemetri oturumu çalışıyor", L"Another SysMonitor Ryzen telemetry session is running"},
        {L"Yardımcı dosya yolu okunamadı", L"Could not read helper file path"},
        {L"Program Files bulunamadı", L"Program Files not found"},
        {L"Yerel Ryzen SDK veya yardımcı uygulama bulunamadı", L"Local Ryzen SDK or helper application not found"},
        {L"SDK çıktı kanalı açılamadı", L"Could not open SDK output pipe"},
        {L"SDK girdi kanalı açılamadı", L"Could not open SDK input pipe"},
        {L"SDK kanal güvenliği hatası", L"SDK pipe security error"},
        {L"SDK yardımcısı başlatılamadı: ", L"SDK helper could not be started: "},
        {L"Anakart", L"Motherboard"}, {L"Bellek modülü", L"Memory module"}, {L"Fiziksel disk", L"Physical disk"},
        {L"Storage", L"Storage"}, {L"Reliability", L"Reliability"}, {L"İşletim sistemi", L"Operating system"},
        {L"Sistem", L"System"}, {L"Adaptör", L"Adapter"}, {L"PnP", L"PnP"}, {L"Monitör", L"Monitor"},
        {L"Ses", L"Audio"}, {L"Pil", L"Battery"}, {L"Servis", L"Service"}, {L"Sürücü", L"Driver"},
        {L"Başlangıç", L"Startup"}, {L"TPM", L"TPM"}, {L"Antivirüs", L"Antivirus"},
        {L"Disk şifreleme", L"Disk encryption"},
        // Advanced inventory
        {L"Evet", L"Yes"}, {L"Hayır", L"No"}, {L"CPU fiziksel topolojisi", L"CPU physical topology"},
        {L"Paket", L"Package"}, {L"Fiziksel çekirdek", L"Physical cores"},
        {L"Mantıksal işlemci", L"Logical processors"}, {L"İşlemci grubu", L"Processor groups"},
        {L"NUMA düğümü", L"NUMA nodes"}, {L"CPUID mimari özellikleri", L"CPUID architectural features"},
        {L"Üretici", L"Manufacturer"}, {L"Aile / Model / Stepping", L"Family / Model / Stepping"},
        {L"SSE / SSE2", L"SSE / SSE2"}, {L"SSE4.1 / SSE4.2", L"SSE4.1 / SSE4.2"},
        {L"AVX (OS ile kullanılabilir)", L"AVX (available to OS)"},
        {L"AVX2 (OS ile kullanılabilir)", L"AVX2 (available to OS)"},
        {L"BMI1 / BMI2", L"BMI1 / BMI2"}, {L"Hypervisor", L"Hypervisor"}, {L"AMD SVM", L"AMD SVM"},
        {L"Etkin ekran", L"Active display"}, {L"Bağlantı teknolojisi", L"Connection technology"},
        {L"Ekran", L"Display"}, {L"Etkin çözünürlük", L"Active resolution"}, {L"Yenileme hızı", L"Refresh rate"},
        {L"Gelişmiş renk desteği", L"Advanced color support"}, {L"Gelişmiş renk etkin", L"Advanced color enabled"},
        {L"Renk bit derinliği", L"Color bit depth"}, {L"Güç yönetimi", L"Power management"},
        {L"Güç kaynağı", L"Power source"}, {L"Batarya", L"Battery"}, {L"Etkin güç planı", L"Active power plan"},
        {L"Uyku (S3)", L"Sleep (S3)"}, {L"Hazırda bekletme (S4)", L"Hibernate (S4)"},
        {L"Sistem pili", L"System battery"}, {L"Önyükleme ve güvenlik", L"Boot and security"},
        {L"Ürün yazılımı modu", L"Firmware mode"}, {L"Firmware modu", L"Firmware mode"},
        {L"Veri erişilemiyor", L"Data unavailable"}, {L"UEFISecureBootEnabled", L"UEFISecureBootEnabled"},
        {L"Etki alanı güvenlik duvarı", L"Domain firewall"},
        {L"Genel ağ güvenlik duvarı", L"Public network firewall"},
        {L"Özel ağ güvenlik duvarı", L"Private network firewall"},
        {L"Bağlantı durumu", L"Connection status"}, {L"Wi-Fi", L"Wi-Fi"}, {L"SSID", L"SSID"},
        {L"Sinyal", L"Signal"}, {L"Alma bağlantı hızı", L"Receive link speed"},
        {L"Gönderme bağlantı hızı", L"Transmit link speed"},
        {L"Görev", L"Task"}, {L"Yol", L"Path"}, {L"Etkin", L"Enabled"},
        {L"Son çalışma", L"Last run"}, {L"Sonraki çalışma", L"Next run"}, {L"Son sonuç", L"Last result"},
        {L"Devre dışı", L"Disabled"}, {L"Kuyrukta", L"Queued"}, {L"Çalışıyor", L"Running"},
        {L"Hazır", L"Ready"}, {L"Tarih", L"Date"}, {L"Sonuç kodu", L"Result code"},
        {L"Güncelleme", L"Update"},
        // SMBIOS
        {L"SMBIOS firmware tablosu", L"SMBIOS firmware table"},
        {L"Tablo boyutu", L"Table size"}, {L"Çözümlenen kayıt", L"Decoded records"},
        {L"Tür", L"Type"}, {L"Handle", L"Handle"},
        {L"GetSystemFirmwareTable · DMTF SMBIOS", L"GetSystemFirmwareTable · DMTF SMBIOS"},
        {L"Kasa", L"Chassis"}, {L"İşlemci soketi", L"Processor socket"},
        {L"Genişleme yuvası", L"Expansion slot"}, {L"Bellek dizisi", L"Memory array"},
        {L"Bellek yuvası", L"Memory device"}, {L"Bellek adres dizisi", L"Memory array mapped address"},
        {L"Bellek aygıtı adres aralığı", L"Memory device mapped address"},
        {L"Ürün", L"Product"}, {L"Kasa türü", L"Chassis type"}, {L"Soket", L"Socket"},
        {L"Maksimum hız", L"Max speed"}, {L"Ürün yazılımı hız bilgisi", L"Firmware speed info"},
        {L"Firmware hız bilgisi", L"Firmware speed info"},
        {L"Önbellek yapılandırması", L"Cache configuration"},
        {L"Kurulu önbellek boyut kodu", L"Installed cache size code"},
        {L"Yuva", L"Slot"}, {L"Yuva türü", L"Slot type"},
        {L"Veri yolu genişliği kodu", L"Bus width code"}, {L"Kullanım durumu", L"Usage"},
        {L"Kullanım", L"Usage"}, {L"Kullanımda", L"In use"},
        {L"PCI aygıt/fonksiyon", L"PCI device/function"}, {L"PCI bus", L"PCI bus"},
        {L"ECC kodu", L"ECC code"}, {L"Bellek yuvası sayısı", L"Memory device count"},
        {L"Maksimum kapasite", L"Max capacity"}, {L"Bank", L"Bank"}, {L"Parça numarası", L"Part number"},
        {L"Bellek dizisi handle", L"Memory array handle"}, {L"Boş yuva", L"Empty slot"},
        {L"Bellek tipi", L"Memory type"}, {L"Toplam veri genişliği", L"Total width"},
        {L"Veri genişliği", L"Data width"}, {L"Rank", L"Rank"}, {L"Nominal hız", L"Speed"},
        {L"Yapılandırılmış hız", L"Configured speed"},
        {L"Yapılandırılmış voltaj", L"Configured voltage"},
        {L"Başlangıç bayt adresi", L"Starting address"}, {L"Bitiş bayt adresi", L"Ending address"},
        {L"İlgili handle", L"Associated handle"},
        // Reports
        {L"Sistem raporu", L"System report"}, {L"Canlı ölçümler", L"Live measurements"},
        {L"Sistem envanteri", L"System inventory"}, {L"Kategori", L"Category"},
        // Human-readable English labels for raw WMI property names
        {L"Name", L"Name"}, {L"Manufacturer", L"Manufacturer"}, {L"Version", L"Version"},
        {L"NumberOfCores", L"Core count"}, {L"NumberOfLogicalProcessors", L"Logical processor count"},
        {L"NumberOfEnabledCore", L"Enabled core count"}, {L"MaxClockSpeed", L"Max clock speed"},
        {L"CurrentClockSpeed", L"Current clock speed"}, {L"L2CacheSize", L"L2 cache size"},
        {L"L3CacheSize", L"L3 cache size"}, {L"SocketDesignation", L"Socket"},
        {L"Architecture", L"Architecture"}, {L"VirtualizationFirmwareEnabled", L"Firmware virtualization"},
        {L"Revision", L"Revision"}, {L"Product", L"Product"}, {L"HostingBoard", L"Motherboard"},
        {L"SMBIOSBIOSVersion", L"SMBIOS BIOS version"}, {L"ReleaseDate", L"Release date"},
        {L"SMBIOSMajorVersion", L"SMBIOS major version"}, {L"SMBIOSMinorVersion", L"SMBIOS minor version"},
        {L"DeviceLocator", L"Slot location"}, {L"BankLabel", L"Bank label"}, {L"PartNumber", L"Part number"},
        {L"Capacity", L"Capacity"}, {L"Speed", L"Speed"}, {L"ConfiguredClockSpeed", L"Configured clock speed"},
        {L"SMBIOSMemoryType", L"SMBIOS memory type"}, {L"DataWidth", L"Data width"}, {L"TotalWidth", L"Total width"},
        {L"ConfiguredVoltage", L"Configured voltage"}, {L"DriverVersion", L"Driver version"},
        {L"DriverDate", L"Driver date"}, {L"VideoProcessor", L"Video processor"},
        {L"PNPDeviceID", L"PnP device ID"}, {L"CurrentHorizontalResolution", L"Horizontal resolution"},
        {L"CurrentVerticalResolution", L"Vertical resolution"}, {L"CurrentRefreshRate", L"Refresh rate"},
        {L"Model", L"Model"}, {L"FirmwareRevision", L"Firmware revision"}, {L"InterfaceType", L"Interface type"},
        {L"Size", L"Size"}, {L"MediaType", L"Media type"}, {L"Status", L"Status"},
        {L"BytesPerSector", L"Bytes per sector"}, {L"Partitions", L"Partitions"}, {L"DeviceID", L"Device ID"},
        {L"FriendlyName", L"Friendly name"}, {L"BusType", L"Bus type"}, {L"HealthStatus", L"Health status"},
        {L"OperationalStatus", L"Operational status"}, {L"FirmwareVersion", L"Firmware version"},
        {L"DeviceId", L"Device ID"}, {L"Temperature", L"Temperature"}, {L"Wear", L"Wear"},
        {L"PowerOnHours", L"Power-on hours"}, {L"ReadErrorsTotal", L"Read errors total"},
        {L"WriteErrorsTotal", L"Write errors total"}, {L"ReadErrorsUncorrected", L"Uncorrected read errors"},
        {L"WriteErrorsUncorrected", L"Uncorrected write errors"}, {L"Caption", L"Caption"},
        {L"BuildNumber", L"Build number"}, {L"OSArchitecture", L"OS architecture"},
        {L"InstallDate", L"Install date"}, {L"LastBootUpTime", L"Last boot time"},
        {L"TotalVisibleMemorySize", L"Total visible memory"}, {L"FreePhysicalMemory", L"Free physical memory"},
        {L"Locale", L"Locale"}, {L"SystemType", L"System type"}, {L"NumberOfProcessors", L"Processor count"},
        {L"TotalPhysicalMemory", L"Total physical memory"}, {L"HypervisorPresent", L"Hypervisor present"},
        {L"Description", L"Description"}, {L"IPSubnet", L"IP subnet"}, {L"DefaultIPGateway", L"Default gateway"},
        {L"DNSServerSearchOrder", L"DNS servers"}, {L"DHCPEnabled", L"DHCP enabled"}, {L"IPEnabled", L"IP enabled"},
        {L"PNPClass", L"PnP class"}, {L"ConfigManagerErrorCode", L"Device Manager error code"},
        {L"MonitorManufacturer", L"Monitor manufacturer"}, {L"ScreenWidth", L"Screen width"},
        {L"ScreenHeight", L"Screen height"}, {L"EstimatedChargeRemaining", L"Estimated charge remaining"},
        {L"BatteryStatus", L"Battery status"}, {L"DesignVoltage", L"Design voltage"},
        {L"DisplayName", L"Display name"}, {L"State", L"State"}, {L"StartMode", L"Start mode"},
        {L"ProcessId", L"Process ID"}, {L"PathName", L"Path"}, {L"DeviceName", L"Device name"},
        {L"DriverProviderName", L"Driver provider"}, {L"InfName", L"INF name"}, {L"IsSigned", L"Signed"},
        {L"Location", L"Location"}, {L"Command", L"Command"}, {L"ManufacturerId", L"Manufacturer ID"},
        {L"ManufacturerVersion", L"Manufacturer version"}, {L"SpecVersion", L"Spec version"},
        {L"IsEnabled_InitialValue", L"Enabled at start"}, {L"IsActivated_InitialValue", L"Activated at start"},
        {L"displayName", L"Display name"}, {L"productState", L"Product state"}, {L"timestamp", L"Timestamp"},
        {L"DriveLetter", L"Drive letter"}, {L"ProtectionStatus", L"Protection status"},
        {L"VolumeType", L"Volume type"}, {L"InstallLocation", L"Install location"},
        {L"DisplayVersion", L"Display version"}
    };
    return dictionary;
}

const std::unordered_map<std::wstring_view, std::wstring_view>& TurkishDisplayFixes() {
    static const std::unordered_map<std::wstring_view, std::wstring_view> fixes = {
        {L"Working set", L"Çalışma kümesi"},
        {L"Peak working set", L"En yüksek çalışma kümesi"},
        {L"Private bytes", L"Özel baytlar"},
        {L"Page faults", L"Sayfa hataları"},
        {L"GPU hotspot", L"GPU sıcak noktası"},
        {L"Handle", L"Tanıtıcı"},
        {L"Kalan spare", L"Kalan yedek oranı"},
        {L"Spare eşiği", L"Yedek eşiği"},
        {L"Okunan data units", L"Okunan veri birimleri"},
        {L"Yazılan data units", L"Yazılan veri birimleri"},
        {L"Controller busy dakika", L"Denetleyici meşgul dakikası"},
        {L"Host okuma komutları", L"Ana makine okuma komutları"},
        {L"Host yazma komutları", L"Ana makine yazma komutları"},
        {L"Storage", L"Depolama"},
        {L"Reliability", L"Güvenilirlik"},
        {L"Rank", L"Kanal (Rank)"},
        // Common WMI field names and raw status values.
        {L"Name", L"Ad"}, {L"Manufacturer", L"Üretici"}, {L"Version", L"Sürüm"},
        {L"DeviceLocator", L"Yuva konumu"}, {L"BankLabel", L"Banka etiketi"}, {L"PartNumber", L"Parça numarası"},
        {L"Capacity", L"Kapasite"}, {L"Speed", L"Hız"}, {L"ConfiguredClockSpeed", L"Yapılandırılmış saat hızı"},
        {L"SMBIOSMemoryType", L"SMBIOS bellek türü"}, {L"DataWidth", L"Veri genişliği"},
        {L"TotalWidth", L"Toplam genişlik"}, {L"ConfiguredVoltage", L"Yapılandırılmış voltaj"},
        {L"DriverVersion", L"Sürücü sürümü"}, {L"DriverDate", L"Sürücü tarihi"},
        {L"VideoProcessor", L"Video işlemcisi"}, {L"PNPDeviceID", L"PnP aygıt kimliği"},
        {L"CurrentHorizontalResolution", L"Yatay çözünürlük"}, {L"CurrentVerticalResolution", L"Dikey çözünürlük"},
        {L"CurrentRefreshRate", L"Yenileme hızı"}, {L"FirmwareRevision", L"Ürün yazılımı revizyonu"},
        {L"InterfaceType", L"Arayüz türü"}, {L"Size", L"Boyut"}, {L"MediaType", L"Ortam türü"},
        {L"Status", L"Durum"}, {L"BytesPerSector", L"Sektör başına bayt"}, {L"Partitions", L"Bölüm sayısı"},
        {L"DeviceID", L"Aygıt kimliği"}, {L"FriendlyName", L"Görünen ad"}, {L"BusType", L"Veri yolu türü"},
        {L"HealthStatus", L"Sağlık durumu"}, {L"OperationalStatus", L"Çalışma durumu"},
        {L"FirmwareVersion", L"Ürün yazılımı sürümü"}, {L"DeviceId", L"Aygıt kimliği"},
        {L"ReadErrorsTotal", L"Toplam okuma hatası"}, {L"WriteErrorsTotal", L"Toplam yazma hatası"},
        {L"ReadErrorsUncorrected", L"Düzeltilemeyen okuma hatası"}, {L"WriteErrorsUncorrected", L"Düzeltilemeyen yazma hatası"},
        {L"Caption", L"Başlık"}, {L"BuildNumber", L"Derleme numarası"},
        {L"OSArchitecture", L"İşletim sistemi mimarisi"}, {L"InstallDate", L"Kurulum tarihi"},
        {L"LastBootUpTime", L"Son önyükleme zamanı"}, {L"TotalVisibleMemorySize", L"Toplam görünür bellek"},
        {L"FreePhysicalMemory", L"Boş fiziksel bellek"}, {L"Locale", L"Bölge ayarı"},
        {L"SystemType", L"Sistem türü"}, {L"NumberOfProcessors", L"İşlemci sayısı"},
        {L"NumberOfLogicalProcessors", L"Mantıksal işlemci sayısı"}, {L"TotalPhysicalMemory", L"Toplam fiziksel bellek"},
        {L"HypervisorPresent", L"Hypervisor etkin"}, {L"Description", L"Açıklama"},
        {L"IPAddress", L"IP adresi"}, {L"IPSubnet", L"IP alt ağı"}, {L"DefaultIPGateway", L"Varsayılan ağ geçidi"},
        {L"DNSServerSearchOrder", L"DNS sunucuları"}, {L"DHCPEnabled", L"DHCP etkin"}, {L"IPEnabled", L"IP etkin"},
        {L"PNPClass", L"PnP sınıfı"}, {L"ConfigManagerErrorCode", L"Aygıt yöneticisi hata kodu"},
        {L"MonitorManufacturer", L"Monitör üreticisi"}, {L"ScreenWidth", L"Ekran genişliği"},
        {L"ScreenHeight", L"Ekran yüksekliği"}, {L"EstimatedChargeRemaining", L"Kalan şarj"},
        {L"BatteryStatus", L"Pil durumu"}, {L"DesignVoltage", L"Tasarım voltajı"},
        {L"DisplayName", L"Görünen ad"}, {L"State", L"Durum"}, {L"StartMode", L"Başlangıç türü"},
        {L"ProcessId", L"İşlem kimliği"}, {L"PathName", L"Yol adı"}, {L"DeviceName", L"Aygıt adı"},
        {L"DriverProviderName", L"Sürücü sağlayıcısı"}, {L"InfName", L"INF adı"}, {L"IsSigned", L"İmzalı"},
        {L"Command", L"Komut"}, {L"ManufacturerId", L"Üretici kimliği"},
        {L"ManufacturerVersion", L"Üretici sürümü"}, {L"SpecVersion", L"Belirtim sürümü"},
        {L"IsEnabled_InitialValue", L"Başlangıçta etkin"}, {L"IsActivated_InitialValue", L"Başlangıçta etkinleştirilmiş"},
        {L"displayName", L"Görünen ad"}, {L"productState", L"Ürün durumu"}, {L"timestamp", L"Zaman damgası"},
        {L"DriveLetter", L"Sürücü harfi"}, {L"ProtectionStatus", L"Koruma durumu"}, {L"VolumeType", L"Birim türü"},
        {L"NumberOfCores", L"Çekirdek sayısı"}, {L"NumberOfEnabledCore", L"Etkin çekirdek sayısı"},
        {L"MaxClockSpeed", L"Maksimum saat hızı"}, {L"CurrentClockSpeed", L"Geçerli saat hızı"},
        {L"L2CacheSize", L"L2 önbellek boyutu"}, {L"L3CacheSize", L"L3 önbellek boyutu"},
        {L"SocketDesignation", L"Soket adı"}, {L"Architecture", L"Mimari"},
        {L"VirtualizationFirmwareEnabled", L"Ürün yazılımı sanallaştırması"}, {L"Revision", L"Revizyon"},
        {L"HostingBoard", L"Anakart"}, {L"SMBIOSBIOSVersion", L"SMBIOS BIOS sürümü"},
        {L"SMBIOSMajorVersion", L"SMBIOS ana sürümü"}, {L"SMBIOSMinorVersion", L"SMBIOS alt sürümü"},
        {L"ReleaseDate", L"Yayın tarihi"}, {L"Location", L"Konum"},
        {L"Running", L"Çalışıyor"}, {L"Stopped", L"Durduruldu"}, {L"OK", L"Tamam"},
        {L"True", L"Evet"}, {L"False", L"Hayır"}, {L"Unknown", L"Bilinmiyor"},
        {L"Auto", L"Otomatik"}, {L"Manual", L"El ile"}, {L"Disabled", L"Devre dışı"}, {L"Enabled", L"Etkin"},
        {L"Firmware modu", L"Ürün yazılımı modu"}, {L"Product", L"Ürün"},
        {L"Temperature", L"Sıcaklık"}, {L"Wear", L"Aşınma oranı"}, {L"PowerOnHours", L"Çalışma saati"},
        {L"ReadErrorsTotal", L"Toplam okuma hatası"}, {L"WriteErrorsTotal", L"Toplam yazma hatası"},
        {L"ReadErrorsUncorrected", L"Düzeltilemeyen okuma hatası"},
        {L"WriteErrorsUncorrected", L"Düzeltilemeyen yazma hatası"},
        {L"FirmwareVersion", L"Ürün yazılımı sürümü"}
    };
    return fixes;
}

std::wstring TranslateEnglish(std::wstring_view text) {
    if (text.empty()) return {};
    const auto& dictionary = EnglishDictionary();
    if (auto it = dictionary.find(text); it != dictionary.end()) return std::wstring(it->second);

    // Prefix rules for generated labels and status messages (checked before
    // composed-label splitting, because some statuses contain " · ").
    static const std::vector<std::pair<std::wstring_view, std::wstring_view>> prefixes = {
        {L"İzlek ", L"Thread "},
        {L"Frekans ", L"Frequency "},
        {L"Çekirdek ", L"Core "},
        {L"Süreç ", L"Process "},
        {L"CPU etkin çekirdek indeksi ", L"CPU effective core index "},
        {L"ETW başlatılamadı · Windows hata ", L"ETW could not start · Windows error "},
        {L"ETW durdurma hata ", L"ETW stop error "},
        {L"ETL analiz sonucu ", L"ETL analysis result "},
        {L"Etkin ekran ", L"Active display "},
        {L"Ryzen SDK: ", L"Ryzen SDK: "},
        {L"SDK yardımcısı başlatılamadı: ", L"SDK helper could not be started: "},
        {L"PresentMon gerçek kare kaydı · ", L"PresentMon live frame capture · "},
        {L"Seçilen süreçten kare kaydı alınamadı · çıkış ", L"Could not capture frames from the selected process · exit "},
        {L"Örnek ", L"Sample "}
    };
    for (const auto& [prefix, replacement] : prefixes) {
        if (text.starts_with(prefix)) {
            std::wstring output(replacement);
            output += TranslateEnglish(text.substr(prefix.size()));
            return output;
        }
    }

    // Compose labels such as "Sensörler · CPU sıcaklığı" segment by segment.
    constexpr std::wstring_view separator = L" · ";
    if (const auto first = text.find(separator); first != std::wstring_view::npos) {
        std::wstring output;
        std::wstring_view remaining = text;
        bool firstPart = true;
        while (true) {
            const auto position = remaining.find(separator);
            if (!firstPart) output += separator;
            firstPart = false;
            if (position == std::wstring_view::npos) {
                output += TranslateEnglish(remaining);
                break;
            }
            output += TranslateEnglish(remaining.substr(0, position));
            remaining.remove_prefix(position + separator.size());
        }
        return output;
    }

    // Generic suffixes for dynamic provider labels and counters.
    if (text.ends_with(L" / sn")) {
        return TranslateEnglish(text.substr(0, text.size() - 5)) + L" / s";
    }
    if (text.ends_with(L" toplam cache")) {
        return TranslateEnglish(text.substr(0, text.size() - 13)) + L" total cache";
    }
    if (text.ends_with(L" blok")) {
        return TranslateEnglish(text.substr(0, text.size() - 5)) + L" blocks";
    }
    if (text.ends_with(L" saniye")) {
        return TranslateEnglish(text.substr(0, text.size() - 7)) + L" seconds";
    }
    return std::wstring(text);
}
} // namespace

std::wstring_view Localizer::Language() {
    return currentLanguage;
}

void Localizer::SetLanguage(std::wstring_view language) {
    currentLanguage = language == L"tr" ? L"tr" : L"en";
}

std::wstring Localizer::T(std::wstring_view turkish) {
    if (currentLanguage != L"en") {
        if (auto it = TurkishDisplayFixes().find(turkish); it != TurkishDisplayFixes().end()) {
            return std::wstring(it->second);
        }
        constexpr std::wstring_view separator = L" · ";
        if (const auto first = turkish.find(separator); first != std::wstring_view::npos) {
            std::wstring output;
            std::wstring_view remaining = turkish;
            bool firstPart = true;
            while (true) {
                const auto position = remaining.find(separator);
                if (!firstPart) output += separator;
                firstPart = false;
                if (position == std::wstring_view::npos) {
                    output += T(remaining);
                    break;
                }
                output += T(remaining.substr(0, position));
                remaining.remove_prefix(position + separator.size());
            }
            return output;
        }
        return std::wstring(turkish);
    }
    return TranslateEnglish(turkish);
}

} // namespace sysmon::ui
