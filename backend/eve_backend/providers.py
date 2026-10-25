"""Speech-to-speech providers behind one interface, so the LLM can be swapped by config.

Audio in both directions is 16-bit little-endian mono PCM at 24 kHz.
A provider yields events as (kind, payload) tuples:
  ("audio", bytes)     a chunk of reply audio
  ("interrupt", None)  the user started talking: drop any reply audio still queued
  ("done", None)       the reply is complete
  ("text", str)        what EVE said, as text (OpenAI transcript of the reply audio)
"""
import asyncio
import base64
import json
import logging
from typing import AsyncIterator, Protocol

from websockets.asyncio.client import connect

from .config import Settings

log = logging.getLogger(__name__)

SAMPLE_RATE = 24000
Event = tuple[str, bytes | str | None]


class Provider(Protocol):
    async def start(self) -> None: ...
    async def send_audio(self, pcm: bytes) -> None: ...
    async def send_text(self, text: str) -> None: ...
    def events(self) -> AsyncIterator[Event]: ...
    async def close(self) -> None: ...


class OpenAIRealtime:
    """OpenAI Realtime API over WebSocket, server-side voice activity detection."""

    URL = "wss://api.openai.com/v1/realtime?model={model}"

    def __init__(self, settings: Settings, instructions: str):
        if not settings.openai_api_key or not settings.realtime_model:
            raise ValueError("OPENAI_API_KEY and EVE_REALTIME_MODEL must be set in backend/.env")
        self._settings = settings
        self._instructions = instructions
        self._ws = None

    async def start(self) -> None:
        self._ws = await connect(
            self.URL.format(model=self._settings.realtime_model),
            additional_headers={"Authorization": f"Bearer {self._settings.openai_api_key}"},
            max_size=None,
        )
        pcm = {"type": "audio/pcm", "rate": SAMPLE_RATE}
        await self._send({
            "type": "session.update",
            "session": {
                "type": "realtime",
                "instructions": self._instructions,
                "audio": {
                    # Threshold above the 0.5 default: room noise and speaker echo triggered replies.
                    "input": {"format": pcm, "turn_detection": {"type": "server_vad", "threshold": 0.6}},
                    "output": {"format": pcm},
                },
            },
        })

    async def _send(self, event: dict) -> None:
        await self._ws.send(json.dumps(event))

    async def send_audio(self, pcm: bytes) -> None:
        await self._send({"type": "input_audio_buffer.append", "audio": base64.b64encode(pcm).decode()})

    async def send_text(self, text: str) -> None:
        await self._send({
            "type": "conversation.item.create",
            "item": {"type": "message", "role": "user", "content": [{"type": "input_text", "text": text}]},
        })
        await self._send({"type": "response.create"})

    async def events(self) -> AsyncIterator[Event]:
        async for message in self._ws:
            event = json.loads(message)
            kind = event.get("type")
            if kind == "response.output_audio.delta":
                yield "audio", base64.b64decode(event["delta"])
            elif kind == "response.output_audio_transcript.done":
                yield "text", event.get("transcript", "")
            elif kind == "input_audio_buffer.speech_started":
                yield "interrupt", None
            elif kind == "response.done":
                yield "done", None
            elif kind == "error":
                log.error("openai: %s", event.get("error"))

    async def close(self) -> None:
        if self._ws is not None:
            await self._ws.close()


class Echo:
    """Bench test without an API key: records 3 s of robot audio, then plays it back."""

    CHUNK_BYTES = SAMPLE_RATE * 2 * 3

    def __init__(self):
        self._buffer = bytearray()
        self._queue: asyncio.Queue[Event] = asyncio.Queue()

    async def start(self) -> None:
        pass

    async def send_audio(self, pcm: bytes) -> None:
        self._buffer += pcm
        if len(self._buffer) >= self.CHUNK_BYTES:
            await self._queue.put(("audio", bytes(self._buffer)))
            await self._queue.put(("done", None))
            self._buffer.clear()

    async def send_text(self, text: str) -> None:
        log.info("echo: ignoring text %r", text)

    async def events(self) -> AsyncIterator[Event]:
        while True:
            yield await self._queue.get()

    async def close(self) -> None:
        pass


def make_provider(settings: Settings, instructions: str) -> Provider:
    if settings.provider == "openai":
        return OpenAIRealtime(settings, instructions)
    if settings.provider == "echo":
        return Echo()
    raise ValueError(f"unknown EVE_PROVIDER: {settings.provider!r}")
