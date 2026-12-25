import unittest

from ue_blueprint_mcp.tools.localization_po import apply_translations, parse_po, render_po, summarize, untranslated_entries

SAMPLE = '''msgid ""
msgstr ""
"Project-Id-Version: Game\\n"
"Content-Type: text/plain; charset=UTF-8\\n"

#. Button caption
#: /Game/UI/WBP_Menu
#, fuzzy
msgctxt "Menu,Play"
msgid "Play \\"now\\""
msgstr ""

#: /Game/UI/WBP_Menu
msgctxt "Menu,Quit"
msgid "Quit"
msgstr "Quitter"

#: /Game/UI/WBP_Menu
msgctxt "Menu,Help"
msgid "Line one\\nLine two"
msgstr ""
'''


class PoRoundTripTests(unittest.TestCase):
    def test_unmodified_file_renders_identically(self):
        self.assertEqual(render_po(parse_po(SAMPLE)), SAMPLE)

    def test_summary_and_untranslated_use_msgctxt_as_identity(self):
        po = parse_po(SAMPLE)
        self.assertEqual(summarize(po), {"total": 3, "translated": 1, "untranslated": 2, "fuzzy": 1})
        self.assertEqual(
            untranslated_entries(po),
            [
                {"id": "Menu,Play", "source": 'Play "now"'},
                {"id": "Menu,Help", "source": "Line one\nLine two"},
            ],
        )


class ApplyTranslationsTests(unittest.TestCase):
    def test_applied_entry_is_escaped_and_loses_fuzzy_flag(self):
        po = parse_po(SAMPLE)
        result = apply_translations(po, {"Menu,Play": 'Jouer "maintenant"', "Menu,Help": "Ligne un\nLigne deux"})
        self.assertEqual(result, {"applied": 2, "missing": []})
        rendered = render_po(po)
        self.assertIn('msgstr "Jouer \\"maintenant\\""', rendered)
        self.assertIn('msgstr "Ligne un\\nLigne deux"', rendered)
        self.assertNotIn("fuzzy", rendered)
        self.assertIn('#: /Game/UI/WBP_Menu\nmsgctxt "Menu,Play"', rendered)
        self.assertEqual(summarize(parse_po(rendered))["untranslated"], 0)

    def test_unknown_ids_are_reported_and_other_entries_are_untouched(self):
        po = parse_po(SAMPLE)
        result = apply_translations(po, {"Menu,Missing": "x"})
        self.assertEqual(result, {"applied": 0, "missing": ["Menu,Missing"]})
        self.assertEqual(render_po(po), SAMPLE)


if __name__ == "__main__":
    unittest.main()
