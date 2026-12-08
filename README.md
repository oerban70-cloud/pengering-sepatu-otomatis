# Pengering Sepatu Otomatis — ESP32 + DHT22 + Relay + LCD I2C

Sepatu basah bau apek? Kotak pengering ini tahu kapan sepatumu sudah
kering. Sensor DHT22 membaca kelembapan di dalam sepatu, ESP32 menyalakan
pemanas PTC + kipas lewat relay, dan begitu kelembapan turun di bawah
ambang kering, pemanas mati sendiri dan buzzer berbunyi. Timer pengaman
memastikan pemanas tidak pernah menyala semalaman.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/kzJKxC5Y4oc

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| DHT22 | Sensor suhu + kelembapan (di dalam sepatu) |
| Relay 1 channel (aktif LOW) | Saklar pemanas + kipas 12V |
| Pemanas PTC 12V + kipas 12V | Pengering di dalam kotak sepatu |
| LCD 16x2 I2C (0x27) | Tampil kelembapan, suhu, sisa timer |
| Buzzer aktif | Bunyi saat sepatu kering / timer habis |
| Tombol | Mulai / batalkan pengeringan (INPUT_PULLUP) |
| Adaptor 12V 2A | Catu pemanas + kipas (JANGAN dari pin 5V ESP32) |
| Resistor pull-up 10k | DATA DHT22 ke 3V3 |

## Wiring

| Dari | Ke |
|---|---|
| DHT22 DATA | ESP32 GPIO4 (pull-up 10k ke 3V3) |
| DHT22 VCC | ESP32 3V3 |
| DHT22 GND | GND |
| Relay IN | ESP32 GPIO26 (aktif LOW) |
| Relay VCC | ESP32 VIN 5V |
| Relay GND | GND |
| Relay COM | Adaptor 12V (+) |
| Relay NO | Pemanas PTC + kipas 12V (+) |
| Pemanas/kipas (-) | Adaptor 12V (-) |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | ESP32 VIN 5V |
| Buzzer (+) | ESP32 GPIO25 (aktif HIGH) |
| Buzzer (-) | GND |
| Tombol | ESP32 GPIO14 → GND |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

1. Masukkan sepatu basah ke kotak pengering bersama sensor DHT22.
2. Tekan tombol → pemanas PTC + kipas menyala, timer 60 menit jalan.
3. ESP32 membaca kelembapan tiap 2 detik (DHT22 hanya bisa dibaca tiap
   2 detik — itu batas datasheet-nya, bukan bug).
4. Kelembapan turun di bawah 60% → pemanas mati sendiri, buzzer berbunyi
   3 kali, LCD tampil "SEPATU KERING!", notifikasi Telegram terkirim
   (bila `USE_TELEGRAM` 1).
5. Kalau sepatu belum kering sampai timer habis → pemanas dimatikan
   paksa, buzzer bunyi panjang, Telegram terkirim.
6. Tekan tombol saat pengeringan berjalan = batalkan pengeringan.
7. LCD idle menampilkan kelembapan + suhu terkini.

## Konfigurasi (di awal sketch)

- `USE_TELEGRAM` (1) — kirim notifikasi Telegram. Set 0 untuk tanpa Telegram.
- `WIFI_SSID` / `WIFI_PASS` — WiFi rumahmu.
- `BOT_TOKEN` / `CHAT_ID` — token bot dan chat ID Telegram.
- `AMBANG_KERING_PERSEN` (60.0) — di bawah ini sepatu dianggap kering.
- `TIMER_DEFAULT_MENIT` (60) — durasi pengeringan sekali tekan tombol.
- `TIMER_MAKS_MENIT` (120) — batas atas timer.
- `BACA_SENSOR_MS` (2000) — jeda baca DHT22 (minimal 2 detik).

## Library yang dibutuhkan

| Library | Versi | Keterangan |
|---|---|---|
| DHT sensor library | 1.4.7 | DHT22 |
| Adafruit Unified Sensor | 1.1.15 | Dependensi DHT |
| LiquidCrystal_I2C | 1.1.2 | LCD 16x2 I2C |
| UniversalTelegramBot | 1.3.0 | Notifikasi Telegram |
| ArduinoJson | 6.21.5 | Parsing Telegram (WAJIB v6 — v7 tidak dipakai di sini) |

Semua library di atas juga tersedia sebagai ZIP di folder [`libraries/`](libraries/)
— install lewat Arduino IDE: Sketch → Include Library → Add .ZIP Library.

## Compile

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 PengeringSepatuOtomatis
```

Terverifikasi 8 Des 2026: sketch 1.080.209 byte (82% flash),
RAM 51.952 byte (15%), ESP32 core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
