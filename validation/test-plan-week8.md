# Hafta 8 test planı (firmware 0.3.0-dev)

Hazırlayan: Bircan Bektaş, Muhammet Egehan Kırmızı · 20.12.2026
Amaç: `P11_Requirements_Verification_v1.docx` tablosundaki "Not verified yet" ve
"Partly verified" maddelerini gerçek ölçümle kanıtlamak. Her testin sonunda sonucu
bu dosyanın sonundaki tablolara yazın; tabloyu ve Hafta 8 raporunu bu sonuçlardan güncelleriz.

| Test | Gereksinim | Süre | Kimi bekliyor? |
|---|---|---|---|
| T1 Buton | HR6 | 10 dk | – |
| T2 Sensör hatası | F6 | 15 dk | – |
| T3 Sıcaklık doğruluğu | P1 | oda 30 dk + buzdolabı 1 saat | Referans termometre |
| T4 Nem doğruluğu (tuz testi) | P2 | kurulum 15 dk + en az 4 saat bekleme | – |
| T5 Buzdolabında çalışma | HR3, HR4, HR9, F1, F4 | 1 gün | Umut / Mert (backend açık kalmalı) |
| T6 Yiyecek testi | P3, F3 | 2–5 gün | T5 bitmiş olmalı |
| T7 Akım ve pil | P4, HR8 | 1 saat | Sefa (pil sorunu) |

## Her testten önce

- **Gaz sensörünü (MQ-135) T1–T4'te çıkarın.** Isıtıcısı sürekli açık (yaklaşık 0,75 W) ve
  yanındaki AHT20'yi ısıtıp sıcaklık ölçümünü bozar.
- Her ölçümü saatiyle not edin, fotoğraf çekin. Seri monitör çıktısını dosyaya kaydedin.
- Kart, sensör ve kablolar yiyecekle temas etmesin. Testte kullanılan yiyecek **yenmez**.

## T1 – Buton (HR6)

Profil: `esp32-bench` (10 s uyku).
1. Kart uyurken (ekran kapalıyken) butona basın. 5 kez tekrarlayın.
2. **Beklenen:** her basışta ekran açılır, yaklaşık 10 s değerleri gösterir, sonra kapanır.
   Seri monitörde `"trigger":"button"` görünür.
3. Bonus: `esp32-bench-mqtt` profiliyle bir kez daha basın; backend'de `trigger: button`
   olan kaydı Umut'tan kontrol etmesini isteyin.

## T2 – Sensör hatası (F6)

Profil: `esp32-bench`.
1. Kart çalışırken normal değerleri görün.
2. Kart uyurken AHT20/BMP280 modülünün kablosunu çıkarın.
3. **Beklenen:** sonraki ölçümde `"status":"sensor_fault"`, sıcaklık ve nem `null`
   (sahte 0 °C **olmamalı**), ekranda `! SENSOR ERROR`.
4. Kabloyu geri takın. **Beklenen:** sonraki ölçümlerde değerler geri gelir.

## T3 – Sıcaklık doğruluğu ±0,5 °C (P1)

Gereken: **referans termometre.** Hedef ±0,5 °C olduğu için referansın kendisi en az
±0,2 °C doğru olmalı. Ucuz ev termometreleri genelde ±1 °C'dir, hedefi kanıtlamaya
yetmez; laboratuvardan kalibre bir dijital termometre isteyin.
Profil: `esp32-bench`, MQ-135 çıkarılmış.

1. **Oda:** referansın ucunu AHT20'nin 1–2 cm yanına koyun (dokunmasın). Elinizi,
   laptopu ve güneşi uzak tutun. 15 dk bekleyin.
2. 1 dakika arayla 10 kez aynı anda kartın değerini (seri monitör) ve referansı yazın.
3. **Buzdolabı:** düzeneği buzdolabına koyun; USB kablosu kapı contasından geçebilir.
   30 dk bekleyin, sonra aynı şekilde 10 okuma alın.
4. Hesap: fark = kart − referans. Ortalama farkı ve en büyük farkı bulun.
   **Geçer:** bütün farklar ±0,5 °C içinde.

## T4 – Nem doğruluğu ±%3 RH: tuz testi (P2)

Fikir: kapalı bir kavanozda **doymuş tuzlu su**, havayı oda sıcaklığında yaklaşık
**%75 RH**'de sabit tutar. Pahalı referans cihaz gerekmez.
Gereken: kapaklı cam kavanoz, sofra tuzu, su, küçük bir kap, bant veya oyun hamuru.
Profil: `esp32-bench`, MQ-135 çıkarılmış.

1. Küçük kaba tuz koyun, ıslak kum kıvamına gelene kadar biraz su ekleyin.
   **Dipte erimemiş tuz kalmalı.**
2. Kabı kavanoza koyun. Sadece sensör modülü kavanozun içinde olsun, uzun kablolarla
   karta bağlanın; ESP32 dışarıda kalsın (ısısı ölçümü etkilemesin). Sensör tuza ve
   suya değmesin.
3. Kabloların geçtiği yeri bant veya oyun hamuruyla sıkıca kapatın.
4. Oda sıcaklığı sabitken **en az 4 saat** bekleyin (bir gece daha iyi).
5. Sonunda 1 dk arayla 10 okuma alın. **Beklenen:** yaklaşık %75 RH.
   **Geçer:** ortalama %72–78 RH arasında.

## T5 – Buzdolabında çalışma (HR3, HR4, HR9, F1, F4)

Profil: **`esp32-fridge-test`** (yeni). Gerçek sensörler, ekran, MQ-135 ve MQTT; **normal
30 dakikalık döngü**, gaz 60 dakikada bir.

Önce:
- **Umut ve Mert'e haber verin:** backend test boyunca açık kalmalı. Kapalıyken gelen
  ölçümler kaydedilmeyebilir.
- Wi-Fi: telefonun hotspot'u günlerce açık kalmayacağı için evin **2.4 GHz** Wi-Fi'ını
  `config/secrets.h` dosyasına yazın (bu dosya git'e girmez).
- Güç: telefon şarj adaptörü + USB kablosu (kapı contasından). Bilgisayar gerekmez.

1. Kartı ve sensörleri boş, kapalı cam kaba koyun, kabı buzdolabına koyun.
2. Bir gün çalıştırın. Ertesi gün Umut'tan History kayıtlarını isteyin.
3. **Kontrol edilecekler:**
   - Kayıtlar yaklaşık 30 dakikada bir geliyor mu, eksik var mı? (HR9, F4)
   - **Wi-Fi buzdolabının içinden çalışıyor mu?** Buzdolabının metal gövdesi sinyali
     zayıflatabilir. Kayıt gelmiyorsa bu bir bulgudur; rapora yazın. (HR4)
   - Sıcaklık yaklaşık 2–6 °C mi? Buzdolabı 8 °C'nin altındaysa uyarı **gelmemeli**. (HR3, F1)
   - Kabın içi, MQ-135'in ısıtıcısı yüzünden buzdolabından daha sıcak mı? Bu, ısıtıcıyı
     sadece ölçüm sırasında açan switch'in neden gerekli olduğunu gösterir.
4. Kartı buzdolabından çıkarınca önce fişi çekin, elektroniğe 30 dk dokunmayın
   (soğuk kartın üstünde su yoğuşabilir).

## T6 – Yiyecek testi (P3, F3)

Profil: `esp32-fridge-test`. T5 sorunsuz bittikten sonra başlayın.

**Önemli:** gaz sensörü normal seviyesini ilk 3 gaz ölçümünde (yaklaşık 3 saat) öğrenir.
Bu süre boyunca kap **boş ve temiz havada** olmalı (11.12'deki ders). Yiyeceği ancak
ondan sonra koyun.

1. Boş kapla başlayın, 3 saat bekleyin.
2. Yiyeceği koyun ve kapağı kapatın. Önerilen yiyecekler:
   - **Çiğ tavuk veya balık** (küçük parça): bozulurken amonyak çıkarır, MQ-135 buna iyi tepki verir.
   - **Muz veya çilek:** daha yavaş, daha zayıf etki.
3. Her gün aynı saatte kapağı **kısa süre** açın: koku ve görünüm için not alın,
   fotoğraf çekin. Kapağı açtığınız saati de yazın (açınca hava değişir).
4. **"Bozuldu" kararı:** iki kişi koku ve görünüme göre birlikte karar verir. Saatini yazın.
5. Backend kayıtlarından uyarının (alarm_mask 16) başladığı saati bulun ve karşılaştırın.
6. **Kontrol deneyi:** taze yiyecek 1 gün buzdolabında kalsın; uyarı **gelmemeli**
   (yanlış alarm kontrolü).
7. Buzdolabında bozulma günler sürer. Zaman yetmezse aynı testi kap kapalıyken
   oda sıcaklığında 1–2 gün yapın ve raporda bunu ayrıca belirtin.
8. Test sonunda yiyeceği kapalı poşette atın, kabı deterjanla yıkayın, eldiven kullanın.

**Bozulma tespit oranı** = uyarı veren bozuk örnek sayısı / bütün bozuk örnekler.
%85 hedefini kanıtlamak için en az 7 bozuk örnek gerekir; az örnekle sonuç sadece bir
**gösterge** olur. Raporda bunu dürüstçe yazın.

## T7 – Akım ve pil (P4, HR8) – Sefa'yı bekliyor

Pil sorunu çözülünce, Sefa ile birlikte: multimetre seri bağlanarak uykudaki ve uyanıkken
çekilen akım ölçülür, günlük tüketim ve pil ömrü hesaplanır. Ayrıntıları devre belli
olunca ekleyeceğiz.

---

## Sonuç tabloları (testte doldurun)

### T3 – Sıcaklık

| Yer | Saat | Kart (°C) | Referans (°C) | Fark |
|---|---|---|---|---|
| Oda | | | | |
| Buzdolabı | | | | |

Ortalama fark: ____ · En büyük fark: ____ · Sonuç: Geçti / Kaldı

### T4 – Nem (tuz testi)

Kavanoz kapanış saati: ____ · Oda sıcaklığı: ____

| Saat | Kart (% RH) |
|---|---|
| | |

Ortalama: ____ · Sonuç: Geçti (%72–78) / Kaldı

### T5 / T6 – Buzdolabı ve yiyecek

| Tarih, saat | Ne yapıldı / görüldü | Kart değerleri (°C, % RH, gaz) | Uyarı (alarm_mask) | Fotoğraf |
|---|---|---|---|---|
| | | | | |

### T1, T2 – Buton ve sensör hatası

| Test | Beklenen | Görülen | Sonuç |
|---|---|---|---|
| T1 Buton (5 basış) | Her basışta ekran ~10 s açık | | |
| T2 Sensör çıkarıldı | sensor_fault, değerler null | | |
| T2 Sensör geri takıldı | Değerler geri geliyor | | |
