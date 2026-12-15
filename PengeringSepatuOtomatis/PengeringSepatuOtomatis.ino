/*
 * Video YouTube (Short): https://www.youtube.com/shorts/kzJKxC5Y4oc
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// Pengering Sepatu Otomatis — ESP32 + DHT22 + Relay + LCD I2C + Buzzer
//
// Cara kerja:
//  - Sepatu basah dimasukkan ke kotak pengering bersama sensor DHT22.
//  - Tekan tombol untuk mulai: ESP32 menyalakan pemanas PTC + kipas 12V
//    lewat relay, lalu membaca kelembapan tiap 2 detik (DHT22 hanya bisa
//    dibaca tiap 2 detik — itu batas datasheet-nya, bukan bug).
//  - Begitu kelembapan turun di bawah ambang kering, pemanas mati sendiri,
//    buzzer berbunyi 3 kali, LCD menampilkan "SEPATU KERING!".
//  - Timer pengaman: kalau sepatu belum juga kering sampai timer habis,
//    pemanas dimatikan paksa supaya tidak menyala semalaman.
//  - Tekan tombol saat pengeringan berjalan = batalkan pengeringan.
//  - Notifikasi Telegram terkirim saat sepatu kering atau timer habis
//    (bila USE_TELEGRAM 1).
//
// Wiring:
//  - DHT22      : DATA -> GPIO4 (resistor pull-up 10k ke 3V3),
//                 VCC -> 3V3, GND -> GND
//  - Relay 1ch  : IN -> GPIO26 (aktif LOW), VCC -> VIN 5V, GND -> GND;
//                 COM -> adaptor 12V (+), NO -> pemanas PTC + kipas 12V (+);
//                 pemanas/kipas (-) -> adaptor 12V (-)
//  - LCD 16x2 I2C (0x27) : SDA -> GPIO21, SCL -> GPIO22, VCC -> VIN 5V
//  - Buzzer aktif : (+) -> GPIO25, (-) -> GND (aktif HIGH)
//  - Tombol mulai/batal : GPIO14 -> GND (INPUT_PULLUP, aktif LOW)
//
// Library yang dibutuhkan (semua tersedia di Library Manager):
//  - DHT sensor library 1.4.7 + Adafruit Unified Sensor 1.1.15,
//    LiquidCrystal_I2C 1.1.2,
//    UniversalTelegramBot 1.3.0 + ArduinoJson 6.21.5 (hanya bila
//    USE_TELEGRAM 1).
// Compile: arduino-cli compile --fqbn esp32:esp32:esp32 PengeringSepatuOtomatis

#include <Wire.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>

// ---------- KONFIGURASI ----------
#define USE_TELEGRAM 1  // 1 = kirim notifikasi Telegram, 0 = tanpa Telegram

#define PIN_DHT 4          // DHT22 DATA (pull-up 10k ke 3V3)
#define PIN_RELAY 26       // relay IN, aktif LOW
#define PIN_BUZZER 25      // buzzer aktif HIGH
#define PIN_TOMBOL 14      // tombol mulai/batal, INPUT_PULLUP, aktif LOW

#define DHT_TIPE DHT22
#define LCD_ALAMAT 0x27
#define LCD_KOLOM 16
#define LCD_BARIS 2

#define AMBANG_KERING_PERSEN 60.0f  // di bawah ini = sepatu dianggap kering
#define TIMER_DEFAULT_MENIT 60      // durasi pengeringan sekali tekan tombol
#define TIMER_MAKS_MENIT 120        // timer tidak boleh lebih dari ini
#define BACA_SENSOR_MS 2000         // DHT22 minimal 2 detik antar baca
#define DEBOUNCE_TOMBOL_MS 50       // anti bouncing tombol
#define BUNYI_SELESAI_KALI 3        // bunyi buzzer saat sepatu kering
#define BUNYI_TOMBOL_MS 80          // bunyi pendek saat tombol ditekan
#define BUNYI_SELESAI_MS 250        // durasi tiap bunyi "sepatu kering"
#define JEDA_BUNYI_MS 200           // jeda antar bunyi
#define BUNYI_TIMER_HABIS_MS 1000   // bunyi panjang saat timer habis

const char *WIFI_SSID = "NAMA_WIFI";
const char *WIFI_PASS = "PASSWORD_WIFI";
const char *BOT_TOKEN = "TOKEN_BOT_TELEGRAM";
const char *CHAT_ID = "CHAT_ID_TELEGRAM";

// ---------- OBJEK ----------
DHT dht(PIN_DHT, DHT_TIPE);
LiquidCrystal_I2C lcd(LCD_ALAMAT, LCD_KOLOM, LCD_BARIS);

// ---------- STATE ----------
bool pengeringAktif = false;     // true selama pemanas menyala
bool sepatuKering = false;       // true setelah kelembapan di bawah ambang
unsigned long pengeringMulai = 0;
unsigned long timerMenit = TIMER_DEFAULT_MENIT;
unsigned long bacaTerakhir = 0;
unsigned long tombolTerakhir = 0;
int tombolDulu = HIGH;
float kelembapan = 0.0f;
float suhu = 0.0f;
bool sensorOK = false;

#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
WiFiClientSecure telegramClient;
UniversalTelegramBot bot(BOT_TOKEN, telegramClient);
void kirimTelegram(const String &pesan) {
  if (WiFi.status() != WL_CONNECTED) return;
  bot.sendMessage(CHAT_ID, pesan, "");
}
#else
void kirimTelegram(const String &) {}
#endif

// Bunyikan buzzer beberapa kali (durasi tiap bunyi + jeda antar bunyi).
void bunyiBuzzer(int kali, int durasiMs, int jedaMs) {
  for (int i = 0; i < kali; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(durasiMs);
    digitalWrite(PIN_BUZZER, LOW);
    if (i < kali - 1) delay(jedaMs);
  }
}

// Nyalakan / matikan pemanas + kipas lewat relay (aktif LOW).
void setPemanas(bool nyala) {
  digitalWrite(PIN_RELAY, nyala ? LOW : HIGH);
}

// Sisa waktu pengeringan dalam menit (0 bila timer sudah habis).
unsigned long sisaMenit() {
  unsigned long jalanDetik = (millis() - pengeringMulai) / 1000;
  unsigned long totalDetik = timerMenit * 60;
  if (jalanDetik >= totalDetik) return 0;
  return (totalDetik - jalanDetik) / 60;
}

// Baca DHT22 (maksimal tiap BACA_SENSOR_MS). Kembalikan true bila valid.
bool bacaSensor() {
  if (millis() - bacaTerakhir < BACA_SENSOR_MS) return sensorOK;
  bacaTerakhir = millis();
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (isnan(h) || isnan(t)) {
    sensorOK = false;
    return false;
  }
  kelembapan = h;
  suhu = t;
  sensorOK = true;
  return true;
}

// Tampilkan status di LCD (2 baris 16 karakter).
void tampilkanLCD() {
  lcd.clear();
  if (!pengeringAktif) {
    if (sepatuKering) {
      lcd.setCursor(0, 0);
      lcd.print("SEPATU KERING!");
      lcd.setCursor(0, 1);
      lcd.print("Tekan utk mulai");
    } else if (sensorOK) {
      lcd.setCursor(0, 0);
      lcd.print("Lembap ");
      lcd.print(kelembapan, 0);
      lcd.print("% ");
      lcd.print(suhu, 0);
      lcd.print("C");
      lcd.setCursor(0, 1);
      lcd.print("Tekan utk kering");
    } else {
      lcd.setCursor(0, 0);
      lcd.print("Sensor DHT22...");
      lcd.setCursor(0, 1);
      lcd.print("Tekan utk mulai");
    }
    return;
  }
  lcd.setCursor(0, 0);
  lcd.print("KERINGKAN ");
  lcd.print(kelembapan, 0);
  lcd.print("%");
  lcd.setCursor(0, 1);
  lcd.print("Sisa ");
  lcd.print(sisaMenit());
  lcd.print(" mnt ");
  lcd.print(suhu, 0);
  lcd.print("C");
}

// Mulai pengeringan: relay ON, timer jalan dari nol.
void mulaiPengeringan() {
  pengeringAktif = true;
  sepatuKering = false;
  pengeringMulai = millis();
  bacaTerakhir = 0;  // paksa baca sensor segera
  setPemanas(true);
  bunyiBuzzer(1, BUNYI_TOMBOL_MS, 0);
  tampilkanLCD();
}

// Hentikan pengeringan (alasan: "kering", "timer", atau "batal").
void hentikanPengeringan(const char *alasan) {
  pengeringAktif = false;
  setPemanas(false);
  if (strcmp(alasan, "kering") == 0) {
    sepatuKering = true;
    bunyiBuzzer(BUNYI_SELESAI_KALI, BUNYI_SELESAI_MS, JEDA_BUNYI_MS);
    kirimTelegram("Sepatu sudah kering! Kelembapan " + String(kelembapan, 0) +
                  "% — pemanas mati sendiri.");
  } else if (strcmp(alasan, "timer") == 0) {
    bunyiBuzzer(1, BUNYI_TIMER_HABIS_MS, 0);
    kirimTelegram("Timer pengering sepatu habis (" + String(timerMenit) +
                  " menit). Pemanas dimatikan paksa, kelembapan masih " +
                  String(kelembapan, 0) + "%.");
  } else {
    bunyiBuzzer(1, BUNYI_TOMBOL_MS, 0);
  }
  tampilkanLCD();
}

// Cek tombol (debounce): tekan = mulai bila idle, batal bila sedang jalan.
void cekTombol() {
  int tombol = digitalRead(PIN_TOMBOL);
  if (tombol == LOW && tombolDulu == HIGH &&
      millis() - tombolTerakhir > DEBOUNCE_TOMBOL_MS) {
    tombolTerakhir = millis();
    if (pengeringAktif) {
      hentikanPengeringan("batal");
    } else {
      mulaiPengeringan();
    }
  }
  tombolDulu = tombol;
}

void setup() {
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_TOMBOL, INPUT_PULLUP);
  setPemanas(false);
  digitalWrite(PIN_BUZZER, LOW);

  dht.begin();
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Pengering Sepatu");
  lcd.setCursor(0, 1);
  lcd.print("DHT22 siap...");

#if USE_TELEGRAM
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  telegramClient.setInsecure();
#endif
}

void loop() {
  cekTombol();

  if (!pengeringAktif) {
    // Idle: tetap baca sensor supaya LCD menampilkan kelembapan terkini.
    if (bacaSensor()) tampilkanLCD();
    return;
  }

  // Pengeringan berjalan: baca sensor, cek ambang kering + timer.
  if (bacaSensor()) {
    tampilkanLCD();
    if (kelembapan < AMBANG_KERING_PERSEN) {
      hentikanPengeringan("kering");
      return;
    }
  }
  if (sisaMenit() == 0) {
    hentikanPengeringan("timer");
  }
}
