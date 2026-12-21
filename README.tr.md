# SysMonitor Ultimate

[English](README.md) | **Türkçe**

**C++23**, **WinUI 3** ve **Windows App SDK** ile geliştirilmiş taşınabilir, yerel bir Windows sistem izleme uygulaması. Canlı telemetri, donanım envanteri, süreç incelemesi, sensör istatistikleri, SQLite geçmişi, olay günlüğü okuma, ETW tanılama ve PresentMon kare analizini tek bir masaüstü uygulamasında birleştirir.

## Öne çıkanlar

- **Canlı panel** — CPU, bellek, GPU, depolama, ağ, sıcaklık, saat hızı, güç, voltaj ve fan verileri; temiz eksen ölçekleri, üzerine gelince değer kartı ve açılıp kapatılabilen seri lejantlarıyla uyarlanabilir genel bakış.
- **Sensörler** — her sensör için anlık, minimum, maksimum ve ortalama değerler; soğuk başlangıç durumu geri bildirimi.
- **İşlemler** — sıralanabilir sütunlar, filtreleme, sistem kapasitesine göre yüzdeler, LRU önbellekli asenkron süreç ikonları, sağ tık menüsü ve modüller ile iş parçacıklarını içeren işlem ayrıntıları.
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

- Windows 10 x64 (1903 veya üzeri) ya da Windows 11 x64.
- Derleme için: Visual Studio 2022 (Build Tools veya IDE), **C++ ile masaüstü geliştirme** iş yükü, MSVC v143, Windows SDK, CMake **3.25+**, Git ve PowerShell. Windows `tar` XZ arşivlerini açamıyorsa NVML bağımlılığı için 7-Zip kurun.
- İsteğe bağlı çalışma zamanı bileşenleri:
  - Ryzen CPU sensörleri için yerel kurulumda **AMD Ryzen Master SDK**. İsteğe bağlı `SysMonitorRyzenHelper.exe`, yapılandırma sırasında SDK başlıkları ve DLL'i mevcutsa derlenir. GitHub üzerinde derlenen paket bu yardımcıyı içermez. Ryzen telemetrisi için yerel SDK ile kaynaktan derleyin. Köprü, gerekli SDK DLL'lerini yerel kurulumdan uygulama veri klasörüne kopyalar.
  - İsteğe bağlı GPU telemetrisi için **NVML / Intel IGCL** başlıkları bootstrap sırasında indirilir; çalışma zamanında ilgili sürücülerin kurulu olması gerekir.
  - **ETW sistem izleme** yönetici yetkisi gerektirebilir.

## Hızlı başlangıç (taşınabilir)

### Sürümden indirerek

1. [GitHub Releases](https://github.com/Varyndor/SysMonitorUltimate/releases/latest) sayfasından `SysMonitorUltimate-0.1.0-win-x64-portable.zip` (veya en güncel sürüm paketini) indirin.
2. İsteğe bağlı olarak yanındaki `.sha256` dosyasıyla doğrulayın (`Get-FileHash .\SysMonitorUltimate-*.zip -Algorithm SHA256`).
3. Arşivi istediğiniz bir klasöre çıkarın ve klasörü birlikte tutun.
4. Klasör içindeki `Start.bat` ya da `SysMonitorUltimate.exe` dosyasını çalıştırın. **Kurulum veya yönetici yetkisi gerekmez.**

Sürüm arşivi; çalıştırılabilir dosya, uygulama yerel Windows App SDK çalışma zamanı, birleşik kaynak dizinleri (`resources.pri`, `SysMonitorUltimate.pri`), PresentMon, lisanslar ve README dosyalarını içerir. Uygulama tek dosyalık bir exe değildir; klasörün tamamı bir arada kalmalıdır.

İsteğe bağlı bir Inno Setup 6 kurulum betiği `tools\installer.iss` altında bulunur; katkıcılar `.\tools\publish.ps1` sonrasında Inno Setup 6 kuruluysa `.\tools\build-installer.ps1` ile `SysMonitorUltimate-0.1.0-win-x64-setup.exe` üretebilir. Kaldırma işlemi `%LOCALAPPDATA%\SysMonitorUltimate` altındaki kullanıcı geçmişi/ayarlarını korur.

### Yerel derlemeden

Depo kökündeki `Start.bat` dosyasını çalıştırın (`dist\SysMonitorUltimate.exe` dosyasını başlatır) ya da `.\tools\publish.ps1` sonrasında doğrudan `dist\SysMonitorUltimate.exe` dosyasını açın.

Kullanıcı verileri yalnızca `%LOCALAPPDATA%\SysMonitorUltimate` altında saklanır (`settings.json`, `history.sqlite`, `frames/`, `traces/`, `exports/`). Uygulamanın kendisi telemetri göndermez ve dış ağ bağlantısı kurmaz; isteğe bağlı PresentMon ve Ryzen yardımcısı alt süreçleri yakalama/sensör erişimi için yerel olarak başlatılır ve bu kapsamın dışındadır.

Raporlar yaygın cihaz kimliklerini, kullanıcı/ağ kimliklerini ve hassas komut alanlarını filtreler. Envanter kurulu yazılımları, aygıt açıklamalarını ve sisteme özel başka bilgileri de içerdiğinden raporu paylaşmadan önce içeriğini gözden geçirin.

## Kaynaktan derleme

```powershell
.\tools\bootstrap.ps1
cmake --preset x64-release
cmake --build --preset x64-release
ctest --preset x64-release
.\tools\publish.ps1
```

`tools\bootstrap.ps1`, `winapp.yaml` içinde sabitlenmiş paketleri geri yükler, isteğe bağlı üretici başlıklarını/araçlarını (ADLX, Intel IGCL, NVML başlığı, PresentMon) indirir ve `tools\prepare-runtime.ps1` ile uygulama yerel çalışma zamanını hazırlar. `.winapp` ve `.tools` mevcutsa bootstrap atlanabilir.

`tools\publish.ps1` taşınabilir `dist\` klasörünü (`dist\Start.bat` dahil) oluşturur ve `artifacts\SysMonitorUltimate-0.1.0-win-x64-portable.zip` ile `.sha256` dosyasını üretir. `v*` etiketi (örneğin `v0.1.0`) itildiğinde `Portable release` GitHub Actions iş akışı derler, test eder, paketler ve bu dosyaları GitHub Release’e yükler.

İsteğe bağlı kurulum ve imzalama:
- **Kurulum dosyası:** [Inno Setup 6](https://jrsoftware.org/isdl.php) kurup `.\tools\build-installer.ps1` çalıştırın; `artifacts\SysMonitorUltimate-0.1.0-win-x64-setup.exe` ve sağlama toplamı üretilir.
- **Kod imzalama:** `publish.ps1` öncesinde `SYSMON_CERT_THUMBPRINT` (ve isteğe bağlı `SYSMON_SIGNTOOL`) ayarlayın; uygulama exe’leri SHA-256 zaman damgalı imzalanır. Sertifika yoksa sürümler imzasızdır ve SmartScreen uyarısı gösterebilir.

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
tests/         Çekirdek ve saf kütüphane fixture testleri (105 kontrol)
tools/         Bootstrap, çalışma zamanı hazırlama, yayın/arşiv, isteğe bağlı Inno Setup kurulumu
docs/          Geliştirme notları (İngilizce birincil, Türkçe ikincil)
assets/        Uygulama simgesi varlıkları
.github/       CI derleme ve etiketle tetiklenen taşınabilir sürüm iş akışları
CMakeLists.txt, CMakePresets.json, .clang-format, winapp.yaml
```

Oluşturulan klasörler (`build\`, `dist\`, `artifacts\`, `.winapp\`, `.tools\`) Git tarafından yok sayılır; sürüm arşivleri yukarıdaki betiklerle yeniden üretilebilir.

Mimari, veri kaynakları ve tasarım notları için: [docs/DEVELOPMENT.tr.md](docs/DEVELOPMENT.tr.md) (English: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)).

## Bilinen sınırlamalar

- Yalnızca Windows x64. Yerel sürüm kontrolleri Windows 10 üzerinde gerçekleştirildi. Windows 11 doğrulaması bekliyor.
- Üretici sensörleri kurulu sürücülere/SDK'lara ve erişim izinlerine bağlıdır; desteklenmeyen metrikler değer yerine “—” veya sağlayıcı durumu gösterir.
- ETW tanılama sistem izlemesi için yükseltilmiş yetki gerektirir; kare analizi için PresentMon gerekir.
- Bazı Windows/sağlayıcı metinleri Windows dilinde kalabilir; tam yerelleştirme uygulama arayüzü ve uygulamanın ürettiği metinler için sağlanır.
- Kare yakalama sonuçları çalışan oyuna ve sunum moduna bağlıdır.

## Katkı, güvenlik ve lisans

- [Katkı rehberi (İngilizce)](CONTRIBUTING.md)
- [Davranış kuralları (İngilizce)](CODE_OF_CONDUCT.md)
- [Güvenlik politikası](SECURITY.md)
- [Değişiklik günlüğü](CHANGELOG.md)
- [Üçüncü taraf bildirimleri](THIRD_PARTY_NOTICES.md)
- [MIT Lisansı](LICENSE)

SysMonitor Ultimate MIT Lisansı ile yayımlanır. Üretici SDK'ları ve araçları bu depoda yeniden dağıtılmaz; bkz. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
