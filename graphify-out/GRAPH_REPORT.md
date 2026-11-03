# Graph Report - EVE Companion Robot  (2026-11-03)

## Corpus Check
- 83 files · ~71,415 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 12 file(s) not represented in the graph (top: (none) 3, .ini 3, .csv 2)

## Summary
- 1299 nodes · 2501 edges · 66 communities (45 shown, 21 thin omitted)
- Extraction: 94% EXTRACTED · 6% INFERRED · 0% AMBIGUOUS · INFERRED: 150 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `c058d24a`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- PARTLIST.md
- wifi.cpp
- faces.cpp
- usb_device_uvc.c
- Expressions
- Eyes
- web.cpp
- usb_cam.cpp
- EVE — Wiring Diagram (DRAFT)
- main/src/main.cpp
- dashboard_server.py
- providers.py
- expressions/README.md
- netcfg.cpp
- FaceResult
- sensors_bench.cpp
- link.cpp
- vision.cpp
- vision_link.cpp
- store.py
- Yi
- Ne
- app.js
- oi
- steps
- i
- _
- li
- Di
- ota.cpp
- Provider
- pi
- Announcer
- console.h
- Robot
- VisionStatus
- OpenAIRealtime
- EVE Vision firmware
- EVE backend
- providers.py
- bA
- jt
- kA
- ProfileStore
- NameStore
- P
- uno_lcd_test/src/main.cpp
- uvc_device_config
- Header
- dependencies
- backend.cpp
- dependencies
- ke
- ti
- Uno LCD test
- fe
- Ge
- Ye
- tud_video_commit_cb

## God Nodes (most connected - your core abstractions)
1. `_` - 93 edges
2. `Yi` - 62 edges
3. `Pe` - 33 edges
4. `A` - 28 edges
5. `li` - 26 edges
6. `Di` - 24 edges
7. `Ne` - 22 edges
8. `Eyes` - 22 edges
9. `handle_line()` - 21 edges
10. `i` - 19 edges

## Surprising Connections (you probably didn't know these)
- `Serial protocol for the dashboard` --references--> `runDashboardCommand()`  [INFERRED]
  dashboard/README.md → firmware/main/src/main.cpp
- `Robot tools` --references--> `runTool()`  [INFERRED]
  backend/README.md → firmware/main/src/main.cpp
- `Pages` --references--> `boot_app0()`  [INFERRED]
  dashboard/README.md → tools/dashboard_server.py
- `What it does` --references--> `slot()`  [INFERRED]
  firmware/vision/README.md → firmware/main/src/ota.cpp
- `mjpeg_handler()` --calls--> `stream_client_add()`  [INFERRED]
  firmware/vision/src/web.cpp → firmware/vision/src/stream.cpp

## Import Cycles
- None detected.

## Hyperedges (group relationships)
- **2S Li-ion Power Chain** — partlist_18650_cells, partlist_bms_2s, partlist_ip2326_charger, partlist_ina219, partlist_buck_converters, claude_safe_shutdown_6_4v [EXTRACTED 1.00]
- **Face Identity to Memory Flow** — readme_vision_board, readme_esp_who_esp_dl, readme_uart_vision_events, readme_main_board, readme_sqlite_memory, plan_forget_me_command [INFERRED 0.85]
- **Voice Conversation Pipeline** — partlist_inmp441, readme_main_board, readme_websocket_link, readme_python_backend, readme_openai_realtime_api, partlist_max98357a [INFERRED 0.85]

## Communities (66 total, 21 thin omitted)

### Community 0 - "PARTLIST.md"
Cohesion: 0.07
Nodes (41): hardware/pinout.md (authoritative pinout), PlatformIO + Arduino Toolchain, Battery Safe Shutdown at 6.4 V, Protected 18650 Cells (2S1P), 2S BMS, Dual 5 V Buck Rails (logic, servos), ESP32-S3 DevKitC-1 N16R8, Freenove ESP32-S3-WROOM CAM (OV2640) (+33 more)

### Community 1 - "wifi.cpp"
Cohesion: 0.11
Nodes (14): add_secrets_network(), join_current(), load(), Net, pass, ssid, on_wifi_event(), save() (+6 more)

### Community 2 - "faces.cpp"
Cohesion: 0.09
Nodes (14): embed(), faces_enroll_message(), faces_forget(), faces_forget_all(), faces_init(), faces_list(), faces_process(), faces_request_enroll() (+6 more)

### Community 3 - "usb_device_uvc.c"
Cohesion: 0.13
Nodes (3): get_time_millis(), video_task(), video_task2()

### Community 4 - "Expressions"
Cohesion: 0.15
Nodes (8): Expressions, header_, kFrameBytes, kHeaderBytes, kMaxExpressions, kMaxFrames, kSlotBytes, part_

### Community 5 - "Eyes"
Cohesion: 0.12
Nodes (13): Eyes, blinking_, blinkStartMs_, canvas_, drawnHeight_, drawnOffsetX_, drawnOffsetY_, lastUpdateMs_ (+5 more)

### Community 7 - "web.cpp"
Cohesion: 0.18
Nodes (20): link_wifi_closed(), stream_enabled(), add(), allow_dashboard(), authorized(), enroll_handler(), forget_all_handler(), forget_handler() (+12 more)

### Community 8 - "usb_cam.cpp"
Cohesion: 0.13
Nodes (12): uvc_fb_t, uvc_format_t, uvc_input_fb_get_cb_t, uvc_input_fb_return_cb_t, uvc_input_start_cb_t, uvc_input_stop_cb_t, stream_set_uvc_active(), stream_wait_frame() (+4 more)

### Community 9 - "EVE — Wiring Diagram (DRAFT)"
Cohesion: 0.12
Nodes (14): Current Main board: Waveshare ESP32-C5-WIFI6-KIT (N16R8), EVE — Main Board Pinout, Previous Main board options, Variant A: ESP32-S3 N16R8 (DevKitC-1), Variant B: classic ESP32 (ESP32-WROOM-32 DevKit), Vision board: Freenove ESP32-S3-WROOM CAM, 1. System overview, 2. Proposed Main board pin map: ESP32-S3 N16R8 variant (+6 more)

### Community 10 - "main/src/main.cpp"
Cohesion: 0.07
Nodes (49): bbByte(), cleanName(), describeRobot(), displayClkDinTest(), displayPinTest(), displaySlowTest(), displaySoftSpiTest(), displaySpeedLadder() (+41 more)

### Community 11 - "dashboard_server.py"
Cohesion: 0.05
Nodes (18): EVE dashboard, Files, Pages, Serial protocol for the dashboard, Setting up once, Start it, board_files(), boot_app0() (+10 more)

### Community 17 - "netcfg.cpp"
Cohesion: 0.08
Nodes (29): addNetwork(), begin(), beginAttempt(), connectedSsid(), connectWifi(), escape(), findBackend(), findHost() (+21 more)

### Community 18 - "FaceResult"
Cohesion: 0.17
Nodes (11): FaceResult, count, enroll_done, enroll_name, enroll_ok, identified, name, present (+3 more)

### Community 20 - "sensors_bench.cpp"
Cohesion: 0.06
Nodes (34): handleKey(), loop(), playTones(), pollTouch(), printMicLevel(), printServos(), recordAndPlay(), sweep() (+26 more)

### Community 21 - "link.cpp"
Cohesion: 0.17
Nodes (17): Chan, CH_MAIN, CH_USB, CH_WIFI, handle_line(), heartbeat_task(), link_send_enroll_result(), link_send_face() (+9 more)

### Community 22 - "vision.cpp"
Cohesion: 0.11
Nodes (12): camera_init(), link_init(), app_main(), stream_client_add(), stream_client_remove(), stream_init(), stream_publish(), stream_set_enabled() (+4 more)

### Community 23 - "vision_link.cpp"
Cohesion: 0.17
Nodes (16): begin(), fresh(), handleLine(), linkVia(), loop(), onWsEvent(), printStatus(), request() (+8 more)

### Community 24 - "store.py"
Cohesion: 0.23
Nodes (3): clean_text(), _read(), _write()

### Community 25 - "Yi"
Cohesion: 0.06
Nodes (9): A, de(), e, gi(), Pe, Qe(), s, t (+1 more)

### Community 26 - "Ne"
Cohesion: 0.05
Nodes (13): Ai, be, ei, Je, Le(), me(), Ne, Te() (+5 more)

### Community 27 - "app.js"
Cohesion: 0.07
Nodes (61): bars(), boardFirmware(), BOARDS, cam, camHost(), camPoll(), camStart(), camStop() (+53 more)

### Community 28 - "oi"
Cohesion: 0.09
Nodes (3): Bi, ni, oi

### Community 29 - "steps"
Cohesion: 0.06
Nodes (32): runs-on, steps, concurrency, cancel-in-progress, group, environment, needs, runs-on (+24 more)

### Community 30 - "i"
Cohesion: 0.09
Nodes (3): ci, i, Mi

### Community 31 - "_"
Cohesion: 0.08
Nodes (16): _, B, c, F, fi, Ft, ii, M (+8 more)

### Community 34 - "ota.cpp"
Cohesion: 0.27
Nodes (5): abort(), answer(), fail(), runCommand(), write()

### Community 37 - "Announcer"
Cohesion: 0.38
Nodes (3): Announcer, _local_ipv4(), run()

### Community 38 - "console.h"
Cohesion: 0.18
Nodes (6): ConsoleMirror, DataHandler, LineHandler, loop(), onEvent(), queue()

### Community 41 - "VisionStatus"
Cohesion: 0.20
Nodes (9): vision_status(), VisionStatus, count, fps, name, present, similarity, x (+1 more)

### Community 43 - "EVE Vision firmware"
Cohesion: 0.22
Nodes (8): slot(), Build and flash, EVE Vision firmware, Partition table (8 MB, `partitions.csv`), Ports on the Freenove board, Tuning (src/config.h), UART protocol, What it does

### Community 44 - "EVE backend"
Cohesion: 0.29
Nodes (6): EVE backend, Name and user profile (backend tools), Robot protocol (WebSocket, `ws://<host>:8765`), Robot tools, Run, WiFi setup page (Main board)

### Community 45 - "providers.py"
Cohesion: 0.12
Nodes (4): load_settings(), Settings, make_provider(), robot_tools()

### Community 46 - "bA"
Cohesion: 0.47
Nodes (6): bA(), lA(), mA(), UA(), WA(), xA()

### Community 47 - "jt"
Cohesion: 0.47
Nodes (6): bt(), jt(), Nt(), vt(), Wt(), zt()

### Community 48 - "kA"
Cohesion: 0.39
Nodes (8): dA(), GA(), HA(), kA(), OA(), PA(), TA(), YA()

### Community 49 - "ProfileStore"
Cohesion: 0.24
Nodes (3): build_instructions(), ProfileStore, ProfileStoreTest

### Community 51 - "P"
Cohesion: 0.40
Nodes (6): k(), L(), o, P(), U(), Y()

### Community 52 - "uno_lcd_test/src/main.cpp"
Cohesion: 0.31
Nodes (4): colorTest(), initDisplay(), loop(), setup()

### Community 53 - "uvc_device_config"
Cohesion: 0.33
Nodes (6): uvc_device_config_t, usb_phy_init(), uvc_device_config(), uvc_device_deinit(), uvc_device_init(), usb_cam_start()

### Community 54 - "Header"
Cohesion: 0.20
Nodes (10): Entry, frames, name, pad, Header, count, entries, magic (+2 more)

### Community 55 - "dependencies"
Cohesion: 0.40
Nodes (4): dependencies, espressif/tinyusb, idf, version

### Community 56 - "backend.cpp"
Cohesion: 0.12
Nodes (11): address(), begin(), endConversation(), HelloHandler, loop(), MessageHandler, onEvent(), send() (+3 more)

### Community 57 - "dependencies"
Cohesion: 0.33
Nodes (5): dependencies, espressif/esp32-camera, espressif/human_face_recognition, espressif/mdns, idf

### Community 60 - "Uno LCD test"
Cohesion: 0.50
Nodes (3): Build, flash, test, Uno LCD test, Wiring

### Community 66 - "tud_video_commit_cb"
Cohesion: 0.40
Nodes (3): tud_video_commit_cb(), tud_video_frame_xfer_complete_cb(), uvc_reset_streaming_ep()

## Knowledge Gaps
- **75 isolated node(s):** `kMaxExpressions`, `kMaxFrames`, `name`, `frames`, `pad` (+70 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 425 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **21 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `_` connect `_` to `li`, `Di`, `ke`, `pi`, `ti`, `bA`, `jt`, `kA`, `P`, `Ge`, `Yi`, `Ne`, `app.js`, `oi`, `fe`, `i`, `Ye`?**
  _High betweenness centrality (0.113) - this node is a cross-community bridge._
- **Are the 12 inferred relationships involving `_` (e.g. with `bA()` and `jt()`) actually correct?**
  _`_` has 12 INFERRED edges - model-reasoned connections that need verification._
- **What connects `kMaxExpressions`, `kMaxFrames`, `name` to the rest of the system?**
  _75 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `PARTLIST.md` be split into smaller, more focused modules?**
  _Cohesion score 0.07213114754098361 - nodes in this community are weakly interconnected._
- **Why does `EVE dashboard` connect `dashboard_server.py` to `PARTLIST.md`?**
  _High betweenness centrality (0.038) - this node is a cross-community bridge._
- **Should `wifi.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.11 - nodes in this community are weakly interconnected._
- **Should `faces.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.09359605911330049 - nodes in this community are weakly interconnected._