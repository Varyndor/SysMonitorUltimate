# Geliştirme Notları

[English](DEVELOPMENT.md) | **Türkçe**

Bu belge, SysMonitor Ultimate'ın mimarisini, veri akışını, derleme hattını ve katkıcılar için tasarım tercihlerini açıklar.

## Teknoloji yığını

- **C++23** (MSVC `/std:c++latest`, `/utf-8`, `/W4`)
- **WinUI 3** ve **Windows App SDK 2.7.2**, sabitlenmiş `winapp` araç zinciriyle üretilen C++/WinRT projeksiyonları
- `CMakePresets.json` içinde hazır ayarlarla **CMake 3.25+**
- Geçmiş için `winsqlite3` üzerinden **SQLite**
- Yerel Windows API'leri: PDH, PSAPI, IP Helper, DXGI, ETW, Olay Günlüğü, WMI, COM, Görev Zamanlayıcı, WLAN, DisplayConfig, NVMe IOCTL, SetupAPI/SMBIOS

## Kaynak düzeni

```text
src/
  main.cpp                WinUI uygulama girişi ve --verify modu
  probe.cpp               Komut satırı tanılama / rapor probu
  core/
    monitor.hpp/.cpp      İzleme iş parçacıkları, anlık görüntü modeli, alarm değerlendirmesi, geçmiş yayını
    metrics.cpp           Saf metrik yardımcıları (oranlar, CPU normalizasyonu, GPU toplama, biçimlendirme, NiceScale)
    history.hpp/.cpp      SQLite WAL yazıcı/okuyucu, CSV/JSON/HTML dışa aktarma
    trace.hpp/.cpp        ETW döngüsel izleme oturumu ve analizi
  ui/
    dashboard.hpp/.cpp    Kabuk, gezinme, zamanlayıcı, pencere olayları, tepsi, geometri, kısayollar
    theme.hpp/.cpp        Palet ve küçük arayüz fabrikaları
    chart_widget.hpp/.cpp Grafik çizimi, eksenler, üzerine gelme katmanı, lejant aç/kapa
    table_pool.hpp/.cpp   Tabloları yerinde güncellemek için yeniden kullanılan satır yuvaları
    pages_overview.cpp    Genel bakış ve uyarlanabilir yerleşim
    pages_performance.cpp CPU, bellek, GPU, depolama, ağ ve sensör sayfaları
    pages_processes.cpp   İşlemler, işlem ayrıntısı ve bağlantılar
    pages_diagnostics.cpp Alarmlar, geçmiş, kare analizi, ETW tanılama, ayarlar
    pages_inventory.cpp   Donanım/Windows/aygıt/servis/olay envanteri sayfaları
    process_icons.hpp/.cpp LRU önbellekli asenkron süreç ikonu çıkarıcı
    settings_store.hpp/.cpp Doğrulamalı JSON ayar okuyucu/yazıcı
    localization.hpp/.cpp İngilizce/Türkçe sözlük ve çeviri kuralları
  windows/
    collector.cpp         PDH/DXGI/IP Helper/Toolhelp sistem toplayıcısı, bağlantı bildirimi
    details.cpp           İşlem inceleme ve TCP/UDP bağlantı numaralandırma
    sensors.cpp           AMD ADLX GPU sensör sağlayıcısı
    other_gpu.cpp         İsteğe bağlı NVIDIA NVML ve Intel IGCL sağlayıcıları
    ryzen_bridge.cpp      İsteğe bağlı AMD Ryzen Master SDK köprüsü
    inventory.cpp         WMI/Olay Günlüğü/NVMe/birim/uygulama envanteri
    advanced_inventory.cpp CPUID topolojisi, ekran yapılandırması, güç, Secure Boot, WLAN, görevler, güncellemeler
    frames.cpp            PresentMon çağrısı ve CSV özetleme
    smbios.cpp            Ham SMBIOS ürün yazılımı tablosu ayrıştırıcısı
```

## Çalışma zamanı mimarisi

- `Monitor` arka plan `jthread` iş parçacıklarını yönetir:
  - toplama döngüsü: ayarlı aralıkla `Snapshot` toplar, alarm değerlendirmesini çalıştırır, geçmişe yazar ve değiştirilemez bir `Snapshot` yayımlar.
  - envanter taraması: istek üzerine (dil değişimi, elle yenileme, olaylarda “Daha fazla yükle”) donanım/Windows envanterini yeniler; depolama sensörlerini düzenli aralıklarla tazeler.
  - işlem inceleme çalışanı: istek üzerine modül/iş parçacığı ayrıntılarını üretir.
  - CPU sensör çalışanı: isteğe bağlı Ryzen köprüsünü örnekler.
- `TraceSession` ve `FrameCapture` gerektiğinde ETW ve PresentMon kayıtlarını çalıştırır.
- Arayüz bir `DispatcherQueueTimer` ile `Monitor::Latest()` durumunu sorgular. Güncellemeler yerinde uygulanır: metin yalnızca değiştiyse yazılır, tablo satırları `TablePool` ile yeniden kullanılır, grafikler kalıcı çokgen/çizgi/işaretçi şekillerini yeniden kullanır ve grafik yenilemeleri sınırlandırılır. Pencere küçültüldüğünde arayüz güncellemeleri atlanır; tepsi modu yalnızca düşük frekanslı tepsi ipucunu ve alarm bildirimlerini günceller.
- `Snapshot` ve `Inventory` salt okunur paylaşılan nesnelerdir; hiçbir çalışan yayımlanmış bir anlık görüntüyü değiştirmez.

## Geçmiş ve dışa aktarma

- `HistoryWriter`, `%LOCALAPPDATA%\SysMonitorUltimate\history.sqlite` altında SQLite WAL kullanır.
- Ham örnekler 24 saat, dakikalık özetler 30 gün, saatlik özetler 365 gün saklanır.
- `Monitor::ClearHistory()` temizleme işini veritabanı bağlantısına sahip çalışan iş parçacığına devreder; böylece bağlantılar arası kilitleme sorunları önlenir. Arayüz önce onay ister.
- `ExportSnapshot` UTF-8 BOM'lu CSV yazar; `ExportReport` kaçış kuralları ve yerelleştirilmiş rapor başlıklarıyla JSON veya HTML üretir.
- ETL izleme dosyaları ve kare yakalama CSV dosyaları özetleri hesaplandıktan sonra silinir; `traces/`, `frames/` ve `exports/` klasörleri sınırlı sayıda en yeni dosya ve toplam boyutla budanır (exports: en yeni 20 / 64 MB, frames: en yeni 4 / 64 MB, traces: en yeni 4 / 512 MB).
- ETW tanılama süreç başlangıç olaylarını yakalamaz; bu yüzden komut satırları ETL dosyalarına yazılmaz.

## Yerelleştirme

- Varsayılan dil İngilizce, ikinci dil Türkçedir. Tercih `settings.json` içinde `lang` olarak saklanır.
- `ui/localization.hpp`, `Localizer::T(metin)` ve dil değiştirici sunar:
  - İngilizce sözlük gezinme, sayfalar, düğmeler, ayarlar, tablo başlıkları, sağlayıcı/sensör etiketleri, WMI/SMBIOS alan adları, durumlar ve üretilen etiketleri kapsar.
  - `" · "` ile ayrılmış bileşik etiketler parça parça çevrilir.
  - Önek/sonek kuralları dinamik etiketleri ve durumları çevirir (örneğin `Mantıksal işlemci 0` → `Logical processor 0`, `15 saniye` → `15 seconds`, ETW/PresentMon durum kalıpları).
  - Türkçe modda küçük bir görünüm düzeltme haritası, karışık İngilizce sağlayıcı etiketlerini ve ham WMI alan adlarını doğal Türkçeye dönüştürür.
- Çekirdek sağlayıcılar kararlı iç Türkçe etiketleri korur (geçmiş metrik anahtarları ve arama kimlikleri olarak kullanılır); çeviri sunum sırasında ve dışa aktarmalarda yapılır. Mevcut geçmiş veritabanlarını ve arama kodlarını etkilememesi için iç metrik anahtarlarını değiştirmeyin.
- Olay günlüğü iletileri İngilizce modda önce en-US kaynaklarını ister, bulunamazsa sistem diline geri döner.

## Ayarlar

`ui/settings_store`, anahtar sırasına ve boşluklara bağlı olmayan düz bir JSON nesnesini ayrıştırır. Geçersiz veya aralık dışı değerler güvenli varsayılanlara döner (aralık 250–5000 ms, eşikler %5–100, pencere genişlik/yükseklik aralıkları, geçerli dil). Pencere geometrisi geçerli monitör çalışma alanına göre geri yüklenir; ekran dışı konumlar düzeltilir.

## Testler

`tests/core_tests.cpp`, CTest'e kayıtlı tek bir test çalıştırabilir dosyasıdır. Kapsamı:

- sayaç/oran matematiği, sıfırlanma davranışı, CPU normalizasyonu, GPU motoru ayrıştırma/toplama
- tepe değerleri, veri boşluklarını ve sıralamayı koruyan seri indirgeme
- SMBIOS tipli kayıt ayrıştırma ve kesik girdi
- BOM'lu PresentMon CSV ayrıştırma
- `ComputeNiceScale` ve alarm histerezisi (`EvaluateAlerts`)
- SQLite geçmiş kaydı/geri yükleme, özetler, saatlik geri yükleme, güvenli temizleme, CSV/JSON/HTML kaçışları ve İngilizce rapor başlıkları
- `SettingsStore` varsayılanları, JSON sıra/boşluk bağımsızlığı, doğrulama, gidiş-dönüş; dil ve bildirim ayarları
- yerelleştirme varsayılanları, sözlük aramaları, bileşik etiketler, dinamik önek/sonekler ve Türkçe teknik düzeltmeler

Güncel test sayısı: **96 çekirdek kontrol** ve 9 saf kütüphane kontrolü (`PureTests`, satıcı SDK'sı gerektirmez). `ctest --preset x64-release` ile çalıştırın. Geçmiş testleri eski ham/dakikalık/saatlik verilerin taşınmasını, başarısız yazım işlemini geri alıp tekrar denemeyi ve raporlardaki hassas alanları kapsar.

Pencere açmadan sürüm doğrulaması:
- `tools/publish.ps1`, `dist/`, `artifacts/SysMonitorUltimate-<sürüm>-win-x64-portable.zip` ve `.sha256` üretir.
- Dosya sürüm bilgisi `(Get-Item .\dist\SysMonitorUltimate.exe).VersionInfo` ile kontrol edilebilir.
- `tools/build-installer.ps1`, `dist/` klasörünü doğrular ve Inno Setup 6 (`ISCC.exe`) gerektirir.

## Derleme ve yayın hattı

1. `tools/bootstrap.ps1`
   - sabitlenmiş `winapp` CLI'ını indirir ve `winapp.yaml` paketlerini geri yükler (C++/WinRT, Windows App SDK, WIL, Windows SDK paketleri)
   - ADLX, Intel IGCL, NVML başlığı ve PresentMon'u yok sayılan `.tools/` klasörüne indirir
   - uygulama yerel çalışma zamanı klasörünü oluşturan, WinUI PRI kaynaklarını birleştiren ve `.winapp/app.local.manifest` dosyasını yazan `tools/prepare-runtime.ps1` betiğini çalıştırır
2. `cmake --preset x64-release` / `cmake --build --preset x64-release`
3. `ctest --preset x64-release`
4. `tools/publish.ps1` `dist/` klasörünü temizleyip uygulama yerel çalışma zamanını, çalıştırılabilir dosyaları (isteğe bağlı Ryzen yardımcısı ve PresentMon dahil), aynı klasörde çalışan `Start.bat`, VC çalışma zamanı DLL'lerini ve üçüncü taraf lisans dosyalarını kopyalar. Ayrıca README/LICENSE/üçüncü taraf bildirimleriyle hazırlanan `artifacts/SysMonitorUltimate-<sürüm>-win-x64-portable.zip` ve `.sha256` sağlama toplamını üretir.
   - İsteğe bağlı Authenticode imzalama: `SYSMON_CERT_THUMBPRINT` (ve `signtool.exe` PATH'te yoksa `SYSMON_SIGNTOOL`) ayarlandığında arşivlemeden önce `SysMonitorUltimate.exe` ve `SysMonitorRyzenHelper.exe` imzalanır.
5. `tools/build-installer.ps1` (isteğe bağlı, Inno Setup 6 gerektirir) `tools/installer.iss` betiğini `artifacts/SysMonitorUltimate-<sürüm>-win-x64-setup.exe` kurulum dosyasına derler; kullanıcı başına kurulum ve Başlat menüsü/Masaüstü/başlangıç kısayolları oluşturur.
6. `.github/workflows/build.yml` push/PR üzerinde bootstrap, configure, build, test ve publish çalıştırır. `.github/workflows/release.yml` `v*` etiketlerinde aynı hattı çalıştırıp taşınabilir ZIP ve sağlama toplamını GitHub Release'e ekler.

Oluşturulan klasörler (`build/`, `dist/`, `artifacts/`, `.winapp/`, `.tools/`) Git tarafından yok sayılır. Üretici SDK'ları/ikilileri depoya eklenmez. Sürüm numaraları `CMakeLists.txt`, `app.manifest` ve `src/app.rc` içindeki `VERSIONINFO` bloğunda eş tutulur (şu an `0.1.0` / `0.1.0.0`).

## Ortam ve erişim notları

- Normal izleme için yönetici yetkisi gerekmez; bazı ETW sistem izlemeleri ve belirli WMI/olay kanalları yetki isteyebilir.
- `--verify` pencere göstermeden çalışma zamanını ve canlı toplamayı başlatır, uygulama veri klasörüne `release-verification.txt` yazar.
- `ui-errors.log`, işlenmemiş WinUI istisnalarını uygulama veri klasörüne kaydeder.
- Ryzen yardımcısı ve SDK DLL kopyası yalnızca yereldir; AMD SDK DLL'leri bu depoya asla eklenmez.
- Tüm ölçümler ve geçmiş yerel makinede kalır; ağ telemetrisi yoktur.
