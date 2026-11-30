# Doğrulama kaydı — v0.2.0-dev

**Tarih:** 30.11.2026. Bu kayıt yalnız yazılım ve derleme kontrollerini kapsar.
Fiziksel ESP32, sensör, pil, OLED, derin uyku akımı veya Wi-Fi testi **yapılmadı**.

## Çalıştırılan kontroller

| Kontrol | Sonuç | Kanıt |
|---|---|---|
| Çekirdek C++ kodunun birim testleri | 37/37 başarılı | `validation/native-tests.log` |
| Örnek veri senaryosu (uçtan uca) | 32 JSON satırı geçerli; 14 beklenen ölçüm/durum doğru | Aynı log |
| Derleme korumaları | Onaysız MQ-135 ve Wi-Fi demo + MQ-135 birleşimi reddedildi | Aynı log |
| Testlerin hata yakalaması | Sayma kuralı bilerek bozulduğunda 13 test başarısız oldu | Elle yapılan kontrol (kayıt dışı kopya) |
| ESP32 profil derlemeleri | 3/3 başarılı, proje kodunda derleyici uyarısı yok | `validation/esp32-build-summary.txt` |

Birim testleri `-std=c++17 -Wall -Wextra -Werror -pedantic` ile, `ziglang` Python
paketindeki `zig c++` derleyicisiyle çalıştırıldı. v0.1'deki AddressSanitizer /
UndefinedBehaviorSanitizer turu v0.2'de **tekrarlanmadı**; `validation/sanitizer-tests.log`
v0.1'e aittir.

Test kapsamı: ayar doğrulama (ölçüm sayısı 0 olamaz), tek seferlik aşımın yok
sayılması, 2. ölçümde uyarı, 2 normal ölçümde kalkma, histerezis, kesilen toparlanma,
1 ve 3 ölçüm ayarları, birden fazla uyarı, sensör hatasında açık uyarının korunması,
hatanın sayacı sıfırlaması, eski veri (Wi-Fi demo), sayaç taşması, derin uyku için
kaydet/geri yükle, sıfırlanmış RTC belleği, JSON'da `null` değerler, kısa tampon,
"bu turda ölçülmedi" gaz durumu ve örnek verinin işaretlenmesi.

## ESP32 derleme çıktıları

PlatformIO Core 6.1.18, espressif32 6.12.0, Arduino-ESP32 2.0.17, kart `esp32dev`.
Bellek değerleri derleyici raporudur, çalışma anı ölçümü değildir.

| Profil | Sonuç | Statik RAM (bayt) | Flash (bayt) |
|---|---|---:|---:|
| esp32-sim | Başarılı | 23.240 | 302.701 |
| esp32-hardware | Başarılı | 23.672 | 333.837 |
| esp32-wifi-demo | Başarılı | 45.560 | 785.005 |

Normal profillerde Wi-Fi ve web sunucusu artık koda dahil edilmediği için bellek
kullanımı v0.1'in yaklaşık yarısıdır. MQTT eklendiğinde Wi-Fi yeniden dahil olacaktır.

## Fiziksel doğrulama planı

| Deney | Beklenen davranış / ölçüm |
|---|---|
| Yalnız ESP32, `esp32-sim` | 10 s'de bir uyanış; `Wake-up #` artmalı (RTC belleği); 16 ölçümlük senaryo README'deki tabloya uymalı |
| AHT20 + BMP280 bağlantısı | I2C adresleri 0x38 ve 0x76/0x77; oda koşullarında makul değerler |
| AHT20 bağlantısını çıkarma | Sonraki uyanışta `sensor_fault`; sahte 0 °C olmamalı |
| BMP280 bağlantısını çıkarma | Basınç `null`; sıcaklık/nem izleme devam etmeli |
| OLED | Her ölçümden sonra ~10 s açık, sonra kapalı; adres 0x3C |
| Uyarı kuralı (gerçek sensör) | Sensörü ısıtınca 2. ölçümde uyarı, soğuyunca 2. normal ölçümde kalkma |
| Derin uyku akımı | Kart + regülatör + USB çipi + modüller dahil uykudaki ve uyanık akım; pil ömrü hesabı |
| MQ-135 | Isıtıcı pini açılışta/uykuda LOW (pull-down), 90 s ısıtma, bölücü gerilimi, sinyal kararlılığı |
| Batarya ADC | Bölücü gerilimi multimetreyle karşılaştırılmalı |
| Referans cihazla sıcaklık/nem | Sapma kaydedilmeli (hedef ±0,5 °C, ±%3 RH) |
| Yoğuşma ve muhafaza | Sensör hava yolu, sızdırmazlık, ısıtıcının AHT20'ye etkisi |

Bir haftalık pil ömrü, sensör doğrulukları ve bozulma tespit oranı bu kontrollerle
kanıtlanmış değildir.
