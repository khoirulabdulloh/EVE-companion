# EVE — Project Plan

Last updated: 2026-10-22 · Status: planning

## Goal

Build a prototype of a desktop companion robot that converses in English, recognizes and remembers people, expresses emotion through animated eyes, and reacts to touch, motion, and faces.

Non-goals (for now): wheels/mobility, smart-home integration, fully offline conversation, mobile app, multi-language.

## Decision log

| # | Decision | Rationale | Revisit if |
|---|---|---|---|
| D1 | Two ESP32 boards (Main + Vision) instead of Raspberry Pi + ESP32 | Lower cost/power, instant boot, product-like | Face recognition accuracy is unacceptable → add Pi for vision only |
| D2 | OpenAI Realtime API as first LLM provider | Lowest latency (speech-to-speech) | Cost, quality, or latency issues; keep provider swappable |
| D3 | Python backend bridges robot ↔ OpenAI | API key stays off the device; owns persona and memory | Amended by D15 (direct mode without the backend) |
| D4 | Language: English only | Scope control | Demand for other languages |
| D5 | Wake word on-device (ESP-SR) | Avoids streaming audio continuously | Wake-word quality is poor |
| D6 | PlatformIO + Arduino framework | Fastest path to a working prototype | Hit a hard limit needing ESP-IDF |
| D7 | 2S Li-ion (2×18650) + 2S BMS + IP2326 charger + 2× buck 5 V + INA219 | Efficient, quiet rails, room to grow. MAX17048/BQ24074 are 1S-only | Prefer 1S2P for simpler charging |
| D8 | Servo: SG90/MG90S metal gear via PCA9685 (2 channels used) | Light head, smooth, jitter-free, expandable | Head too heavy → stronger servo |
| D9 | Display: Waveshare ST7789 SPI | Fast enough for eye animation | Resolution/size needs change |
| D10 | MPU6050 on body frame for shake/pick-up/fall | Cheap, I2C | Clone chip incompatibility → adjust driver |
| D11 | Charge only while robot is switched off (prototype) | Charger has no power-path | Add power-path circuit later |
| D12 | Expression faces are user-supplied 320x240 RGB565 images (max 10 expressions x 5 frames, ~7.7 MB), stored raw in a custom flash partition on the Main board (16 MB flash). Code-drawn eyes remain for look-at/blink | No SD card needed; mmap reads avoid a filesystem | Classic ESP32 (4 MB) cannot hold them raw: use compression, a 16 MB module, or SD |
| D13 | Vision firmware on ESP-IDF (Main stays Arduino); recognition on-device with esp-dl; optional preview (WiFi MJPEG + USB webcam) off by default | esp-dl face models and the UVC webcam component exist only for ESP-IDF; Arduino-ESP32 3.x dropped face recognition. Approved by the user 2026-10-19 | Accuracy too low, or ESP-IDF slows development too much |
| D14 | Main board is the Waveshare ESP32-C5-WIFI6-KIT (N16R8: single-core RISC-V 240 MHz, 16 MB flash, 8 MB PSRAM, dual-band WiFi 6). Replaces the ESP32-S3 DevKitC-1. Vision stays ESP32-S3. User decision 2026-10-21 | The user's chosen board | Single core cannot keep audio, WiFi and 30 fps eyes smooth, or the lack of spare GPIOs blocks a feature |
| D15 | Direct mode on the Main board (firmware 0.9.0): with no backend connected and an OpenAI key saved on the robot (`#openai`, dashboard over USB), a conversation goes straight to the OpenAI Realtime API over TLS (certificate checked). Persona and robot tools are in the firmware; no per-person memory or health knowledge file in this mode. Amends D3: the backend stays the first choice, the key may also live in the robot's NVS. User decision 2026-12-10 | EVE should talk without the backend PC running | The key leaks (use a robot-only key with a hard spend limit), or the single-core C5 cannot keep TLS audio smooth |

## Phase 1 — Eyes + voice conversation

Hardware: ESP32-C5 Main (Waveshare ESP32-C5-WIFI6-KIT), display, INMP441, MAX98357A, speaker (USB powered, breadboard). ~AED 160.

Tasks
- [x] Repo scaffold: `firmware/main`, `backend`, `hardware/pinout.md`, `.env.example` (firmware builds for both boards; nothing run on hardware yet)
- [x] Pinout for Main board agreed and documented (`hardware/pinout.md`, two variants; not yet tested on hardware)
- [x] ESP32-C5 Main pin map approved 2026-10-21 (`hardware/pinout.md`; not tested on hardware)
- [ ] Port `firmware/main` to the ESP32-C5: env `eve_c5` builds and boots on the board (flashed 2026-10-22 via COM11): audio I2S init ok, 8 expressions found, eye frame about 30 ms, full expression frame about 63 ms. Display output not yet confirmed by eye; PSRAM not in the heap (boot log: "MSPI Timing: Failed to allocate dummy cacheline for PSRAM")
- [ ] Display driver + eye renderer (neutral, blink, look-at) — code written and builds for both boards (`firmware/main/src/eyes.*`, ST7789V 240x320 landscape); not run on hardware, fps not measured. 2026-10-26: the display module itself works on an Arduino Uno (`firmware/uno_lcd_test`, user confirmed colors and text), so the dark screen on the C5 is wiring, pins or SPI setup on the C5 side
- [ ] Emotion set: happy, talking, curious, sad, excited, sleepy (+ dizzy later)
- [x] I2S microphone capture and I2S speaker playback working independently — code written and builds for all three boards (`firmware/main/src/audio.*`, 24 kHz mono since 2026-10-23, full duplex on the C5); serial test keys `t` tone, `l` mic level, `r` record 3 s and play back. Speaker playback confirmed on the C5 2026-10-23 (MAX98357A test tones heard, user confirmed); mic record-and-play-back audible on the C5 2026-10-23 (user confirmed); mic gain about +27 dB (+30 dB hissed), bench playback uses a simple noise gate; record-and-play-back sounds OK (user confirmed 2026-10-23)
- [ ] Wake word on-device (ESP-SR)
- [ ] WebSocket audio streaming Main ↔ backend — code written 2026-10-25 (`firmware/main/src/backend.*`, protocol in `backend/README.md`): 24 kHz PCM both ways, conversation started/ended by touch pad 1 or serial key `c` (no wake word yet), half duplex (mic muted while EVE talks). Builds for eve_c5 and eve_s3. On the C5 2026-10-25: WiFi 5 GHz up, backend link connects, echo round-trips work (serial `c`); playback not yet confirmed by ear
- [ ] Backend: OpenAI Realtime bridge, persona prompt, config-driven model name — code written 2026-10-25 (`backend/eve_backend`: provider interface with OpenAI Realtime and an `echo` bench provider, persona in `persona.txt`, model from `EVE_REALTIME_MODEL`). Echo path tested on the PC with a fake robot client and with the C5 over WiFi 2026-10-25; OpenAI path (gpt-realtime-mini) works with the C5 2026-10-25: typed serial messages get spoken replies, and the reply text is printed as "EVE: ..."; spoken conversation used by the user 2026-10-26 to control the LED rings
- [ ] Emotion control: model → backend → Main (function call or structured event) drives the eyes — OpenAI function calling done 2026-10-25: tools `set_expression` (the robot reports its expression names on connect), `move_head`, `read_sensors` (protocol and tools in `backend/README.md`). Tested on the C5 from serial text: the model read the ToF distance, turned the head left and back, and chose `happy` for good news. Expressions not visible yet (display still dark); head direction signs not checked on the real head; OLED build (Main 0.8.4, 2026-11-04): curious face while listening, talking face with the mouth following the reply loudness while speaking, `set_expression` takes `seconds` (`neutral` or a new conversation ends a hold), `sleep` tool (0.8.5: sleeping face until touch pad 1 wakes her), idle demo only on serial key `x`; built, not yet checked on the board
- [ ] Mouth/"talking" animation synced to playback
- [ ] Idle behaviors: blink, look around, fall asleep after inactivity — Main 0.8.6/0.8.7 (2026-11-04; 0.8.7 fixes falling asleep again right after waking): idle sleep after `#sleep` timeout_min (default 5, 0 = never, dashboard Control page), sleep has no time limit, wake by touch pad 1, dashboard chat or sustained mic loudness (no wake word); built, not yet checked on the board

Acceptance (targets, to be measured)
- Eyes render smoothly (target ≥ 30 fps) without tearing.
- Wake word → first audio response in about 2 s or less on a normal connection.
- A 5-minute conversation runs without crash or audio glitches.
- Echo from the speaker does not trigger false self-conversation (tune mic/speaker placement, gain, or half-duplex gating).
- API key is not present anywhere in firmware or the repo.

## Phase 2 — Movement and touch

Hardware: PCA9685, 2× SG90/MG90S metal, 3× TTP223, VL53L0X, MPU6050, WS2812B rings, level shifter, caps.

Tasks
- [x] I2C bus bring-up with all addresses verified (INA219 at 0x41) — 2026-10-22 on the C5 with `eve_c5_sensors` (serial key `i` rescans): 0x29 VL53L0X, 0x40 PCA9685 (+ all-call 0x70), 0x41 INA219 (A0 soldered), 0x68 MPU6050 (WHO_AM_I 0x74: clone or MPU-6500 family; readings plausible). INA219 not yet in the battery path
- [ ] Servo control via PCA9685: yaw/pitch with smoothing, limits, OE kill pin — `firmware/main/src/servos.*`: 50 Hz, CH0 yaw, CH1 pitch, +-60 deg clamp, OE kill pin; both servos moved correctly on the C5 bench 2026-10-22 (user confirmed). Smoothing not done yet
- [ ] Head gestures tied to emotions (nod, tilt, look around) — the model can already turn the head with `move_head` (Phase 1 tools, 2026-10-25); gestures and smoothing not done
- [ ] Touch events (pet, tap) → reactions — pads 1 (GPIO 24) and 2 (GPIO 23) report press/release on the C5 bench 2026-10-22; pad 3 needs a new pin (GPIO15 is PSRAM CS); reactions not done
- [ ] ToF proximity → "someone is near" behavior
- [ ] IMU: shake, pick-up, fall detection (thresholds tuned, gated during servo/speaker activity)
- [ ] LED rings: state indication (listening, thinking, speaking) — ring test (serial `w`: red, green, blue, white, chase over 24 pixels on GPIO 27) lit correctly on the C5 2026-10-26 (user confirmed). The model can turn the rings on/off, set a color and dim them with the `set_lights` tool (2026-10-26: works by text and by voice on the C5, user confirmed: color, dimming, off); state indication not done
- [ ] Servo rail brownout test (separate supply, 1000 µF)

Acceptance
- No ESP32 resets when servos move on their own supply.
- Shake triggers reaction reliably; EVE's own movement does not.
- Touch and ToF events produce consistent reactions.

## Phase 3 — Vision and memory

Hardware: Freenove ESP32-S3-WROOM CAM (N16R8).

Tasks
- [ ] Vision firmware: camera capture, face detection (ESP-WHO/ESP-DL) — code written in `firmware/vision` (esp-dl, local dashboard, WiFi/USB preview); runs on the user's board (COM15, OV3660, about 11 fps). 2026-10-26: image turned 180 degrees in the sensor (`CAM_ROTATE_180`, camera mounted upside down), after which detection works; dashboard reachable over WiFi (login admin/admin)
- [ ] UART protocol Vision → Main (event schema, heartbeat) — schema in `firmware/vision/README.md`, Vision side written; Main side (`vision_link`) logs events and forwards serial `{...}` commands. Verified on hardware 2026-10-26: heartbeat, ping/pong, list, forget, enroll ack, face/lost events reach Main; Main does not yet act on them
- [ ] Face enrollment flow (name via voice, stored in flash) — dashboard and UART `enroll` command written; voice flow not yet
- [ ] Face recognition with confidence threshold and "unknown person" handling — written (threshold 0.55, untuned). 2026-10-26 with the image upright: the user re-enrolled from the dashboard and is recognized at 0.79-0.91 similarity, events reach Main; false-accept/false-reject not yet measured. Main greets a known face by name through the model (once per person per 10 min, serial `e`); worked on the C5 2026-10-26 ("Hello, Khoirul!"). Head following the face is written (serial `g`, off by default) but direction signs are not checked on the real head. Conversations now end by themselves after 60 s without a reply from EVE
- [ ] Head follows face (x/y → servo targets)
- [ ] Backend memory: SQLite `people`, `facts`, `conversation_summaries`
- [ ] Greeting by name and recall of past topics
- [ ] Consent flow and "forget me" command that wipes face ID and memory

Acceptance
- Enrolled people recognized in normal indoor lighting; evaluate false-accept/false-reject rate with real tests and record results in `docs/`.
- Unknown people are not greeted by a wrong name.
- "Forget me" removes the person's data on both Vision and backend.

## Phase 4 — Power and enclosure

Hardware: 18650 ×2 + holder, BMS 2S, IP2326, 2× buck, INA219, switch/fuse, enclosure print.

Tasks
- [ ] Verify IP2326 output = 8.40 V (2S jumper open) with multimeter before connecting cells
- [ ] Check BMS rating, balancing support, and wiring order (B−, BM, B+)
- [ ] Match and equalize cells before series connection
- [ ] Power chain bring-up on bench: fuse, switch, INA219 high-side, two buck rails
- [ ] Firmware battery monitor from INA219 (voltage, current, SoC estimate); low-battery behavior; safe shutdown at 6.4 V
- [ ] Optional ADC voltage-divider backup reading
- [ ] Enclosure design: head/body shells, neck bearing, speaker chamber, vent, IMU mount, battery bay
- [ ] Thermal and runtime test (target ≥ 4 h typical use)

Acceptance
- No overheating in the enclosure during a 1-hour session.
- Safe shutdown triggers before BMS cut-off.
- Charging completes without intervention while powered off.

## Risks

| Risk | Mitigation |
|---|---|
| Voice latency feels slow | Streaming, filler expressions, on-device wake word |
| Speaker echo into mic | Mic placement, gain, half-duplex gating, AEC if available |
| Face recognition accuracy on ESP32-S3 | Limit enrolled people, require good lighting, fall back to Pi for vision |
| ESP32-C5 Main is single-core with no spare GPIO | Measure CPU load early (audio + WiFi + eyes); partial display updates; an I2C GPIO expander if a pin is needed |
| Brownouts from servos | Separate buck rail, bulk caps, OE kill pin |
| Cheap BMS lacks balancing | Matched cells, periodic cell-voltage checks, upgrade BMS |
| Li-ion safety | BMS, fuse, supervised first charges, ventilation, protected mounting |
| API cost and privacy | Session limits, idle timeouts, local storage of identity data, consent flow |
| Clone MPU6050 (WHO_AM_I mismatch) | Driver tweak or swap sensor |

## Open questions

- Exact Waveshare display model/size and its pinout
- Whether to use one or two microphones
- Cell choice (protected 18650 vs LiPo 2S) and exact BMS model
- Persona and system prompt for EVE
- Where the backend runs (PC on the same network for the prototype, or cloud later)
- License

## Milestones

| Milestone | Definition |
|---|---|
| M1 | EVE talks and emotes on the desk (end of Phase 1) |
| M2 | EVE moves and reacts to touch/shake (end of Phase 2) |
| M3 | EVE recognizes and remembers people (end of Phase 3) |
| M4 | Portable battery-powered prototype in enclosure (end of Phase 4) |
