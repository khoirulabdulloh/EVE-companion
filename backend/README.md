# EVE backend

Bridges the Main board to a speech-to-speech provider (OpenAI Realtime by default). The API key lives only in `backend/.env`.

## Run

```powershell
cd backend
python -m pip install -r requirements.txt
copy ..\.env.example .env   # then fill in OPENAI_API_KEY and EVE_REALTIME_MODEL
python -m eve_backend
```

Other ways to start it (Windows): `START_BACKEND.bat` (this window), `START_DASHBOARD.bat` (starts it hidden when nothing listens on port 8765; log in `backend/logs/backend.log`; Start, Stop and Restart on the dashboard's WiFi page), or at every logon: double-click `INSTALL_AUTOSTART.bat` once per PC (Task Scheduler task "EVE Backend", restarts it after a crash; runs `tools\install_backend_autostart.ps1`), remove with `UNINSTALL_AUTOSTART.bat`. On a new PC, `SETUP_PC_BARU.bat` checks Python, installs the packages, creates `backend\.env` from `.env.example` (you fill in the key), asks whether to install the autostart and starts the dashboard.

Set `EVE_PROVIDER=echo` to test the audio path without a key: every 3 s of robot audio is played back to the robot. The persona prompt is in `eve_backend/persona.txt`: health is the main topic (WHO guidance, no diagnosis, emergencies go to the local emergency number), everyday small talk is allowed, other topics are declined. The model answers from what it knows; it does not open who.int.

The laptop firewall must allow inbound TCP on `EVE_BACKEND_PORT` (8765) from the robot's network, and mDNS (UDP 5353). The backend announces itself on the network with mDNS (service `_eve._tcp`, needs the `zeroconf` package from requirements.txt), and the Main board finds it by itself, so no IP address has to be typed when the PC or the network changes. It announces only the address of the adapter with the default route (not Hyper-V, WSL or VPN adapters), checks it every 10 s and announces again when the PC joins another network, so the backend need not be restarted. Once the Main board has connected through mDNS it keeps that address as its saved one. Where mDNS is blocked (some office and campus networks), the Main board uses its saved backend address instead: set it from the web dashboard ("Use this PC") or the setup page, or `BACKEND_HOST` in `firmware/main/src/secrets.h` until something is saved.

## Direct mode (Main 0.9.0+, no backend)

When no backend is connected, the Main board can talk to the OpenAI Realtime API by itself (PLAN.md D15). Save a key on the robot from the dashboard (WiFi page, "OpenAI direct mode", USB only) or over USB serial:

```
#openai {"key":"sk-...","model":"gpt-realtime-mini"}
#openai                       shows {key_set, key_end, model, mode}; never the key
#openai {"key":""}            direct mode off
```

The key is stored in flash (NVS `oai`), not in code, and is only sent to `api.openai.com` after its certificate is checked (`firmware/main/src/openai_ca.h`). Anyone holding the board could read the flash, so use a key made for EVE alone with a hard monthly spend limit. In direct mode EVE has her persona (`firmware/main/src/direct_persona.h`), local time (UTC+4 by NTP) and the robot tools (lights, volume, head, sensors, faces, sleep), but no memory of people and no health knowledge file: those live in the backend. A backend that is connected always wins.

## WiFi setup page (Main board)

The Main board keeps up to 5 WiFi networks and a fallback backend address in flash. It joins the strongest saved network in range, so each network is entered only once. The easiest way to add one is the web dashboard over USB (`dashboard/`, WiFi page: scan, pick, password, Save and connect); it also sends the network to the Vision board. The setup page below does the same without a cable. To open it, send `n` on the serial monitor or hold touch pad 2 for 5 s (the C5 Main board has no pad 2 since 2026-10-26). The page also opens by itself when nothing is saved, or when none of the saved networks comes up (15 s each). The robot then opens its own network `EVE-Setup` (password `eve-setup`, or `SETUP_AP_PASS` in `secrets.h`). Join it from a phone or laptop and open `http://192.168.4.1/` (most phones show the page by themselves). Fill in the WiFi name and password (the backend PC address is optional), then press Save; the robot adds the network, restarts and joins it.

- Home WiFi (WPA2/WPA3-Personal): leave Username empty.
- Office or campus WiFi (WPA2-Enterprise, PEAP): fill in Username and Password; Identity is optional (some networks want an anonymous outer identity). The server certificate is not checked, so only use this on networks you trust.
- The page never shows the saved password; leave the field empty to keep it.
- The page is plain HTTP on the robot's own network. If nobody joins it for 10 min, the robot restarts and tries the saved WiFi again.

Bluetooth setup from a phone app is planned; it will write the same settings.

## Robot protocol (WebSocket, `ws://<host>:8765`)

Audio in both directions: binary frames, 16-bit little-endian mono PCM at 24 kHz.

Robot → backend

| Frame | Meaning |
|---|---|
| `{"t":"hello","name":"EVE","expressions":[...]}` | Sent on connect: the robot's name (kept in its flash, the source of truth) and what it offers (expression names for `set_expression`) |
| `{"t":"name","name":"..."}` | The robot was renamed (serial `#name`) |
| `{"t":"profile","op":"get\|clear\|set","field":"..","value":".."}` | Serial `#profile`: read, delete or change one profile field |
| `{"t":"start"}` | Open a provider session (one conversation) |
| binary | Microphone audio, only while a conversation is open |
| `{"t":"text","text":"..."}` | Typed message (serial `>text`); the reply comes back as audio |
| `{"t":"result","id":"...","result":{...}}` | Outcome of a tool call (`{"ok":true,...}` or `{"error":"..."}`) |
| `{"t":"end"}` | Close the provider session |

Backend → robot

| Frame | Meaning |
|---|---|
| binary | Reply audio to play |
| `{"t":"interrupt"}` | The user started talking: drop reply audio still queued |
| `{"t":"say","text":"..."}` | What EVE is saying, as text (printed on the serial monitor) |
| `{"t":"call","id":"...","name":"...","args":{...}}` | The model calls a tool on the robot body (below); the robot answers with `result` |
| `{"t":"done"}` | The reply is complete |
| `{"t":"name","name":"..."}` | The model renamed the robot (`set_robot_name`); the robot saves it in flash |
| `{"t":"profile","profile":{...},"saved":[...],"cleared":true,"error":".."}` | Answer to a `profile` message (printed by the robot as `@profile`) |
| `{"t":"end"}` | The provider session failed; the robot should end the conversation |

## Robot tools

The model can call these on the Main board (declared in `eve_backend/providers.py`, run by `runTool` in `firmware/main/src/main.cpp`):

| Tool | Arguments | Robot does |
|---|---|---|
| `set_volume` | `step` (`up`/`down`, 15 % a notch) or `percent` (0-100) | Speaker volume, kept in flash (Main 0.8.7+, default 100 = loudest; also `#volume`) |
| `sleep` | none (offered when the robot has a `sleepy` expression) | Shows the sleeping face, ends the conversation once the good-night reply has played, and ignores faces, with no time limit, until touch pad 1, a typed message (dashboard chat) or sustained voice on the mic wakes EVE (she then says a short good morning). Main 0.8.6 also falls asleep by itself after the idle timeout (`#sleep`, default 5 min). If the model says good night without calling `sleep`, the backend calls it on the robot itself (id `backend_auto_sleep`, result not passed to the model) |
| `set_expression` | `name` (one of the robot's expressions), `seconds` (optional, 1 to 600, default 6) | Shows that expression for that long, then the automatic faces return (OLED: curious while listening, talking while EVE speaks, code-drawn eyes when idle). `neutral` ends a hold at once |
| `move_head` | `yaw_deg` (-45 left … 45 right), `pitch_deg` (-25 down … 25 up), both optional | Enables the servo outputs and moves; the firmware clamps to those limits. Direction signs are not yet checked on the real head |
| `read_sensors` | none | Returns distance (mm, -1 = out of range), accelerometer and gyro, supply volts and current, touch pads, head angles |
| `set_lights` | `on` (bool), `color` (`#RRGGBB`), `brightness` (0-100 %), all optional | Lights both LED rings in one color, dims them or turns them off; a value left out keeps its setting (first default warm white, 50 %). 100 % is capped at half of full LED scale to keep the 5 V rail load near 0.7 A. Main 0.8.7+: the rings follow EVE's face and voice by themselves (mood lights, `#mood`); a `set_lights` call takes them over until one with `auto: true`. Main 0.8.9+: after power-up the rings turn green once WiFi and the backend are connected (ready light) and stay green until a `set_lights` call or `#mood` change |

## Name and user profile (backend tools)

The backend runs these tools itself (`BACKEND_TOOLS` in `eve_backend/providers.py`, `Robot.run_tool` in `server.py`); they never reach the robot:

| Tool | Arguments | Backend does |
|---|---|---|
| `set_robot_name` | `name` (up to 24 characters, control characters dropped) | Saves it in `backend/data/robot.json`, sends `{"t":"name"}` to the robot (saved in its flash), and updates the live session instructions so it answers to the new name at once |
| `update_user_profile` | `name`, `age` (1-120), `health_notes`, `mood` (cheerful, gloomy, anxious, tired, neutral, other), `mood_note`; all optional, empty string forgets a field | Saves `backend/data/profile.json` with `updated_at`. The persona tells EVE to ask for consent first, above all for health notes and mood |
| `get_user_profile` | none | Returns the saved profile to the model |
| `clear_user_profile` | none | Deletes `profile.json`; only on the person's explicit request |
| `remember` | `note` (up to 300 characters) | Adds a dated `- ` line to `backend/data/memory.md` (git-ignored, max 6000 characters), EVE's long-term memory, like a CLAUDE.md for her; she asks before saving anything personal or about health. The log says only `memory: note saved` |
| `forget_memory` | `words` | Removes every memory line containing these words |

What goes into the session instructions, in order: `persona.txt`, `knowledge.md` (health self-care for common minor problems, red flags for a doctor or the emergency number; edit it to change what EVE knows), the laptop's local date and time (EVE greets by the time of day; bracketed notes from the robot such as the wake note also get the time), `memory.md`, the profile summary. Turn taking (how long EVE waits before answering) is `backend/data/settings.json` `"turn"`: `mode` `server` (server VAD: `silence_ms`, default 1200, and `threshold`, default 0.6) or `semantic` (semantic VAD, `eagerness` low/medium/high/auto). Memory and turn taking are edited on the dashboard's Name & profile page (served by `tools/dashboard_server.py`, `/api/memory` and `/api/turn`, localhost only) and read again at every conversation start, so no restart is needed.

`persona.txt` uses `{robot_name}`; a short profile summary is appended to the instructions at the start of each conversation and after every change (`session.update`). `backend/data/` is git-ignored. The backend log only says `profile updated: fields=[...]`, never the values, but the conversation transcript lines (`EVE: ...`, `robot text: ...`) can still contain what was said. Serial: `#name`, `#name <text>`, `#profile`, `#profile clear`, `#profile set <field> <value>` (see `dashboard/README.md`). Tests: `python -m unittest discover tests` in `backend/`.
