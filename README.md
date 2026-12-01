# Smart Food Storage Box — ESP32 prototip yazılımı

**Sürüm:** 0.2.0-dev · **Tarih:** 30.11.2026 · **Hedef:** klasik ESP32-WROOM-32 geliştirme kartı
**Proje:** XXX497 Engineering Design, P11, Takım 27

v0.1.0, ekip dışından bir mekatronik mühendisinin desteğiyle hazırlandı. v0.2, gömülü
sistem ekibinin (Bircan Bektaş, Muhammet Egehan Kırmızı) bu sürümü Hafta 3–4
raporlarındaki ekip kararlarına uyarladığı sürümdür. Değişikliklerin adım adım
listesi `CHANGELOG.md` içindedir.

## 1. Kısaca nasıl çalışır?

Kart sürekli çalışmaz; pil ömrü için **derin uyku döngüsü** kullanır:

```text
uyan (30 dk'da bir) → sıcaklık/nem/basınç oku → (her 2. uyanışta) MQ-135'i 90 s ısıt ve oku
→ değerlendir → OLED'de ~10 s göster → JSON olarak gönder → derin uyku
```

- Derin uykuda ESP32'nin normal belleği silinir; kart uyanınca program `setup()`
  fonksiyonundan yeniden başlar. Uyanma sayacı ve uyarı sayaçları **RTC belleğinde**
  (`RTC_DATA_ATTR`) tutulur, bu bellek uykuda silinmez.
- **Uyarı kuralı:** sıcaklık veya nem sınırı **üst üste 2 ölçüm** aşarsa uyarı açılır
  (30 dk döngüde ≈ 30 dk). Tek seferlik değişim (ör. kapak açılışı) uyarı vermez.
  Uyarı, değer histerezis payı kadar geri dönüp **üst üste 2 normal ölçüm** alınınca kalkar.
- **Sensör hatası:** sıcaklık/nem okunamazsa `sensor_fault` gösterilir; sahte değer
  üretilmez, açık bir uyarı da sensör koptu diye kapanmaz.
- **Buton (GPIO33):** Hafta 4'te kaldırılmış, 01.12.2026'da ekip kararıyla geri gelmiştir.
  Butona basınca kart uykudan hemen uyanır, ölçüm yapar ve değerleri OLED'de ~10 s
  gösterir. Bu ek ölçüm "art arda 2 ölçüm" sayımına girmez; ardından kart 30 dk
  düzenini bozmadan yalnızca kalan süre kadar uyur. Ekran yalnızca butona basınca açılır
  (pil tasarrufu). Butonsuz derleme için `SMARTBOX_BUTTON=0`: ekran her ölçümden sonra açılır.
- **Gönderim:** şimdilik USB seri porta JSON satırı yazılır. MQTT (backend ekibinin
  broker'ı) sonraki adımda eklenecektir.

**Bu sürümün sınırları:** gerçek kartta henüz denenmedi; MQTT yok; gıda bozulma
sınıflandırması ve raf ömrü tahmini yok; bir haftalık pil ömrü doğrulanmadı.
`monitoring` durumu yalnızca saklama koşullarının sınırlar içinde olduğunu söyler,
"gıda tüketilebilir" anlamı taşımaz. MQ-135 verisi ham ADC değeridir; ppm veya
bozulma kararına çevrilmez.

## 2. Derleme profilleri

| Profil | Ne yapar? | Uyku |
|---|---|---|
| `esp32-sim` | Sensör/ekran gerekmez; örnek veri senaryosu (`simulated: true`) | 10 s (izlemek kolay olsun diye) |
| `esp32-hardware` | Gerçek AHT20 + BMP280 ve OLED | 30 dk |
| `esp32-wifi-demo` | Uyanık kalır, aynı Wi-Fi ağından okunabilen yerel HTTP API, örnek veri | Uyku yok — yalnız gösterim içindir, pil dostu değildir |

### A. Yalnız ESP32 ile deneme modu

1. VS Code ve PlatformIO IDE eklentisini kurun, `platformio.ini` dosyasının bulunduğu klasörü açın.
2. PlatformIO terminalinde:

```sh
pio settings set enable_telemetry No
pio run -e esp32-sim -t upload
pio device monitor -b 115200
```

Beklenen çıktı (her 10 saniyede bir):

```text
# SmartBox 0.2.0-dev - storage conditions prototype
# Wake-up #1
{"schema_version":"1.0","firmware_version":"0.2.0-dev","simulated":true, ... "status":"monitoring", ...}
# Deep sleep for 10 s
# SmartBox 0.2.0-dev - storage conditions prototype
# Wake-up #2
...
```

`Wake-up` numarasının her seferinde artması, RTC belleğinin uykuda korunduğunu gösterir.
USB kablosu veri desteklemelidir.

### B. Gerçek sensörlerle

Önce `docs/HARDWARE.md` bağlantılarını kontrol edin, sonra:

```sh
pio run -e esp32-hardware -t upload
pio device monitor -b 115200
```

Sensör yoksa sahte veri üretilmez, `sensor_fault` görülür. BMP280 veya ekranın
olmaması sıcaklık/nem izlemeyi durdurmaz. MQ-135 ve batarya ölçümü varsayılan kapalıdır.

### C. Bilgisayarda test (ESP32 gerekmez)

Python 3 ve bir C++17 derleyicisi gerekir (g++, clang++ veya zig).

```sh
python tools/test_native.py
```

Windows'ta derleyici yoksa: `pip install ziglang`, ardından içinde
`@python -m ziglang c++ %*` yazan bir `zigcxx.cmd` dosyası oluşturup `CXX` ortam
değişkenini bu dosyanın yoluna ayarlayın. Klasör yolunda Türkçe karakter varsa
projeyi İngilizce karakterli bir yola kopyalayıp orada çalıştırın.
Bu test donanımdan bağımsız C++ çekirdeğini çalıştırır; I2C/ADC/Wi-Fi ve pil
tüketimini doğrulamaz.

## 3. Ayarlar

`config/AppConfig.h`:

| Ayar | Değer | Anlamı |
|---|---:|---|
| Sıcaklık alt / üst sınır | 0 / 8 °C | Soğuk saklama için örnek değer |
| Sıcaklık histerezisi | 0,5 °C | Uyarının kalkması için gereken geri dönüş payı |
| Nem alt / üst sınır | %20 / %95 RH | Örnek değer |
| Nem histerezisi | 3 puan | Ör. yüksek nem uyarısı %92 ve altında kalkabilir |
| Uyarı için art arda ölçüm | **2** | `readingsToRaise` — 1 = hemen, 3 ≈ 60 dk |
| Uyarının kalkması için art arda normal ölçüm | **2** | `readingsToClear` |
| Uyanma aralığı | 30 dk | `kWakeIntervalMinutes` |
| Gaz ölçümü | her 2. uyanış (60 dk) | `kGasEveryNthWake` |
| OLED açık kalma | 10 s | `kScreenOnMs` |
| Verinin eski sayılması | 15 s | Yalnız Wi-Fi demo döngüsünde kullanılır |

Sınırlar gıda türüne göre doğrulanmış değildir; test aşamasında belirlenecektir.

`config/DeviceConfig.h` pinleri, I2C adreslerini ve özellik anahtarlarını içerir:

| Anahtar | Varsayılan | İşlev |
|---|---:|---|
| `SMARTBOX_SIMULATION` | 1 | Örnek veri kaynağı |
| `SMARTBOX_OLED` | 0 | `esp32-hardware` profilinde 1 |
| `SMARTBOX_WIFI` | 0 | Yalnız `esp32-wifi-demo`: yerel HTTP API |
| `SMARTBOX_MQ135` | 0 | Gerçek MQ-135 ısıtıcı ve ADC kolu |
| `SMARTBOX_MQ_WIRING_CONFIRMED` | 0 | MQ-135 kablolaması kontrol edilmeden derlemeyi engeller |
| `SMARTBOX_BATTERY_ADC` | 0 | Harici bölücü üzerinden batarya gerilimi |

Özellikleri `platformio.ini` içindeki ortamın `build_flags` alanına `-DANAHTAR=1`
yazarak açın. MQ-135, Wi-Fi demo profiliyle birlikte kullanılamaz (derleme durur).

## 4. Deneme senaryosu (`esp32-sim`)

Senaryo **ölçüm sırasına göre** ilerler ve 16 ölçümde bir tekrar eder
(cihazda 10 s'de bir ölçüm → ~3 dakika):

| Ölçüm no. | Örnek olay | Beklenen durum |
|---|---|---|
| 1–2 | 4 °C, %65 RH | `monitoring` |
| 3 | Tek seferlik 10 °C | `monitoring` (kısa sıçrama yok sayılır) |
| 5–7 | 10 °C | 6. ölçümde `condition_warning` |
| 8–9 | Yeniden 4 °C | 9. ölçümde `monitoring` |
| 10 | Sıcaklık okunamadı | `sensor_fault` |
| 11 | Geçerli veri | `monitoring` |
| 12–14 | Nem %98 | 13. ölçümde `condition_warning` |
| 15–16 | Nem %65 | 16. ölçümde `monitoring` |

## 5. Wi-Fi demo (yerel API)

`config/secrets.example.h` dosyasını `config/secrets.h` olarak kopyalayıp SSID ve
parolayı yalnız kendi bilgisayarınızda girin (dosya `.gitignore` kapsamındadır).

```sh
pio run -e esp32-wifi-demo -t upload
pio device monitor -b 115200
```

Telefon aynı ağdayken seri portta yazılan adresi açın: `http://CIHAZ_IP/api/v1/status`.
Kimlik doğrulama ve TLS yoktur; yalnız güvenilen yerel ağda gösterim içindir.
Ürünün asıl haberleşmesi MQTT olacaktır (Hafta 3 ekip kararı).

## 6. Proje yapısı

| Konum | Sorumluluk |
|---|---|
| `src/main.cpp` | Derin uyku döngüsü (ve Wi-Fi demo döngüsü) |
| `src/SensorService.*` | AHT20/BMP280 okuma, MQ-135 ısıtma + okuma, örnek veri |
| `src/DisplayService.*` | OLED ve açık kalma süresi |
| `src/NetworkService.*` | Yalnız Wi-Fi demo: yerel HTTP API |
| `lib/SmartBoxCore/src/SmartBoxCore.*` | Veri doğrulama, "art arda N ölçüm" kuralı, histerezis, durumlar, RTC'ye kaydetme |
| `lib/SmartBoxCore/src/Telemetry.cpp` | Sabit tamponla JSON üretimi |
| `config/` | Sınırlar, süreler, pinler, yerel Wi-Fi bilgileri |
| `test/native/`, `tools/` | Bilgisayar testleri ve senaryo aracı |
| `docs/` | Bağlantılar, mimari, JSON biçimi, doğrulama |

## 7. Doğrulama ve sonraki adımlar

Çalıştırılan kontroller `docs/VALIDATION.md` içindedir (37/37 test, 3/3 ESP32
derlemesi). Derleme başarısı gerçek donanım testi değildir. İlk masa denemesi
sırası: USB ile ESP32 (`esp32-sim`) → AHT20/BMP280 → OLED → batarya ve MQ-135
(ayrı besleme incelemesiyle).

Sonraki adımlar: MQTT gönderimi (backend ekibiyle topic ve JSON biçimi), gerçek
kartta akım ölçümü ve pil ömrü hesabı, MQ-135 kararlılık deneyi.
