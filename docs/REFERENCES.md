# Dayanaklar ve bağımlılıklar

İnceleme tarihi: 30.11.2026. BOM bir başlangıç varsayımıdır; tedarik edilmiş kesin
parça numaraları ve bağlantı şeması henüz yoktur. Üçüncü taraf kaynak kodları ZIP'e
kopyalanmadı; PlatformIO belirtilen sürümleri indirir. Lisansları ilgili depolarda
korunur ve kullanım/dağıtımda dikkate alınmalıdır.

## Kullanıcı girdileri

- v0.2 için: Takım 27'nin Hafta 3 ve Hafta 4 ilerleme raporları (derin uyku döngüsü,
  ESP32-WROOM-32, buton yok, ısıtıcı GPIO25, MQTT kararı) ve `Cost Analysis` güç bütçesi
  (30 dk ölçüm, 60 dk gaz, 90 s ısıtma).

- `Smart Box BOM.xlsx`: ESP32-WROOM-32 geliştirme kartı, AHT20+BMP280,
  SSD1306, MQ135, 2×3000 mAh 18650 ve güç yönetimi varsayımları.
- Proje tanıtım posteri: sıcaklık/nem izleme, kullanıcı uyarısı, yaklaşık bir hafta
  pil ömrü ve 50 USD maliyet hedefleri. Son iki hedef bu yazılımda doğrulanmış değildir.
- İki mekanik yerleşim görseli: elektronik ve batarya bölmesi için görsel referans;
  imalat ölçüsü veya elektrik bağlantı şeması değildir.

## Birincil belgeler

1. Espressif, ESP32-WROOM-32 veri sayfası:
   https://documentation.espressif.com/esp32-wroom-32_datasheet_en.pdf
2. Arduino-ESP32 ADC API:
   https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html
3. ESP32 uyku modları; light-sleep ve deep-sleep farkı:
   https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/sleep_modes.html
4. ESP-IDF yüksek çözünürlüklü zamanlayıcı ve light-sleep davranışı:
   https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/esp_timer.html
5. Winsen MQ135 üretici kılavuzu; 5 V ısıtıcı, en fazla 950 mW, 48 saatten uzun ilk ön ısıtma:
   https://www.winsen-sensor.com/manual/mq135.html
6. Aosong AHT20 veri sayfası:
   https://www.aosong.com/userfiles/files/media/Data%20Sheet%20AHT20.pdf

API belgelerinin güncel sürümü ile sabitlenen Arduino 2.0.17 arasında sürüm farkı
olabilir; bu projede kullanılan somut çağrılar hedef derlemeleriyle kontrol edilir.

## Sabitlenen araç ve kütüphaneler

| Bağımlılık | Sürüm | Kaynak |
|---|---|---|
| PlatformIO Core | 6.1.18 | https://github.com/platformio/platformio-core |
| PlatformIO espressif32 | 6.12.0 | https://github.com/platformio/platform-espressif32/releases/tag/v6.12.0 |
| Arduino-ESP32 | 2.0.17; platform tarafından çözülür | https://github.com/espressif/arduino-esp32/releases/tag/2.0.17 |
| Adafruit AHTX0 | 2.0.5 | https://github.com/adafruit/Adafruit_AHTX0 |
| Adafruit BMP280 Library | 2.6.8 | https://github.com/adafruit/Adafruit_BMP280_Library |
| Adafruit SSD1306 | 2.5.15 | https://github.com/adafruit/Adafruit_SSD1306 |
| Adafruit GFX Library | 1.12.1 | https://github.com/adafruit/Adafruit-GFX-Library |
| Adafruit BusIO | 1.17.2 | https://github.com/adafruit/Adafruit_BusIO |
| Adafruit Unified Sensor | 1.1.15 | https://github.com/adafruit/Adafruit_Sensor |
| Adafruit SH110X | 2.1.12 | https://github.com/adafruit/Adafruit_SH110x |

SH110X, AHTX0 paketinin bildirdiği geçişli bağımlılık olduğundan ayrıca sabitlendi;
cihaz ekran sürücüsü SSD1306'dır. Sürüm sabitlemesi "en yeni sürüm" iddiası değildir;
ilk teslimde tekrar derlenebilir bir temel elde etmek içindir.
