"""Backend settings, read from environment variables (see .env.example)."""
import os
from dataclasses import dataclass


@dataclass(frozen=True)
class Settings:
    openai_api_key: str
    realtime_model: str
    host: str
    port: int


def load_settings() -> Settings:
    return Settings(
        openai_api_key=os.environ.get("OPENAI_API_KEY", ""),
        realtime_model=os.environ.get("NOVA_REALTIME_MODEL", ""),
        host=os.environ.get("NOVA_BACKEND_HOST", "0.0.0.0"),
        port=int(os.environ.get("NOVA_BACKEND_PORT", "8765")),
    )
