# EVE Vision firmware

Firmware for the Vision board (Freenove ESP32-S3-WROOM CAM). It runs face detection and recognition on the board, serves a local dashboard for teaching faces, and sends events to the Main board over UART.

Status (2026-10-19): flashed to the user's board over COM15. It boots, finds the OV3660 camera and 8 MB PSRAM, loads both face models, starts the access point, dashboard and USB webcam. Face detection and recognition, the dashboard in a browser, the USB webcam on a PC and the UART link to Main are **not yet tested**.

The board on hand reports **8 MB flash** and 8 MB octal PSRAM (not the N16R8 in PARTLIST), so the build targets 8 MB.

## What it does

- **Camera:** 320x240 RGB565, frame buffers in PSRAM.
- **Faces:** esp-dl models from Espressif's component registry: `human_face_detect` (MSR+MNP) every frame, `human_face_recognition` (MFN, about 250 ms per face). Only the largest face is recognized. Since 0.5.2 (see Tuning): recognition skips only frames that would give a poor guess (tiny, strongly turned, very dark or bright face), a person's score is their best sample's similarity (threshold 0.50), with two or more people enrolled the best must beat the next by a margin (0.05), and Main hears a name only after 2 identifications in a row agree. Until then recognition runs on every frame, then once a second.
- **Store:** names and face embeddings (no images) in `/sd/eve/faces.bin` on the microSD card (FAT32, checked at boot or with `sd_rescan`), else in the `storage` flash partition (`/faces/faces.bin`). Samples are held in PSRAM. Deleting a person rewrites the file after zero-filling the old one. This is best effort: flash wear levelling and the card's controller can keep old sectors. For a full wipe of flash, erase the partition (see below).
- **Guided enrollment (0.5.2):** one request collects several good samples (default 8, at most 15, within 30 s). A frame is skipped if there is not exactly one face, the face is small (under 70 px wide) or at the picture edge, the head is tilted or turned, the light is poor or the picture is blurry, or the sample is nearly the same as one already taken. The progress and the reason for a skip are in `enroll` (status). If the face matches a different enrolled person, the run stops and nothing is stored. When time is up, the samples taken are stored if there are at least 3.
- **Accuracy test (0.5.2):** dashboard section, `/api/test` or the `test` command. While on, every identification is scored against who is really in front of the camera (an enrolled name, or `other` for someone not enrolled): correct, false accept (taken for someone else), false reject (shown as unknown), the own-person and best-other-person score ranges, and a suggested threshold just above the highest other-person score. Threshold and margin can be changed from the dashboard or with `tune` (kept in NVS).
- **Maintenance without USB (0.5.2):** `POST /api/restart` or `{"cmd":"restart"}` restarts the board; `POST /api/sd_rescan` or `{"cmd":"sd_rescan"}` tries a card put in after boot (and moves the faces from flash to it, as at boot); `sd_error` in status says why a card is not used; `GET /api/log` returns the last 8 KB of the log.
- **Dashboard:** `http://<board-ip>/`, HTTP basic auth. Shows who is in view, toggles the preview, enrolls samples, deletes one person or everyone.
- **Preview:** MJPEG on port 81 and a USB webcam (UVC) on the USB-OTG port. Both are **off by default** and only carry frames while the preview is switched on (dashboard or UART `stream` command). JPEG is encoded only while someone is watching.
- **UART link:** events to Main, commands from Main. No video.
- **WiFi link (TCP, since 0.4.0):** Main (0.8.0+) runs a link server on TCP port 7070, announced by mDNS as `_evelink._tcp` on `eve.local`. This board is the client: it connects to the address Main sends over UART (`link_target`, see below), else the address of its last good session (kept in NVS), else looks Main up by mDNS (`_evelink._tcp`, then `eve.local`), and reconnects by itself (1 s, doubling up to 16 s). The first line is a hello with a shared token, `{"t":"hello","board":"vision","fw":"0.4.0","ip":"...","token":"..."}` (`LINK_TOKEN` in both boards' `secrets.h`, default `eve-link`); Main answers `{"t":"hello","board":"main","fw":"0.8.0","ok":true}` or closes the socket. After that the same JSON lines as on UART run over it, and both sides send a heartbeat every second (Main's is `{"t":"hb","up":123}`). Main closes the socket after 5 s without a line, this board after 5 s without one from Main. One Vision at a time: a new connection replaces the old one. Events and heartbeats always go out on UART and the TCP link; Main uses the UART copy whenever UART heartbeats arrive, else the TCP one. The token is sent in plain text: keep both boards on a trusted network.
- **Main's address by hand:** on networks that block mDNS, send `{"cmd":"main_ip","ip":"192.168.1.50"}` (Main's IP) over any link, e.g. from a PC on the USB port, or `#vision ip` on Main while UART works (no address = Main's own IP, `#vision ip clear` = back to mDNS). `"ip":""` clears it. Stored in NVS and used instead of mDNS from the next connect. `status` shows `link_sessions` (sessions Main accepted since boot), `link_last` (why the last one ended) and `main_ip_manual`.
- **Old WiFi link removed (0.4.2):** the WebSocket at `ws://<board>/link` that Main 0.7.x and older opened is gone; use Main 0.8.0 or newer.
- **WiFi and lwIP buffers may use PSRAM (0.4.4):** the face models leave little internal RAM; `/api/status` shows `heap_int` and `heap_int_min` (free internal RAM now and lowest since boot), and since 0.5.2 `heap_int_low` (lowest while the camera loop runs) and `heap_int_block` (largest free block). Since 0.5.2 allocations of 4 KB and more go to PSRAM (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`), and the camera task's 16 KB stack is in PSRAM when the store is on the SD card (a task with its stack in PSRAM must not write flash). The boot log prints free internal RAM after each start step.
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
| `{"t":"enrolled","id":"ahmed","ok":true,"count":8}` | An enrollment run finished: `count` samples stored, or `ok:false` (see `enroll` in status for why). |
| `{"t":"hb","up":123,"people":3,"stream":false,"ip":"192.168.1.23"}` | Heartbeat, every second. Main treats about 3 s without one as "Vision offline" on that link. `ip` is the board's WiFi address (empty when not on a network), shown in Main's status. |
| `{"t":"ack","cmd":"forget","ok":true}` | Reply to a command. |
| `{"t":"people","ids":["ahmed","sara"]}` | Reply to `list`. |
| `{"t":"pong"}` / `{"t":"err","msg":"..."}` | Reply to `ping` / bad input. |

Main to Vision:

| Command | Effect |
|---|---|
| `{"cmd":"enroll","id":"ahmed","n":8}` | Guided enrollment of `n` good samples (default 8, max 15). Answer: `ack` at once, `enrolled` when done. |
| `{"cmd":"test","on":true,"label":"ahmed","reset":true}` | Accuracy test on (`label`: enrolled name or `other`; `reset` clears the totals). `"on":false` stops it and answers `{"t":"test","frames":..,"correct":..,"false_accept":..,"false_reject":..,"suggested_threshold":..}`. |
| `{"cmd":"tune","threshold":0.62,"margin":0.08}` | Set the match threshold (0.30-0.95) and margin (0-0.50), kept in NVS. Answer: `ack`. |
| `{"cmd":"restart"}` | Restart the board about 1 s after the `ack`. |
| `{"cmd":"sd_rescan"}` | Try the SD card again. Answer `{"t":"sd","msg":"...","store":"sd"}`. |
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

Names: 1 to 31 characters, letters, digits, space, `-` or `_`; `unknown` and `other` are reserved.

## Tuning (src/config.h)

- `FACE_MATCH_THRESHOLD` (0.50) and `FACE_MATCH_MARGIN` (0.05, only with 2+ people enrolled): defaults for the score a person needs and how far they must beat the next person. Raise the threshold if strangers get named, lower it if enrolled people show as unknown; use the accuracy test to choose, then save from the dashboard (NVS overrides config.h). Record test results in `docs/` (PLAN.md Phase 3 acceptance).
- `FACE_TOPK` (1), `FACE_CONFIRM_VOTES` (2): samples averaged per person (1 = best sample only), identifications in a row before Main hears a name.
- Quality gates (`ID_*` for recognition, lenient; `ENROLL_*` and `FACE_*` for enrollment, strict): face size, yaw, roll, pitch, light and sharpness; recognition only skips clearly bad frames. The dashboard shows the measured values of the last face (`quality` in status) to tune them. The sharpness limit (3.0) is a first guess, not yet checked on the board.
- If detection never fires on real hardware, the RGB565 byte order may be the cause: try `DL_IMAGE_PIX_TYPE_RGB565LE` in `faces.cpp`.
- The image is turned 180 degrees in the sensor (`CAM_ROTATE_180` in `config.h`), because the camera on the user's board is mounted upside down. Set it to 0 for a board where the image is upright without it.
