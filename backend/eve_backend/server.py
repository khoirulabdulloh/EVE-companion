"""WebSocket server the Main board connects to. Protocol: backend/README.md."""
import asyncio
import json
import logging
import re
import time
from datetime import datetime
from importlib import resources

from websockets.asyncio.server import ServerConnection, serve

from .config import Settings
from .discovery import Announcer
from .providers import BACKEND_TOOLS, SAMPLE_RATE, Provider, make_provider
from .store import MemoryStore, NameStore, ProfileStore, TurnSettings

log = logging.getLogger(__name__)

AUDIO_FRAME_BYTES = SAMPLE_RATE * 2 // 10  # 100 ms
BACKEND_TOOL_NAMES = {tool["name"] for tool in BACKEND_TOOLS}
# The model sometimes says good night without calling the sleep tool, so EVE stayed awake. A reply that says
# good night with no sleep call in the last SLEEP_CALL_WINDOW_S makes the backend call sleep on the robot itself;
# the robot's result for AUTO_SLEEP_ID is not passed to the model.
GOOD_NIGHT = re.compile(r"\bgood ?night\b|\bsweet dreams\b|\bi[’']?ll (?:rest|sleep|take a nap) now\b", re.IGNORECASE)
AUTO_SLEEP_ID = "backend_auto_sleep"
SLEEP_CALL_WINDOW_S = 30


def part_of_day(hour: int) -> str:
    if 5 <= hour < 12:
        return "morning"
    if 12 <= hour < 17:
        return "afternoon"
    return "evening" if 17 <= hour < 21 else "night"


def local_time_line(now: datetime | None = None) -> str:
    now = now or datetime.now()
    return f"Local time now: {now.strftime('%A %d %B %Y, %H:%M')} ({part_of_day(now.hour)})."


def build_instructions(persona: str, robot_name: str, profile: ProfileStore, knowledge: str = "",
                       memory: MemoryStore | None = None) -> str:
    """persona.txt with {robot_name} filled in, the health knowledge, the local time, EVE's memory and what is
    remembered about the user."""
    parts = [persona.replace("{robot_name}", robot_name)]
    if knowledge:
        parts.append(knowledge)
    parts.append(local_time_line() + " Greet by the time of day (good morning, good afternoon, good evening; "
                 "at night a quiet hello), never by habit.")
    for summary in (memory.summary() if memory else "", profile.summary()):
        if summary:
            parts.append(summary)
    return "\n\n".join(parts)


def robot_note(text: str) -> str:
    """Notes from the robot in brackets (wake up, a face came into view) get the local time; Main <= 0.8.7
    asks for a "good morning" on every wake, so that becomes a greeting for the time of day."""
    if not text.startswith("("):
        return text
    text = text.replace("Say a short, sleepy good morning",
                        "Say a short, sleepy greeting that fits the time of day")
    return f"{text} ({local_time_line()})"


class Robot:
    """One connected robot: its name, the user profile, and the open conversation (if any)."""

    def __init__(self, ws: ServerConnection, persona: str, names: NameStore, profile: ProfileStore,
                 knowledge: str = "", memory: MemoryStore | None = None):
        self.ws = ws
        self.persona = persona
        self.names = names
        self.profile = profile
        self.knowledge = knowledge
        self.memory = memory or MemoryStore()
        self.conversation: "Conversation | None" = None

    def instructions(self) -> str:
        return build_instructions(self.persona, self.names.get(), self.profile, self.knowledge, self.memory)

    async def refresh(self) -> None:
        """Gives an open conversation the new name and profile at once (session.update)."""
        if self.conversation is not None:
            await self.conversation.provider.update_instructions(self.instructions())

    async def rename(self, name: str, tell_robot: bool) -> str:
        old = self.names.get()
        name = self.names.set(name)
        if name != old:
            log.info("robot name: %s", name)
            await self.refresh()
        if tell_robot:
            await self.ws.send(json.dumps({"t": "name", "name": name}, ensure_ascii=False))
        return name

    async def name_from_robot(self, raw) -> None:
        """The robot's own name (hello, serial #name). Sent back only if cleaning changed it."""
        try:
            name = await self.rename(raw, tell_robot=False)
        except ValueError:
            name = self.names.get()
        if name != raw:
            await self.ws.send(json.dumps({"t": "name", "name": name}, ensure_ascii=False))

    async def update_profile(self, fields: dict) -> list[str]:
        changed = self.profile.update(fields)
        log.info("profile updated: fields=%s", changed)  # never the values: personal health data
        if changed:
            await self.refresh()
        return changed

    async def clear_profile(self) -> None:
        self.profile.clear()
        log.info("profile cleared")
        await self.refresh()

    async def run_tool(self, name: str, args: dict) -> dict:
        """The tools in BACKEND_TOOLS. The result goes to the model only, never to the log."""
        try:
            if name == "set_robot_name":
                return {"ok": True, "name": await self.rename(args.get("name", ""), tell_robot=True)}
            if name == "update_user_profile":
                return {"ok": True, "saved": await self.update_profile(args)}
            if name == "remember":
                line = self.memory.add(args.get("note", ""))
                log.info("memory: note saved")  # never the text: it may hold health data
                await self.refresh()
                return {"ok": True, "saved": line}
            if name == "forget_memory":
                removed = self.memory.forget(args.get("words", ""))
                log.info("memory: %d note(s) removed", removed)
                if removed:
                    await self.refresh()
                return {"ok": True, "removed": removed}
            if name == "get_user_profile":
                return {"ok": True, "profile": self.profile.get()}
            if name == "clear_user_profile":
                await self.clear_profile()
                return {"ok": True}
        except ValueError as e:
            return {"error": str(e)}
        return {"error": "unknown tool"}

    async def on_profile_message(self, event: dict) -> None:
        """{"t":"profile","op":"get"|"clear"|"set","field":..,"value":..} from the robot (serial #profile)."""
        op = event.get("op", "get")
        reply: dict = {"t": "profile"}
        try:
            if op == "set":
                reply["saved"] = await self.update_profile({event.get("field", ""): event.get("value")})
            elif op == "clear":
                await self.clear_profile()
                reply["cleared"] = True
            elif op != "get":
                raise ValueError("use get, set or clear")
        except ValueError as e:
            reply["error"] = str(e)
        reply["profile"] = self.profile.get()
        await self.ws.send(json.dumps(reply, ensure_ascii=False))


class Conversation:
    """One provider session, from the robot's "start" to its "end" (or disconnect)."""

    def __init__(self, robot: Robot, provider: Provider, can_sleep: bool):
        self._owner = robot
        self._robot = robot.ws
        self.provider = provider
        self._can_sleep = can_sleep  # the robot offers the sleep tool
        self._said_good_night = False  # in the reply now streaming
        self._last_sleep_call = 0.0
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
                    if GOOD_NIGHT.search(payload):
                        self._said_good_night = True
                    await self._robot.send(json.dumps({"t": "say", "text": payload}, ensure_ascii=False))
                elif kind == "call" and payload["name"] in BACKEND_TOOL_NAMES:
                    log.info("tool call: %s (backend)", payload["name"])  # arguments may hold health data
                    result = await self._owner.run_tool(payload["name"], payload["args"])
                    await self.provider.send_tool_result(payload["id"], result)
                elif kind == "call":
                    log.info("tool call: %s %s", payload["name"], payload["args"])
                    if payload["name"] == "sleep":
                        self._last_sleep_call = time.monotonic()
                    await self._robot.send(json.dumps({"t": "call", **payload}))
                else:
                    if kind == "done":
                        await self._sleep_if_said_good_night()
                    await self._robot.send(json.dumps({"t": kind}))
        except Exception:
            log.exception("provider stream failed")
            await self._robot.send(json.dumps({"t": "end"}))

    async def _sleep_if_said_good_night(self) -> None:
        said, self._said_good_night = self._said_good_night, False
        if said and self._can_sleep and time.monotonic() - self._last_sleep_call > SLEEP_CALL_WINDOW_S:
            log.info("EVE said good night without the sleep tool: calling sleep on the robot")
            self._last_sleep_call = time.monotonic()
            await self._robot.send(json.dumps({"t": "call", "id": AUTO_SLEEP_ID, "name": "sleep", "args": {}}))

    async def close(self) -> None:
        self._pump.cancel()
        await self.provider.close()


async def handle_robot(ws: ServerConnection, settings: Settings, persona: str, names: NameStore,
                       profile: ProfileStore, knowledge: str = "") -> None:
    log.info("robot connected from %s", ws.remote_address)
    robot = Robot(ws, persona, names, profile, knowledge)
    expressions: list[str] = []  # from the robot's hello
    try:
        async for message in ws:
            conversation = robot.conversation
            if isinstance(message, bytes):
                if conversation is not None:
                    await conversation.provider.send_audio(message)
                continue
            event = json.loads(message)
            kind = event.get("t")
            if kind == "hello":
                expressions = event.get("expressions", [])
                log.info("robot expressions: %s", ", ".join(expressions) or "none")
                # The robot keeps its name in flash and is the source of truth; older firmware sends none.
                if "name" in event:
                    await robot.name_from_robot(event["name"])
            elif kind == "name":
                await robot.name_from_robot(event.get("name", ""))
            elif kind == "profile":
                await robot.on_profile_message(event)
            elif kind == "start" and conversation is None:
                try:
                    turn = TurnSettings().get()  # read each time: the dashboard may have changed it
                    provider = make_provider(settings, robot.instructions(), expressions, turn)
                    await provider.start()
                except Exception:
                    log.exception("could not start the provider")
                    await ws.send(json.dumps({"t": "end"}))
                    continue
                robot.conversation = Conversation(robot, provider, "sleepy" in expressions)
                log.info("conversation started (%s, turn %s)", settings.provider, turn)
            elif kind == "text" and conversation is not None:
                text = robot_note(event.get("text", ""))
                log.info("robot text: %s", text)
                await conversation.provider.send_text(text)
            elif kind == "result" and event.get("id") == AUTO_SLEEP_ID:
                log.info("auto sleep result: %s", event.get("result"))
            elif kind == "result" and conversation is not None:
                log.info("tool result: %s", event.get("result"))
                await conversation.provider.send_tool_result(event["id"], event.get("result", {}))
            elif kind == "end" and conversation is not None:
                robot.conversation = None
                await conversation.close()
                log.info("conversation ended")
    finally:
        if robot.conversation is not None:
            await robot.conversation.close()
        log.info("robot disconnected")


async def run(settings: Settings) -> None:
    persona = resources.files(__package__).joinpath("persona.txt").read_text(encoding="utf-8")
    knowledge = resources.files(__package__).joinpath("knowledge.md").read_text(encoding="utf-8").strip()
    names, profile = NameStore(), ProfileStore()
    log.info("robot name: %s", names.get())
    async with serve(lambda ws: handle_robot(ws, settings, persona, names, profile, knowledge), settings.host,
                     settings.port,
                     max_size=None) as server:
        log.info("listening on ws://%s:%d (provider: %s)", settings.host, settings.port, settings.provider)
        announcer = Announcer(settings.port)
        await announcer.start()
        try:
            await server.serve_forever()
        finally:
            await announcer.stop()
