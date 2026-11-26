# Ölçüm Notları — Aşama 1

Tarih: 26.11.2026 · Ortam: (oda, pencere açık/kapalı) ____

| Sensör | Baseline (normal) | Tehlike testi | Not |
|---|---|---|---|
| MQ-2 (A0) | ort: ≈68 (ısınma sürdükçe 85 → 68'e indi) | gaz 5 cm (yakmadan, 1–2 sn): tepe 755 · 755 → 100 altı ≈9 sn · baseline'a (≈68) dönüş ≈45–50 sn | İlk açılışta ısınırken 281 → 243'e indi; tam ısındıktan sonra temiz havada ≈68; hohlama da MQ-2'yi ≈78 → ≈107'ye çıkardı (nefes nemi/gazları) → eşik bunun üstünde olmalı; çakmak çakılırken çıkan yanmamış gaz tepe 353 |
| Alev (A1) | ort: ≈1009 | çakmak sensöre doğru: 1010 → 37 (~3 sn, alev çekilince hemen 1010) · 1 m: ___ | Alev yokken ≈1010, alev varken ≈37; ara değer yok → çıkış dijital gibi davranıyor (DO bağlı ya da 3 pinli modül olabilir, kontrol edilecek) |
| PIR (D2) | — | algıladı mı: E · menzil: ___ m | Kablolama düzeltildi; sessizken doğru şekilde `-` okuyor. Time ve Sens potları en solda (≈3 sn, ≈3 m); örtü kaldırınca ve el sallayınca tetiklendi (sayaç 2 → 4), ≈1–3 sn sonra `-` dönüyor |
| DHT11 (D4) | 23.8–24.1 °C / %46–48 | hohlayınca nem: %49 → %88 (~8 sn), sıcaklık 24.1 → 24.8 °C | Nem tepkisi hızlı ve net |

## Hata günlüğü
| Tarih | Belirti | Sebep | Çözüm |
|---|---|---|---|
| 26.11.2026 | 3 sensör uç değerde, DHT11 `nan` | Sensörler breadboard'un karşı taraftaki +/− hatlarına bağlıydı, besleme yoktu | Hepsini Arduino 5V/GND'ye bağlı hatta taşıdım |
| 26.11.2026 | PIR sürekli `VAR` | VCC ve OUT ikisi birden + hattına bağlıydı | GND'yi − hattına, OUT'u D2'ye bağladım; Time/Sens potlarını en sola aldım → düzeldi |
| 26.11.2026 | Alev sensörü çakmağa tepki vermedi | Arıza değil: çakmak yanlışlıkla MQ-2'ye tutulmuştu | Sensöre doğru tutunca 1010 → 37 düştü, çalışıyor |

## Çıkarılan kurallar
- Sensör saçma ya da uç değer okuyorsa önce beslemeye (+/− hattı, ortak GND) bak; kod en son şüphelenilecek yer.
- Kablolamayı sıraya göre değil, modülün üzerindeki pin etiketine göre yap.
- Serial tablosunda MQ2max/ALVmin sütunları tepe değeri TUTAR; anlık değer için 2. (MQ2) ve 5. (ALEV) sütunlara bak.
- Arıza sonucuna varmadan önce testin doğru yapıldığını kontrol et (doğru sensör, doğru yön).
