# Graph Report - EVE Companion Robot  (2026-10-19)

## Corpus Check
- 42 files · ~25,047 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 9 file(s) not represented in the graph (top: (none) 2, .csv 2, .ini 2)

## Summary
- 345 nodes · 594 edges · 17 communities (11 shown, 6 thin omitted)
- Extraction: 90% EXTRACTED · 10% INFERRED · 0% AMBIGUOUS · INFERRED: 59 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `37a3ea2f`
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
- VisionStatus
- make_expr_bin.py
- EVE Vision firmware
- config.py
- expressions/README.md

## God Nodes (most connected - your core abstractions)
1. `Eyes` - 22 edges
2. `Expressions` - 16 edges
3. `handle_line()` - 15 edges
4. `FaceResult` - 13 edges
5. `Phase 2: Movement and Touch` - 11 edges
6. `VisionStatus` - 10 edges
7. `app_main()` - 9 edges
8. `status_handler()` - 9 edges
9. `Decision Log` - 9 edges
10. `Phase 1: Eyes + Voice Conversation` - 9 edges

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

## Communities (17 total, 6 thin omitted)

### Community 0 - "PARTLIST.md"
Cohesion: 0.07
Nodes (41): hardware/pinout.md (authoritative pinout), PlatformIO + Arduino Toolchain, Battery Safe Shutdown at 6.4 V, Protected 18650 Cells (2S1P), 2S BMS, Dual 5 V Buck Rails (logic, servos), ESP32-S3 DevKitC-1 N16R8, Freenove ESP32-S3-WROOM CAM (OV2640) (+33 more)

### Community 1 - "link.cpp"
Cohesion: 0.07
Nodes (24): camera_init(), handle_line(), heartbeat_task(), link_init(), link_send_enroll_result(), link_send_face(), link_send_lost(), rx_task() (+16 more)

### Community 2 - "faces.cpp"
Cohesion: 0.06
Nodes (25): embed(), FaceResult, count, enroll_done, enroll_name, enroll_ok, identified, name (+17 more)

### Community 3 - "usb_device_uvc.c"
Cohesion: 0.07
Nodes (11): get_time_millis(), tud_video_commit_cb(), tud_video_frame_xfer_complete_cb(), usb_phy_init(), uvc_device_config(), uvc_device_deinit(), uvc_device_init(), uvc_reset_streaming_ep() (+3 more)

### Community 4 - "Expressions"
Cohesion: 0.07
Nodes (18): Entry, frames, name, pad, Expressions, header_, kFrameBytes, kHeaderBytes (+10 more)

### Community 5 - "Eyes"
Cohesion: 0.09
Nodes (13): Eyes, blinking_, blinkStartMs_, canvas_, drawnHeight_, drawnOffsetX_, drawnOffsetY_, lastUpdateMs_ (+5 more)

### Community 7 - "web.cpp"
Cohesion: 0.24
Nodes (14): stream_enabled(), add(), authorized(), enroll_handler(), forget_all_handler(), forget_handler(), index_handler(), mjpeg_handler() (+6 more)

### Community 8 - "usb_cam.cpp"
Cohesion: 0.15
Nodes (6): stream_set_uvc_active(), stream_wait_frame(), on_fb_get(), on_fb_return(), on_start(), on_stop()

### Community 9 - "EVE — Wiring Diagram (DRAFT)"
Cohesion: 0.15
Nodes (11): EVE — Main Board Pinout, Variant A: ESP32-S3 N16R8 (DevKitC-1), Variant B: classic ESP32 (ESP32-WROOM-32 DevKit), Vision board: Freenove ESP32-S3-WROOM CAM, 1. System overview, 2. Proposed Main board pin map: ESP32-S3 N16R8 variant, 2b. Proposed Main board pin map: classic ESP32 variant (ESP32-WROOM-32 DevKit), 3. Power wiring rules (+3 more)

### Community 10 - "VisionStatus"
Cohesion: 0.20
Nodes (9): vision_status(), VisionStatus, count, fps, name, present, similarity, x (+1 more)

### Community 12 - "EVE Vision firmware"
Cohesion: 0.29
Nodes (6): Build and flash, EVE Vision firmware, Ports on the Freenove board, Tuning (src/config.h), UART protocol, What it does

## Knowledge Gaps
- **46 isolated node(s):** `kMaxExpressions`, `kMaxFrames`, `name`, `frames`, `pad` (+41 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 136 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **6 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `FaceResult` connect `faces.cpp` to `link.cpp`?**
  _High betweenness centrality (0.046) - this node is a cross-community bridge._
- **Are the 9 inferred relationships involving `handle_line()` (e.g. with `faces_enroll_message()` and `faces_forget()`) actually correct?**
  _`handle_line()` has 9 INFERRED edges - model-reasoned connections that need verification._
- **What connects `kMaxExpressions`, `kMaxFrames`, `name` to the rest of the system?**
  _46 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `PARTLIST.md` be split into smaller, more focused modules?**
  _Cohesion score 0.07344632768361582 - nodes in this community are weakly interconnected._
- **Should `link.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.06533575317604355 - nodes in this community are weakly interconnected._
- **Should `faces.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.06282051282051282 - nodes in this community are weakly interconnected._
- **Should `usb_device_uvc.c` be split into smaller, more focused modules?**
  _Cohesion score 0.06543385490753911 - nodes in this community are weakly interconnected._