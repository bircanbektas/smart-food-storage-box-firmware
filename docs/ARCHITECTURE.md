# Yazılım mimarisi ve davranış sözleşmesi (v0.2)

## Katmanlar

`main.cpp` derin uyku döngüsünü yönetir. Donanım servisleri (`SensorService`,
`DisplayService`, `NetworkService`) Arduino/ESP32 kütüphanelerine bağlıdır.
`SmartBoxCore` yalnız standart C++17 kullanır; aynı dosyalar hem firmware'de hem
bilgisayar testlerinde derlenir.

## Derin uyku döngüsü (`esp32-sim`, `esp32-hardware`)

```mermaid
flowchart TD
    A["Uyan (timer: 30 dk; sim: 10 s)"] --> B["wakeCount++ (RTC belleği)"]
    B --> C["AHT20 + BMP280 oku"]
    C --> D{"Gaz sırası mı?\n(her 2. uyanış)"}
    D -- Evet --> E["Isıtıcı AÇ → 90 s bekle → MQ-135 oku → Isıtıcı KAPAT"]
    D -- Hayır --> F["gas = not_measured_this_cycle"]
    E --> G["Uyarı sayaçlarını RTC'den geri yükle → değerlendir → RTC'ye kaydet"]
    F --> G
    G --> H["OLED ~10 s"]
    H --> I["JSON gönder (şimdilik USB seri; sonra MQTT)"]
    I --> J["Isıtıcı pini LOW → derin uyku"]
    J --> A
```

**Buton (GPIO33):** butona basmak kartı uykudan hemen uyandırır (ext0). Bu "anlık kontrol"
sensörleri okur ve OLED'de ~10 s gösterir; uyarı sayaçlarını değiştirmez, gazı ısıtmaz.
Ardından kart yalnızca dönemin kalan süresi kadar uyur (`nextScheduledUs`, RTC belleği),
böylece 30 dk düzeni bozulmaz. Ekran yalnızca butona basınca açılır.

Derin uykuda normal RAM silinir ve kart uyanınca `setup()` baştan çalışır; `loop()`
bu profillerde hiç çalışmaz. Uykudan uykuya taşınması gereken iki bilgi RTC
belleğindedir (`RTC_DATA_ATTR`):

| Değişken | İçerik |
|---|---|
| `wakeCount` | Kaçıncı uyanış (gaz sırası ve JSON `sequence` alanı için) |
| `savedAlarms` (`MonitorMemory`) | Her uyarı için "açık mı" ve "art arda kaç ölçüm" sayacı |

Güç kesilirse RTC belleği de sıfırlanır; sayaçlar sıfırdan başlar (uyarı yok).

## Uyarı kuralı: art arda N ölçüm

Her uyarı (`TemperatureLow`, `TemperatureHigh`, `HumidityLow`, `HumidityHigh`) bir
sayaç tutar. `Monitor::ingest()` her **yeni** ölçümde bir kez çağrılır:

- Uyarı kapalıyken değer sınırı aşarsa sayaç 1 artar; sınır içine dönerse sayaç sıfırlanır.
- Sayaç `readingsToRaise` değerine (varsayılan 2) ulaşınca uyarı açılır.
- Uyarı açıkken değer histerezis payı kadar geri dönerse sayaç artar; `readingsToClear`
  (varsayılan 2) değerine ulaşınca uyarı kapanır.
- Sıcaklık/nem okunamazsa tüm sayaçlar sıfırlanır, **açık uyarılar korunur**.

`Monitor::tick()` yalnız durumu günceller; aynı ölçüm için tekrar tekrar çağrılması
sayaçları artırmaz. Derin uyku döngüsünde ölçüm, alındığı ana göre değerlendirilir
(`tick(sample.capturedAtMs)`), böylece 90 s'lik gaz ısıtması veriyi "eski" yapmaz.

## Durumlar

| Durum | Koşul |
|---|---|
| `waiting_for_data` | Henüz ölçüm yok |
| `configuration_fault` | Sınır, histerezis veya ölçüm sayısı ayarı geçersiz |
| `sensor_fault` | Sıcaklık/nem geçersiz ya da (Wi-Fi demo) ölçüm zaman aşımında |
| `condition_warning` | En az bir uyarı açık |
| `monitoring` | Geçerli ölçüm var, açık uyarı yok |

Basınç, MQ-135 ve batarya yardımcı alanlardır; bunların kaybı ana durumu arızaya
taşımaz. MQ-135 için uyarı üretilmez: kalibrasyon ve gıda verisi yoktur.

## Wi-Fi demo profili (`esp32-wifi-demo`)

v0.1'in sürekli döngüsü yalnız bu profilde kalmıştır: 5 s'de bir örnek veri,
yerel HTTP API (`NetworkService`). Kart uyumaz; pil ömrü hedefiyle uyumlu değildir,
yalnız gösterim içindir. MQ-135 bu profilde derleme aşamasında engellenir.

## Testlerle izlenen gereksinimler

| Kimlik | Gereksinim | Kontrol |
|---|---|---|
| R01 | Geçersiz veri gerçek ölçüm gibi sunulmaz | `valid*`, JSON `null` testleri |
| R02 | Tek seferlik aşım uyarı vermez | "single hot reading is ignored" |
| R03 | Uyarı art arda N ölçümle açılır/kapanır, histerezis uygulanır | ölçüm sayısı ve histerezis testleri |
| R04 | Kayıp veri açık uyarıyı kapatmaz | "sensor fault keeps an active warning" |
| R05 | Uyarı durumu derin uykudan sonra korunur | save/restore testleri |
| R06 | Örnek veri açıkça işaretlenir | `simulated` alanı, senaryo testi |
| R07 | Telemetri geçerli JSON'dur | 32 satırlık senaryo, kısa tampon testi |
| R08 | Firmware ESP32 hedefine derlenir | 3 PlatformIO profili |
| R09 | Bir haftalık pil ömrü | Doğrulanmadı; gerçek kartta akım ölçümü gerekir |
| R10 | Gıda bozulmasını sınıflandırma | Uygulanmadı; deney verisi gerekir |

## Bilinen sınırlar ve sonraki geliştirme

1. Gerçek kart, pinler ve sensör adresleri masada doğrulanacak.
2. MQTT gönderimi (TLS, QoS 1, topic/JSON biçimi backend ekibiyle) eklenecek.
3. Wi-Fi bağlanamazsa ölçüm o turda gönderilmez; yeniden gönderme tasarlanmadı.
4. Gerçek zaman saati yok; zaman damgası backend'de eklenmeli.
5. Gerçek akımlar ölçülüp enerji bütçesi yeniden hesaplanacak.
6. MQ-135 için 90 s ısıtmanın yeterliliği deneyle doğrulanacak.
