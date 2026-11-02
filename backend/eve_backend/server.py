"""WebSocket server the Main board connects to. Protocol: backend/README.md."""
import asyncio
import json
import logging
from importlib import resources

from websockets.asyncio.server import ServerConnection, serve

from .config import Settings
from .discovery import Announcer
from .providers import SAMPLE_RATE, Provider, make_provider

log = logging.getLogger(__name__)

AUDIO_FRAME_BYTES = SAMPLE_RATE * 2 // 10  # 100 ms


class Conversation:
    """One provider session, from the robot's "start" to its "end" (or disconnect)."""

    def __init__(self, robot: ServerConnection, provider: Provider):
        self._robot = robot
        self.provider = provider
        self._pump = asyncio.create_task(self._forward_events())

    async def _forward_events(self) -> None:
        try:
            async for kind, payload in self.provider.events():
                if kind == "audio":
                    # The robot's WebSocket library rejects large messages: send 100 ms per frame.
                    for i in range(0, len(payload), AUDIO_FRAME_BYTES):
                        await self._robot.send(payload[i:i + AUDIO_FRAME_BYTES])
                elif kind == "text":
                    log.info("EVE: %s", payload)
                    await self._robot.send(json.dumps({"t": "say", "text": payload}, ensure_ascii=False))
                elif kind == "call":
                    log.info("tool call: %s %s", payload["name"], payload["args"])
                    await self._robot.send(json.dumps({"t": "call", **payload}))
                else:
                    await self._robot.send(json.dumps({"t": kind}))
        except Exception:
            log.exception("provider stream failed")
            await self._robot.send(json.dumps({"t": "end"}))

    async def close(self) -> None:
        self._pump.cancel()
        await self.provider.close()


async def handle_robot(robot: ServerConnection, settings: Settings, instructions: str) -> None:
    log.info("robot connected from %s", robot.remote_address)
    conversation: Conversation | None = None
    expressions: list[str] = []  # from the robot's hello
    try:
        async for message in robot:
            if isinstance(message, bytes):
                if conversation is not None:
                    await conversation.provider.send_audio(message)
                continue
            event = json.loads(message)
            kind = event.get("t")
            if kind == "hello":
                expressions = event.get("expressions", [])
                log.info("robot expressions: %s", ", ".join(expressions) or "none")
            elif kind == "start" and conversation is None:
                try:
                    provider = make_provider(settings, instructions, expressions)
                    await provider.start()
                except Exception:
                    log.exception("could not start the provider")
                    await robot.send(json.dumps({"t": "end"}))
                    continue
                conversation = Conversation(robot, provider)
                log.info("conversation started (%s)", settings.provider)
            elif kind == "text" and conversation is not None:
                log.info("robot text: %s", event.get("text", ""))
                await conversation.provider.send_text(event.get("text", ""))
            elif kind == "result" and conversation is not None:
                log.info("tool result: %s", event.get("result"))
                await conversation.provider.send_tool_result(event["id"], event.get("result", {}))
            elif kind == "end" and conversation is not None:
                await conversation.close()
                conversation = None
                log.info("conversation ended")
    finally:
        if conversation is not None:
            await conversation.close()
        log.info("robot disconnected")


async def run(settings: Settings) -> None:
    instructions = resources.files(__package__).joinpath("persona.txt").read_text(encoding="utf-8")
    async with serve(lambda ws: handle_robot(ws, settings, instructions), settings.host, settings.port,
                     max_size=None) as server:
        log.info("listening on ws://%s:%d (provider: %s)", settings.host, settings.port, settings.provider)
        announcer = Announcer(settings.port)
        await announcer.start()
        try:
            await server.serve_forever()
        finally:
            await announcer.stop()
