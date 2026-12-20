# SysMonitor Ultimate

[English](README.md) | **Türkçe**

**C++23**, **WinUI 3** ve **Windows App SDK** ile geliştirilmiş taşınabilir, yerel bir Windows sistem izleme uygulaması. Canlı telemetri, donanım envanteri, süreç incelemesi, sensör istatistikleri, SQLite geçmişi, olay günlüğü okuma, ETW tanılama ve PresentMon kare analizini tek bir masaüstü uygulamasında birleştirir.

## Öne çıkanlar

- **Canlı panel** — CPU, bellek, GPU, depolama, ağ, sıcaklık, saat hızı, güç, voltaj ve fan verileri; temiz eksen ölçekleri, üzerine gelince değer kartı ve açılıp kapatılabilen seri lejantlarıyla uyarlanabilir genel bakış.
- **Sensörler** — her sensör için anlık, minimum, maksimum ve ortalama değerler; soğuk başlangıç durumu geri bildirimi.
- **İşlemler** — sıralanabilir sütunlar, filtreleme, sistem kapasitesine göre yüzdeler, LRU önbellekli asenkron süreç ikonları, sağ tık menüsü ve modüller ile izlekleri içeren işlem ayrıntıları.
- **Bağlantılar** — IPv4/IPv6 TCP ve UDP uç noktaları, bağlantının sahibi süreçle birlikte; satıra tıklayınca işlem ayrıntıları açılır.
- **Depolama** — fiziksel disk etkinliği, IOPS, gecikme, kuyruk ve NVMe SMART sağlık verileri.
- **Ağ** — fiziksel bağdaştırıcı trafiği, bağlantı hızı, toplam baytlar ve paket hataları.
- **Donanım ve Windows envanteri** — WMI, CPUID, SMBIOS, kayıt defteri, Görev Zamanlayıcı, Windows Update geçmişi, ekran yapılandırması, güvenlik duvarı, Secure Boot, birimler, uygulamalar ve servisler.
- **Olaylar** — Sistem ve Uygulama olay günlüğü kayıtları; okunabilir mesajlar, seviye ve zaman aralığı filtreleri ve “Daha fazla yükle”.
- **Alarmlar** — CPU/RAM/Disk eşikleri; 10 saniye sürekli aşım algılama, 5 puanlık toparlanma histerezisi ve tepsi bildirimleri.
- **Geçmiş ve raporlar** — SQLite WAL geçmişi (24 saat ham örnek, 30 gün dakikalık özet, 365 gün saatlik özet) ve CSV / JSON / HTML rapor dışa aktarma.
- **ETW tanılama** — isteğe bağlı 128 MiB döngüsel ETL sistem izleme kaydı; PID bazında ağ ve disk özetleri.
- **Kare analizi** — PresentMon ile uygulama/ekran FPS, P99 kare süresi, en yavaş %1 ortalama ve düşen kareler.
- **Masaüstü entegrasyonu** — mini mod, tepsi özet ipucu, desteklenen sistemlerde Mica/Acrylic arka plan, açık/koyu tema, JSON ayarlar ve klavye kısayolları (`Ctrl+F`, `F5`, `Space`, `Esc`).
- **Çoklu dil** — **varsayılan dil İngilizce**, ikinci dil Türkçe; Ayarlar üzerinden çalışma anında değiştirilebilir.

## Gereksinimler

- Windows 10 x64 (1809 veya üzeri) ya da Windows 11 x64.
- Derleme için: Visual Studio 2022 (Build Tools veya IDE), **C++ ile masaüstü geliştirme** iş yükü, MSVC v143, Windows SDK, CMake **3.25+**, Git ve PowerShell.
- İsteğe bağlı çalışma zamanı bileşenleri:
  - Ryzen CPU sensörleri için yerel kurulumda **AMD Ryzen Master SDK** (paketle birlikte dağıtılmaz; köprü, gerekli SDK DLL'lerini yerel kurulumdan uygulama veri klasörüne kopyalar).
  - İsteğe bağlı GPU telemetrisi için **NVML / Intel IGCL** başlıkları bootstrap sırasında indirilir; çalışma zamanında ilgili sürücülerin kurulu olması gerekir.
  - **ETW sistem izleme** yönetici yetkisi gerektirebilir.

## Hızlı başlangıç (taşınabilir)

1. Taşınabilir `dist` klasörünü indirin veya derleyin.
2. `Start.bat` ya da `dist\SysMonitorUltimate.exe` dosyasını çalıştırın.
3. Çalışma zamanı dosyalarını `SysMonitorUltimate.exe` yanında tutun; uygulama yerel Windows App SDK çalışma zamanı ve birleşik kaynak dizinleri (`resources.pri`, `SysMonitorUltimate.pri`) gereklidir.

Kullanıcı verileri yalnızca `%LOCALAPPDATA%\SysMonitorUltimate` altında saklanır (`settings.json`, `history.sqlite`, `frames/`, `traces/`, `exports/`). Uygulama telemetri göndermez ve dış ağ bağlantısı kurmaz.

## Kaynaktan derleme

```powershell
.\tools\bootstrap.ps1
cmake --preset x64-release
cmake --build --preset x64-release
ctest --preset x64-release
.\tools\publish.ps1
```

`tools\bootstrap.ps1`, `winapp.yaml` içinde sabitlenmiş paketleri geri yükler, isteğe bağlı üretici başlıklarını/araçlarını (ADLX, Intel IGCL, NVML başlığı, PresentMon) indirir ve `tools\prepare-runtime.ps1` ile uygulama yerel çalışma zamanını hazırlar. `.winapp` ve `.tools` mevcutsa bootstrap atlanabilir.

Derleme ayrıca komut satırı kontrolleri için `build\bin\Release\SysMonitorProbe.exe` üretir:

```powershell
.\build\bin\Release\SysMonitorProbe.exe
.\build\bin\Release\SysMonitorProbe.exe --inventory
.\build\bin\Release\SysMonitorProbe.exe --reports
.\build\bin\Release\SysMonitorTests.exe
```

Taşınabilir çıktının penceresiz çalışma zamanı kontrolü:

```powershell
Start-Process -FilePath .\dist\SysMonitorUltimate.exe -ArgumentList '--verify' -WindowStyle Hidden -Wait
Get-Content "$env:LOCALAPPDATA\SysMonitorUltimate\release-verification.txt"
```

## Dil ve ayarlar

- **Varsayılan dil:** İngilizce.
- **İkinci dil:** Türkçe (`Settings → Language → Türkçe` / `Ayarlar → Dil → Türkçe`).
- Tercih, `%LOCALAPPDATA%\SysMonitorUltimate\settings.json` içinde `"lang": "en"` veya `"lang": "tr"` olarak saklanır.
- Tüm uygulama arayüzü metinleri yerelleştirme katmanından geçer. Windows'un kendisinden gelen bazı veriler (olay günlüğü iletileri, WMI/sağlayıcı değerleri, aygıt adları) Windows diline veya sağlayıcı kaynaklarına bağlıdır; olay günlüğü iletileri İngilizce dil kaynağı yoksa sistem diline geri döner.

## Proje düzeni

```text
src/
  core/        Metrikler, izleme iş parçacığı döngüsü, SQLite geçmişi, ETW kayıt oturumu
  ui/          WinUI 3 paneli, tema, grafikler, tablo havuzu, yerelleştirme, ayarlar
  windows/     Toplayıcılar, WMI/envanter sağlayıcıları, sensörler, ayrıntılar, PresentMon köprüsü
tests/         Çekirdek ve fixture testleri (73 kontrol)
tools/         Bağımlılık bootstrap, çalışma zamanı hazırlama, taşınabilir yayın betikleri
docs/          Geliştirme notları (İngilizce birincil, Türkçe ikincil)
assets/        Uygulama simgesi varlıkları
CMakeLists.txt, CMakePresets.json, .clang-format, winapp.yaml
```

Mimari, veri kaynakları ve tasarım notları için: [docs/DEVELOPMENT.tr.md](docs/DEVELOPMENT.tr.md) (English: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)).

## Bilinen sınırlamalar

- Yalnızca Windows x64; Windows 11 ve ARM64 tam olarak doğrulanmadı.
- Üretici sensörleri kurulu sürücülere/SDK'lara ve erişim izinlerine bağlıdır; desteklenmeyen metrikler değer yerine “—” veya sağlayıcı durumu gösterir.
- ETW tanılama sistem izlemesi için yükseltilmiş yetki gerektirir; kare analizi için PresentMon gerekir.
- Bazı Windows/sağlayıcı metinleri Windows dilinde kalabilir; tam yerelleştirme uygulama arayüzü ve uygulamanın ürettiği metinler için sağlanır.
- Kare yakalama sonuçları çalışan oyuna ve sunum moduna bağlıdır.

## Katkı, güvenlik ve lisans

- [Katkı rehberi (İngilizce)](CONTRIBUTING.md)
- [Güvenlik politikası](SECURITY.md)
- [Değişiklik günlüğü](CHANGELOG.md)
- [Üçüncü taraf bildirimleri](THIRD_PARTY_NOTICES.md)
- [MIT Lisansı](LICENSE)

SysMonitor Ultimate MIT Lisansı ile yayımlanır. Üretici SDK'ları ve araçları bu depoda yeniden dağıtılmaz; bkz. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
