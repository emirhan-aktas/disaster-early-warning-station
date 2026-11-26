// =============================================================
//  AFET ERKEN UYARI ISTASYONU — Asama 1: Sensor testi
//  Kart: Arduino Uno R3
//  Amac: Her sensorun ham degerini gormek, normal/tehlike
//        araliklarini olcmek (Asama 3'teki esikler buradan cikacak)
//
//  Baglantilar:
//    MQ-2  AO  -> A0      (VCC 5V, GND)
//    Alev  AO  -> A1      (VCC 5V, GND)
//    PIR   OUT -> D2      (VCC 5V, GND)
//    DHT11 S   -> D4      (+ 5V, - GND)
//
//  Kutuphane: "DHT sensor library" (Adafruit) +
//             "Adafruit Unified Sensor"  (Library Manager'dan)
//  Serial Monitor: 9600 baud
// =============================================================
#include <DHT.h>

const uint8_t PIN_MQ2   = A0;
const uint8_t PIN_FLAME = A1;
const uint8_t PIN_PIR   = 2;
const uint8_t PIN_DHT   = 4;

DHT dht(PIN_DHT, DHT11);

const unsigned long PRINT_INTERVAL = 1000;     // 1 sn'de bir tablo satiri
const unsigned long DHT_INTERVAL   = 2000;     // DHT11 daha hizli okunamaz
const unsigned long MQ2_WARMUP     = 120000UL; // MQ-2 isinma suresi: 2 dk

unsigned long lastPrint = 0, lastDht = 0;
float tempC = NAN, hum = NAN;

int mq2Min = 1023, mq2Max = 0;
int flameMin = 1023, flameMax = 0;

bool lastPir = LOW;
unsigned int pirCount = 0;

// 8 okumanin ortalamasi: ADC gurultusunu bastirir
int readAvg(uint8_t pin) {
  long sum = 0;
  for (uint8_t i = 0; i < 8; i++) sum += analogRead(pin);
  return sum / 8;
}

void setup() {
  Serial.begin(9600);
  pinMode(PIN_PIR, INPUT);
  dht.begin();

  Serial.println(F("=== Afet istasyonu - Asama 1: sensor testi ==="));
  Serial.println(F("MQ-2 2 dk isinacak, PIR ilk ~60 sn kararsiz olabilir."));
  Serial.println(F("sn\tMQ2\tMQ2min\tMQ2max\tALEV\tALVmin\tALVmax\tPIR\tPIRsay\tC\t%Nem\tdurum"));
}

void loop() {
  unsigned long now = millis();

  // --- PIR: her dongude oku, sadece yukselen kenarda say ---
  bool pir = digitalRead(PIN_PIR);
  if (pir && !lastPir) {
    pirCount++;
    Serial.println(F(">> PIR: hareket algilandi"));
  }
  lastPir = pir;

  // --- DHT11: 2 sn'de bir ---
  if (now - lastDht >= DHT_INTERVAL) {
    lastDht = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (isnan(t) || isnan(h)) {
      Serial.println(F("!! DHT11 okunamadi - S pini D4'te mi, + ve - dogru mu?"));
    } else {
      tempC = t;
      hum = h;
    }
  }

  // --- Tablo satiri: 1 sn'de bir ---
  if (now - lastPrint >= PRINT_INTERVAL) {
    lastPrint = now;

    int mq2   = readAvg(PIN_MQ2);
    int flame = readAvg(PIN_FLAME);
    bool warm = (now >= MQ2_WARMUP);

    if (warm) {                       // isinmadan once min/max yaniltir
      if (mq2 < mq2Min) mq2Min = mq2;
      if (mq2 > mq2Max) mq2Max = mq2;
    }
    if (flame < flameMin) flameMin = flame;
    if (flame > flameMax) flameMax = flame;

    Serial.print(now / 1000);  Serial.print('\t');
    Serial.print(mq2);         Serial.print('\t');
    Serial.print(warm ? mq2Min : 0); Serial.print('\t');
    Serial.print(mq2Max);      Serial.print('\t');
    Serial.print(flame);       Serial.print('\t');
    Serial.print(flameMin);    Serial.print('\t');
    Serial.print(flameMax);    Serial.print('\t');
    Serial.print(pir ? "VAR" : "-"); Serial.print('\t');
    Serial.print(pirCount);    Serial.print('\t');
    Serial.print(tempC, 1);    Serial.print('\t');
    Serial.print(hum, 0);      Serial.print('\t');
    if (warm) {
      Serial.println(F("HAZIR"));
    } else {
      Serial.print(F("ISINIYOR "));
      Serial.print((MQ2_WARMUP - now) / 1000);
      Serial.println('s');
    }
  }
}
