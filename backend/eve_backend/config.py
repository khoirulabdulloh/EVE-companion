"""Backend settings, read from environment variables (see .env.example)."""
import os
from dataclasses import dataclass


@dataclass(frozen=True)
class Settings:
    openai_api_key: str
    realtime_model: str
    provider: str  # "openai" or "echo" (bench test without an API key)
    host: str
    port: int


def load_settings() -> Settings:
    return Settings(
        openai_api_key=os.environ.get("OPENAI_API_KEY", ""),
        realtime_model=os.environ.get("EVE_REALTIME_MODEL", ""),
        provider=os.environ.get("EVE_PROVIDER", "openai"),
        host=os.environ.get("EVE_BACKEND_HOST", "0.0.0.0"),
        port=int(os.environ.get("EVE_BACKEND_PORT", "8765")),
    )
