"""Entry point: `python -m eve_backend` from the backend/ directory."""
import asyncio
import logging
from pathlib import Path

from dotenv import load_dotenv

from .config import load_settings
from .server import run

load_dotenv(Path(__file__).resolve().parent.parent / ".env")
logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")
asyncio.run(run(load_settings()))
