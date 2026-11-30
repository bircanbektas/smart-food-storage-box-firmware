# Telemetri sözleşmesi v1.0

USB seri çıktısı bir JSON nesnesi/satır biçimindedir. `#` ile başlayan açılış ve
teşhis satırları JSON değildir; okuyucu bunları atlamalıdır. Yerel HTTP
`GET /api/v1/status` aynı nesneyi döndürür; gizli Wi-Fi bilgileri yayınlanmaz.

```json
{
  "schema_version": "1.0",
  "firmware_version": "0.1.0",
  "simulated": true,
  "uptime_ms": 50000,
  "sequence": 51,
  "status": "condition_warning",
  "alarm_mask": 2,
  "sample_age_ms": 0,
  "temperature_c": 10.0,
  "humidity_rh": 65.0,
  "pressure_hpa": 1013.25,
  "battery_v": 3.85,
  "gas": {"state": "raw_only", "raw_adc": 800, "unit": "adc_count"},
  "assessment": "storage_conditions_only",
  "food_safety_verified": false
}
```

Örnek bilgisayar demosunun 50. saniyesindendir. ESP32 profili farklı örnekleme
aralığı nedeniyle farklı sequence üretir. `uptime_ms` açılışta sıfırlanır, yaklaşık
49,7 günde taşar; Unix/UTC zaman damgası değildir. Sunucuya kalıcı veri kaydı
eklendiğinde açılış kimliği ve duvar saati ayrıca tasarlanmalıdır.

Geçersiz/kapalı alanlar `null` olur. Eski ama fiziksel aralıkta olan son örnek
sayısal olarak kalabilir; istemci her zaman `status` ve `sample_age_ms` alanlarını
birlikte değerlendirmelidir. Eski veri yeni ölçüm gibi sunulmamalıdır.

Alarm maskesi bitleri:

| Bit değeri | Koşul |
|---:|---|
| 1 | Düşük sıcaklık |
| 2 | Yüksek sıcaklık |
| 4 | Düşük nem |
| 8 | Yüksek nem |

Birden fazla bit aynı anda set olabilir. `sensor_fault` durumunda geçmişten
yeterlilik kazanmış bitler kalabilir; bu, yeni geçerli ölçüm alındığı anlamına gelmez.

Gaz durumları `disabled`, `warming`, `raw_only`, `fault` şeklindedir. Yalnız
`raw_only` ve geçerli ADC durumunda `raw_adc` sayısaldır. Birimi ppm değildir.
Pil gerilimi opsiyoneldir, yüzde doluluk ve kalan çalışma süresi değildir.

HTTP uç noktaları salt-okunurdur. `GET /health` veri kullanılabilirliğini bildirir;
gıda güvenliği, batarya sağlığı veya kalibrasyon sertifikası anlamı taşımaz.
