# EVE — Teman Robot yang Ramah

> *Robot kecil dengan kepribadian besar.*

🇬🇧 English: [README.md](README.md)

EVE adalah robot pendamping sosial berukuran meja yang dirancang untuk mendengarkan, memahami, dan menceriakan hari Anda. EVE bisa mengobrol, mengenali wajah yang dikenal, mengingat interaksi sebelumnya, menunjukkan emosi lewat mata animasi, dan merespons sentuhan serta gerakan.

**Status:** Perencanaan / pra-prototype (Fase 1 belum dimulai). Lihat [PLAN.md](PLAN.md).

> Catatan: dokumen proyek lainnya (PLAN, PARTLIST, CLAUDE) ditulis dalam bahasa Inggris.

---

## Fitur

| Fitur | Keterangan |
|---|---|
| Interaksi suara | Wake word + percakapan natural lewat OpenAI Realtime API |
| Pengenalan wajah | Deteksi dan pengenalan di perangkat (ESP32-S3 + ESP-WHO/ESP-DL) |
| Mengingat orang | Memori per orang (nama, preferensi, ringkasan percakapan) disimpan di backend |
| Respons emosional | Mata animasi: senang, bicara, penasaran, sedih, semangat, mengantuk, pusing |
| Gerakan kepala | Servo yaw + pitch, mengikuti wajah |
| Sensor sentuh | Pad sentuh kapasitif (usap EVE) |
| Deteksi guncangan / diangkat / jatuh | IMU MPU6050 |
| Perilaku idle | Berkedip, melihat sekeliling, tertidur |
| Portabel | Baterai Li-ion 2S, pengisian USB-C |

## Arsitektur

```
┌───────────────────────┐   UART (event)    ┌───────────────────────────────┐
│ ESP32-S3 "Vision"     │ ────────────────▶ │ ESP32-C5 "Main"               │
│ Freenove S3-CAM       │  {id, x, y}       │ Display · Audio · Servo       │
│ Deteksi/kenali wajah  │                   │ Sensor · LED · State machine  │
└───────────────────────┘                   └──────────────┬────────────────┘
                                                           │ WiFi / WebSocket
                                                           │ (audio PCM + event)
                                                ┌──────────▼──────────┐
                                                │ Backend (Python)    │
                                                │ Jembatan Realtime   │
                                                │ Memori (SQLite)     │
                                                └──────────┬──────────┘
                                                           │ WebSocket
                                                ┌──────────▼──────────┐
                                                │ OpenAI Realtime API │
                                                └─────────────────────┘
```

Keputusan desain utama:

- **Dua board ESP32, tanpa Raspberry Pi.** Biaya dan daya lebih rendah (rata-rata ±2–3 W), boot instan.
- **Otak di cloud lewat jembatan backend.** API key OpenAI tidak pernah ada di robot. Backend juga mengelola persona dan memori.
- **Tidak ada video yang keluar dari robot.** Board Vision hanya mengirim event identitas dan posisi yang ringkas. Preview kamera opsional untuk setup dan pendaftaran wajah mati secara default.
- **Mode offline terbatas** (ekspresi, sentuhan, reaksi sederhana). Percakapan offline penuh di luar cakupan.

## Ringkasan hardware

- Main controller: Waveshare ESP32-C5-WIFI6-KIT (N16R8)
- Vision: Freenove ESP32-S3 CAM (N16R8)
- Display SPI Waveshare ST7789 (mata)
- Mikrofon I2S INMP441, amplifier I2S MAX98357A, speaker 3 W
- PCA9685 + 2× servo metal gear SG90/MG90S (yaw/pitch kepala)
- 3× TTP223 (sentuh), VL53L0X (ToF), MPU6050 (IMU), cincin LED WS2812B
- 18650 2S (atau LiPo 2S) + BMS 2S + charger USB-C IP2326 + 2× buck 5 V + INA219

Daftar lengkap beserta jumlah dan estimasi biaya: [PARTLIST.md](PARTLIST.md).

## Struktur repositori (rencana)

```
EVE Companion Robot/
├── README.md / README.id.md
├── CLAUDE.md          # Konteks untuk Claude Code
├── PLAN.md            # Roadmap dan keputusan
├── PARTLIST.md        # Daftar komponen
├── firmware/
│   ├── main/          # Proyek PlatformIO (framework Arduino)
│   └── vision/        # Proyek PlatformIO (ESP-IDF)
├── backend/           # Jembatan realtime Python + memori
├── hardware/          # Wiring, pinout, file enclosure
└── docs/
```

## Dashboard

Dashboard web untuk memantau EVE, mengubah setting, dan mem-flash firmware: [dashboard/README.md](dashboard/README.md). Klik dua kali `START_DASHBOARD.bat`, buka di Chrome atau Edge, lalu sambungkan board Main lewat USB. Dashboard menampilkan status dan sensor, menjalankan tes hardware untuk setiap komponen (`#test`, dengan OK/FAIL dan nilai yang terukur), menggerakkan kepala, menambah jaringan WiFi (scan, isi password, konek; EVE mengingat sampai 5 jaringan dan meneruskannya ke board Vision), dan mem-flash kedua board dari browser. Dashboard juga menampilkan versi dashboard dan firmware. Backend ditemukan otomatis di jaringan (mDNS), jadi alamat IP tidak perlu diketik.

Topik utama percakapan EVE adalah kesehatan, berdasarkan panduan WHO; obrolan ringan sehari-hari tetap boleh, dan topik lain ditolak dengan sopan (`backend/eve_backend/persona.txt`). Nama robot bisa diganti (bawaan EVE) lewat suara, perintah serial `#name <nama baru>`, atau dashboard. Dengan persetujuan pengguna, EVE mengingat profil singkat (nama, umur, catatan kesehatan, suasana hati) untuk menyapa dan menyesuaikan obrolan; profil hanya disimpan di PC backend (`backend/data/`, tidak masuk git) dan dihapus bila diminta (lewat suara, `#profile clear`, atau dashboard).

## Memulai

Belum tersedia. Fase 1 akan menghasilkan:

1. Mata animasi di display.
2. Wake word + pipeline mikrofon/speaker di board Main.
3. Backend yang menjembatani ke OpenAI Realtime.

Petunjuk instalasi akan ditambahkan di sini setelah Fase 1 selesai.

## Roadmap

| Fase | Tujuan |
|---|---|
| 1 | Mata + percakapan suara (board Main, daya USB) |
| 2 | Servo, sentuh, ToF, IMU, cincin LED |
| 3 | Board Vision: deteksi wajah, pengenalan, memori |
| 4 | Sistem daya baterai dan enclosure final |

Detail: [PLAN.md](PLAN.md).

## Keselamatan

- Sel Li-ion/LiPo bisa terbakar jika rusak, korslet, atau overcharge. Selalu gunakan BMS 2S, pasang fuse di keluaran baterai, dan awasi charge pertama.
- Pastikan charger IP2326 menghasilkan **8.4 V** (jumper 2S) dengan multimeter **sebelum** menyambung baterai.
- Jangan pernah meng-commit API key. Gunakan file `.env` lokal (diabaikan git).
- Data wajah dan percakapan adalah data pribadi. Simpan lokal bila memungkinkan, minta persetujuan, dan sediakan cara menghapus memori.

## Lisensi

Belum ditentukan.
