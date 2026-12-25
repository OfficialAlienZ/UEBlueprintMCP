import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from ue_blueprint_mcp.tools import localization

PO_TEXT = 'msgid ""\nmsgstr ""\n\n#, fuzzy\nmsgctxt "Menu,Play"\nmsgid "Play"\nmsgstr ""\n'


class SetTranslationsTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.project = Path(self._tmp.name)
        po_dir = self.project / "Content" / "Localization" / "Game" / "fr"
        po_dir.mkdir(parents=True)
        self.po_path = po_dir / "Game.po"
        self.po_path.write_text(PO_TEXT, encoding="utf-8")
        patcher = patch.object(localization, "_project", return_value=(self.project, self.project / "X.uproject", None))
        patcher.start()
        self.addCleanup(patcher.stop)
        self.addCleanup(self._tmp.cleanup)

    async def call(self, arguments):
        result = await localization.handle_tool("set_translations", arguments)
        return json.loads(result[0].text)

    async def test_writes_translation_and_reports_unknown_ids(self):
        payload = await self.call({"target": "Game", "culture": "fr", "translations": {"Menu,Play": "Jouer", "Menu,Nope": "x"}})
        self.assertTrue(payload["success"])
        self.assertEqual(payload["applied"], 1)
        self.assertEqual(payload["missing_ids"], ["Menu,Nope"])
        written = self.po_path.read_text(encoding="utf-8")
        self.assertIn('msgstr "Jouer"', written)
        self.assertNotIn("fuzzy", written)

    async def test_rejects_target_that_is_not_a_plain_name(self):
        payload = await self.call({"target": "../Game", "culture": "fr", "translations": {"a": "b"}})
        self.assertFalse(payload["success"])
        self.assertIn("Invalid target", payload["error"])


if __name__ == "__main__":
    unittest.main()
