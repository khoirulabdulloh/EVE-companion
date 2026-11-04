# EVE Vision firmware

Firmware for the Vision board (Freenove ESP32-S3-WROOM CAM). It runs face detection and recognition on the board, serves a local dashboard for teaching faces, and sends events to the Main board over UART.

Status (2026-10-19): flashed to the user's board over COM15. It boots, finds the OV3660 camera and 8 MB PSRAM, loads both face models, starts the access point, dashboard and USB webcam. Face detection and recognition, the dashboard in a browser, the USB webcam on a PC and the UART link to Main are **not yet tested**.

The board on hand reports **8 MB flash** and 8 MB octal PSRAM (not the N16R8 in PARTLIST), so the build targets 8 MB.

## What it does

- **Camera:** 320x240 RGB565, frame buffers in PSRAM.
- **Faces:** esp-dl models from Espressif's component registry: `human_face_detect` (MSR+MNP) every frame, `human_face_recognition` (MFN, about 250 ms per face) on a new face and then once a second. Only the largest face is recognized.
- **Store:** names and face embeddings (no images) in the `storage` flash partition (FAT, mounted at `/faces`). Deleting a person rewrites the file after zero-filling the old one. This is best effort: flash wear levelling can keep old sectors until they are reused. For a full wipe, erase the partition (see below).
- **Dashboard:** `http://<board-ip>/`, HTTP basic auth. Shows who is in view, toggles the preview, enrolls samples, deletes one person or everyone.
- **Preview:** MJPEG on port 81 and a USB webcam (UVC) on the USB-OTG port. Both are **off by default** and only carry frames while the preview is switched on (dashboard or UART `stream` command). JPEG is encoded only while someone is watching.
- **UART link:** events to Main, commands from Main. No video.
- **WiFi link (TCP, since 0.4.0):** Main (0.8.0+) runs a link server on TCP port 7070, announced by mDNS as `_evelink._tcp` on `eve.local`. This board is the client: it connects to the address Main sends over UART (`link_target`, see below), else the address of its last good session (kept in NVS), else looks Main up by mDNS (`_evelink._tcp`, then `eve.local`), and reconnects by itself (1 s, doubling up to 16 s). The first line is a hello with a shared token, `{"t":"hello","board":"vision","fw":"0.4.0","ip":"...","token":"..."}` (`LINK_TOKEN` in both boards' `secrets.h`, default `eve-link`); Main answers `{"t":"hello","board":"main","fw":"0.8.0","ok":true}` or closes the socket. After that the same JSON lines as on UART run over it, and both sides send a heartbeat every second (Main's is `{"t":"hb","up":123}`). Main closes the socket after 5 s without a line, this board after 5 s without one from Main. One Vision at a time: a new connection replaces the old one. Events and heartbeats always go out on UART and the TCP link; Main uses the UART copy whenever UART heartbeats arrive, else the TCP one. The token is sent in plain text: keep both boards on a trusted network.
- **Main's address by hand:** on networks that block mDNS, send `{"cmd":"main_ip","ip":"192.168.1.50"}` (Main's IP) over any link, e.g. from a PC on the USB port, or `#vision ip` on Main while UART works (no address = Main's own IP, `#vision ip clear` = back to mDNS). `"ip":""` clears it. Stored in NVS and used instead of mDNS from the next connect. `status` shows `link_sessions` (sessions Main accepted since boot), `link_last` (why the last one ended) and `main_ip_manual`.
- **Old WiFi link removed (0.4.2):** the WebSocket at `ws://<board>/link` that Main 0.7.x and older opened is gone; use Main 0.8.0 or newer.
- **WiFi and lwIP buffers may use PSRAM (0.4.4):** the face models leave little internal RAM; `/api/status` shows `heap_int` and `heap_int_min` (free internal RAM now and lowest since boot).
- **WiFi power save is off:** with modem sleep the access point held every packet to the board until the next beacon (ping 150 to 370 ms), which cut the camera preview to under 1 fps.
- **Update over WiFi (OTA):** `POST /api/ota` with the app image (`firmware.bin`) as body, dashboard login. It goes to the other app slot; the board answers `{"ok":true,"msg":"app1"}` and restarts into it, or keeps the running one if the image is bad. The dashboard's Flash page does this (Via: WiFi, board Vision). `{"cmd":"status"}` and `/api/status` show the running `slot`.

Without `src/secrets.h` the board starts its own access point `EVE-Vision` (password `eve-setup`) and the dashboard is at `http://192.168.4.1/` with user `admin`, password `admin`. WiFi networks added on the Main board from the web dashboard are passed to Vision over the link and stored (up to 5), so Vision joins the same networks; `WIFI_SSID` in `src/secrets.h` is one more network. Copy `src/secrets.example.h` to `src/secrets.h` to set your own dashboard password. The dashboard uses plain HTTP, so keep it on a trusted network.

## Ports on the Freenove board

The board has two USB-C ports. The **USB-UART** port (CH343) is for flashing and logs. The **USB-OTG** port (native USB, GPIO 19/20) is the webcam. Webcam apps on the PC show "EVE Vision". Opening the webcam from a PC turns the preview on by itself (it is a deliberate local action over a cable); the WiFi stream still needs the preview switch.

**USB-only dashboard:** open `tools/usb-dashboard.html` in Chrome or Edge with both ports plugged in. It shows the webcam video (OTG port) and controls the board over the USB-UART port with the same JSON commands as the Main link, plus `{"cmd":"status"}` (who is in view, fps, people). No WiFi needed. Log lines share the USB-UART port with the JSON replies, so the page skips anything that is not JSON. Tested from a PC: `ping`, `status` and `list` answer over COM15. The page itself and the webcam video are not yet tested in a browser.

## Build and flash

From PowerShell. ESP-IDF's component manager unpacks components inside the project folder and the OneDrive path is too long for Windows, so `build.ps1` mirrors the project to `C:\pio\eve-vision` and runs PlatformIO there:

```powershell
.\build.ps1                                   # build (first run downloads ESP-IDF)
.\build.ps1 -t upload --upload-port COM15     # flash via the USB-UART port
.\build.ps1 -t monitor --monitor-port COM15   # logs, including the dashboard address
```

`components/usb_device_uvc` is a vendored copy of Espressif's component, patched so PlatformIO compiles it (see its CMakeLists.txt).

## Partition table (8 MB, `partitions.csv`)

| Name | Offset | Size | Use |
|---|---|---|---|
| nvs | 0x9000 | 24 KB | WiFi networks |
| phy_init | 0xf000 | 4 KB | |
| app0 | 0x10000 | 3.75 MB | firmware slot 1 |
| app1 | 0x3d0000 | 3.75 MB | firmware slot 2 (OTA) |
| otadata | 0x790000 | 8 KB | which slot boots |
| storage | 0x792000 | 440 KB | fallback face store (FAT) when no SD card mounts |

Enrolled faces live on the microSD card (`/sd/eve/faces.bin`, FAT32 only, checked at boot) since 0.5.0; `storage` only holds them when no card mounts.

0.5.1 changed the table: app slots grew from 3.4 MB (0x370000) to 3.75 MB (0x3C0000), and `storage` shrank from 1 MB to 440 KB. `nvs` kept its offset, so the saved WiFi networks survive. `storage` moved, so it is formatted empty on the first boot (faces on the SD card are not touched). A new table must be flashed once over USB (`build.ps1 -t upload --upload-port COMx`, or the dashboard's Flash page via USB), which also writes `ota_data_initial.bin` at 0x790000; after that updates can go over WiFi. A USB flash always starts the board from app0 again. Before 0.3.0 one 7 MB `factory` app filled 0x10000 to 0x700000.

The face models are about 1.5 MB of the app (embedded as rodata). If the app outgrows the slot, move the models to their own flash partitions (`HUMAN_FACE_*_MODEL_IN_FLASH_PARTITION` in the esp-dl components): both slots then share one copy and each app shrinks to about 2 MB.

To wipe the flash face store completely: `pio pkg exec -p tool-esptoolpy -- esptool.py erase_region 0x792000 0x6E000` (see `partitions.csv`). Faces on the SD card are removed with the dashboard's forget buttons or by deleting `eve/faces.bin` on the card.

## UART protocol

UART1, 115200 8N1, 3.3 V (the same lines also run over the TCP link above). Vision TX = GPIO 42 to Main RX, Vision RX = GPIO 41 from Main TX (pins in `hardware/pinout.md`). One JSON object per line, ending with `\n`.

Vision to Main:

| Message | When |
|---|---|
| `{"t":"face","id":"ahmed","conf":0.82,"x":0.41,"y":0.58}` | A face is in view, at most every 200 ms. `id` is `"unknown"` below the match threshold. `x`, `y` are the face centre, 0..1 from the top-left of the image. |
| `{"t":"lost"}` | No face for 1 s. |
| `{"t":"enrolled","id":"ahmed","ok":true}` | An enrollment sample was stored (or failed). |
| `{"t":"hb","up":123,"people":3,"stream":false,"ip":"192.168.1.23"}` | Heartbeat, every second. Main treats about 3 s without one as "Vision offline" on that link. `ip` is the board's WiFi address (empty when not on a network), shown in Main's status. |
| `{"t":"ack","cmd":"forget","ok":true}` | Reply to a command. |
| `{"t":"people","ids":["ahmed","sara"]}` | Reply to `list`. |
| `{"t":"pong"}` / `{"t":"err","msg":"..."}` | Reply to `ping` / bad input. |

Main to Vision:

| Command | Effect |
|---|---|
| `{"cmd":"enroll","id":"ahmed"}` | Store one sample from the next frame with exactly one face. Repeat 3 to 5 times. |
| `{"cmd":"forget","id":"ahmed"}` | Delete all samples for that person ("forget me"). |
| `{"cmd":"forget_all"}` | Delete everyone. |
| `{"cmd":"stream","on":true}` | Preview on or off. |
| `{"cmd":"list"}` / `{"cmd":"ping"}` | List names / liveness check. |
| `{"cmd":"wifi_add","ssid":"home","pass":"..."}` | Save a WiFi network (up to 5, newest first; WPA2/WPA3-Personal or open). Main sends these when a network is added from the dashboard. Joins it at once when the board is running its own access point. Answer: `ack`. |
| `{"cmd":"wifi_remove","ssid":"home"}` | Forget a saved network. |
| `{"cmd":"rotate","deg":90}` | Turn the picture clockwise in software (0, 90, 180 or 270), before face detection, so detection, the preview and the face position all use the upright picture. Kept in NVS; default `CAM_ROTATE_DEFAULT` (90). 90 and 270 give 240x320 frames. Answer: `ack`; `status` shows `rotate`. |
| `{"cmd":"link_target","ip":"192.168.1.50","port":7070}` | Main (0.8.3+) sends this over UART when the UART link comes up, when its IP changes and every 30 s: where its TCP link server is. Vision connects straight to it and skips mDNS while it keeps arriving (60 s). No answer. |
| `{"cmd":"main_ip","ip":"192.168.1.50"}` | Main's address for the TCP link, for networks without mDNS; `""` = find Main by mDNS again. Answer: `ack`. |
| `{"cmd":"wifi_list"}` | Answer `{"t":"wifi","ssids":[...],"ssid":"home","ip":"192.168.1.23"}`: saved networks, the one in use and the dashboard address. |

Names: 1 to 31 characters, letters, digits, space, `-` or `_`; `unknown` is reserved.

## Tuning (src/config.h)

- `FACE_MATCH_THRESHOLD` (0.55): cosine similarity needed to accept a match. Raise it if strangers get named, lower it if enrolled people show as unknown. Record test results in `docs/` (PLAN.md Phase 3 acceptance).
- If detection never fires on real hardware, the RGB565 byte order may be the cause: try `DL_IMAGE_PIX_TYPE_RGB565LE` in `faces.cpp`.
- The image is turned 180 degrees in the sensor (`CAM_ROTATE_180` in `config.h`), because the camera on the user's board is mounted upside down. Set it to 0 for a board where the image is upright without it.
