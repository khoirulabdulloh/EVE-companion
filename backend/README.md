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
| `{"t":"start"}` | Open a provider session (one conversation) |
| binary | Microphone audio, only while a conversation is open |
| `{"t":"text","text":"..."}` | Typed message (serial `>text`); the reply comes back as audio |
| `{"t":"end"}` | Close the provider session |

Backend → robot

| Frame | Meaning |
|---|---|
| binary | Reply audio to play |
| `{"t":"interrupt"}` | The user started talking: drop reply audio still queued |
| `{"t":"say","text":"..."}` | What EVE is saying, as text (printed on the serial monitor) |
| `{"t":"done"}` | The reply is complete |
| `{"t":"end"}` | The provider session failed; the robot should end the conversation |
