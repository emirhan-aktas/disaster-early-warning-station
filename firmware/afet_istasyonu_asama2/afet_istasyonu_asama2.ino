// =============================================================
//  AFET ERKEN UYARI ISTASYONU — Asama 2: Cikislar
//  Kart: Arduino Uno R3
//  Amac: LCD, RGB LED ve pasif buzzer'i kurmak; her alarm turunun
//        "yuzunu ve sesini" Serial komutlariyla test etmek.
//        (Sensorlere gore OTOMATIK karar Asama 3'te gelecek.)
//
//  Baglantilar:
//    MQ-2  AO  -> A0          Alev  -> A1
//    PIR   OUT -> D2          DHT11 S -> D4
//    LCD I2C   -> SDA A4, SCL A5 (VCC 5V, GND)
//    RGB LED   -> R D5, G D6, B D9, ortak bacak GND (ortak katot)
//    Pasif buzzer -> D10 (220 ohm uzerinden), diger bacak GND
//
//  Kutuphaneler: DHT sensor library (Adafruit), Adafruit Unified
//                Sensor, LiquidCrystal I2C (Frank de Brabander)
//
//  Serial Monitor (9600) komutlari:
//    n = normal   u = uyari   g = gaz alarmi   a = alev alarmi
//    h = hareket  s = sustur  ? = yardim
// =============================================================
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- Pinler ----------
const uint8_t PIN_MQ2   = A0;
const uint8_t PIN_FLAME = A1;
const uint8_t PIN_PIR   = 2;
const uint8_t PIN_DHT   = 4;
const uint8_t PIN_R     = 5;   // PWM (Timer0)
const uint8_t PIN_G     = 6;   // PWM (Timer0)
const uint8_t PIN_B     = 9;   // PWM (Timer1) — tone() Timer2 kullanir, cakisma yok
const uint8_t PIN_BUZ   = 10;

// RGB modulunun ortak bacagi + (5V) ise true yap
const bool RGB_ORTAK_ANOT = false;

// LCD adresi (keypad projesinde 0x27 calismisti)
LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(PIN_DHT, DHT11);

// ---------- Zamanlama ----------
const unsigned long MQ2_WARMUP     = 120000UL;
const unsigned long DHT_INTERVAL   = 2000;
const unsigned long LCD_INTERVAL   = 500;
const unsigned long PAGE_INTERVAL  = 3000;
const unsigned long SERIAL_INTERVAL= 2000;
const int FLAME_ESIK = 500;  // Asama 1: alev yokken ~1010, varken ~37

// ---------- Durum ----------
enum Mod { M_NORMAL, M_UYARI, M_GAZ, M_ALEV, M_HAREKET };
Mod mod = M_NORMAL;
unsigned long modBaslangic = 0;
bool sessiz = false;

float sicaklik = NAN, nem = NAN;
int mq2 = 0, alev = 1023;
bool pir = false;
unsigned long sonDht = 0, sonLcd = 0, sonSayfa = 0, sonSerial = 0;
uint8_t sayfa = 0;

// ---------- Yardimcilar ----------
const char* modAdi(Mod m) {
  switch (m) {
    case M_NORMAL:  return "NORMAL";
    case M_UYARI:   return "UYARI";
    case M_GAZ:     return "!! GAZ ALARMI !!";
    case M_ALEV:    return "!! ALEV ALARMI !";
    case M_HAREKET: return "HAREKET";
  }
  return "?";
}

const char* kisaAd(Mod m) {
  switch (m) {
    case M_NORMAL:  return "NORMAL";
    case M_UYARI:   return "UYARI";
    case M_GAZ:     return "GAZ";
    case M_ALEV:    return "ALEV";
    case M_HAREKET: return "HAREKET";
  }
  return "?";
}

void rgb(uint8_t r, uint8_t g, uint8_t b) {
  if (RGB_ORTAK_ANOT) { r = 255 - r; g = 255 - g; b = 255 - b; }
  analogWrite(PIN_R, r);
  analogWrite(PIN_G, g);
  analogWrite(PIN_B, b);
}

// tone()'u her dongude yeniden baslatmamak icin: sadece frekans degisince cagir
void buzzer(unsigned int f) {
  static unsigned int aktif = 0;
  if (f == aktif) return;
  aktif = f;
  if (f == 0) noTone(PIN_BUZ);
  else tone(PIN_BUZ, f);
}

void setMod(Mod m) {
  mod = m;
  modBaslangic = millis();
  sessiz = false;
  Serial.print(F(">> Mod: "));
  Serial.println(modAdi(m));
}

// 16 karaktere tamamlayip yaz (eski karakter kalmasin)
void lcdSatir(uint8_t satir, const char* metin) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", metin);
  lcd.setCursor(0, satir);
  lcd.print(buf);
}

// ---------- Cikis desenleri (bloklamayan) ----------
void cikislariGuncelle() {
  unsigned long t = millis() - modBaslangic;
  switch (mod) {
    case M_NORMAL:                          // sabit soluk yesil, sessiz
      rgb(0, 40, 0);
      buzzer(0);
      break;

    case M_UYARI:                           // sabit sari, 5 sn'de bir kisa bip
      rgb(200, 80, 0);
      buzzer((!sessiz && (t % 5000) < 120) ? 1500 : 0);
      break;

    case M_GAZ: {                           // kirmizi yanip soner + kesik bip
      bool acik = (t % 400) < 200;
      rgb(acik ? 255 : 0, 0, 0);
      buzzer((!sessiz && acik) ? 1000 : 0);
      break;
    }

    case M_ALEV: {                          // kirmizi/mavi cakar + yukselen siren
      bool faz = (t % 200) < 100;
      rgb(faz ? 255 : 0, 0, faz ? 0 : 255);
      unsigned int f = 600 + ((t % 1000) / 50) * 50;   // 600 -> 1550 Hz
      buzzer(sessiz ? 0 : f);
      break;
    }

    case M_HAREKET:                         // 1.5 sn mavi + tek cik, sonra normale don
      rgb(0, 0, 255);
      buzzer((!sessiz && t < 150) ? 2000 : 0);
      if (t > 1500) setMod(M_NORMAL);
      break;
  }
}

// ---------- LCD ----------
void lcdGuncelle() {
  char s1[17], s2[17];
  unsigned long now = millis();

  if (sayfa == 0) {
    snprintf(s1, sizeof(s1), "G:%4d  Alev:%s", mq2, alev < FLAME_ESIK ? "VAR" : "-");
  } else {
    char t[6];
    if (isnan(sicaklik)) strcpy(t, "--.-");
    else dtostrf(sicaklik, 4, 1, t);
    snprintf(s1, sizeof(s1), "%sC %%%-3d PIR:%s", t,
             isnan(nem) ? 0 : (int)nem, pir ? "V" : "-");
  }

  if (mod == M_NORMAL && now < MQ2_WARMUP) {
    snprintf(s2, sizeof(s2), "Isiniyor %3lus", (MQ2_WARMUP - now) / 1000);
  } else if (sessiz && mod != M_NORMAL) {
    snprintf(s2, sizeof(s2), "%s SUSTURULDU", kisaAd(mod));
  } else {
    snprintf(s2, sizeof(s2), "%s", modAdi(mod));
  }

  lcdSatir(0, s1);
  lcdSatir(1, s2);
}

// ---------- Serial komutlari ----------
void yardim() {
  Serial.println(F("Komutlar: n=normal u=uyari g=gaz a=alev h=hareket s=sustur ?=yardim"));
}

void komutOku() {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'n': setMod(M_NORMAL);  break;
      case 'u': setMod(M_UYARI);   break;
      case 'g': setMod(M_GAZ);     break;
      case 'a': setMod(M_ALEV);    break;
      case 'h': setMod(M_HAREKET); break;
      case 's': sessiz = true; buzzer(0); Serial.println(F(">> Susturuldu (isik devam)")); break;
      case '?': yardim(); break;
      default: break;   // \r \n ve digerlerini yok say
    }
  }
}

// ---------- Acilis self-test ----------
void selfTest() {
  lcdSatir(0, "AFET ISTASYONU");
  lcdSatir(1, "Self-test...");
  rgb(255, 0, 0);   tone(PIN_BUZ, 1000); delay(300);
  rgb(0, 255, 0);   tone(PIN_BUZ, 1500); delay(300);
  rgb(0, 0, 255);   tone(PIN_BUZ, 2000); delay(300);
  rgb(0, 0, 0);     noTone(PIN_BUZ);     delay(300);
}

void setup() {
  Serial.begin(9600);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_R, OUTPUT);
  pinMode(PIN_G, OUTPUT);
  pinMode(PIN_B, OUTPUT);
  pinMode(PIN_BUZ, OUTPUT);

  lcd.init();
  lcd.backlight();
  dht.begin();

  Serial.println(F("=== Afet istasyonu - Asama 2: cikislar ==="));
  selfTest();
  yardim();
  setMod(M_NORMAL);
}

void loop() {
  unsigned long now = millis();

  // Sensorler (sadece gosterim icin — karar Asama 3'te)
  mq2  = analogRead(PIN_MQ2);
  alev = analogRead(PIN_FLAME);
  pir  = digitalRead(PIN_PIR);

  if (now - sonDht >= DHT_INTERVAL) {
    sonDht = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) { sicaklik = t; nem = h; }
  }

  komutOku();
  cikislariGuncelle();

  if (now - sonSayfa >= PAGE_INTERVAL) { sonSayfa = now; sayfa ^= 1; }
  if (now - sonLcd >= LCD_INTERVAL)    { sonLcd = now; lcdGuncelle(); }

  if (now - sonSerial >= SERIAL_INTERVAL) {
    sonSerial = now;
    Serial.print(F("Gaz:"));    Serial.print(mq2);
    Serial.print(F(" Alev:"));  Serial.print(alev);
    Serial.print(F(" PIR:"));   Serial.print(pir ? "VAR" : "-");
    Serial.print(F(" "));       Serial.print(sicaklik, 1);
    Serial.print(F("C %"));     Serial.print(nem, 0);
    Serial.print(F(" Mod:"));   Serial.println(modAdi(mod));
  }
}
