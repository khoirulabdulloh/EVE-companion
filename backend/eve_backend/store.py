"""Local files for the robot's name and the user profile (backend/data/, git-ignored).

The profile holds personal health data: it stays on this PC, is never logged (only the names of the
fields that changed), and can be deleted with clear_user_profile or `#profile clear`.
"""
import json
import os
import re
from datetime import datetime, timezone
from pathlib import Path

DATA_DIR = Path(__file__).resolve().parent.parent / "data"

DEFAULT_ROBOT_NAME = "EVE"
MAX_ROBOT_NAME = 24
MOODS = ("cheerful", "gloomy", "anxious", "tired", "neutral", "other")
# Profile fields and their length limits (age is a number).
TEXT_LIMITS = {"name": 40, "health_notes": 500, "mood_note": 120}
PROFILE_FIELDS = ("name", "age", "health_notes", "mood", "mood_note")

_CONTROL = re.compile(r"[\x00-\x1f\x7f-\x9f]")


def clean_text(value, limit: int) -> str:
    """Drops control characters, joins whitespace, cuts to `limit` characters."""
    text = _CONTROL.sub(" ", str(value))
    return " ".join(text.split())[:limit].strip()


def _read(path: Path) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def _write(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
    os.replace(tmp, path)


class NameStore:
    def __init__(self, path: Path = DATA_DIR / "robot.json"):
        self._path = path
        self._name = clean_text(_read(path).get("name", ""), MAX_ROBOT_NAME) or DEFAULT_ROBOT_NAME

    def get(self) -> str:
        return self._name

    def set(self, name) -> str:
        """Saves and returns the cleaned name; ValueError when nothing is left."""
        cleaned = clean_text(name, MAX_ROBOT_NAME)
        if not cleaned:
            raise ValueError("the name is empty")
        if cleaned != self._name:
            self._name = cleaned
            _write(self._path, {"name": cleaned})
        return cleaned


class ProfileStore:
    def __init__(self, path: Path = DATA_DIR / "profile.json"):
        self._path = path
        self._profile = {k: v for k, v in _read(path).items() if k in PROFILE_FIELDS + ("updated_at",)}

    def get(self) -> dict:
        return dict(self._profile)

    def update(self, fields: dict) -> list[str]:
        """Sets the given fields (None or "" removes one). Returns the names of the fields that changed.
        ValueError on a bad value; nothing is saved then."""
        new = dict(self._profile)
        for key, value in fields.items():
            if key not in PROFILE_FIELDS:
                raise ValueError(f"unknown field {key!r} (use {', '.join(PROFILE_FIELDS)})")
            if value is None or (isinstance(value, str) and not value.strip()):
                new.pop(key, None)
            elif key == "age":
                try:
                    age = int(float(value))
                except (TypeError, ValueError):
                    raise ValueError("age must be a number") from None
                if not 1 <= age <= 120:
                    raise ValueError("age must be 1 to 120")
                new[key] = age
            elif key == "mood":
                mood = str(value).strip().lower()
                if mood not in MOODS:
                    raise ValueError(f"mood must be one of {', '.join(MOODS)}")
                new[key] = mood
            else:
                new[key] = clean_text(value, TEXT_LIMITS[key])
        changed = [k for k in PROFILE_FIELDS if new.get(k) != self._profile.get(k)]
        if changed:
            new["updated_at"] = datetime.now(timezone.utc).isoformat(timespec="seconds")
            self._profile = new
            _write(self._path, new)
        return changed

    def clear(self) -> None:
        self._profile = {}
        try:
            self._path.unlink()
        except FileNotFoundError:
            pass

    def summary(self) -> str:
        """A few lines for the session instructions; empty when nothing is saved."""
        p = self._profile
        lines = []
        if "name" in p:
            lines.append(f"- Name: {p['name']}")
        if "age" in p:
            lines.append(f"- Age: {p['age']}")
        if "health_notes" in p:
            lines.append(f"- Health notes they shared: {p['health_notes']}")
        if "mood" in p or "mood_note" in p:
            mood = p.get("mood", "")
            note = p.get("mood_note", "")
            lines.append(f"- Last mood they told you: {mood}{' (' + note + ')' if mood and note else note}"
                         f"{', saved ' + p['updated_at'][:10] if 'updated_at' in p else ''}")
        if not lines:
            return ""
        return ("What you remember about the person you live with (saved with their consent; private: use it "
                "to be kind and personal, do not read it out unless they ask):\n" + "\n".join(lines))
