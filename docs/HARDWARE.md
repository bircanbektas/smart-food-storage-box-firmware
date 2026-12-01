# Taslak bağlantı planı (v0.2)

Hedef kart, BOM'daki klasik ESP32-WROOM-32 geliştirme kartıdır (`esp32dev`).
Pinler Hafta 4 raporundaki ön pin atamasıyla aynıdır. Kesin kart modeli ve Sefa
Bahçeci'nin devre şeması gelmediğinden bu plan öneridir.
USB-UART çipi, 30/38 pin dizilimi ve kart üzerindeki güç regülatörü doğrulanmalıdır.

## Pinler

| İşaret | ESP32 GPIO | Bağlantı / koşul |
|---|---:|---|
| I2C SDA | 21 | AHT20, BMP280 ve OLED ortak veri hattı |
| I2C SCL | 22 | Ortak saat; 100 kHz |
| MQ135 AO | 34 | ADC1, yalnız giriş; aşağıdaki bölücü üzerinden |
| Buton | 33 | Butonun bir bacağı GPIO33, diğeri GND; dahili/RTC pull-up; derin uykudan uyandırır |
| Batarya ölçümü | 35 | ADC1, yalnız giriş; 220k (üst) / 120k (alt) bölücü üzerinden |
| MQ135 ısıtıcı anahtarı | 25 | 3,3 V mantıkla sürülen harici anahtarın girişi; harici pull-down şart |
| GND | GND | Beslemeler/modüller ortak referans |

| I2C parçası | Yazılım adresi |
|---|---|
| AHT20 | `0x38` |
| BMP280 | Önce `0x76`, ardından `0x77` denenir |
| SSD1306 OLED | `0x3C` (masa testinde doğrulandı) |

I2C hattının pull-up direnci 3,3 V'a bağlı olmalıdır. Modülün üzerinde 5 V'a bağlı
pull-up varsa ESP32'ye doğrudan bağlanmamalıdır. AHT20/BMP280 birleşik kartın
gerçekten bu iki sensörü içerdiği ve modül besleme/giriş seviyeleri kontrol edilir.

### OLED (masa testi, 01.12.2026)

Kullanılan ekran **0,91" SSD1306, 128 × 32 piksel**tir (BOM'da 0,96" / 128 × 64 yazıyor;
BOM düzeltilmeli). Ekran boyutu `config/DeviceConfig.h` içindeki `kOledWidth` /
`kOledHeight` ile ayarlanır.

- Bu modül **3,3 V ile beslendiğinde görüntü vermedi**: çip I2C komutlarını kabul etti
  (SDA/SCL pull-up'ları üzerinden kısmen beslenen "hayalet besleme"), ama panel yanmadı
  ve hat zaman zaman bozuldu. **VCC → VIN (5 V)** ile besleyince ekran çalıştı.
- 5 V ile beslemeden önce güvenlik kontrolü yapıldı: SDA/SCL ESP32'den ayrıyken,
  modül 5 V ile beslenip modülün SDA ve SCL pinlerinde gerilim ölçüldü (**3,26 V**); 3,3 V'u
  geçmediği için (pull-up'lar modülün kendi 3,3 V regülatörüne bağlı) SDA → GPIO21,
  SCL → GPIO22 bağlandı. **Farklı bir OLED modülünde bu ölçüm tekrarlanmalıdır;**
  5 V'a yakın çıkarsa seviye dönüştürücü gerekir.

## MQ135 kolu (varsayılan kapalı)

MQ135 ısıtıcısı GPIO'dan beslenmez. Ayrı, yeterli akım sağlayan 5 V besleme ve
ESP32 mantık seviyesine uygun harici yük anahtarı kullanılır. Bu anahtar ESP32'nin
kendi beslemesini değil yalnız MQ135 kolunu kontrol eder. EN hattına harici
pull-down gerekir: açılış ve reset sırasındaki pin seviyesini yazılım garanti edemez.
Bu pin planı aktif-HIGH EN varsayar; gerçek modül bununla uyuşmalıdır. Derin uykuda
ESP32 pinleri boşta kalabilir; ısıtıcının uykuda kapalı kalmasını bu pull-down sağlar.

5 V ile çalışan MQ135 modülünün AO çıkışı ESP32 ADC'sine doğrudan bağlanmaz:

```text
MQ135 AO — 100 kohm — GPIO34 — 100 kohm — GND
```

Bu bölücü 5 V'u yaklaşık 2,5 V'a indirir. Direnç toleransı, çıkış empedansı ve
gerçek azami AO gerilimi ölçülmeli; gerekirse uygun RC/buffer tasarlanmalıdır.
ADC1 seçimi Wi-Fi ile ADC2 kaynak paylaşımını önler. Doymuş ADC gaz hata durumu
üretir; kopuk analog kabloyu güvenilir biçimde tespit eden ek devre bu taslakta yoktur.

MQ135 aktif edilirse yazılım ısıtıcıyı yalnız gaz ölçümünde açar: her 2. uyanışta
(60 dk'da bir) 90 s ısıtma, ardından ölçüm ve ısıtıcıyı kapatma (güç bütçesi).
Yeni bir sensör kullanılmadan önce üreticinin tanımladığı ilk ön ısıtma (Winsen
kılavuzu: 48 saatten uzun) masada, bu yazılımdan bağımsız yapılmalıdır. 90 s'nin kararlı ölçüm için
yeterli olup olmadığı test aşamasında doğrulanacaktır.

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
- Batarya gerilimi ölçümü: pilin artı ucu (şarj modülünün B+/BAT+ ucu, boost'un 5 V
  çıkışı değil) → 220 kohm → GPIO35 → 120 kohm → GND. Oran 2,833; 4,2 V hücrede
  GPIO35'e yaklaşık 1,48 V gelir, sürekli akım yaklaşık 12 µA. İsteğe bağlı 100 nF
  kondansatör GPIO35–GND arasına konabilir.
- Batarya ölçümü varsayılan kapalıdır; devre kurulduktan ve multimetreyle karşılaştırıldıktan sonra açılır.

## Mekanik yerleşim

Görseller boyutsal doğrulama veya kablolama şeması yerine geçmez. Sensörlerin gıda
bölmesi havasını örneklemesi, MQ135/ESP32 ısısının AHT20'yi saptırmaması,
yoğuşmanın elektronik bölmeye yürümemesi ve bataryanın ayrı tutulması doğrulanır.
PTFE membran sıvı girişini sınırlandırırken örnek hava yolunu kapatmamalıdır.
Ekip kararıyla gıda kabı **camdır** (BOM ile uyumlu; tasarım dosyasında hâlâ PP yazıyor, güncellenecek);
kapak contası ve gıdaya temas uygunluğu yazılımdan bağımsızdır.

## BOM'daki açık noktalar

Buton Hafta 4'te kaldırılmış, 01.12.2026'da geri gelmiştir (GPIO33); BOM'a buton satırı eklenmelidir. Şarj/boost, koruma, ısıtıcı
anahtarı ve ekranın kesin modülü belirlenmeli. LED ve buzzer isteğe bağlı olduğundan
v0.2'de sürülmüyor. Vakum pompası kapsamdan çıkarıldı. BMP280 basıncı kaydedilir,
fakat uyarı kararına dahil edilmez.
