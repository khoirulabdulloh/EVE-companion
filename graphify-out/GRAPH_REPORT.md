# Graph Report - NOVA Companion Robot  (2026-10-19)

## Corpus Check
- Corpus is ~4,318 words - fits in a single context window. You may not need a graph.

## Summary
- 61 nodes · 129 edges · 7 communities (6 shown, 1 thin omitted)
- Extraction: 88% EXTRACTED · 12% INFERRED · 0% AMBIGUOUS · INFERRED: 15 edges (avg confidence: 0.88)
- Token cost: 96,293 input · 0 output

## Community Hubs (Navigation)
- Movement and Touch (Phase 2)
- Vision, Memory and Privacy
- Backend and LLM Decisions
- Battery and Power System
- Project Docs and Pinout
- Eyes and Voice (Phase 1)

## God Nodes (most connected - your core abstractions)
1. `Phase 2: Movement and Touch` - 11 edges
2. `Decision Log` - 9 edges
3. `Phase 1: Eyes + Voice Conversation` - 9 edges
4. `ESP32-S3 Main Board` - 7 edges
5. `Python Backend (Realtime Bridge)` - 7 edges
6. `D7: 2S Li-ion Power System` - 7 edges
7. `Phase 4: Power and Enclosure` - 7 edges
8. `I2C Address Map (Main Board)` - 7 edges
9. `ESP32-S3 Vision Board` - 6 edges
10. `Phase 3: Vision and Memory` - 6 edges

## Surprising Connections (you probably didn't know these)
- `ESP32-S3 Main Board` --references--> `ESP32-S3 DevKitC-1 N16R8`  [INFERRED]
  README.md → PARTLIST.md
- `No Video Leaves the Robot` --semantically_similar_to--> `Personal Data Consent and Delete-Memory Path`  [INFERRED] [semantically similar]
  README.md → CLAUDE.md
- `PlatformIO + Arduino Toolchain` --semantically_similar_to--> `D6: PlatformIO + Arduino Framework`  [INFERRED] [semantically similar]
  CLAUDE.md → PLAN.md
- `ESP32-S3 Vision Board` --references--> `Freenove ESP32-S3-WROOM CAM (OV2640)`  [INFERRED]
  README.md → PARTLIST.md
- `No Secrets in Repo (.env.example)` --conceptually_related_to--> `Python Backend (Realtime Bridge)`  [EXTRACTED]
  CLAUDE.md → README.md

## Hyperedges (group relationships)
- **Voice Conversation Pipeline** — partlist_inmp441, readme_main_board, readme_websocket_link, readme_python_backend, readme_openai_realtime_api, partlist_max98357a [INFERRED 0.85]
- **2S Li-ion Power Chain** — partlist_18650_cells, partlist_bms_2s, partlist_ip2326_charger, partlist_ina219, partlist_buck_converters, claude_safe_shutdown_6_4v [EXTRACTED 1.00]
- **Face Identity to Memory Flow** — readme_vision_board, readme_esp_who_esp_dl, readme_uart_vision_events, readme_main_board, readme_sqlite_memory, plan_forget_me_command [INFERRED 0.85]

## Communities (7 total, 1 thin omitted)

### Community 0 - "Movement and Touch (Phase 2)"
Cohesion: 0.24
Nodes (12): I2C Address Map (Main Board), 74AHCT125 Level Shifter, MPU6050 IMU, PCA9685 Servo Controller, SG90/MG90S Metal Gear Servos, TTP223 Touch Sensors, VL53L0X ToF Sensor, WS2812B LED Rings (+4 more)

### Community 1 - "Vision, Memory and Privacy"
Cohesion: 0.26
Nodes (9): Freenove ESP32-S3-WROOM CAM (OV2640), Forget Me Command, Phase 3: Vision and Memory, ESP-WHO / ESP-DL Face Recognition, ESP32-S3 Main Board, Per-Person Memory (SQLite), UART Vision Events {id,x,y}, ESP32-S3 Vision Board (+1 more)

### Community 2 - "Backend and LLM Decisions"
Cohesion: 0.22
Nodes (4): PlatformIO + Arduino Toolchain, Decision Log, OpenAI Realtime API, Python Backend (Realtime Bridge)

### Community 3 - "Battery and Power System"
Cohesion: 0.42
Nodes (7): Battery Safe Shutdown at 6.4 V, Protected 18650 Cells (2S1P), 2S BMS, Dual 5 V Buck Rails (logic, servos), INA219 Power Monitor, IP2326 USB-C Charger, Phase 4: Power and Enclosure

### Community 4 - "Project Docs and Pinout"
Cohesion: 0.43
Nodes (3): hardware/pinout.md (authoritative pinout), ESP32-S3 DevKitC-1 N16R8, NOVA Companion Robot

### Community 5 - "Eyes and Voice (Phase 1)"
Cohesion: 0.40
Nodes (6): INMP441 I2S Microphone, MAX98357A I2S Amplifier, Waveshare ST7789 SPI LCD, Emotion Control (model -> backend -> Main), Phase 1: Eyes + Voice Conversation, Animated Eye Emotions

## Knowledge Gaps
- **1 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Decision Log` connect `Backend and LLM Decisions` to `Movement and Touch (Phase 2)`, `Vision, Memory and Privacy`, `Battery and Power System`, `Project Docs and Pinout`?**
  _High betweenness centrality (0.142) - this node is a cross-community bridge._
- **Why does `Phase 1: Eyes + Voice Conversation` connect `Eyes and Voice (Phase 1)` to `Movement and Touch (Phase 2)`, `Vision, Memory and Privacy`, `Backend and LLM Decisions`, `Project Docs and Pinout`?**
  _High betweenness centrality (0.099) - this node is a cross-community bridge._
- **Why does `Phase 2: Movement and Touch` connect `Movement and Touch (Phase 2)` to `Project Docs and Pinout`?**
  _High betweenness centrality (0.097) - this node is a cross-community bridge._