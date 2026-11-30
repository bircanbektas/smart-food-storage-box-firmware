# Doğrulama kaydı — v0.1.0

**Tarih:** 30.11.2026. Bu kayıt yazılım ve derleme kontrollerini kapsar; fiziksel
ESP32, sensör, pil, OLED veya Wi-Fi erişim testi yapılmış gibi değerlendirilmemelidir.

## Çalıştırılan kontroller

| Kontrol | Sonuç | Kanıt |
|---|---|---|
| Gerçek çekirdek C++ kodunun birim testleri | 35/35 başarılı | `validation/native-tests.log` |
| Örnek veri akışının uçtan uca kontrolü | 161 JSON nesnesi; 10 beklenen zaman/durum başarılı | Aynı log ve `examples/demo_trace.jsonl` |
| MQ135 kablolama onayı derleme koruması | Onaysız etkinleştirme reddedildi | Aynı log |
| Uyumsuz light-sleep profili koruması | Wi-Fi + light-sleep birleşimi reddedildi | Aynı log |
| AddressSanitizer + UndefinedBehaviorSanitizer | 35 test başarılı; bildirilen ihlal yok | `validation/sanitizer-tests.log` |
| ESP32 profil derlemeleri | 5/5 başarılı | `validation/esp32-build-summary.txt` |

Native kontroller `g++ -std=c++17 -Wall -Wextra -Werror -pedantic` ile çalıştırıldı.
Sanitizer turunda ortamın ptrace kısıtı nedeniyle LeakSanitizer çalıştırılamadı;
yalnız leak tespiti `ASAN_OPTIONS=detect_leaks=0` ile kapatılarak ASan/UBSan
kontrolü tamamlandı. Sızıntı testi yapılmış olduğu iddia edilmez.

Kapsam; eşik sınırları, kısa sıçrama, kalıcı aşım, histerezis, kesintiye uğrayan
toparlanma, birden fazla alarm, sensör/veri kaybı, alarmın arızada korunması,
millis taşması, buton sıçraması, ısınmanın kilitlenmesi, geçersiz sayıların JSON
`null` olarak sunulması ve kısa tamponda kısmi JSON'un yayınlanmamasıdır.

## ESP32 derleme çıktıları

Hedef kart: `esp32dev`. PlatformIO Core 6.1.18; espressif32 6.12.0;
Arduino-ESP32 2.0.17. Bellek değerleri derleyici/linker raporudur; çalışma anındaki
en yüksek yığın/heap kullanımı veya fiziksel ölçüm değildir.

| Profil | Sonuç | Statik RAM (bayt) | Flash (bayt) |
|---|---|---:|---:|
| esp32-sim | Başarılı | 43.912 | 739.597 |
| esp32-hardware | Başarılı | 44.360 | 770.597 |
| esp32-wifi-demo | Başarılı | 45.592 | 785.025 |
| esp32-lowpower | Başarılı | 44.456 | 776.829 |
| MQ135 + batarya ADC özel derleme kontrolü | Başarılı | 44.368 | 775.613 |

MQ135/ADC kontrolünde yalnız derleme kapsamı genişletildi; karta yükleme ve ısıtıcı
açma işlemi yapılmadı. Bu özel kontrol profili teslimde varsayılan profil değildir.

Kütüphaneler `platformio.ini` içindeki sürümlerin aynı etiketli resmi Adafruit
depolarından edinilip sürüm bilgileri kontrol edilerek derlendi. Paket kayıt
servisinin yavaş indirmesini aşmak için doğrulama sırasında bu yerel kopyalar
`lib_extra_dirs` ile kullanıldı; uygulama kodu/profil bayrakları değiştirilmedi.
Etiket arşivlerinin SHA-256 değerleri `validation/dependencies.json` içindedir.
Teslim edilen ana yapılandırma normal PlatformIO paket bağımlılıklarını kullanır.
Normal paket yöneticisinin tüm profillerde sıfırdan indirme akışı ayrıca
tamamlanmış olarak raporlanmaz.

Derleme aracının ayrı kullanım telemetrisi gönderimi otomatik incelemede
engellendi. `enable_telemetry=No` ayarıyla veri paylaşımı kapatıldı ve yalnız
derleme işlemi tamamlandı. Bu durum uygulamanın yerel ölçüm telemetrisi ile ilgili
değildir. Teslimdeki CI ayarında da araç kullanım telemetrisi kapalıdır.

## Fiziksel doğrulama planı

| Deney | Beklenen davranış / ölçüm |
|---|---|
| Yalnız ESP32, deneme profili | 160 saniyelik senaryo ve `simulated:true` görülmeli |
| AHT20 bağlantısı çıkarma | Sonraki başarısız okumada `sensor_fault`; sahte 0 °C üretilmemeli |
| AHT20 yeniden bağlama | Yeniden deneme ve sonraki ölçüm döngüsünde geçerli veri geri gelmeli |
| BMP280 bağlantısı çıkarma | Basınç null; AHT20 sağlamsa koşul izleme devam etmeli |
| Referans cihazla sıcaklık/nem | Sapma ve tepki süresi kaydedilmeli; eşikler ayrı değerlendirilir |
| OLED ve buton | Butonla açılma; süre sonunda kapanma; I2C adresi teyidi |
| Yerel Wi-Fi API | Aynı ağdan GET, bağlantı kaybı/yeniden bağlanma ve arıza durumları |
| Batarya ADC | Bölücü gerilimleri ve telemetri multimetreyle karşılaştırılmalı |
| MQ135 | GPIO reset seviyesi, güç kolu, AO bölücüsü, ısınma ve sinyal kararlılığı |
| Güç tüketimi | USB-UART/regülatör/boost dahil uyanık, ekran kapalı ve light-sleep akımları |
| Yoğuşma ve muhafaza | Sensör hava yolu, sızdırmazlık ve ısı kaynaklarının etkisi |

Bir haftalık pil ömrü, bildirilen sensör doğrulukları, bozulma tespit yüzdesi ve
gıda tazeliği artış oranı bu kontrollerle kanıtlanmış değildir. Sonraki revizyon,
kesin kart/modül modelleri ve masaüstü test sonuçları üzerine yapılmalıdır.
