"""Speech-to-speech providers behind one interface, so the LLM can be swapped by config.

Audio in both directions is 16-bit little-endian mono PCM at 24 kHz.
A provider yields events as (kind, payload) tuples:
  ("audio", bytes)     a chunk of reply audio
  ("interrupt", None)  the user started talking: drop any reply audio still queued
  ("done", None)       the reply is complete
  ("text", str)        what EVE said, as text (OpenAI transcript of the reply audio)
  ("call", dict)       the model calls a robot tool: {"id", "name", "args"}; answer with send_tool_result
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
Event = tuple[str, bytes | str | dict | None]


class Provider(Protocol):
    async def start(self) -> None: ...
    async def send_audio(self, pcm: bytes) -> None: ...
    async def send_text(self, text: str) -> None: ...
    async def send_tool_result(self, call_id: str, result: dict) -> None: ...
    async def update_instructions(self, instructions: str) -> None: ...
    def events(self) -> AsyncIterator[Event]: ...
    async def close(self) -> None: ...


def robot_tools(expressions: list[str]) -> list[dict]:
    """Tools the model can call on the robot body. The Main board runs them (runTool in main.cpp)."""
    tools = [
        {
            "type": "function",
            "name": "move_head",
            "description": "Turn your head. yaw_deg: -45 (your left) to 45 (your right), 0 = straight ahead. "
                           "pitch_deg: -25 (down) to 25 (up). A value you leave out keeps its current angle.",
            "parameters": {
                "type": "object",
                "properties": {"yaw_deg": {"type": "number"}, "pitch_deg": {"type": "number"}},
            },
        },
        {
            "type": "function",
            "name": "read_sensors",
            "description": "Read your body sensors: distance to the nearest object in front of you in mm "
                           "(-1 = nothing within about 2 m), accelerometer (g) and gyro (deg/s) of your body, "
                           "supply voltage and current, your two touch pads, and your current head angles.",
            "parameters": {"type": "object", "properties": {}},
        },
        {
            "type": "function",
            "name": "set_lights",
            "description": "Control your LED rings. By themselves they follow your face and voice (a color "
                           "for each mood). Only call this when the person asks for a light: turn them on or off, "
                           "set a color, dim or brighten them; your lights then stay that way until you call it "
                           "with auto true, which hands them back to your moods. color: '#RRGGBB'. brightness: 0 "
                           "to 100 percent. A value you leave out keeps its current setting.",
            "parameters": {
                "type": "object",
                "properties": {
                    "auto": {"type": "boolean"},
                    "on": {"type": "boolean"},
                    "color": {"type": "string", "pattern": "^#[0-9a-fA-F]{6}$"},
                    "brightness": {"type": "number", "minimum": 0, "maximum": 100},
                },
            },
        },
    ]
    tools.append({
        "type": "function",
        "name": "set_volume",
        "description": "Change your speaker volume when the person asks you to speak louder or quieter, or "
                       "for a level. step 'up' or 'down' changes it by a notch; percent sets it, 0 to 100 "
                       "(100 = your loudest). Answer at the new volume.",
        "parameters": {
            "type": "object",
            "properties": {
                "step": {"type": "string", "enum": ["up", "down"]},
                "percent": {"type": "number", "minimum": 0, "maximum": 100},
            },
        },
    })
    if "sleepy" in expressions:
        tools.append({
            "type": "function",
            "name": "sleep",
            "description": "Go to sleep. Call it every time the person tells you to sleep, rest or take a "
                           "nap, or says good night: saying good night alone does not put you to sleep, and "
                           "set_expression 'sleepy' is only a look, not sleep. Your screen shows a sleeping face "
                           "and you stop listening once your reply ends, until a touch on your touch pad, a typed "
                           "message or the person calling you wakes you. Say good night in a few words.",
            "parameters": {"type": "object", "properties": {}},
        })
    if expressions:
        tools.append({
            "type": "function",
            "name": "set_expression",
            "description": "Show a facial expression on your face screen, to match your mood or because the "
                           "person asked for one. It replaces your automatic faces (curious while you listen, "
                           "talking while you speak) until it ends; 'neutral' ends it at once and brings them back. "
                           "seconds: how long to hold it, default 6, up to 600.",
            "parameters": {
                "type": "object",
                "properties": {
                    "name": {"type": "string", "enum": expressions},
                    "seconds": {"type": "number", "minimum": 1, "maximum": 600},
                },
                "required": ["name"],
            },
        })
    return tools


# Tools the backend runs itself (server.py), not the robot: the robot's name and the user profile.
BACKEND_TOOLS = [
    {
        "type": "function",
        "name": "set_robot_name",
        "description": "Change your own name, when the person clearly asks to call you something else. "
                       "You answer to the new name from then on.",
        "parameters": {
            "type": "object",
            "properties": {"name": {"type": "string", "maxLength": 24}},
            "required": ["name"],
        },
    },
    {
        "type": "function",
        "name": "update_user_profile",
        "description": "Remember facts about the person you live with: their name, age, health notes they "
                       "share, and their mood. Only call it after they agreed that you remember it. "
                       "Give only the fields to change; an empty string forgets that field.",
        "parameters": {
            "type": "object",
            "properties": {
                "name": {"type": "string", "maxLength": 40},
                "age": {"type": "integer", "minimum": 1, "maximum": 120},
                "health_notes": {"type": "string", "maxLength": 500,
                                 "description": "Short notes in their own words, e.g. 'mild asthma, walks daily'."},
                "mood": {"type": "string", "enum": ["cheerful", "gloomy", "anxious", "tired", "neutral", "other"]},
                "mood_note": {"type": "string", "maxLength": 120, "description": "Their mood in a few words."},
            },
        },
    },
    {
        "type": "function",
        "name": "remember",
        "description": "Save a short note in your long-term memory (memory.md), to know it in later "
                       "conversations: something the person taught you, a preference, a routine, a reminder "
                       "they want. Ask first for anything personal or about health, and save only after they "
                       "agree. One fact per note, in a few words.",
        "parameters": {
            "type": "object",
            "properties": {"note": {"type": "string", "maxLength": 300}},
            "required": ["note"],
        },
    },
    {
        "type": "function",
        "name": "forget_memory",
        "description": "Delete notes from your long-term memory: every note containing these words. Use it when "
                       "the person asks you to forget something, or when a note is wrong or out of date.",
        "parameters": {
            "type": "object",
            "properties": {"words": {"type": "string", "maxLength": 300}},
            "required": ["words"],
        },
    },
    {
        "type": "function",
        "name": "get_user_profile",
        "description": "Read what you remember about the person (name, age, health notes, mood).",
        "parameters": {"type": "object", "properties": {}},
    },
    {
        "type": "function",
        "name": "clear_user_profile",
        "description": "Delete everything you remember about the person. Only when they explicitly ask you "
                       "to forget or delete it.",
        "parameters": {"type": "object", "properties": {}},
    },
]


class OpenAIRealtime:
    """OpenAI Realtime API over WebSocket, server-side voice activity detection."""

    URL = "wss://api.openai.com/v1/realtime?model={model}"

    def __init__(self, settings: Settings, instructions: str, tools: list[dict], turn: dict | None = None):
        if not settings.openai_api_key or not settings.realtime_model:
            raise ValueError("OPENAI_API_KEY and EVE_REALTIME_MODEL must be set in backend/.env")
        self._settings = settings
        self._instructions = instructions
        self._tools = tools
        self._turn = turn or {"mode": "server", "silence_ms": 1200, "threshold": 0.6}
        self._ws = None
        # A tool result needs a new response.create, but only once the response that made the call is done.
        self._responding = False
        self._reply_pending = False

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
                "tools": self._tools,
                "tool_choice": "auto",
                "audio": {
                    "input": {"format": pcm, "turn_detection": self._turn_detection()},
                    "output": {"format": pcm},
                },
            },
        })

    def _turn_detection(self) -> dict:
        """From settings.json "turn" (dashboard). server_vad: threshold above the 0.5 default (room noise and
        speaker echo triggered replies), silence_ms above the 500 default (EVE answered mid-sentence)."""
        t = self._turn
        if t.get("mode") == "semantic":
            return {"type": "semantic_vad", "eagerness": t.get("eagerness", "low")}
        return {"type": "server_vad", "threshold": t.get("threshold", 0.6),
                "silence_duration_ms": t.get("silence_ms", 1200), "prefix_padding_ms": 300}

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

    async def send_tool_result(self, call_id: str, result: dict) -> None:
        await self._send({
            "type": "conversation.item.create",
            "item": {"type": "function_call_output", "call_id": call_id, "output": json.dumps(result)},
        })
        if self._responding:
            self._reply_pending = True
        else:
            await self._send({"type": "response.create"})

    async def update_instructions(self, instructions: str) -> None:
        self._instructions = instructions
        await self._send({"type": "session.update", "session": {"type": "realtime", "instructions": instructions}})

    async def events(self) -> AsyncIterator[Event]:
        async for message in self._ws:
            event = json.loads(message)
            kind = event.get("type")
            if kind == "response.output_audio.delta":
                yield "audio", base64.b64decode(event["delta"])
            elif kind == "response.output_audio_transcript.done":
                yield "text", event.get("transcript", "")
            elif kind == "response.function_call_arguments.done":
                yield "call", {"id": event["call_id"], "name": event["name"],
                               "args": json.loads(event.get("arguments") or "{}")}
            elif kind == "input_audio_buffer.speech_started":
                yield "interrupt", None
            elif kind == "response.created":
                self._responding = True
            elif kind == "response.done":
                self._responding = False
                if self._reply_pending:
                    self._reply_pending = False
                    await self._send({"type": "response.create"})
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

    async def send_tool_result(self, call_id: str, result: dict) -> None:
        pass

    async def update_instructions(self, instructions: str) -> None:
        pass

    async def events(self) -> AsyncIterator[Event]:
        while True:
            yield await self._queue.get()

    async def close(self) -> None:
        pass


def make_provider(settings: Settings, instructions: str, expressions: list[str], turn: dict | None = None) -> Provider:
    if settings.provider == "openai":
        return OpenAIRealtime(settings, instructions, robot_tools(expressions) + BACKEND_TOOLS, turn)
    if settings.provider == "echo":
        return Echo()
    raise ValueError(f"unknown EVE_PROVIDER: {settings.provider!r}")
