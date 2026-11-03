# EVE backend

Bridges the Main board to a speech-to-speech provider (OpenAI Realtime by default). The API key lives only in `backend/.env`.

## Run

```powershell
cd backend
python -m pip install -r requirements.txt
copy ..\.env.example .env   # then fill in OPENAI_API_KEY and EVE_REALTIME_MODEL
python -m eve_backend
```

Set `EVE_PROVIDER=echo` to test the audio path without a key: every 3 s of robot audio is played back to the robot. The persona prompt is in `eve_backend/persona.txt`: health is the main topic (WHO guidance, no diagnosis, emergencies go to the local emergency number), everyday small talk is allowed, other topics are declined. The model answers from what it knows; it does not open who.int.

The laptop firewall must allow inbound TCP on `EVE_BACKEND_PORT` (8765) from the robot's network, and mDNS (UDP 5353). The backend announces itself on the network with mDNS (service `_eve._tcp`, needs the `zeroconf` package from requirements.txt), and the Main board finds it by itself, so no IP address has to be typed when the PC or the network changes. Where mDNS is blocked (some office and campus networks), the Main board uses its saved backend address instead: set it from the web dashboard ("Use this PC") or the setup page, or `BACKEND_HOST` in `firmware/main/src/secrets.h` until something is saved.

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
| `{"t":"hello","expressions":[...]}` | Sent on connect: what the robot offers (expression names for `set_expression`) |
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
| `{"t":"end"}` | The provider session failed; the robot should end the conversation |

## Robot tools

The model can call these on the Main board (declared in `eve_backend/providers.py`, run by `runTool` in `firmware/main/src/main.cpp`):

| Tool | Arguments | Robot does |
|---|---|---|
| `set_expression` | `name` (one of the robot's expressions) | Shows that expression for about 6 s, then the code-drawn eyes return |
| `move_head` | `yaw_deg` (-45 left … 45 right), `pitch_deg` (-25 down … 25 up), both optional | Enables the servo outputs and moves; the firmware clamps to those limits. Direction signs are not yet checked on the real head |
| `read_sensors` | none | Returns distance (mm, -1 = out of range), accelerometer and gyro, supply volts and current, touch pads, head angles |
| `set_lights` | `on` (bool), `color` (`#RRGGBB`), `brightness` (0-100 %), all optional | Lights both LED rings in one color, dims them or turns them off; a value left out keeps its setting (first default warm white, 50 %). 100 % is capped at half of full LED scale to keep the 5 V rail load near 0.7 A |
