# Afet Erken Uyarı İstasyonu

**Başlangıç:** 2026-11-26 · **Durum:** 🔨 Aşama 6 — portföy (Proteus şeması, demo videosu, GitHub)

## Ne yapıyor?
Gaz (MQ-2), alev, hareket (PIR) ve sıcaklık-nem (DHT11) izleyen; NORMAL → UYARI → ALARM durum makinesiyle ışık ve sesle uyaran, olayları zaman damgasıyla (şimdilik açılış no + süre, ileride RTC) EEPROM'a kaydeden Arduino Uno istasyonu.

## Malzemeler (hepsi Kids Maker setinden)
Arduino Uno R3 · MQ-2 · alev sensörü · HC-SR501 PIR · DHT11 · 16x2 I2C LCD · RGB LED modülü · pasif buzzer · buton · breadboard güç modülü

## Pin planı
| Modül | Pin |
|---|---|
| MQ-2 (AO) | A0 |
| Alev sensörü (AO) | A1 |
| I2C LCD | A4 (SDA), A5 (SCL) |
| PIR | D2 (interrupt) |
| Susturma butonu | D3 (interrupt) |
| DHT11 | D4 |
| RGB LED | D5, D6, D9 (PWM) |
| Pasif buzzer | D10 |
| RTC (ileride DS3231) | A4/A5 — I2C, LCD ile ortak hat |

## Alarm dili (Aşama 2)
| Mod | RGB LED | Buzzer |
|---|---|---|
| NORMAL | Sabit soluk yeşil | Sessiz |
| UYARI | Sabit sarı | 5 sn'de bir kısa bip (1500 Hz) |
| GAZ ALARMI | Kırmızı yanıp söner (200 ms) | Kesik bip (1000 Hz) |
| ALEV ALARMI | Kırmızı/mavi çakar | Yükselen siren (600 → 1550 Hz) |
| HAREKET | 1.5 sn mavi | Tek kısa "cık" (2000 Hz) |

Susturma (s): ses kesilir, ışık devam eder.

## Aşamalar
1. [x] **Sensör testi** — ham değerler, normal/tehlike aralıkları → `firmware/afet_istasyonu_asama1/`
   - [x] DHT11, MQ-2, alev, PIR bağlandı ve test edildi; sonuçlar `docs/olcum-notlari.md`'de
   - [ ] Alev 1 m ve PIR menzil testleri atlandı (gerekirse sonra)
2. [x] **Çıkışlar** — LCD sayfaları, RGB LED, buzzer ton desenleri → `firmware/afet_istasyonu_asama2/`
   - Serial komutları: n=normal, u=uyarı, g=gaz, a=alev, h=hareket, s=sustur, ?=yardım
   - [x] LCD · [x] RGB LED · [x] Buzzer bağlandı ve test edildi (26.11.2026): self-test ve tüm komutlar çalıştı, renkler doğru, ses seviyesi yeterli (220 Ω ile)
3. [x] **Durum makinesi** — `firmware/afet_istasyonu_asama3/` (26.11.2026, test edildi)
   - Öncelik: ALEV ALARMI > GAZ ALARMI > UYARI > HAREKET > NORMAL
   - Açılış: 2 dk ısınma + 60 sn kalibrasyon (taban ölçümü); gaz kontrolü ancak sonra aktif, alev/PIR hemen aktif
   - Gaz UYARI: taban +100 (2 sn), biter < +60 · GAZ ALARMI: taban +250 (2 sn), biter < +180
   - Alev: 0.3 sn görülürse alarm, 3 sn görünmezse biter · Sıcaklık ≥ 45 °C → UYARI · Alarm en az 5 sn sürer
   - Taban temiz havada yavaşça takip edilir · Serial: s=sustur, b=eşikler, r=yeniden kalibre
   - Test: hohlama alarm vermedi ✅, gaz ✅, alev ✅
4. [x] **Kayıt** — `firmware/afet_istasyonu_asama4/` · EEPROM olay günlüğü (9 byte/olay, 112 olay, dairesel tampon)
   - RTC modülü sette yok → zaman damgası `#açılış_no +SS:DD:ss` (ör. `#3 +01:24:10`); her açılış/elektrik gelişi sayacı 1 artırır
   - Kaydedilen: açılış, kalibrasyon, uyarı (gaz/sıcaklık), gaz alarmı, alev alarmı, normale dönüş (süre), susturma; HAREKET kaydedilmez
   - Serial: l=listele, x=sil, z=açılış/süre
   - İleride DS3231 eklenince sadece zaman fonksiyonları değişecek
   - Test edildi (26.11.2026): kayıtlar listeleniyor, USB çıkarılıp takılınca kayıtlar korunuyor ve açılış no artıyor ✅
5. [x] **Susturma butonu + açılış sensör kontrolü** — `firmware/afet_istasyonu_asama5/`
   - Buton D3 (INPUT_PULLUP, diğer bacak GND): kısa basış = sustur, 3 sn basılı tut = yeniden kalibre — **opsiyonel, şimdilik takılmadı** (alarm koşul geçince kendi biter; kod buton takılı değilken sorunsuz çalışır, D3 boşta HIGH okur)
   - Açılışta MQ-2, alev ve DHT11 kontrol edilir; sorun varsa LCD'de gösterilir ve "SENSOR HATASI" olarak kaydedilir
   - Test edildi (26.11.2026): açılışta "Tum sensorler OK" ✅
6. [ ] **Portföy**
   - [x] Devre şeması → `hardware/sema.png`, `sema.pdf`, `sema.svg` (kaynak: `sema.py`, Python schemdraw; Proteus .pdsprj yerine) — pin planı kodla karşılaştırıldı ✅
   - [x] Demo videosu → `media/demo.mp4` (28 sn: başlık + gaz alarmı + alev alarmı + normale dönüş + şema, İngilizce altyazı) ve `media/demo.gif` (README için); çekim planı `media/cekim-plani.md`
   - [ ] GitHub reposu

## Bilinen tuzaklar
- MQ-2: ilk kullanımda birkaç saat burn-in, her açılışta 1–2 dk ısınma; ppm vermez → eşik baseline'a göre.
- MQ-2 ısıtıcısı ~150 mA → tam sistemde breadboard güç modülünden besle, GND ortak.
- Alev sensörü güneş ışığındaki IR'a tepki verir (pencere kenarı = yanlış alarm).

## Öğrendiklerim / karşılaştığım sorunlar
- Arduino IDE yeniden kurulunca kütüphaneler ve port seçimi sıfırlanır: `LiquidCrystal_I2C.h: No such file` → Library Manager'dan "LiquidCrystal I2C" (Frank de Brabander); `no upload port provided` → Tools → Port → COM3.
- `tone()` Timer2'yi kullanır, D3 ve D11'de PWM bozulur; RGB bu yüzden D5/D6/D9'da.
- Uno'da Serial Monitor'ü açmak kartı resetler → ısınma/kalibrasyon sayacı baştan başlar. Kalibrasyon sırasında sensörün yanında gaz/nefes olmamalı.
