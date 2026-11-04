"""Memory file, turn-taking settings, local time in the instructions. Run from backend/: python -m unittest discover tests"""
import tempfile
import unittest
from datetime import datetime
from pathlib import Path

from eve_backend.server import build_instructions, local_time_line, part_of_day, robot_note
from eve_backend.store import MAX_MEMORY_CHARS, MemoryStore, ProfileStore, TurnSettings


class MemoryStoreTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.mem = MemoryStore(Path(self.dir.name) / "memory.md")

    def tearDown(self):
        self.dir.cleanup()

    def test_add_forget_summary(self):
        self.assertEqual(self.mem.summary(), "")
        self.mem.add("Likes warm tea without sugar")
        self.mem.add("likes warm tea without sugar")  # duplicate: kept once
        self.mem.add("Walks every morning at 6")
        self.assertEqual(self.mem.text().count("\n"), 2)
        self.assertIn("Your memory", self.mem.summary())
        self.assertEqual(self.mem.forget("TEA"), 1)
        self.assertNotIn("tea", self.mem.text())
        self.assertIn("Walks", self.mem.text())

    def test_limits(self):
        with self.assertRaises(ValueError):
            self.mem.add("  ")
        with self.assertRaises(ValueError):
            self.mem.set_text("x" * (MAX_MEMORY_CHARS + 1))
        self.mem.set_text("- " + "y" * (MAX_MEMORY_CHARS - 10))
        with self.assertRaises(ValueError):
            self.mem.add("one more note that does not fit")

    def test_in_instructions(self):
        self.mem.add("Takes blood pressure pills after breakfast")
        profile = ProfileStore(Path(self.dir.name) / "profile.json")
        text = build_instructions("I am {robot_name}.", "EVE", profile, "KNOWLEDGE", self.mem)
        self.assertTrue(text.startswith("I am EVE."))
        self.assertIn("KNOWLEDGE", text)
        self.assertIn("Local time now:", text)
        self.assertIn("blood pressure", text)


class TurnSettingsTest(unittest.TestCase):
    def test_defaults_set_clamp(self):
        with tempfile.TemporaryDirectory() as d:
            turn = TurnSettings(Path(d) / "settings.json")
            self.assertEqual(turn.get()["silence_ms"], 1200)
            turn.set({"mode": "semantic", "silence_ms": 99999, "eagerness": "low"})
            self.assertEqual(TurnSettings(Path(d) / "settings.json").get()["silence_ms"], 3000)
            self.assertEqual(TurnSettings(Path(d) / "settings.json").get()["mode"], "semantic")
            with self.assertRaises(ValueError):
                turn.set({"mode": "fast"})


class TimeTest(unittest.TestCase):
    def test_part_of_day_and_note(self):
        self.assertEqual([part_of_day(h) for h in (6, 13, 19, 23, 2)],
                         ["morning", "afternoon", "evening", "night", "night"])
        self.assertIn("(evening)", local_time_line(datetime(2026, 11, 4, 19, 30)))
        note = robot_note("(The person just woke you up by touching you. Say a short, sleepy good morning.)")
        self.assertNotIn("good morning", note)
        self.assertIn("Local time now:", note)
        self.assertEqual(robot_note("hi eve"), "hi eve")


if __name__ == "__main__":
    unittest.main()
