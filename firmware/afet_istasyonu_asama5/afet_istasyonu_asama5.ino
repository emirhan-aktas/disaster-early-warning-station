// =============================================================
//  AFET ERKEN UYARI ISTASYONU — Asama 5: Susturma butonu + acilis kontrolu
//  (Asama 4'un uzerine)
//  YENI: D3'teki buton -> kisa bas = sustur, 3 sn basili tut = yeniden kalibre
//        Acilista MQ-2, alev ve DHT11 kontrol edilir; hata LCD'ye ve kayda gider.
//  Buton: bir bacak D3, capraz bacak GND (dahili pull-up, direnc gerekmez)
//
//  --- Asama 4 aciklamasi ---
//  Kart: Arduino Uno R3
//  Asama 3'un durum makinesi + her olay EEPROM'a yazilir.
//  Elektrik gitse de kayitlar korunur.
//
//  Zaman damgasi (RTC olmadigi icin):  #acilis_no +SS:DD:ss
//    "#3 +01:24:10" = 3. acilistan 1 sa 24 dk 10 sn sonra
//    Her acilis (elektrik gelmesi / reset) acilis numarasini 1 artirir.
//    RTC (DS3231) eklenince sadece zaman fonksiyonlari degisecek.
//
//  Kayit: 9 byte/olay, dairesel tampon, 112 olay (dolunca en eski
//         silinir). Olaylar: ACILIS, KALIBRE, UYARI-GAZ, UYARI-SICAK,
//         GAZ ALARMI, ALEV ALARMI, NORMALE DONUS, SUSTURMA
//
//  Baglantilar Asama 3 ile ayni (yeni donanim yok):
//    MQ-2 A0 | Alev A1 | PIR D2 | DHT11 D4 | LCD A4/A5
//    RGB D5/D6/D9 | Pasif buzzer D10 (220 ohm)
//
//    Buton  -> D3 (diger bacak GND)
//
//  Serial (9600) komutlari:
//    l = kayitlari listele   x = kayitlari sil   z = acilis no/sure
//    s = sustur   b = esik/taban   r = yeniden kalibre   ? = yardim
// =============================================================
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <EEPROM.h>

// ---------- Pinler ----------
const uint8_t PIN_MQ2   = A0;
const uint8_t PIN_FLAME = A1;
const uint8_t PIN_PIR   = 2;
const uint8_t PIN_DHT   = 4;
const uint8_t PIN_R     = 5;
const uint8_t PIN_G     = 6;
const uint8_t PIN_B     = 9;
const uint8_t PIN_BUZ   = 10;
const uint8_t PIN_BUTON = 3;

const bool RGB_ORTAK_ANOT = false;

LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(PIN_DHT, DHT11);
uint16_t acilisNo = 0;   // bu acilisin numarasi (EEPROM'da sayilir)

// ---------- Olay kaydi (EEPROM) ----------
enum OlayTip : uint8_t {
  O_ACILIS = 0, O_KALIBRE, O_UYARI_GAZ, O_UYARI_SICAK,
  O_GAZ, O_ALEV, O_NORMAL, O_SUSTUR, O_HATA
};

// Sensor hata bitleri (O_HATA kaydinin degeri)
const uint8_t HATA_MQ2  = 1;
const uint8_t HATA_ALEV = 2;
const uint8_t HATA_DHT  = 4;

struct Olay {          // 9 byte (AVR'de dolgu yok)
  uint16_t acilis;     // hangi acilista oldu
  uint32_t saniye;     // o acilistan kac sn sonra
  uint8_t  tip;
  int16_t  deger;      // gaz farki / sicaklik*10 / alev ham / sure sn / taban
};

const uint16_t KAYIT_SIHIR = 0xAF05;   // EEPROM bu proje tarafindan bicimlendi mi
const uint16_t ADR_SIHIR   = 0;        // 2 byte
const uint16_t ADR_BAS     = 2;        // siradaki yazilacak indeks
const uint16_t ADR_SAYI    = 3;        // kayitli olay sayisi
const uint16_t ADR_ACILIS  = 4;        // 2 byte: toplam acilis sayaci
const uint16_t ADR_KAYIT   = 8;
const uint8_t  KAYIT_MAX   = (1024 - ADR_KAYIT) / sizeof(Olay);   // 112

// ---------- Esikler (Asama 1 olcumlerinden) ----------
// Gaz: "fark" = filtrelenmis MQ-2 - taban (baseline)
const int GAZ_UYARI_ON   = 100;  // nefes (+40) bunu gecemez
const int GAZ_UYARI_OFF  = 60;   // histerezis: 60'in altina inince uyari biter
const int GAZ_ALARM_ON   = 250;  // cakmak cakma tepesi (+285) ancak ~1 sn gecer
const int GAZ_ALARM_OFF  = 180;
const unsigned long GAZ_ONAY_MS = 2000;  // esik 2 sn kesintisiz asilmali

// Alev: sensor dijital gibi davraniyor (1010 / 37)
const int FLAME_ESIK = 500;
const unsigned long ALEV_ONAY_MS  = 300;   // 0.3 sn gorulmeli
const unsigned long ALEV_BIRAK_MS = 3000;  // 3 sn gorunmezse biter

// Sicaklik: yangin oncesi isinma
const float SICAK_UYARI_C = 45.0;

// Alarm en az bu kadar surer (yanip sonmeyi onler)
const unsigned long MIN_ALARM_MS = 5000;
const unsigned long HAREKET_MS   = 1500;

// ---------- Zamanlama ----------
const unsigned long MQ2_WARMUP     = 120000UL;  // 2 dk isinma
const unsigned long KALIBRE_MS     = 60000UL;   // 1 dk taban olcumu
const unsigned long ORNEK_MS       = 100;
const unsigned long DHT_INTERVAL   = 2000;
const unsigned long LCD_INTERVAL   = 500;
const unsigned long PAGE_INTERVAL  = 3000;
const unsigned long SERIAL_INTERVAL= 2000;
const unsigned long TABAN_TAKIP_MS = 1000;

// ---------- Durum ----------
// Siralama = oncelik (buyuk olan kazanir)
enum Mod { M_NORMAL, M_HAREKET, M_UYARI, M_GAZ, M_ALEV };
Mod mod = M_NORMAL;
unsigned long modBaslangic = 0;
bool sessiz = false;

enum Faz { F_ISINMA, F_KALIBRE, F_HAZIR };
Faz faz = F_ISINMA;
unsigned long kalibreBaslangic = 0;
long kalibreToplam = 0;
unsigned int kalibreSayac = 0;

float mq2f = 0;        // filtrelenmis MQ-2
float taban = 0;       // temiz hava tabani
int alev = 1023;
bool pir = false, sonPir = false;
float sicaklik = NAN, nem = NAN;

uint8_t gazSeviye = 0;              // 0 yok, 1 uyari, 2 alarm
unsigned long gazUyariT = 0, gazAlarmT = 0;
bool alevVar = false;
unsigned long alevGorulduT = 0, alevSonGorulduT = 0;
unsigned long hareketT = 0;
bool hareketAktif = false;

unsigned long sonOrnek = 0, sonDht = 0, sonLcd = 0, sonSayfa = 0;
unsigned long sonSerial = 0, sonTabanTakip = 0;
uint8_t sayfa = 0;

void esikBilgisi();   // asagida tanimli

// ---------- Zaman damgasi (RTC'siz) ----------
void zamanYaz(uint16_t acilis, uint32_t sn) {   // Serial'e "#3 +01:24:10"
  char buf[20];
  snprintf(buf, sizeof(buf), "#%u +%02lu:%02lu:%02lu",
           acilis, sn / 3600UL, (sn / 60UL) % 60UL, sn % 60UL);
  Serial.print(buf);
}

// ---------- Olay kaydi ----------
const char* olayAdi(uint8_t t) {
  switch (t) {
    case O_ACILIS:      return "ACILIS";
    case O_KALIBRE:     return "KALIBRE (taban)";
    case O_UYARI_GAZ:   return "UYARI - GAZ (fark)";
    case O_UYARI_SICAK: return "UYARI - SICAKLIK (C x10)";
    case O_GAZ:         return "GAZ ALARMI (fark)";
    case O_ALEV:        return "ALEV ALARMI (ham)";
    case O_NORMAL:      return "NORMALE DONUS (sure sn)";
    case O_SUSTUR:      return "SUSTURMA";
    case O_HATA:        return "SENSOR HATASI (1=MQ2 2=ALEV 4=DHT)";
  }
  return "?";
}

// Sadece olaylari siler; acilis sayaci korunur
void kayitBicimlendir() {
  uint16_t sihir = KAYIT_SIHIR;
  EEPROM.put(ADR_SIHIR, sihir);
  EEPROM.update(ADR_BAS, 0);
  EEPROM.update(ADR_SAYI, 0);
}

void kayitBaslat() {
  uint16_t sihir;
  EEPROM.get(ADR_SIHIR, sihir);
  if (sihir != KAYIT_SIHIR) {
    Serial.println(F(">> EEPROM ilk kez bicimlendiriliyor"));
    kayitBicimlendir();
    uint16_t sifir = 0;
    EEPROM.put(ADR_ACILIS, sifir);
  }
  EEPROM.get(ADR_ACILIS, acilisNo);
  acilisNo++;
  EEPROM.put(ADR_ACILIS, acilisNo);
  Serial.print(F(">> Acilis #"));
  Serial.println(acilisNo);
  Serial.print(F(">> Kayitli olay: "));
  Serial.print(EEPROM.read(ADR_SAYI));
  Serial.print('/');
  Serial.println(KAYIT_MAX);
}

void olayKaydet(uint8_t tip, int16_t deger) {
  uint8_t bas  = EEPROM.read(ADR_BAS);
  uint8_t sayi = EEPROM.read(ADR_SAYI);
  if (bas >= KAYIT_MAX) bas = 0;

  Olay o;
  o.acilis = acilisNo;
  o.saniye = millis() / 1000UL;
  o.tip    = tip;
  o.deger  = deger;
  EEPROM.put(ADR_KAYIT + bas * sizeof(Olay), o);   // put = sadece degisen byte'lari yazar

  EEPROM.update(ADR_BAS, (bas + 1) % KAYIT_MAX);
  if (sayi < KAYIT_MAX) EEPROM.update(ADR_SAYI, sayi + 1);

  Serial.print(F("[KAYIT] "));
  zamanYaz(o.acilis, o.saniye);
  Serial.print(F("  "));
  Serial.print(olayAdi(tip));
  Serial.print(F(" = "));
  Serial.println(deger);
}

void kayitlariListele() {
  uint8_t bas  = EEPROM.read(ADR_BAS);
  uint8_t sayi = EEPROM.read(ADR_SAYI);
  Serial.println(F("===== OLAY KAYDI (eskiden yeniye) ====="));
  if (sayi == 0) { Serial.println(F("(bos)")); return; }
  uint8_t ilk = (bas + KAYIT_MAX - sayi) % KAYIT_MAX;
  for (uint8_t i = 0; i < sayi; i++) {
    uint8_t idx = (ilk + i) % KAYIT_MAX;
    Olay o;
    EEPROM.get(ADR_KAYIT + idx * sizeof(Olay), o);
    if (o.tip > O_HATA) continue;          // bozuk/bos kayit
    Serial.print(i + 1);
    Serial.print(F(". "));
    zamanYaz(o.acilis, o.saniye);
    Serial.print(F("  "));
    Serial.print(olayAdi(o.tip));
    Serial.print(F(" = "));
    Serial.println(o.deger);
  }
  Serial.println(F("======================================="));
}

// ---------- Yardimcilar ----------
const char* modAdi(Mod m) {
  switch (m) {
    case M_NORMAL:  return "NORMAL";
    case M_HAREKET: return "HAREKET";
    case M_UYARI:   return "UYARI";
    case M_GAZ:     return "!! GAZ ALARMI !!";
    case M_ALEV:    return "!! ALEV ALARMI !";
  }
  return "?";
}

const char* kisaAd(Mod m) {
  switch (m) {
    case M_NORMAL:  return "NORMAL";
    case M_HAREKET: return "HAREKET";
    case M_UYARI:   return "UYARI";
    case M_GAZ:     return "GAZ";
    case M_ALEV:    return "ALEV";
  }
  return "?";
}

void rgb(uint8_t r, uint8_t g, uint8_t b) {
  if (RGB_ORTAK_ANOT) { r = 255 - r; g = 255 - g; b = 255 - b; }
  analogWrite(PIN_R, r);
  analogWrite(PIN_G, g);
  analogWrite(PIN_B, b);
}

unsigned int buzAktif = 0;   // buzzer'in su an caldigi frekans

void buzzer(unsigned int f) {
  if (f == buzAktif) return;
  buzAktif = f;
  if (f == 0) noTone(PIN_BUZ);
  else tone(PIN_BUZ, f);
}

unsigned long tehlikeBaslangic = 0;   // UYARI/ALARM zincirinin basladigi an

bool tehlikeli(Mod m) { return m == M_UYARI || m == M_GAZ || m == M_ALEV; }

void setMod(Mod m) {
  Mod onceki = mod;
  mod = m;
  modBaslangic = millis();
  sessiz = false;                // yeni durum = yeni uyari, ses geri gelir
  Serial.print(F(">> Mod: "));
  Serial.println(modAdi(m));

  // --- Olay kaydi (HAREKET kaydedilmez: EEPROM'u doldurur) ---
  if (tehlikeli(m) && !tehlikeli(onceki)) tehlikeBaslangic = millis();
  int fark = (int)(mq2f - taban);
  switch (m) {
    case M_UYARI:
      if (gazSeviye == 1) olayKaydet(O_UYARI_GAZ, fark);
      else olayKaydet(O_UYARI_SICAK, (int16_t)(sicaklik * 10));
      break;
    case M_GAZ:  olayKaydet(O_GAZ, fark); break;
    case M_ALEV: olayKaydet(O_ALEV, alev); break;
    case M_NORMAL:
    case M_HAREKET:
      if (tehlikeli(onceki))
        olayKaydet(O_NORMAL, (int16_t)((millis() - tehlikeBaslangic) / 1000));
      break;
  }
}

void lcdSatir(uint8_t satir, const char* metin) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", metin);
  lcd.setCursor(0, satir);
  lcd.print(buf);
}

bool sicakYuksek() {
  return !isnan(sicaklik) && sicaklik >= SICAK_UYARI_C;
}

// ---------- Cikis desenleri (Asama 2 ile ayni dil) ----------
void cikislariGuncelle() {
  unsigned long t = millis() - modBaslangic;
  switch (mod) {
    case M_NORMAL:
      if (faz == F_HAZIR) rgb(0, 40, 0);            // soluk yesil
      else rgb(0, 0, ((millis() / 1000) % 2) ? 30 : 0);  // isinma/kalibre: soluk mavi nabiz
      buzzer(0);
      break;
    case M_HAREKET:
      rgb(0, 0, 255);
      buzzer((!sessiz && t < 150) ? 2000 : 0);
      break;
    case M_UYARI:
      rgb(200, 80, 0);
      buzzer((!sessiz && (t % 5000) < 120) ? 1500 : 0);
      break;
    case M_GAZ: {
      bool acik = (t % 400) < 200;
      rgb(acik ? 255 : 0, 0, 0);
      buzzer((!sessiz && acik) ? 1000 : 0);
      break;
    }
    case M_ALEV: {
      bool f2 = (t % 200) < 100;
      rgb(f2 ? 255 : 0, 0, f2 ? 0 : 255);
      unsigned int f = 600 + ((t % 1000) / 50) * 50;
      buzzer(sessiz ? 0 : f);
      break;
    }
  }
}

// ---------- Sensor okuma ----------
void sensorleriOku(unsigned long now) {
  if (now - sonOrnek >= ORNEK_MS) {
    sonOrnek = now;
    int ham = analogRead(PIN_MQ2);
    mq2f = (mq2f == 0) ? ham : mq2f * 0.7 + ham * 0.3;   // gurultu filtresi
    alev = analogRead(PIN_FLAME);
  }

  pir = digitalRead(PIN_PIR);
  if (pir && !sonPir) { hareketT = now; hareketAktif = true; }
  sonPir = pir;
  if (hareketAktif && now - hareketT >= HAREKET_MS) hareketAktif = false;

  if (now - sonDht >= DHT_INTERVAL) {
    sonDht = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) { sicaklik = t; nem = h; }
  }
}

// ---------- Isinma -> kalibrasyon -> hazir ----------
void fazGuncelle(unsigned long now) {
  if (faz == F_ISINMA && now >= MQ2_WARMUP) {
    faz = F_KALIBRE;
    kalibreBaslangic = now;
    kalibreToplam = 0;
    kalibreSayac = 0;
    Serial.println(F(">> Isinma bitti, 60 sn taban olcumu basladi. Sensorun yaninda gaz/nefes olmasin."));
  }
  if (faz == F_KALIBRE) {
    static unsigned long sonKal = 0;
    if (now - sonKal >= 250) {
      sonKal = now;
      kalibreToplam += (long)mq2f;
      kalibreSayac++;
    }
    if (now - kalibreBaslangic >= KALIBRE_MS && kalibreSayac > 0) {
      taban = (float)kalibreToplam / kalibreSayac;
      faz = F_HAZIR;
      Serial.print(F(">> Kalibrasyon tamam. Taban = "));
      Serial.println(taban, 1);
      olayKaydet(O_KALIBRE, (int16_t)taban);
      esikBilgisi();
    }
  }
}

// ---------- Karar mantigi ----------
void gazDegerlendir(unsigned long now) {
  if (faz != F_HAZIR) { gazSeviye = 0; return; }
  int fark = (int)(mq2f - taban);

  // Yukari gecis: esik GAZ_ONAY_MS boyunca kesintisiz asilmali
  if (fark > GAZ_ALARM_ON) { if (!gazAlarmT) gazAlarmT = now; } else gazAlarmT = 0;
  if (fark > GAZ_UYARI_ON) { if (!gazUyariT) gazUyariT = now; } else gazUyariT = 0;

  if (gazAlarmT && now - gazAlarmT >= GAZ_ONAY_MS) gazSeviye = 2;
  else if (gazSeviye < 1 && gazUyariT && now - gazUyariT >= GAZ_ONAY_MS) gazSeviye = 1;

  // Asagi gecis: histerezis (daha dusuk esikle cikilir)
  if (gazSeviye == 2 && fark < GAZ_ALARM_OFF) gazSeviye = 1;
  if (gazSeviye == 1 && fark < GAZ_UYARI_OFF) gazSeviye = 0;

  // Taban yavas takip: sadece temiz havada (oda sicakligi/nem kaymasi icin)
  if (gazSeviye == 0 && fark < 40 && now - sonTabanTakip >= TABAN_TAKIP_MS) {
    sonTabanTakip = now;
    taban += (mq2f - taban) * 0.01;
  }
}

void alevDegerlendir(unsigned long now) {
  bool goruyor = alev < FLAME_ESIK;
  if (goruyor) {
    if (!alevGorulduT) alevGorulduT = now;
    alevSonGorulduT = now;
    if (now - alevGorulduT >= ALEV_ONAY_MS) alevVar = true;
  } else {
    alevGorulduT = 0;
    if (alevVar && now - alevSonGorulduT >= ALEV_BIRAK_MS) alevVar = false;
  }
}

void modSec(unsigned long now) {
  Mod hedef = M_NORMAL;
  if (hareketAktif)                     hedef = M_HAREKET;
  if (gazSeviye == 1 || sicakYuksek())  hedef = M_UYARI;
  if (gazSeviye == 2)                   hedef = M_GAZ;
  if (alevVar)                          hedef = M_ALEV;

  if (hedef == mod) return;

  // Alarmdan daha dusuk bir duruma inerken en az MIN_ALARM_MS bekle
  bool alarmdayiz = (mod == M_GAZ || mod == M_ALEV);
  if (hedef < mod && alarmdayiz && now - modBaslangic < MIN_ALARM_MS) return;

  setMod(hedef);
}

// ---------- LCD ----------
void lcdGuncelle(unsigned long now) {
  char s1[17], s2[17];

  if (sayfa == 0) {
    int fark = (faz == F_HAZIR) ? (int)(mq2f - taban) : 0;
    snprintf(s1, sizeof(s1), "G:%4d%+4d A:%s", (int)mq2f, fark, alev < FLAME_ESIK ? "VAR" : "-");
  } else if (sayfa == 2) {
    unsigned long sn = now / 1000UL;
    snprintf(s1, sizeof(s1), "#%u +%02lu:%02lu:%02lu", acilisNo,
             sn / 3600UL, (sn / 60UL) % 60UL, sn % 60UL);
  } else {
    char t[6];
    if (isnan(sicaklik)) strcpy(t, "--.-");
    else dtostrf(sicaklik, 4, 1, t);
    snprintf(s1, sizeof(s1), "%sC %%%-3d PIR:%s", t, isnan(nem) ? 0 : (int)nem, pir ? "V" : "-");
  }

  if (mod == M_NORMAL && faz == F_ISINMA) {
    snprintf(s2, sizeof(s2), "Isiniyor %3lus", (MQ2_WARMUP - now) / 1000);
  } else if (mod == M_NORMAL && faz == F_KALIBRE) {
    snprintf(s2, sizeof(s2), "Kalibre %3lus", (KALIBRE_MS - (now - kalibreBaslangic)) / 1000);
  } else if (sessiz && mod != M_NORMAL) {
    snprintf(s2, sizeof(s2), "%s SUSTURULDU", kisaAd(mod));
  } else if (mod == M_UYARI) {
    snprintf(s2, sizeof(s2), "UYARI: %s", gazSeviye == 1 ? "GAZ" : "SICAKLIK");
  } else {
    snprintf(s2, sizeof(s2), "%s", modAdi(mod));
  }

  lcdSatir(0, s1);
  lcdSatir(1, s2);
}

// ---------- Serial ----------
void esikBilgisi() {
  Serial.print(F("Taban: "));        Serial.println(taban, 1);
  Serial.print(F("Gaz UYARI: >"));   Serial.print(taban + GAZ_UYARI_ON, 0);
  Serial.print(F("  (biter <"));     Serial.print(taban + GAZ_UYARI_OFF, 0); Serial.println(')');
  Serial.print(F("Gaz ALARM: >"));   Serial.print(taban + GAZ_ALARM_ON, 0);
  Serial.print(F("  (biter <"));     Serial.print(taban + GAZ_ALARM_OFF, 0); Serial.println(')');
  Serial.print(F("Onay suresi: "));  Serial.print(GAZ_ONAY_MS / 1000); Serial.println(F(" sn"));
  Serial.print(F("Alev esigi: <"));  Serial.println(FLAME_ESIK);
  Serial.print(F("Sicaklik UYARI: >=")); Serial.println(SICAK_UYARI_C, 1);
}

void yardim() {
  Serial.println(F("Komutlar: l=kayitlar  x=kayitlari sil  z=acilis/sure"));
  Serial.println(F("          s=sustur  b=esik/taban  r=yeniden kalibre  ?=yardim"));
}

// ---------- Ortak eylemler (Serial ve buton ikisi de kullanir) ----------
void sustur() {
  if (mod != M_NORMAL && !sessiz) {
    sessiz = true; buzzer(0);
    Serial.println(F(">> Susturuldu (isik devam)"));
    olayKaydet(O_SUSTUR, 0);
  }
}

void yenidenKalibre(unsigned long now) {
  if (faz == F_ISINMA) { Serial.println(F(">> Isinma bitmeden kalibre edilemez")); return; }
  faz = F_KALIBRE; kalibreBaslangic = now; kalibreToplam = 0; kalibreSayac = 0;
  gazSeviye = 0; gazUyariT = gazAlarmT = 0;
  Serial.println(F(">> Yeniden kalibrasyon: 60 sn"));
}

// ---------- Buton (yazilimsal debounce, kisa/uzun basis) ----------
const unsigned long DEBOUNCE_MS  = 30;
const unsigned long UZUN_BASIS_MS = 3000;

void butonOku(unsigned long now) {
  static bool kararli = HIGH, sonHam = HIGH;
  static unsigned long degisimT = 0, basmaT = 0;
  static bool uzunIslendi = false;

  bool ham = digitalRead(PIN_BUTON);          // basili = LOW (pull-up)
  if (ham != sonHam) { sonHam = ham; degisimT = now; }
  if (now - degisimT < DEBOUNCE_MS) return;   // kontak sekmesi bitene kadar bekle

  if (ham != kararli) {
    kararli = ham;
    if (kararli == LOW) {                     // basildi
      basmaT = now; uzunIslendi = false;
    } else if (!uzunIslendi) {                // kisa basis birakildi
      sustur();
    }
  }
  if (kararli == LOW && !uzunIslendi && now - basmaT >= UZUN_BASIS_MS) {
    uzunIslendi = true;                       // uzun basis: birakmayi bekleme
    tone(PIN_BUZ, 2500, 150);                 // onay "bip"i
    buzAktif = 0xFFFF;                        // buzzer() bir sonraki cagrida kendi sesini geri kursun
    yenidenKalibre(now);
  }
}

void komutOku(unsigned long now) {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 's': sustur(); break;
      case 'l': kayitlariListele(); break;
      case 'x':
        kayitBicimlendir();
        Serial.println(F(">> Tum kayitlar silindi"));
        break;
      case 'z':
        Serial.print(F(">> Simdi: ")); zamanYaz(acilisNo, millis() / 1000UL); Serial.println();
        break;
      case 'b':
        if (faz == F_HAZIR) esikBilgisi();
        else Serial.println(F(">> Taban henuz olculmedi"));
        break;
      case 'r': yenidenKalibre(now); break;
      case '?': yardim(); break;
      default: break;
    }
  }
}

void durumYaz() {
  Serial.print(F("Gaz:"));     Serial.print((int)mq2f);
  if (faz == F_HAZIR) {
    Serial.print(F(" (taban ")); Serial.print((int)taban);
    Serial.print(F(", fark "));  Serial.print((int)(mq2f - taban)); Serial.print(')');
  }
  Serial.print(F(" Alev:"));   Serial.print(alev);
  Serial.print(F(" PIR:"));    Serial.print(pir ? "VAR" : "-");
  Serial.print(F(" "));        Serial.print(sicaklik, 1);
  Serial.print(F("C %"));      Serial.print(nem, 0);
  Serial.print(F(" Mod:"));    Serial.println(modAdi(mod));
}

// ---------- Acilis ----------
void selfTest() {
  lcdSatir(0, "AFET ISTASYONU");
  lcdSatir(1, "Self-test...");
  rgb(255, 0, 0);   tone(PIN_BUZ, 1000); delay(300);
  rgb(0, 255, 0);   tone(PIN_BUZ, 1500); delay(300);
  rgb(0, 0, 255);   tone(PIN_BUZ, 2000); delay(300);
  rgb(0, 0, 0);     noTone(PIN_BUZ);     delay(300);
}

// ---------- Acilis sensor kontrolu ----------
// Kablo kopuk/kisa devre gibi bariz arizalari yakalar.
uint8_t sensorKontrol() {
  uint8_t hata = 0;
  lcdSatir(1, "Sensor kontrol..");

  // MQ-2: isitici soguk olsa bile 0 veya 1023'e yapisik olmamali
  long t = 0;
  for (uint8_t i = 0; i < 10; i++) { t += analogRead(PIN_MQ2); delay(10); }
  int mq = t / 10;
  if (mq <= 5 || mq >= 1020) hata |= HATA_MQ2;

  // Alev: alev yokken ~1010; surekli dusuk = arizali/kisa devre ya da gercek alev
  int al = analogRead(PIN_FLAME);
  if (al < FLAME_ESIK) hata |= HATA_ALEV;

  // DHT11: 3 deneme
  bool dhtOk = false;
  for (uint8_t i = 0; i < 3 && !dhtOk; i++) {
    delay(i == 0 ? 1200 : 2100);   // DHT11 acilistan ~1 sn sonra, sonra 2 sn arayla okunur
    float tc = dht.readTemperature();
    float h  = dht.readHumidity();
    if (!isnan(tc) && !isnan(h)) { dhtOk = true; sicaklik = tc; nem = h; }
  }
  if (!dhtOk) hata |= HATA_DHT;

  Serial.print(F(">> Sensor kontrol: MQ2=")); Serial.print(mq);
  Serial.print(F(" Alev=")); Serial.print(al);
  Serial.print(F(" DHT11=")); Serial.println(dhtOk ? "OK" : "YOK");

  if (hata == 0) {
    lcdSatir(1, "Sensorler OK");
    Serial.println(F(">> Tum sensorler OK"));
    delay(800);
  } else {
    char s[17];
    snprintf(s, sizeof(s), "HATA:%s%s%s",
             (hata & HATA_MQ2) ? " MQ2" : "",
             (hata & HATA_ALEV) ? " ALEV" : "",
             (hata & HATA_DHT) ? " DHT" : "");
    lcdSatir(1, s);
    Serial.print(F("!! ")); Serial.println(s);
    for (uint8_t i = 0; i < 3; i++) {          // 3 alcak bip + kirmizi
      rgb(255, 0, 0); tone(PIN_BUZ, 400); delay(250);
      rgb(0, 0, 0);   noTone(PIN_BUZ);    delay(250);
    }
    delay(2500);                               // okumak icin zaman
  }
  return hata;
}

void setup() {
  Serial.begin(9600);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_R, OUTPUT);
  pinMode(PIN_G, OUTPUT);
  pinMode(PIN_B, OUTPUT);
  pinMode(PIN_BUZ, OUTPUT);
  pinMode(PIN_BUTON, INPUT_PULLUP);

  lcd.init();
  lcd.backlight();
  dht.begin();

  Serial.println(F("=== Afet istasyonu - Asama 5: buton + sensor kontrol ==="));
  selfTest();
  kayitBaslat();
  olayKaydet(O_ACILIS, 0);
  uint8_t hata = sensorKontrol();
  if (hata) olayKaydet(O_HATA, hata);
  yardim();
  Serial.println(F("Buton: kisa bas = sustur, 3 sn basili tut = yeniden kalibre"));
  Serial.println(F("Alev ve PIR hemen aktif; gaz 2 dk isinma + 1 dk kalibrasyon sonra aktif."));
  setMod(M_NORMAL);
}

void loop() {
  unsigned long now = millis();

  sensorleriOku(now);
  fazGuncelle(now);
  gazDegerlendir(now);
  alevDegerlendir(now);
  komutOku(now);
  butonOku(now);
  modSec(now);
  cikislariGuncelle();

  if (now - sonSayfa >= PAGE_INTERVAL) { sonSayfa = now; sayfa = (sayfa + 1) % 3; }
  if (now - sonLcd >= LCD_INTERVAL)    { sonLcd = now; lcdGuncelle(now); }
  if (now - sonSerial >= SERIAL_INTERVAL) { sonSerial = now; durumYaz(); }
}
