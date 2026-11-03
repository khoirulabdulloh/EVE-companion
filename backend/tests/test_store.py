"""Name and profile store. Run from backend/: python -m unittest discover tests"""
import tempfile
import unittest
from pathlib import Path

from eve_backend.server import build_instructions
from eve_backend.store import NameStore, ProfileStore


class NameStoreTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.path = Path(self.dir.name) / "robot.json"

    def tearDown(self):
        self.dir.cleanup()

    def test_default_and_persist(self):
        self.assertEqual(NameStore(self.path).get(), "EVE")
        self.assertEqual(NameStore(self.path).set("  Nova\n\x07 Bot "), "Nova Bot")
        self.assertEqual(NameStore(self.path).get(), "Nova Bot")

    def test_limit_and_empty(self):
        self.assertEqual(len(NameStore(self.path).set("x" * 50)), 24)
        with self.assertRaises(ValueError):
            NameStore(self.path).set("\x00\t ")


class ProfileStoreTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.path = Path(self.dir.name) / "profile.json"

    def tearDown(self):
        self.dir.cleanup()

    def test_update_persist_clear(self):
        store = ProfileStore(self.path)
        self.assertEqual(store.summary(), "")
        changed = store.update({"name": "Ahmed", "age": "34", "mood": "Gloomy", "mood_note": "long week"})
        self.assertEqual(changed, ["name", "age", "mood", "mood_note"])
        again = ProfileStore(self.path).get()
        self.assertEqual(again["age"], 34)
        self.assertEqual(again["mood"], "gloomy")
        self.assertIn("updated_at", again)
        self.assertEqual(store.update({"name": "Ahmed"}), [])  # unchanged
        self.assertEqual(store.update({"mood_note": ""}), ["mood_note"])  # empty removes
        self.assertNotIn("mood_note", ProfileStore(self.path).get())
        store.clear()
        self.assertFalse(self.path.exists())
        self.assertEqual(ProfileStore(self.path).get(), {})

    def test_bad_values_save_nothing(self):
        store = ProfileStore(self.path)
        for fields in ({"age": 300}, {"age": "old"}, {"mood": "angry"}, {"weight": 80}):
            with self.assertRaises(ValueError):
                store.update({"name": "A", **fields})
        self.assertEqual(store.get(), {})

    def test_instructions(self):
        store = ProfileStore(self.path)
        store.update({"name": "Ahmed", "health_notes": "mild asthma", "mood": "tired"})
        text = build_instructions("You are {robot_name}.", "Nova", store)
        self.assertTrue(text.startswith("You are Nova."))
        self.assertIn("Name: Ahmed", text)
        self.assertIn("mild asthma", text)
        self.assertIn("tired", text)


if __name__ == "__main__":
    unittest.main()
