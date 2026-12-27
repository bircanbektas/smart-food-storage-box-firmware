# Smart Food Storage Box — ESP32 prototip yazılımı

**Sürüm:** 0.3.0-dev · **Güncelleme:** 27.12.2026 · **Hedef:** klasik ESP32-WROOM-32 geliştirme kartı
**Proje:** XXX497 Engineering Design, P11, Takım 27 (İstanbul Okan Üniversitesi)

Kabın içindeki sıcaklığı, nemi ve bozulma gazlarını ölçen, pille çalışan ve uyarıları
telefondaki uygulamaya gönderen bir saklama kabı. Bu depo, kapaktaki modülün ESP32 yazılımıdır.

## Fotoğraflar

| Kapalı kutu | Modülün içi |
|---|---|
| <img src="docs/images/box-closed.jpg" alt="Kapalı kutu: kapaktaki 3D baskılı modül, ekran pencereden okunuyor" width="380"> | <img src="docs/images/module-inside.jpg" alt="Açık modül: piller, şarj/boost modülü, ESP32 ve kablolar" width="380"> |
| Kapaktaki 3D baskılı modül; ekran pencereden okunur (22,8 °C, %44). | Sol bölme: 2 × 21700 pil ve J5019 şarj/boost modülü. Sağ bölme: ESP32, sensörler ve kablolar. |

| İlk prototip (breadboard) | CAD modeli |
|---|---|
| <img src="docs/images/breadboard.jpg" alt="Breadboard prototipi: ESP32, AHT20+BMP280, MQ-135, OLED ve buton" width="380"> | <img src="docs/images/cad-model.jpg" alt="Kapak modülünün Fusion 360 CAD modeli" width="380"> |
| ESP32, AHT20 + BMP280, MQ-135, OLED ve buton. OLED'de "! TOO WARM" uyarısı. | Fusion 360: ekran penceresi ve vidalı sensör yuvası olan modül. |

| Uygulama: buzdolabında | Uygulama: buzdolabı testi grafiği |
|---|---|
| <img src="docs/images/app-home.jpg" alt="Web uygulaması: All good, 6.3 °C, pil %90" width="260"> | <img src="docs/images/app-history-fridge.jpg" alt="Web uygulaması: 24 saatlik sıcaklık, nem ve gaz grafiği" width="260"> |
| Buzdolabı testi (27.12.2026): 6,3 °C, "All good", pil %90. | 24 saatlik grafik: oda sıcaklığından buzdolabına iniş, nem ve gaz. |

Web uygulaması ve backend (Umut Varol, Mert Erden) ayrı bir projedir; bu depo yalnızca
cihaz yazılımını içerir. Test kayıtları `validation/` klasöründedir.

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
- **Gaz yükseliyor (v0.3):** kutu ilk 3 gaz ölçümünde kendi "normal hava" değerini
  (taban çizgisi) öğrenir; sonra değer tabanın **%30 üstüne** art arda 2 gaz ölçümünde
  çıkarsa `alarm_mask` 16 ve OLED'de "! GAS RISING". Taban yavaş değişimleri izler,
  gaz yüksekken dondurulur. Ayarlar `config/AppConfig.h` içinde.
- **Sensör hatası:** sıcaklık/nem okunamazsa `sensor_fault` gösterilir; sahte değer
  üretilmez, açık bir uyarı da sensör koptu diye kapanmaz.
- **Buton (GPIO33):** Hafta 4'te kaldırılmış, 01.12.2026'da ekip kararıyla geri gelmiştir.
  Butona basınca kart uykudan hemen uyanır, ölçüm yapar ve değerleri OLED'de ~10 s
  gösterir. Bu ek ölçüm "art arda 2 ölçüm" sayımına girmez; ardından kart 30 dk
  düzenini bozmadan yalnızca kalan süre kadar uyur. Ekran yalnızca butona basınca açılır
  (pil tasarrufu). Butonsuz derleme için `SMARTBOX_BUTTON=0`: ekran her ölçümden sonra açılır.
- **Gönderim:** her uyanışta JSON satırı USB seri porta yazılır. `SMARTBOX_MQTT=1` ile
  aynı JSON Wi-Fi + MQTT ile backend'e gider (backend biçimi v0.2: `device_id` ve
  `trigger` alanları eklidir; topic `p11/box/{device_id}/telemetry`, QoS 1). Kart broker'ın
  onayını (PUBACK) bekler, bağlantıyı kapatır, Wi-Fi'ı kapatır ve uyur. Ayrıntı: bölüm 5.

**Test edilenler (Aralık 2026):** gerçek broker (EMQX, TLS) → backend → web uygulaması
uçtan uca (23.12); 30 dk döngüyle gece testi, 18/18 ölçüm (23./24.12); pille ve kapalı
kutuda çalışma (26.12); ev buzdolabı testi, 27 ölçümün hiçbiri kaybolmadı (26./27.12).
Ayrıntılar `validation/` içinde.

**Bu sürümün sınırları:** gönderilemeyen ölçümleri saklayan kuyruk (`OfflineQueue`,
CHANGELOG adım 9) yazıldı ve bilgisayar testlerinden geçti ama kutuya henüz yüklenmedi;
kutudaki sürümde gönderilemeyen ölçüm kaybolur. Gıda bozulma sınıflandırması ve raf ömrü
tahmini yok; pil ömrü (hedef ≥ 2 hafta) yalnızca hesaplandı, ölçülmedi.
`monitoring` durumu yalnızca saklama koşullarının sınırlar içinde olduğunu söyler,
"gıda tüketilebilir" anlamı taşımaz. MQ-135 verisi ham ADC değeridir; ppm veya
bozulma kararına çevrilmez.

## 2. Derleme profilleri

| Profil | Ne yapar? | Uyku |
|---|---|---|
| `esp32-sim` | Sensör/ekran gerekmez; örnek veri senaryosu (`simulated: true`) | 10 s (izlemek kolay olsun diye) |
| `esp32-hardware` | Gerçek AHT20 + BMP280 ve OLED | 30 dk |
| `esp32-bench` | Masa testi: gerçek sensörler ve OLED | 10 s |
| `esp32-bench-gas` | Masa testi + MQ-135 (modül sürekli 5 V'ta, 2 s bekleme) | 10 s |
| `esp32-bench-mqtt` | Masa testi + her ölçümü MQTT ile broker'a gönderir (`config/secrets.h` gerekir) | 60 s |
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

## 5. MQTT ile gönderme (`esp32-bench-mqtt`)

1. `config/secrets.example.h` dosyasını `config/secrets.h` olarak kopyalayın ve doldurun:
   Wi-Fi adı/parolası (2,4 GHz, WPA2; telefon hotspot'u uygundur, eduroam çalışmaz),
   broker adresi, port, kullanıcı adı/parola ve broker'ın CA sertifikası (PEM).
   `secrets.h` `.gitignore` kapsamındadır; parolalar gruba yazılmaz, koda girmez.
2. Yükleyin ve izleyin:

```sh
pio run -e esp32-bench-mqtt -t upload
pio device monitor -b 115200
```

Beklenen çıktı (her 60 s'de bir):

```text
# Wake-up #1
{"schema_version":"1.0","firmware_version":"0.2.0-dev","device_id":"p11-box-24A1609C2B3C","trigger":"timer","simulated":false, ...}
# Wi-Fi: connected, IP 192.168.1.23 (2150 ms)
# MQTT: connecting to <broker>:8883 (TLS) as p11-box-24A1609C2B3C
# MQTT: published to p11/box/p11-box-24A1609C2B3C/telemetry, PUBACK received
# Deep sleep for 60 s
```

`PUBACK received` = broker mesajı aldı ve onayladı. Hata satırları:
`Wi-Fi: no connection` (ağ adı/parola, 2,4 GHz), `connect failed (error -X, broker code 5)`
(5 = kullanıcı adı/parola reddedildi; negatif hata = ağ/TLS/sertifika sorunu),
`no PUBACK` (broker onay vermedi). `device_id` ESP32'nin MAC adresinden üretilir,
resetten sonra değişmez. CA sertifikası boş bırakılırsa TLS kullanılmaz (yalnız yerel
test broker'ı, port 1883). Her adımın süre sınırı vardır (Wi-Fi 15 s, broker 5 s);
ağ yoksa kart vazgeçip uyur.

## 6. Wi-Fi demo (yerel API)

`config/secrets.example.h` dosyasını `config/secrets.h` olarak kopyalayıp SSID ve
parolayı yalnız kendi bilgisayarınızda girin (dosya `.gitignore` kapsamındadır).

```sh
pio run -e esp32-wifi-demo -t upload
pio device monitor -b 115200
```

Telefon aynı ağdayken seri portta yazılan adresi açın: `http://CIHAZ_IP/api/v1/status`.
Kimlik doğrulama ve TLS yoktur; yalnız güvenilen yerel ağda gösterim içindir.
Ürünün asıl haberleşmesi MQTT olacaktır (Hafta 3 ekip kararı).

## 7. Proje yapısı

| Konum | Sorumluluk |
|---|---|
| `src/main.cpp` | Derin uyku döngüsü (ve Wi-Fi demo döngüsü) |
| `src/SensorService.*` | AHT20/BMP280 okuma, MQ-135 ısıtma + okuma, örnek veri |
| `src/DisplayService.*` | OLED ve açık kalma süresi |
| `src/MqttService.*` | Wi-Fi + MQTT ile tek mesaj gönderme (QoS 1, PUBACK bekleme), cihaz kimliği |
| `src/NetworkService.*` | Yalnız Wi-Fi demo: yerel HTTP API |
| `lib/SmartBoxCore/src/SmartBoxCore.*` | Veri doğrulama, "art arda N ölçüm" kuralı, histerezis, durumlar, RTC'ye kaydetme |
| `lib/SmartBoxCore/src/Telemetry.cpp` | Sabit tamponla JSON üretimi |
| `config/` | Sınırlar, süreler, pinler; `secrets.h` = yerel Wi-Fi ve broker bilgileri (git'e girmez) |
| `test/native/`, `tools/` | Bilgisayar testleri ve senaryo aracı |
| `docs/` | Bağlantılar, mimari, JSON biçimi, doğrulama |

## 8. Doğrulama ve sonraki adımlar

Çalıştırılan kontroller `docs/VALIDATION.md` içindedir (56/56 test, 6/6 ESP32
derlemesi). Derleme başarısı gerçek donanım testi değildir. İlk masa denemesi
sırası: USB ile ESP32 (`esp32-sim`) → AHT20/BMP280 → OLED → batarya ve MQ-135
(ayrı besleme incelemesiyle).

Sonraki adımlar: uzak broker ile uçtan uca test (ESP32 → broker → REST API → uygulama), gerçek
kartta akım ölçümü ve pil ömrü hesabı, MQ-135 kararlılık deneyi.
