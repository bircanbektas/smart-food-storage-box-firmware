# Yazılım mimarisi ve davranış sözleşmesi

## Katmanlar

`main.cpp` uygulama döngüsünü birleştirir. Donanım servisleri Arduino/ESP32
kütüphanelerine bağımlıdır. `SmartBoxCore` yalnız standart C++17 kullanır;
aynı dosyalar gerçek firmware ve bilgisayar testlerinde derlenir.

```mermaid
flowchart TD
    A["AHT20, BMP280, MQ135 / örnek veriler"] --> B["SensorService"]
    B --> C["Monitor: geçerlilik, süre ve histerezis"]
    C --> D["OLED"]
    C --> E["JSON telemetri"]
    E --> F["USB seri port / yerel HTTP API"]
```

## Zamanlama

Ana döngü 5 saniyede bir örnek alır; alarm durumu her döngüde güncellenir.
Zamanlar işaretsiz 32 bit milisaniye olarak tutulur. Süre kontrolü unsigned fark
ile yapılır; tüm süreler yarım sayaç aralığından kısa seçilir. Isınma yeterliliği
tamamlandığında kilitlenir; sonraki sayaç taşması bu yeterliliği geri almaz.

Wi-Fi bağlantısı için sonsuz bekleme veya uzun `delay()` kullanılmaz. I2C ve
Arduino WebServer çağrıları kendi kısa bloklamalarını içerebilir; bu sürüm bir
hard-real-time veya RTOS görev zamanlaması iddiası taşımaz. Uzun veri toplama
durumunda `capturedAtMs` ölçümün başlama zamanıdır, tamamlanma zamanı değildir.

OLED kapatma ve light-sleep uygulandı. Light-sleep RAM ve alarm süre durumunu
korur. Wi-Fi/MQ135 kapalıyken 50 ms timer uyanması kullanılır. Bu kısa uyku
aralığı bir ilk entegrasyondur; akım ölçümüyle optimizasyon bekler. Deep-sleep
reset benzeri açılış yaptığı için alarm geçmişini kalıcılaştırmadan eklenmedi.

## Durumlar

| Durum | Koşul |
|---|---|
| `waiting_for_data` | Henüz örnek gelmedi |
| `configuration_fault` | Eşik veya süre yapılandırması geçersiz |
| `sensor_fault` | Sıcaklık/nem geçersiz ya da örnek zaman aşımına uğradı |
| `condition_warning` | En az bir koşul alarmı yeterlilik süresini tamamladı |
| `monitoring` | Geçerli, güncel veri var; yeterlilik kazanmış koşul alarmı yok |

Sensör arızasında mevcut alarm bitleri korunur, sürmekte olan yeterlilik veya
toparlanma zamanlayıcısı sıfırlanır. Veri geri geldiğinde alarm normal toparlanma
kuralına tabidir. Böylece bir sensörün kopması aktif bir sıcaklık alarmını silmez.

Basınç, MQ135 ve batarya yardımcı alanlardır; bunların kaybı ana sıcaklık/nem
izleme durumunu tek başına arızaya taşımaz. Gaz durumunu ayrıca izlemek gerekir.
MQ135 için alarm üretmeme kararı, kalibrasyon/veri seti eksikliğinden kaynaklanır.

## Testlerle izlenen gereksinimler

| Kimlik | Gereksinim | Uygulama / kontrol |
|---|---|---|
| R01 | Geçersiz veri gerçek ölçüm gibi sunulmaz | `valid*`, `Monitor`, JSON null testleri |
| R02 | Kısa eşik aşımı filtrelenir | Süre yeterliliği ve kısa sıçrama testi |
| R03 | Histerezis ve toparlanma gecikmesi uygulanır | `PersistentCondition`, toparlanma testleri |
| R04 | Kaybolan veri normal durum yaratmaz | Eski veri ve aktif alarmı koruma testleri |
| R05 | Sayaç taşması zamanlayıcıları bozmaz | Alarm, örnek yaşı, buton, ısınma testleri |
| R06 | Örnek veri açıkça işaretlenir | `simulated` alanı ve senaryo testi |
| R07 | Telemetri geçerli JSON'dur | 161 satır JSON parse ve kısa tampon testi |
| R08 | Donanım katmanı gerçek hedefe derlenir | PlatformIO profil derlemeleri |
| R09 | Bir haftalık pil ömrü | Henüz doğrulanmadı; akım ve çalışma döngüsü deneyi gerekir |
| R10 | Gıda bozulmasını doğru sınıflandırma | Bu sürümde uygulanmadı; deney/veri seti gerekir |

## Bilinen sınırlar ve sonraki geliştirme

1. Gerçek kart/pin planı, modül besleme yolları ve sensör adresleri masaüstünde doğrulanacak.
2. MQTT/bulut veya mobil bildirim gerekiyorsa veri saklama, kimlik doğrulama ve tekrar gönderim tasarlanacak.
3. Kalibrasyon, gerçek zaman saati ve kalıcı ölçüm geçmişi eklenecek; mevcut zaman yalnız açılıştan geçen süredir.
4. Gaz ısıtıcısı güç kesintisi geri bildirimi ve analog hat teşhisi donanımla ele alınacak.
5. Gerçek akımlar ölçülüp enerji bütçesi yeniden kurulacak; geliştirme kartı ve modül akımları sensör çipinden farklıdır.
6. Gıda türüyle etiketlenmiş deney verisi varsa gaz/sıcaklık/nem ilişkisi ayrıca modellenecek.
