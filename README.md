# EVE — Your Friendly Companion

> *A small robot with a big personality.*

🇮🇩 Bahasa Indonesia: [README.id.md](README.id.md)

EVE is a desktop social companion robot designed to listen, understand, and brighten your day. It talks with you, recognizes familiar faces, remembers past interactions, shows emotions through animated eyes, and reacts to touch and motion.

**Status:** Planning / pre-prototype (Phase 1 not started). See [PLAN.md](PLAN.md).

---

## Features

| Feature | Description |
|---|---|
| Voice interaction | Wake word + natural conversation via OpenAI Realtime API |
| Face recognition | On-device detection and recognition (ESP32-S3 + ESP-WHO/ESP-DL) |
| Remembers people | Per-person memory (name, preferences, conversation summaries) stored in the backend |
| Emotional responses | Animated eyes: happy, talking, curious, sad, excited, sleepy, dizzy |
| Head movement | Yaw + pitch servos, follows faces |
| Touch sensing | Capacitive touch pads (pet EVE) |
| Shake / pick-up / fall detection | MPU6050 IMU |
| Idle behaviors | Blinking, looking around, falling asleep |
| Portable | 2S Li-ion battery, USB-C charging |

## Architecture

```
┌───────────────────────┐   UART (events)   ┌───────────────────────────────┐
│ ESP32-S3 "Vision"     │ ────────────────▶ │ ESP32-C5 "Main"               │
│ Freenove S3-CAM       │  {id, x, y}       │ Display · Audio · Servos      │
│ Face detect/recognize │                   │ Sensors · LEDs · State machine│
└───────────────────────┘                   └──────────────┬────────────────┘
                                                           │ WiFi / WebSocket
                                                           │ (PCM audio + events)
                                                ┌──────────▼──────────┐
                                                │ Backend (Python)    │
                                                │ Realtime bridge     │
                                                │ Memory (SQLite)     │
                                                └──────────┬──────────┘
                                                           │ WebSocket
                                                ┌──────────▼──────────┐
                                                │ OpenAI Realtime API │
                                                └─────────────────────┘
```

Key design choices:

- **Two ESP32 boards, no Raspberry Pi.** Lower cost, lower power (~2–3 W average), instant boot.
- **Cloud brain via a backend bridge.** The OpenAI API key never lives on the robot. The backend also owns persona and memory.
- **No video leaves the robot.** The Vision board sends only compact identity/position events. An optional camera preview for setup and face enrollment is off by default.
- **Offline mode is limited** (expressions, touch, simple reactions). Full offline conversation is out of scope.

## Hardware summary

- Main controller: Waveshare ESP32-C5-WIFI6-KIT (N16R8)
- Vision: Freenove ESP32-S3 CAM (N16R8)
- Waveshare ST7789 SPI display (eyes)
- INMP441 I2S microphone, MAX98357A I2S amplifier, 3 W speaker
- PCA9685 + 2× SG90/MG90S metal-gear servos (head yaw/pitch)
- 3× TTP223 touch, VL53L0X ToF, MPU6050 IMU, WS2812B LED rings
- 2S 18650 (or 2S LiPo) + 2S BMS + IP2326 USB-C charger + 2× 5 V buck + INA219

Full list with quantities and estimated cost: [PARTLIST.md](PARTLIST.md).

## Repository layout (planned)

```
EVE Companion Robot/
├── README.md / README.id.md
├── CLAUDE.md          # Context for Claude Code
├── PLAN.md            # Roadmap and decisions
├── PARTLIST.md        # Bill of materials
├── firmware/
│   ├── main/          # PlatformIO project (Arduino framework)
│   └── vision/        # PlatformIO project (ESP-IDF)
├── backend/           # Python realtime bridge + memory
├── hardware/          # Wiring, pinout, enclosure files
└── docs/
```

## Dashboard

A web dashboard to monitor EVE, change settings and flash firmware: [dashboard/README.md](dashboard/README.md). Double-click `START_DASHBOARD.bat`, open it in Chrome or Edge, and connect the Main board over USB. It shows status and sensors, runs a hardware test for every part (`#test`, with OK/FAIL and the measured value), moves the head, adds WiFi networks (scan, password, connect; EVE remembers up to 5 and passes them to the Vision board) and flashes both boards from the browser. It shows the dashboard and firmware versions. The backend is found automatically on the network (mDNS), so no IP address has to be typed.

EVE's main conversation topic is health, based on WHO guidance; everyday small talk is welcome and other topics are politely declined (`backend/eve_backend/persona.txt`). The robot's name can be changed (default EVE) by voice, with serial `#name <new name>` or on the dashboard. With the person's consent EVE remembers a short user profile (name, age, health notes, mood) to greet them and personalize the chat; it is stored only on the backend PC (`backend/data/`, git-ignored) and deleted on request (by voice, `#profile clear` or the dashboard).

## Getting started

Not available yet. Phase 1 will deliver:

1. Animated eyes on the display.
2. Wake word + microphone/speaker pipeline on the Main board.
3. Backend bridging to OpenAI Realtime.

Setup instructions will be added here when Phase 1 lands.

## Roadmap

| Phase | Goal |
|---|---|
| 1 | Eyes + voice conversation (Main board, USB powered) |
| 2 | Servos, touch, ToF, IMU, LED rings |
| 3 | Vision board: face detection, recognition, memory |
| 4 | Battery power system and final enclosure |

Details: [PLAN.md](PLAN.md).

## Safety

- Li-ion/LiPo cells can ignite if damaged, shorted, or overcharged. Always use a 2S BMS, fuse the battery output, and supervise first charges.
- Verify the IP2326 charger outputs **8.4 V** (2S jumper setting) with a multimeter **before** connecting a battery.
- Never commit API keys. Use a local `.env` file (git-ignored).
- Face data and conversations are personal data. Store locally where possible, obtain consent, and provide a way to delete memory.

## License

TBD.
