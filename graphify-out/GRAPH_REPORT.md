# Graph Report - EVE Companion Robot  (2026-10-25)

## Corpus Check
- 56 files · ~75,615 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 9 file(s) not represented in the graph (top: (none) 2, .csv 2, .ini 2)

## Summary
- 487 nodes · 826 edges · 26 communities (19 shown, 7 thin omitted)
- Extraction: 92% EXTRACTED · 8% INFERRED · 0% AMBIGUOUS · INFERRED: 66 edges (avg confidence: 0.87)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `a131510c`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- PARTLIST.md
- vision/src/main.cpp
- faces.cpp
- usb_device_uvc.c
- Expressions
- Eyes
- web.cpp
- usb_cam.cpp
- EVE — Wiring Diagram (DRAFT)
- sensors_bench.cpp
- make_expr_bin.py
- EVE Vision firmware
- server.py
- expressions/README.md
- backend.cpp
- FaceResult
- sensors.cpp
- link.cpp
- vision.cpp
- VisionStatus
- stream.cpp
- faces_list

## God Nodes (most connected - your core abstractions)
1. `Eyes` - 22 edges
2. `Expressions` - 17 edges
3. `handle_line()` - 15 edges
4. `FaceResult` - 13 edges
5. `Provider` - 12 edges
6. `OpenAIRealtime` - 12 edges
7. `Phase 2: Movement and Touch` - 11 edges
8. `Echo` - 10 edges
9. `runCommand()` - 10 edges
10. `Readings` - 10 edges

## Surprising Connections (you probably didn't know these)
- `Robot tools` --references--> `runTool()`  [INFERRED]
  backend/README.md → firmware/main/src/main.cpp
- `mjpeg_handler()` --calls--> `stream_client_add()`  [INFERRED]
  firmware/vision/src/web.cpp → firmware/vision/src/stream.cpp
- `mjpeg_handler()` --calls--> `stream_client_remove()`  [INFERRED]
  firmware/vision/src/web.cpp → firmware/vision/src/stream.cpp
- `vision_task()` --calls--> `stream_wanted()`  [INFERRED]
  firmware/vision/src/vision.cpp → firmware/vision/src/stream.cpp
- `app_main()` --calls--> `camera_init()`  [INFERRED]
  firmware/vision/src/main.cpp → firmware/vision/src/camera.cpp

## Import Cycles
- None detected.

## Hyperedges (group relationships)
- **2S Li-ion Power Chain** — partlist_18650_cells, partlist_bms_2s, partlist_ip2326_charger, partlist_ina219, partlist_buck_converters, claude_safe_shutdown_6_4v [EXTRACTED 1.00]
- **Face Identity to Memory Flow** — readme_vision_board, readme_esp_who_esp_dl, readme_uart_vision_events, readme_main_board, readme_sqlite_memory, plan_forget_me_command [INFERRED 0.85]
- **Voice Conversation Pipeline** — partlist_inmp441, readme_main_board, readme_websocket_link, readme_python_backend, readme_openai_realtime_api, partlist_max98357a [INFERRED 0.85]

## Communities (26 total, 7 thin omitted)

### Community 0 - "PARTLIST.md"
Cohesion: 0.07
Nodes (41): hardware/pinout.md (authoritative pinout), PlatformIO + Arduino Toolchain, Battery Safe Shutdown at 6.4 V, Protected 18650 Cells (2S1P), 2S BMS, Dual 5 V Buck Rails (logic, servos), ESP32-S3 DevKitC-1 N16R8, Freenove ESP32-S3-WROOM CAM (OV2640) (+33 more)

### Community 1 - "vision/src/main.cpp"
Cohesion: 0.12
Nodes (7): camera_init(), link_init(), app_main(), on_wifi_event(), wifi_start(), stream_init(), vision_start()

### Community 2 - "faces.cpp"
Cohesion: 0.13
Nodes (7): embed(), faces_forget(), faces_forget_all(), faces_init(), faces_process(), load(), save_locked()

### Community 3 - "usb_device_uvc.c"
Cohesion: 0.07
Nodes (11): get_time_millis(), tud_video_commit_cb(), tud_video_frame_xfer_complete_cb(), usb_phy_init(), uvc_device_config(), uvc_device_deinit(), uvc_device_init(), uvc_reset_streaming_ep() (+3 more)

### Community 4 - "Expressions"
Cohesion: 0.07
Nodes (22): EVE backend, Robot protocol (WebSocket, `ws://<host>:8765`), Robot tools, Run, Entry, frames, name, pad (+14 more)

### Community 5 - "Eyes"
Cohesion: 0.10
Nodes (13): Eyes, blinking_, blinkStartMs_, canvas_, drawnHeight_, drawnOffsetX_, drawnOffsetY_, lastUpdateMs_ (+5 more)

### Community 7 - "web.cpp"
Cohesion: 0.26
Nodes (14): stream_enabled(), add(), authorized(), enroll_handler(), forget_all_handler(), forget_handler(), index_handler(), mjpeg_handler() (+6 more)

### Community 8 - "usb_cam.cpp"
Cohesion: 0.16
Nodes (6): stream_set_uvc_active(), stream_wait_frame(), on_fb_get(), on_fb_return(), on_start(), on_stop()

### Community 9 - "EVE — Wiring Diagram (DRAFT)"
Cohesion: 0.13
Nodes (13): Current Main board: Waveshare ESP32-C5-WIFI6-KIT (N16R8), EVE — Main Board Pinout, Previous Main board options, Variant A: ESP32-S3 N16R8 (DevKitC-1), Variant B: classic ESP32 (ESP32-WROOM-32 DevKit), Vision board: Freenove ESP32-S3-WROOM CAM, 1. System overview, 2. Proposed Main board pin map: ESP32-S3 N16R8 variant (+5 more)

### Community 10 - "sensors_bench.cpp"
Cohesion: 0.07
Nodes (25): handleKey(), loop(), playTones(), pollTouch(), printMicLevel(), printServos(), recordAndPlay(), sweep() (+17 more)

### Community 12 - "EVE Vision firmware"
Cohesion: 0.29
Nodes (6): Build and flash, EVE Vision firmware, Ports on the Freenove board, Tuning (src/config.h), UART protocol, What it does

### Community 13 - "server.py"
Cohesion: 0.05
Nodes (10): load_settings(), Settings, Echo, make_provider(), OpenAIRealtime, Provider, robot_tools(), Conversation (+2 more)

### Community 17 - "backend.cpp"
Cohesion: 0.13
Nodes (5): begin(), endConversation(), onEvent(), sendText(), toggleConversation()

### Community 18 - "FaceResult"
Cohesion: 0.18
Nodes (11): FaceResult, count, enroll_done, enroll_name, enroll_ok, identified, name, present (+3 more)

### Community 20 - "sensors.cpp"
Cohesion: 0.16
Nodes (17): begin(), isIna219(), present(), print(), read(), Readings, accG, busVolts (+9 more)

### Community 21 - "link.cpp"
Cohesion: 0.24
Nodes (14): faces_request_enroll(), faces_valid_name(), handle_line(), heartbeat_task(), link_send_enroll_result(), link_send_face(), link_send_lost(), rx_task() (+6 more)

### Community 23 - "VisionStatus"
Cohesion: 0.20
Nodes (9): vision_status(), VisionStatus, count, fps, name, present, similarity, x (+1 more)

### Community 24 - "stream.cpp"
Cohesion: 0.22
Nodes (4): stream_client_add(), stream_client_remove(), stream_publish(), stream_wanted()

### Community 25 - "faces_list"
Cohesion: 0.29
Nodes (5): faces_enroll_message(), faces_list(), Sample, feat, name

## Knowledge Gaps
- **54 isolated node(s):** `kMaxExpressions`, `kMaxFrames`, `name`, `frames`, `pad` (+49 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 192 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **7 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Robot tools` connect `Expressions` to `sensors_bench.cpp`?**
  _High betweenness centrality (0.215) - this node is a cross-community bridge._
- **Are the 9 inferred relationships involving `handle_line()` (e.g. with `faces_enroll_message()` and `faces_forget()`) actually correct?**
  _`handle_line()` has 9 INFERRED edges - model-reasoned connections that need verification._
- **What connects `kMaxExpressions`, `kMaxFrames`, `name` to the rest of the system?**
  _54 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `PARTLIST.md` be split into smaller, more focused modules?**
  _Cohesion score 0.07344632768361582 - nodes in this community are weakly interconnected._
- **Should `vision/src/main.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.11578947368421053 - nodes in this community are weakly interconnected._
- **Should `faces.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.13450292397660818 - nodes in this community are weakly interconnected._
- **Should `usb_device_uvc.c` be split into smaller, more focused modules?**
  _Cohesion score 0.06543385490753911 - nodes in this community are weakly interconnected._