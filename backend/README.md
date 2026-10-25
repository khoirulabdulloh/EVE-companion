# EVE backend

Bridges the Main board to a speech-to-speech provider (OpenAI Realtime by default). The API key lives only in `backend/.env`.

## Run

```powershell
cd backend
python -m pip install -r requirements.txt
copy ..\.env.example .env   # then fill in OPENAI_API_KEY and EVE_REALTIME_MODEL
python -m eve_backend
```

Set `EVE_PROVIDER=echo` to test the audio path without a key: every 3 s of robot audio is played back to the robot. The persona prompt is in `eve_backend/persona.txt`.

The laptop firewall must allow inbound TCP on `EVE_BACKEND_PORT` (8765) from the robot's network. The Main board finds the backend through `BACKEND_HOST` in `firmware/main/src/secrets.h`.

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
