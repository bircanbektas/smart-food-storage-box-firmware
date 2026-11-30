# Smart Food Storage Box — ESP32 prototip yazılımı

**Sürüm:** 0.1.0 · **Tarih:** 30.11.2026 · **Hedef:** klasik ESP32-WROOM geliştirme kartı

Bu proje, paylaşılan Smart Box BOM ve mekanik yerleşim taslağı için hazırlanmıştır.
Sıcaklık ve nemi izler, süre ve histerezis içeren saklama koşulu uyarıları üretir;
ölçümleri OLED, USB seri port ve isteğe bağlı yerel Wi-Fi API üzerinden sunar.
Donanım henüz hazır değilken aynı karar mantığı örnek verilerle çalıştırılabilir.

İlk açılacak dosyalar: bu README, `config/AppConfig.h`, `config/DeviceConfig.h`
ve `src/main.cpp`. Bağlantı planı `docs/HARDWARE.md` içindedir.

## 1. Bu sürümde çalışanlar

- AHT20 sıcaklık/nem okuma; BMP280 basıncı ayrı ve isteğe bağlı telemetri alanıdır.
- OLED SSD1306 128×64; açılışta, durum değişiminde veya butona basınca görünür,
  ardından 15 saniyede kapanır.
- Düşük/yüksek sıcaklık ve düşük/yüksek nem için ayrı alarm durumları.
- Varsayılan 15 saniye alarm gecikmesi, 10 saniye normale dönme gecikmesi.
- Geçersiz/eksik/eski sıcaklık-nem verisinde sensör arızası durumu.
- Sensör yeniden bağlandığında 30 saniyelik yeniden başlatma denemeleri.
- USB üzerinde JSON satırları; tüm verilerde birim, geçerlilik ve örnek yaşı.
- İsteğe bağlı, aynı Wi-Fi ağından erişilen salt-okunur HTTP/JSON API.
- MQ135 için kapalı / ısınıyor / yalnız ham ADC / hata durumları.
- İsteğe bağlı 1S batarya gerilimi ölçümü; gerilimden SOC yüzdesi uydurulmaz.
- Düşük güç profilinde OLED yönetimi ve aralıklı light-sleep.
- Bilgisayarda gerçek çekirdek kodunu çalıştıran test ve senaryo aracı.

**Bu sürümün sınırı:** gıda bozulma sınıflandırıcısı, raf ömrü tahmini, bulut,
telefon push bildirimi ve yerel mobil uygulama henüz geliştirilmedi. `monitoring`
durumu yalnız izleme eşiklerine ilişkin bir durumdur; "gıda tüketilebilir" anlamı
taşımaz. Gaz sensörü verisi alarm kararına veya ppm hesabına dahil edilmez.

## 2. Başlamak için üç yol

### A. ESP32 veya sensör olmadan bilgisayarda deneme

Python 3 ve bir C++17 derleyicisi (g++ veya clang++) gerekir. Harici Python paketi
gerektirmez. Proje klasöründe çalıştırın:

```sh
python tools/test_native.py
```

Windows'ta `python` yerine gerekirse `py` kullanın; MinGW/g++ kurulu değilse bu
bilgisayar testi için derleyici kurulmalıdır. Derleyici konumu `CXX` ortam
değişkeni ile belirtilebilir. Test sonrası `.build/demo.jsonl` oluşur.

Bu, ESP32 emülatörü değildir: donanımdan bağımsız C++ karar ve serileştirme kodunun
bilgisayarda çalıştırılmasıdır. I2C/ADC/Wi-Fi ve pil tüketimini doğrulamaz.

### B. Yalnız ESP32 ile deneme modu

1. VS Code ve PlatformIO IDE eklentisini kurun.
2. ZIP'i çıkartın; `platformio.ini` dosyasının bulunduğu proje klasörünü açın.
3. PlatformIO terminalinde aşağıdaki komutları çalıştırın:

```sh
pio settings set enable_telemetry No
pio run -e esp32-sim
pio run -e esp32-sim -t upload
pio device monitor -b 115200
```

Bu profilde harici sensör/ekran gerekmez; MQ135 çıkışı kapalıdır, Wi-Fi kapalıdır.
Seri çıktıların `simulated: true` alanı örnek veriyi açıkça işaretler. USB kablosu
veri desteklemelidir; kartın USB-UART sürücüsü ve portu bilgisayara göre değişir.

### C. Gerçek sensörlerle çalışma

Önce `docs/HARDWARE.md` bağlantı tablosunu ve modül modellerini doğrulayın:

```sh
pio run -e esp32-hardware
pio run -e esp32-hardware -t upload
pio device monitor -b 115200
```

Sensör yoksa gerçek veri yerine örnek veri üretilmez; `sensor_fault` görülür.
BMP280 veya ekran yokluğu sıcaklık/nem okumalarını tek başına durdurmaz.
MQ135 ve batarya ADC'si bu profilde de ayrıca etkinleştirilene kadar kapalıdır.

## 3. Yapılandırma

`config/AppConfig.h` uygulama sürelerini ve eşikleri içerir:

| Ayar | İlk değer | Anlamı |
|---|---:|---|
| Sıcaklık alt / üst eşik | 0 / 8 °C | Soğuk saklama denemesi için örnek değer |
| Sıcaklık histerezisi | 0,5 °C | Alarmın normale dönmesi için gereken fark |
| Nem alt / üst eşik | %20 / %95 RH | Örnek koşul uyarısı |
| Nem histerezisi | 3 yüzde puan | Örneğin yüksek nem alarmı %92'de toparlanır |
| Alarm gecikmesi | 15 s | Eşik aşımının kesintisiz sürmesi gereken süre |
| Normale dönme gecikmesi | 10 s | Toparlanma koşulunun sürmesi gereken süre |
| Ölçüm / seri log aralığı | 5 / 5 s | Durum değişiminde ek log da üretilir |
| Verinin eski sayılması | 15 s üstü | Son sıcaklık/nem verisi zaman aşımı |

Bu eşikler gıda türüne göre doğrulanmış değildir. Ürün üzerinde kullanılacak
eşikler ve gecikmeler deney/şartname sonucunda seçilmelidir. Örneğin 8 °C üstünde
uyarı başladıktan sonra sıcaklığın 7,5 °C veya altına inip 10 saniye kalması gerekir.
Tam üst/alt eşik değerleri yeni alarm başlatmaz; aşım gerekir.

`config/DeviceConfig.h` pinleri, I2C adreslerini ve özellik anahtarlarını içerir:

| Anahtar | Varsayılan | İşlev |
|---|---:|---|
| `SMARTBOX_SIMULATION` | 1 | Örnek veri kaynağı |
| `SMARTBOX_OLED` | 0 | Profil gerçek donanımda 1 yapar |
| `SMARTBOX_WIFI` | 0 | Yerel HTTP API |
| `SMARTBOX_MQ135` | 0 | Gerçek MQ135 güç ve ADC kolu |
| `SMARTBOX_MQ_WIRING_CONFIRMED` | 0 | MQ135 kablolaması kontrol edilmeden derlemeyi engeller |
| `SMARTBOX_BATTERY_ADC` | 0 | Harici bölücü üzerinden batarya gerilimi |
| `SMARTBOX_LIGHT_SLEEP` | 0 | Wi-Fi ve MQ135 kapalıyken kısa light-sleep |

Özellikleri `platformio.ini` içindeki ilgili ortamın `build_flags` alanında
`-DANAHTAR=1` ile açın. MQ135 ve light-sleep aynı anda bu sürümde desteklenmez.

## 4. Wi-Fi ve telefondan görüntüleme

`config/secrets.example.h` dosyasını `config/secrets.h` olarak kopyalayın ve yalnız
kendi bilgisayarınızda SSID/parolayı girin. Dosya `.gitignore` kapsamındadır.

```sh
pio run -e esp32-wifi-demo -t upload
pio device monitor -b 115200
```

Telefondan aynı yerel ağa bağlanıp seri portta yazılan adresi açın:

```text
http://CIHAZ_IP/api/v1/status
```

`/health` ölçüm verisi mevcutken 200, veri yok/eski/geçersizken 503 döndürür.
Koşul uyarısında veri hâlâ mevcut olduğundan 200 dönebilir; sağlık uç noktası
alarm sorgusunun yerine geçmez. `/api/v1/status` durum ve alarm maskesini içerir.

Bu yerel API, mobil uygulamanın kullanabileceği ilk arayüzdür. Kimlik doğrulama ve
TLS yoktur; prototipi güvenilen yerel ağda kullanın ve internetten erişime açmayın.
API salt-okunurdur; uzaktan ısıtıcı veya eşik değiştirme komutu içermez.
SSID boş bırakıldığında otomatik erişim noktası açılmaz; Wi-Fi kapalı kalır.

## 5. Deneme senaryosu

Senaryo 160 saniyede tekrar eder. Bilgisayar demosu 1 saniyede bir, ESP32 demosu
5 saniyede bir örnek üretir; süre kuralları aynıdır.

| Zaman | Örnek olay | Beklenen sonuç |
|---|---|---|
| 0–15 s | 4 °C, %65 RH | İzleme |
| 15–20 s | Kısa süreli 10 °C | Süre dolmadığı için alarm yok |
| 35–70 s | Kalıcı 10 °C | 50. saniyede sıcaklık uyarısı |
| 70–90 s | Yeniden 4 °C | 80. saniyede uyarı kalkar |
| 90–100 s | Sıcaklık ölçümü kayıp | Sensör arızası |
| 100–110 s | Geçerli veri geri geldi | İzleme devam eder |
| 110–145 s | Nem %98 RH | 125. saniyede yüksek nem uyarısı |
| 145–160 s | Nem %65 RH | 155. saniyede uyarı kalkar |

## 6. Proje yapısı

| Konum | Sorumluluk |
|---|---|
| `src/main.cpp` | Uygulama yaşam döngüsü ve zamanlama |
| `src/SensorService.*` | Gerçek / örnek veri kaynağı ve sensör tekrar denemesi |
| `src/DisplayService.*` | OLED ve ekran açık kalma süresi |
| `src/NetworkService.*` | İsteğe bağlı yerel ağ bağlantısı ve HTTP API |
| `lib/SmartBoxCore/src/SmartBoxCore.*` | Veri doğrulama, süre/histerezis, durumlar, buton |
| `lib/SmartBoxCore/src/Telemetry.cpp` | Sabit tamponla JSON üretimi |
| `config/` | Eşikler, süreler, pinler, yerel Wi-Fi bilgileri |
| `test/native/` | Donanımdan bağımsız davranış testleri |
| `tools/` | Test çalıştırma ve bilgisayarda senaryo üretme |
| `docs/` | Bağlantılar, mimari, API, doğrulama ve geliştirme planı |

## 7. Doğrulama ve sonraki adım

Çalıştırılan kontrollerin sonucu `docs/VALIDATION.md` içindedir. Derleme başarısı
gerçek donanım testi değildir. İlk masaüstü donanım denemesinde şu sıra izlenir:
USB ile ESP32, AHT20, BMP280, OLED/buton, Wi-Fi; en son ayrı besleme incelemesiyle
batarya ve MQ135. Önce USB ile çalışmak, yazılım ve pil kaynaklı sorunları ayırır.

Bir haftalık pil ömrü bu sürümde doğrulanmamıştır. Kartın, yükselticinin, sensörün
ve ekranın gerçek akımları ölçülmeden BOM'daki senaryo A/B değerleri sonuç olarak
kullanılmamalıdır. Gaz sensörünü kısa aralıklarla kapatıp açan bir çalışma modu
özellikle eklenmemiştir; kararlılık deneyi önce yapılmalıdır.

Kaynak belgeler ve sabitlenen kütüphaneler: `docs/REFERENCES.md`.
