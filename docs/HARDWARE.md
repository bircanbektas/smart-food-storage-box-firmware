# Taslak bağlantı planı

Hedef kart, BOM'daki klasik ESP32-WROOM-32 geliştirme kartıdır (`esp32dev`).
Kesin kart modeli/fotoğrafı ve modül şemaları gelmediğinden bu pin planı öneridir.
USB-UART çipi, 30/38 pin dizilimi ve kart üzerindeki güç regülatörü doğrulanmalıdır.

## Pinler

| İşaret | ESP32 GPIO | Bağlantı / koşul |
|---|---:|---|
| I2C SDA | 21 | AHT20, BMP280 ve OLED ortak veri hattı |
| I2C SCL | 22 | Ortak saat; 100 kHz |
| Buton | 33 | Normalde açık butonla GND; dahili pull-up |
| MQ135 AO | 34 | ADC1, yalnız giriş; aşağıdaki bölücü üzerinden |
| Batarya ölçümü | 35 | ADC1, yalnız giriş; 220k/100k bölücü üzerinden |
| MQ135 güç etkinleştirme | 27 | 3,3 V mantıkla sürülen harici güç anahtarının EN girişi |
| GND | GND | Beslemeler/modüller ortak referans |

| I2C parçası | Yazılım adresi |
|---|---|
| AHT20 | `0x38` |
| BMP280 | Önce `0x76`, ardından `0x77` denenir |
| SSD1306 OLED | `0x3C`; satın alınan ekrana göre teyit edilmeli |

I2C hattının pull-up direnci 3,3 V'a bağlı olmalıdır. Modülün üzerinde 5 V'a bağlı
pull-up varsa ESP32'ye doğrudan bağlanmamalıdır. AHT20/BMP280 birleşik kartın
gerçekten bu iki sensörü içerdiği ve modül besleme/giriş seviyeleri kontrol edilir.

## MQ135 kolu (varsayılan kapalı)

MQ135 ısıtıcısı GPIO'dan beslenmez. Ayrı, yeterli akım sağlayan 5 V besleme ve
ESP32 mantık seviyesine uygun harici yük anahtarı kullanılır. Bu anahtar ESP32'nin
kendi beslemesini değil yalnız MQ135 kolunu kontrol eder. EN hattına harici
pull-down gerekir: açılış ve reset sırasındaki pin seviyesini yazılım garanti edemez.
Bu pin planı aktif-HIGH EN varsayar; gerçek modül bununla uyuşmalıdır.

5 V ile çalışan MQ135 modülünün AO çıkışı ESP32 ADC'sine doğrudan bağlanmaz:

```text
MQ135 AO — 100 kohm — GPIO34 — 100 kohm — GND
```

Bu bölücü 5 V'u yaklaşık 2,5 V'a indirir. Direnç toleransı, çıkış empedansı ve
gerçek azami AO gerilimi ölçülmeli; gerekirse uygun RC/buffer tasarlanmalıdır.
ADC1 seçimi Wi-Fi ile ADC2 kaynak paylaşımını önler. Doymuş ADC gaz hata durumu
üretir; kopuk analog kabloyu güvenilir biçimde tespit eden ek devre bu taslakta yoktur.

MQ135 aktif edilirse ilk örnek yeterliliği için yazılım her açılışta ihtiyatlı
48 saat ısınma uygular. Üretici başlangıç ön ısıtmasını 48 saatin üzerinde tanımlar;
bu süre ve güç çevrimi sonrası kararlılık gerçek modülde doğrulanmalıdır. Isıtma
kesildiği halde ESP32 resetlenmiyorsa bu taslak kesintiyi algılayamaz; böyle bir
besleme mimarisinde geri bildirim ve yeterlilik sıfırlama eklenmelidir.

Ham sayımın ppm'e dönüşümü veya belirli bir gıdanın bozulmasına eşlenmesi yoktur.
MQ135'te yalnız farklı gazlara duyarlı bir ham sinyal ölçülür. Kalibrasyon ve gıda
türüyle etiketlenmiş deney verisi olmadan raf ömrü sınıflandırması eklenmez.

## Batarya ve besleme

BOM'da iki 3000 mAh hücre **1S2P**, yani paralel düşünülmüştür. Seri 2S paket bu
şarj/besleme varsayımına uymaz. Uygun, eşlenmiş hücreler ve paket korumasıyla
yaklaşık 3,7 V nominal / 6000 mAh elde edilir. Bu, pil ömrü garantisi değildir.
Koruma devresi şarj devresinin yerine geçmez; şarj devresi de her zaman hücre
koruması veya yük paylaşımı içermez.

- Şarj/boost modülünün kesin parça numarası henüz bilinmiyor.
- 1S şarj sonu gerilimi, aşırı deşarj/akım koruması ve 5 V çıkış kapasitesi teyit edilmeli.
- ESP32 geliştirme kartının 5 V girişini kart şemasına göre besleyin; 3V3 pinine 5 V vermeyin.
- ESP32 modülünün mantık/besleme alanı 3,3 V'tur; geliştirme kartının 5 V girişi farklıdır.
- USB ve harici 5 V'un birlikte bağlanması kartın güç yoluna göre değerlendirilmelidir.
- Şarj sırasında çalıştırma için power-path/yük paylaşımı desteği modül bazında incelenmeli.
- Batarya gerilimi ölçümü için 220 kohm üst / 100 kohm alt bölücü öngörülür.
  GPIO35'e en fazla yaklaşık 1,31 V gelir (4,2 V hücre geriliminde).
- Batarya ölçümü varsayılan kapalıdır; devre kurulduktan ve multimetreyle karşılaştırıldıktan sonra açılır.

## Mekanik yerleşim

Görseller boyutsal doğrulama veya kablolama şeması yerine geçmez. Sensörlerin gıda
bölmesi havasını örneklemesi, MQ135/ESP32 ısısının AHT20'yi saptırmaması,
yoğuşmanın elektronik bölmeye yürümemesi ve bataryanın ayrı tutulması doğrulanır.
PTFE membran sıvı girişini sınırlandırırken örnek hava yolunu kapatmamalıdır.
Cam kabın malzemesi, kapak contası ve gıdaya temas uygunluğu yazılımdan bağımsızdır.

## BOM'daki açık noktalar

Buton, BOM özetinde geçiyor fakat ayrı satırı yok; GPIO33 planı için eklenmeli.
Şarj/boost, koruma, yük anahtarı ve ekranın kesin modülü belirlenmeli. LED ve buzzer
isteğe bağlı olduğundan v0.1'de sürülmüyor. Vakum pompası kontrolü kapsamda yok.
BMP280 basıncı kaydedilir, fakat vakum seviyesi veya raf ömrü kontrolüne dönüştürülmez.
