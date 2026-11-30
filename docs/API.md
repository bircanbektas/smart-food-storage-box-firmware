# Telemetri sözleşmesi v1.0

Derin uyku döngüsünde her uyanışta USB seri porta bir JSON satırı yazılır (MQTT
eklendiğinde aynı nesne broker'a gönderilecektir). `#` ile başlayan açılış ve
teşhis satırları JSON değildir; okuyucu bunları atlamalıdır. Wi-Fi demo profilinde
yerel HTTP `GET /api/v1/status` aynı nesneyi döndürür; gizli Wi-Fi bilgileri yayınlanmaz.

```json
{
  "schema_version": "1.0",
  "firmware_version": "0.2.0-dev",
  "simulated": true,
  "uptime_ms": 6000,
  "sequence": 6,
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

Örnek, bilgisayar senaryosunun 6. ölçümüdür (ikinci sıcak ölçüm → uyarı). Derin uyku döngüsünde
`sequence` uyanma sayacıdır (RTC belleğinde tutulur; güç kesilince 1'den başlar).
`uptime_ms` her uyanışta sıfırdan başlar ve yalnız o uyanış içindeki süreyi gösterir;
Unix/UTC zaman damgası değildir. Zaman damgası backend tarafında eklenmelidir.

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

Birden fazla bit aynı anda set olabilir. `sensor_fault` durumunda önceden açılmış
uyarı bitleri kalabilir; bu, yeni geçerli ölçüm alındığı anlamına gelmez.

Gaz durumları `disabled`, `warming`, `raw_only`, `fault` ve `not_measured_this_cycle`
şeklindedir. Gaz her 2. uyanışta (60 dk'da bir) ölçülür; arada kalan mesajlarda durum
`not_measured_this_cycle` olur ve `raw_adc` `null` gönderilir. Yalnız
`raw_only` ve geçerli ADC durumunda `raw_adc` sayısaldır. Birimi ppm değildir.
Pil gerilimi opsiyoneldir, yüzde doluluk ve kalan çalışma süresi değildir.

HTTP uç noktaları salt-okunurdur. `GET /health` veri kullanılabilirliğini bildirir;
gıda güvenliği, batarya sağlığı veya kalibrasyon sertifikası anlamı taşımaz.
