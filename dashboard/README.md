# EVE dashboard

One web page to monitor EVE, change its settings and flash firmware. It talks to the Main board over the USB cable with Web Serial, which needs **Chrome or Edge** on a PC, or over WiFi once EVE is on a network (any browser).

## Start it

- **On this PC (recommended):** double-click `START_DASHBOARD.bat` in the repository root (needs Python 3). It opens http://localhost:8780/. The local server adds three things the plain page cannot do: build the firmware with PlatformIO, flash what was built on this PC, and fill in this PC's address and WiFi name.
- **From GitHub Pages:** the same page, published by `.github/workflows/dashboard-pages.yml` together with a Main firmware build. Flashing then uses that GitHub build.

Then choose **USB (Serial)** in the dropdown at the top, press **Connect** and pick the Main board's COM port (CH343 USB-UART). Close the Arduino or PlatformIO serial monitor first: only one program can own a COM port.

**Over WiFi:** type EVE's address in the box at the top (its IP is in the Monitor page's status as `ip`, or try `eve.local`) choose **WiFi** in the dropdown and press **Connect**. The dashboard then opens `ws://<address>:81/` (Main firmware 0.4.0 or newer, `firmware/main/src/console.cpp`), which carries the same `#` and `@` lines as the serial port plus all of EVE's serial output, so every page works except Flash. It has no password: anyone on the same WiFi can use it, so use it on networks you trust. Only from the local page (`START_DASHBOARD.bat`): a page from GitHub Pages (https) may not open a plain `ws://` link.

## Pages

| Page | What it does |
|---|---|
| Monitor | Uptime, free heap, WiFi, backend, Vision link (UART or TCP, Vision IP, TCP sessions since boot and why the last one closed; Main 0.8.1+), sensor tiles (distance, supply voltage and current, touch, head angle), the live chat (what EVE says, and a message box to talk to EVE in writing), and the camera: **Start** turns the Vision preview on and shows its live picture with the recognised name (or unknown) and a list of who was recognised. Needs the local page (`START_DASHBOARD.bat`): it asks the Vision board through `/api/vision` of `tools/dashboard_server.py` with the Vision login (admin/admin by default; the password is not stored), and loads the MJPEG picture from the Vision board (one viewer at a time). **Stop** turns the preview off again. |
| Control | Behaviour toggles (`s f v u g e`), conversation, hardware tests (one Run button per part and Run all, with OK/FAIL and the measured value), head servo sliders, record and play back, the display bench tests, and Vision commands (status, people, enroll, forget, preview, WiFi), Main's address for Vision's TCP link where mDNS is blocked (`#vision ip`), and the Sleep card (idle sleep timeout in minutes, 0 = never; voice wake on/off, level and duration; sleep now; wake). |
| WiFi & backend | **Status koneksi** card (local page only, Indonesian labels, refreshed every 5 s): backend running or stopped with Start / Restart / Stop, this PC's IP and WiFi, the address the backend announced, and whether EVE is connected, with a hint when the PC and EVE are on different networks. **Cek koneksi** checks step by step (backend, PC address, mDNS announcement, Windows network profile and firewall, EVE's network, EVE's backend link). **Kirim ke EVE**: one click sends the WiFi this PC is on to EVE (`#wifi add`), with the password taken from the saved Windows profile (`/api/wifikey`: never shown, logged or stored); for another network, or when Windows has no saved password, a password field appears. Scan for networks, choose one, type the password once, **Save and connect**. EVE keeps up to 5 networks and joins the strongest one in range by itself; the network is also sent to the Vision board. Remove networks, re-send them to Vision, and see which backend EVE uses. |
| Name & profile | The robot's name (saved on the Main board, also changed by voice) and the user profile (name, age, health notes, mood): load, edit, delete. The profile is stored only on the backend PC; EVE passes the commands on, so the backend must be connected. Also EVE's memory (`backend/data/memory.md`, view and edit) and turn taking (silence before she answers, server or semantic VAD), read from the dashboard server on this PC (`START_DASHBOARD.bat` only, not GitHub Pages). |
| Faces | Face enrollment on the Vision board (local page only, Vision firmware 0.5.0+; same Vision address and login as the Monitor camera, through `/api/vision`). **Known people** with their sample counts and a **Forget** button each. **Teach a face**: name and number of samples (8 by default), **Start enroll** runs Vision's guided enrollment (`/api/enroll`) and shows its progress, the next head-movement hint and why a sample was skipped (too small, turned, dark, blurry, more than one face). **Preview on** shows the live picture, upright 3:4 when Vision turns it 90 or 270 degrees; it stops the Monitor camera, because Vision serves one viewer. **Accuracy test**: pick who is in front of the camera (or someone not enrolled), Start, Stop, Reset, and the result table with the suggested threshold (`/api/test`). |
| Serial | Full serial monitor with send box and log download. Lines the dashboard sends and reads itself (`#...` and `@...`) are hidden unless ticked. |
| Flash | Flash the Main board (ESP32-C5) or the Vision board (ESP32-S3) with esptool-js: built firmware, or your own `.bin` files with offsets. Optional full erase. **Via WiFi** (Main firmware 0.4.1 or newer, connected over WiFi): only the app image (`firmware.bin`, offset 0x10000) goes over the WiFi link (`#ota begin/end`, binary chunks, `firmware/main/src/ota.cpp`) to the other app slot; EVE checks it, restarts into it, and keeps the old one if it is bad. A USB flash (which also writes `boot_app0` at 0xe000) makes EVE start from slot app0 again. **Vision via WiFi** (Vision firmware 0.3.0 or newer, flashed once over USB because it brings the two-slot partition table): enter Vision's address (`eve-vision.local`, or the IP from the Vision WiFi button) and its dashboard login; `firmware.bin` is uploaded with one HTTP POST to `http://<vision>/api/ota` (`firmware/vision/src/web.cpp`). Needs the dashboard opened over http (START_DASHBOARD.bat), not GitHub Pages. |

The sidebar shows the dashboard version (`DASHBOARD_VERSION` in `app.js`). The Flash page shows the version of the built firmware next to the version the connected board runs (`EVE_FW_VERSION` in `firmware/main/src/version.h`, `EVE_VISION_VERSION` in `firmware/vision/src/version.h`).

## Setting up once

1. Start the backend on the PC: `START_DASHBOARD.bat` starts it by itself (or `START_BACKEND.bat`, or `python -m eve_backend` in `backend/`; `INSTALL_AUTOSTART.bat` starts it at every logon; on a new PC start with `SETUP_PC_BARU.bat`). It announces itself on the network with mDNS (`_eve._tcp`), and EVE finds it by itself, so there is no IP address to type, even after the PC or network changes.
2. In the dashboard, WiFi page: **Kirim ke EVE** in the Status koneksi card adds the PC's own WiFi in one click; or scan, pick the network, password, Save and connect. Repeat once per place (home, office, phone hotspot).
3. Where the network blocks mDNS (some office and campus WiFi), press **Use this PC** on the WiFi page (local server only) to save this PC's address as the fallback.

The password is sent over the USB cable, or unencrypted over the WiFi link when that is in use. The dashboard does not store it, and the serial monitor shows it as `…`.

## Serial protocol for the dashboard

Lines starting with `#` (firmware/main/src/main.cpp, `runDashboardCommand`); each answer is one line `@tag {json}`:

| Line | Answer |
|---|---|
| `#head {"yaw":deg,"pitch":deg}`, `#head center` | `@head {"ok":true,"yaw_deg":..,"pitch_deg":..}` (yaw ±45°, pitch ±25°, a value left out stays), or `{"ok":false,"error":...}` without the PCA9685 |
| `#test <name>`: `i2c tof power imu touch wifi backend vision mic speaker leds display servo` | `@test {"name":..,"ok":true\|false,"detail":"short text", ...measured values}` (e.g. `distance_mm`, `volts`, `rms`). Mic and speaker answer `ok:false` during a conversation. |
| `#test all` | every test above (servo last), one `@test` line each, then `@test {"name":"all","ok":..,"passed":n,"failed":m}` |
| `#name`, `#name <text>` | `@name {"name":".."}`; a new name (up to 24 characters) is saved in flash and sent to the backend |
| `#sleep`, `#sleep {"timeout_min":5,"voice_wake":true,"voice_rms":1000,"voice_ms":400}`, `#sleep now`, `#sleep wake` | `@sleep {"asleep":false,"timeout_min":5,"idle_s":42,"voice_wake":true,"voice_rms":1000,"voice_ms":400}` (Main 0.8.6+, also in `@status` as `sleep`); given fields are saved in flash; timeout 0 = never, 0-720 min |
| `#volume`, `#volume <0-100>` | `@volume {"volume":100}` (Main 0.8.7+, also `volume` in `@status`); speaker volume saved in flash, default 100 = loudest |
| `#mood`, `#mood {"on":true,"brightness":30}` | `@mood {"on":true,"manual":false,"brightness":30,"mood":"neutral"}` (Main 0.8.7+, also in `@status` as `mood`); LED rings follow the face and voice; `on` and `brightness` are saved in flash; `on: true` also ends a `set_lights` override (`manual`) |
| `#profile`, `#profile clear`, `#profile set <field> <value>` | `@profile {"profile":{...},"saved":[..]\|"cleared":true\|"error":".."}` from the backend; fields `name age health_notes mood mood_note`, empty value forgets a field |
| `#status` | `@status` robot name, uptime, heap, chip, firmware version and date, app slot, backend link and address, Vision online and `vision_link` (`uart`, `wifi` = UART link down and Vision reached over WiFi, `none`), toggles |
| `#sensors` | `@sensors` same fields as the `read_sensors` tool |
| `#net` | `@net` saved networks (no passwords), connection, fallback backend address |
| `#scan` | `@scan` networks in range with signal, security and whether saved |
| `#wifi add {"ssid":"..","pass":"..","user":"..","identity":".."}` | `@net {"saved":".."}`, then EVE restarts and joins |
| `#wifi remove {"ssid":".."}` | `@net {"removed":true}` |
| `#wifi sync` | sends every saved Personal network to Vision |
| `#backend {"host":"..","port":8765}` | fallback backend address; empty host = mDNS only |

## Files

- `index.html`, `app.js`: the page (no build step, no framework).
- `vendor/esptool-js-0.7.0.js`: [esptool-js](https://github.com/espressif/esptool-js) 0.7.0 bundle, Apache-2.0 (`vendor/esptool-js-LICENSE`). Kept in the repo so the page works offline.
- `firmware/`: created by the GitHub workflow; the local server answers `firmware/manifest.json` from the PlatformIO build folders instead (`C:\pio\build\eve_c5`, `C:\pio\eve-vision\.pio\build\eve_vision`).
- `../tools/dashboard_server.py`: the local server (Python standard library only).

Not yet tested with the real boards: flashing the C5 and S3 from the browser, and the WiFi commands on hardware.
