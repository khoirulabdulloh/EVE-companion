# Graph Report - EVE Companion Robot  (2026-10-25)

## Corpus Check
- 56 files · ~73,574 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 9 file(s) not represented in the graph (top: (none) 2, .csv 2, .ini 2)

## Summary
- 456 nodes · 782 edges · 20 communities (14 shown, 6 thin omitted)
- Extraction: 92% EXTRACTED · 8% INFERRED · 0% AMBIGUOUS · INFERRED: 64 edges (avg confidence: 0.87)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `38e20a2f`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- PARTLIST.md
- link.cpp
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

## God Nodes (most connected - your core abstractions)
1. `Eyes` - 22 edges
2. `Expressions` - 16 edges
3. `handle_line()` - 15 edges
4. `FaceResult` - 13 edges
5. `Phase 2: Movement and Touch` - 11 edges
6. `Provider` - 10 edges
7. `OpenAIRealtime` - 10 edges
8. `VisionStatus` - 10 edges
9. `Settings` - 9 edges
10. `handleSerial()` - 9 edges

## Surprising Connections (you probably didn't know these)
- `mjpeg_handler()` --calls--> `stream_client_add()`  [INFERRED]
  firmware/vision/src/web.cpp → firmware/vision/src/stream.cpp
- `mjpeg_handler()` --calls--> `stream_client_remove()`  [INFERRED]
  firmware/vision/src/web.cpp → firmware/vision/src/stream.cpp
- `app_main()` --calls--> `camera_init()`  [INFERRED]
  firmware/vision/src/main.cpp → firmware/vision/src/camera.cpp
- `app_main()` --calls--> `faces_init()`  [INFERRED]
  firmware/vision/src/main.cpp → firmware/vision/src/faces.cpp
- `vision_task()` --calls--> `faces_process()`  [INFERRED]
  firmware/vision/src/vision.cpp → firmware/vision/src/faces.cpp

## Import Cycles
- None detected.

## Hyperedges (group relationships)
- **2S Li-ion Power Chain** — partlist_18650_cells, partlist_bms_2s, partlist_ip2326_charger, partlist_ina219, partlist_buck_converters, claude_safe_shutdown_6_4v [EXTRACTED 1.00]
- **Face Identity to Memory Flow** — readme_vision_board, readme_esp_who_esp_dl, readme_uart_vision_events, readme_main_board, readme_sqlite_memory, plan_forget_me_command [INFERRED 0.85]
- **Voice Conversation Pipeline** — partlist_inmp441, readme_main_board, readme_websocket_link, readme_python_backend, readme_openai_realtime_api, partlist_max98357a [INFERRED 0.85]

## Communities (20 total, 6 thin omitted)

### Community 0 - "PARTLIST.md"
Cohesion: 0.07
Nodes (44): EVE backend, Robot protocol (WebSocket, `ws://<host>:8765`), Run, hardware/pinout.md (authoritative pinout), PlatformIO + Arduino Toolchain, Battery Safe Shutdown at 6.4 V, Protected 18650 Cells (2S1P), 2S BMS (+36 more)

### Community 1 - "link.cpp"
Cohesion: 0.07
Nodes (19): camera_init(), heartbeat_task(), link_init(), link_send_enroll_result(), link_send_face(), link_send_lost(), send_line(), app_main() (+11 more)

### Community 2 - "faces.cpp"
Cohesion: 0.06
Nodes (28): embed(), faces_enroll_message(), faces_forget(), faces_forget_all(), faces_init(), faces_list(), faces_process(), faces_request_enroll() (+20 more)

### Community 3 - "usb_device_uvc.c"
Cohesion: 0.06
Nodes (11): get_time_millis(), tud_video_commit_cb(), tud_video_frame_xfer_complete_cb(), usb_phy_init(), uvc_device_config(), uvc_device_deinit(), uvc_device_init(), uvc_reset_streaming_ep() (+3 more)

### Community 4 - "Expressions"
Cohesion: 0.07
Nodes (27): Entry, frames, name, pad, Expressions, header_, kFrameBytes, kHeaderBytes (+19 more)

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
Cohesion: 0.08
Nodes (19): handleKey(), loop(), playTones(), pollTouch(), printMicLevel(), printServos(), recordAndPlay(), sweep() (+11 more)

### Community 12 - "EVE Vision firmware"
Cohesion: 0.29
Nodes (6): Build and flash, EVE Vision firmware, Ports on the Freenove board, Tuning (src/config.h), UART protocol, What it does

### Community 13 - "server.py"
Cohesion: 0.06
Nodes (9): load_settings(), Settings, Echo, make_provider(), OpenAIRealtime, Provider, Conversation, handle_robot() (+1 more)

### Community 17 - "backend.cpp"
Cohesion: 0.16
Nodes (4): begin(), endConversation(), onEvent(), toggleConversation()

### Community 18 - "FaceResult"
Cohesion: 0.18
Nodes (11): FaceResult, count, enroll_done, enroll_name, enroll_ok, identified, name, present (+3 more)

## Knowledge Gaps
- **46 isolated node(s):** `kMaxExpressions`, `kMaxFrames`, `name`, `frames`, `pad` (+41 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 175 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **6 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Eyes` connect `Eyes` to `Expressions`?**
  _High betweenness centrality (0.061) - this node is a cross-community bridge._
- **Are the 9 inferred relationships involving `handle_line()` (e.g. with `faces_enroll_message()` and `faces_forget()`) actually correct?**
  _`handle_line()` has 9 INFERRED edges - model-reasoned connections that need verification._
- **What connects `kMaxExpressions`, `kMaxFrames`, `name` to the rest of the system?**
  _46 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `PARTLIST.md` be split into smaller, more focused modules?**
  _Cohesion score 0.06646825396825397 - nodes in this community are weakly interconnected._
- **Why does `FaceResult` connect `FaceResult` to `link.cpp`, `faces.cpp`?**
  _High betweenness centrality (0.040) - this node is a cross-community bridge._
- **Should `link.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.07227891156462585 - nodes in this community are weakly interconnected._
- **Should `faces.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.06376811594202898 - nodes in this community are weakly interconnected._