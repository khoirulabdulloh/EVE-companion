# CLAUDE.md

Context for Claude Code when working on EVE. Read this before making changes.

## Project

EVE is a desktop social companion robot (prototype product). Two ESP32 boards (ESP32-C5 Main, ESP32-S3 Vision) plus a Python backend that bridges to the OpenAI Realtime API. See [README.md](README.md), [PLAN.md](PLAN.md), [PARTLIST.md](PARTLIST.md).

**Current status:** planning. No firmware or backend code exists yet. Phase 1 is next.

## Language

- All documentation, code, comments, commit messages, and identifiers: **English**.
- Only exception: [README.id.md](README.id.md) (Indonesian translation of the README). Keep it in sync with README.md when the README changes.
- The robot's spoken language is **English**.
- The user may chat in Indonesian; reply in the language they use, but write files in English.

## Architecture (decided)

- **Main board:** Waveshare ESP32-C5-WIFI6-KIT N16R8 (PLAN.md D14; replaced the ESP32-S3 DevKitC-1 on 2026-10-21). Owns display, audio (I2S), servos (via PCA9685), sensors, LEDs, emotion state machine, WiFi/WebSocket to backend.
- **Vision board:** Freenove ESP32-S3-WROOM CAM (N16R8). Owns camera, face detection/recognition (ESP-WHO/ESP-DL). Sends compact events to Main over UART, e.g. `{"t":"face","id":"ahmed","conf":0.82,"x":0.4,"y":0.6}` (protocol in `firmware/vision/README.md`). No video leaves the board, except an optional preview (WiFi MJPEG and USB webcam) that is off by default and meant for setup and enrollment.
- **Backend:** Python. Bridges Main ↔ OpenAI Realtime API over WebSocket, holds persona and per-person memory (SQLite). The OpenAI API key lives in the backend `.env`; for direct mode (PLAN.md D15) a robot-only key may also be saved in the Main board's NVS with `#openai`, never in code or git.
- **LLM provider:** OpenAI Realtime. Keep the provider behind an interface so it can be swapped (Gemini Live, Claude pipeline) via config. Model name is configuration, not hardcoded.
- **Toolchain:** PlatformIO. Main uses the Arduino framework. Vision uses ESP-IDF, because the esp-dl face models and the USB webcam (UVC) component exist only for ESP-IDF (PLAN.md D13).

## Planned repository layout

```
firmware/main/      PlatformIO project
firmware/vision/    PlatformIO project
backend/            Python package (realtime bridge, memory)
hardware/           wiring, pinout.md, enclosure files
docs/
```

Create directories only when there is content for them.

## Hardware facts to respect

- **ESP32-C5 Main pins:** GPIO 16–22 are flash/PSRAM (not on the header), 13/14 USB, 11/12 UART0 console. Strapping pins 2, 3, 7, 25, 26, 27, 28: GPIO28 is BOOT and must stay high; use the others only for ESP outputs or pulled-up lines. GPIO27 also drives the onboard RGB LED. One I2S peripheral only. No spare GPIO in the current map. VBAT is a 1S charger input: leave it open.
- **ESP32-S3 N16R8 pins (Vision, and the old Main variant):** avoid GPIO 26–37 (flash/octal PSRAM). Avoid GPIO 19/20 (USB). Avoid strapping pins 0, 3, 45, 46 where possible. Do not use ADC2 while WiFi is active; use ADC1 (GPIO 1–10).
- **I2C bus (Main):** VL53L0X `0x29`, PCA9685 `0x40`, INA219 `0x41` (A0 jumper soldered), MPU6050 `0x68`, PCA9685 all-call `0x70`. Do not introduce conflicting addresses.
- **Logic levels:** 3.3 V on all ESP32 signals. WS2812B runs on 5 V; use a level shifter or a 330 Ω series resistor with a short data line.
- **Power:** 2S Li-ion (6.0–8.4 V) → two separate 5 V buck rails (logic, servos). Firmware safe-shutdown at **6.4 V** battery. MAX17048 and BQ24074 are 1S-only and must **not** be used.
- **IMU placement:** body frame, not the head. Ignore/raise thresholds while servos move or the speaker is loud.
- **Servos:** SG90/MG90S class only; keep head under about 300 g. Never use MG996R.
- Authoritative pin assignments will live in `hardware/pinout.md`. **Do not invent pin numbers**; read that file, or propose a mapping and ask the user to confirm before writing it into code.

## Safety rules

- Never commit secrets (`.env`, API keys, WiFi passwords). Provide `.env.example` / `secrets.example.h` instead.
- Battery-related guidance must stay conservative: BMS required, fuse required, verify charger voltage with a multimeter before connecting a pack.
- Face data and conversations are personal data: store locally, require consent, provide a delete-memory path.
- Do not purchase, order, or flash hardware on the user's behalf without explicit confirmation.

## Working agreements

- Follow [PLAN.md](PLAN.md). Work phase by phase; do not pull Phase 3–4 work into Phase 1.
- Keep changes small and runnable. Each phase has acceptance criteria in PLAN.md; verify against them and report honestly if something is untested or needs hardware the user has not yet bought.
- When hardware is needed to verify something, say so rather than claiming it works.
- Update PLAN.md checkboxes and the PARTLIST status column when work or purchases complete.
- Ask before changing a decision recorded in PLAN.md's decision log.

## Coding principles

Adapted from the "Karpathy guidelines" ([forrestchang/andrej-karpathy-skills](https://github.com/forrestchang/andrej-karpathy-skills)), which distill Andrej Karpathy's observations on common LLM coding mistakes. They favor caution over speed; for a trivial one-line fix, use judgment.

1. **Think before coding.** State assumptions before acting. If a request has more than one reading (which board, which pin, which phase), name the options instead of silently picking one. If something is unclear, stop and ask. Push back when a simpler approach exists.
2. **Simplicity first.** Write the minimum that satisfies the current phase. No speculative features, no abstraction for single-use code, no configurability nobody asked for. Exception: things this file already requires (LLM provider behind an interface, model name in config). If 200 lines could be 50, rewrite it.
3. **Surgical changes.** Touch only what the task needs. Match the existing style, do not reformat or refactor adjacent working code, and mention unrelated dead code rather than deleting it. Remove only the imports, variables, and functions your own change made unused. Every changed line should trace back to the request.
4. **Goal-driven execution.** Turn each task into a verifiable goal before starting (for example: "reproduce the bug, then make it pass", or a PLAN.md acceptance criterion). For multi-step work, write a short plan where each step has its own check. Where the check needs hardware, say which part and what to observe.

## Commands

Firmware (`firmware/main`, envs `eve_c5` (current Main board), `eve_s3` and `eve_esp32`). On Windows run from PowerShell, not Git Bash (PlatformIO's ESP32 toolchain install fails under MSys). The long OneDrive path breaks package unpacking and library installs, so point PlatformIO at short directories:

```powershell
$env:PLATFORMIO_CORE_DIR='C:\pio'; $env:PLATFORMIO_LIBDEPS_DIR='C:\pio\libdeps'; $env:PLATFORMIO_BUILD_DIR='C:\pio\build'
pio run -e eve_c5      # or eve_s3, eve_esp32
```

Vision firmware (`firmware/vision`, env `eve_vision`, ESP-IDF): run `firmware\vision\build.ps1`. It mirrors the project to `C:\pio\eve-vision` because ESP-IDF's component paths exceed the Windows path limit under OneDrive. PlatformIO arguments pass through, e.g. `.\build.ps1 -t upload --upload-port COM15`. The user's Vision board is on COM15 and has 8 MB flash (not 16 MB).

Upload/monitor: `pio run -e <env> -t upload`, `pio device monitor` (not yet run: needs a board).

Backend: `cd backend; python -m pip install -r requirements.txt; python -m eve_backend` (reads `backend/.env`; `EVE_PROVIDER=echo` tests the audio path without an API key). Robot protocol and setup: [backend/README.md](backend/README.md). The Main board stores up to 5 WiFi networks (Personal or Enterprise PEAP) and a fallback backend address in flash, added from the web dashboard over USB (serial `#wifi add`, forwarded to Vision) or its setup page (`EVE-Setup` network, serial key `n`, see backend/README.md); `firmware/main/src/secrets.h` (copy `secrets.example.h`) only gives first defaults. The backend announces itself by mDNS (`_eve._tcp`) and Main finds it by itself.

Dashboard (`dashboard/`, static page with Web Serial + esptool-js): `START_DASHBOARD.bat` or `python tools/dashboard_server.py` serves it on http://localhost:8780 and adds building, this PC's address, and the backend (started hidden if not running, log `backend/logs/backend.log`; `--no-backend` to skip). `START_BACKEND.bat` runs the backend in a window; `INSTALL_AUTOSTART.bat` / `UNINSTALL_AUTOSTART.bat` add or remove a logon task for it (`tools/install_backend_autostart.ps1`); `SETUP_PC_BARU.bat` sets up a new PC. Serial lines for it start with `#`, answers with `@` (see `runDashboardCommand` in firmware/main/src/main.cpp). GitHub Pages copy: `.github/workflows/dashboard-pages.yml` (publish only when the user asks).

## Definition of done (any task)

- Builds (or runs) cleanly, with the command used stated.
- Docs updated if behavior, pins, or setup changed.
- No secrets in the diff.
- Limitations and untested parts are stated plainly.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
- A committed graphify-out/graph.json is rewritten whole on every build, so a large diff to it in a pull request is expected. Do not flag it as churn or suggest skipping the graph rebuild or its hooks.
