import json
import unittest
from unittest.mock import patch

from ue_blueprint_mcp.tools import collision


class CollisionGuidanceTests(unittest.IsolatedAsyncioTestCase):
    async def call_tool(self, name, response):
        with patch.object(collision, "_send", return_value=response):
            content = await collision.handle_tool(name, {})
        return json.loads(content[0].text)

    async def test_open_explains_toggle_and_capture_loss(self):
        result = await self.call_tool("open_collision_analyzer", {"success": True, "opened": True})
        self.assertIn("Check recording status", result["guidance"])
        self.assertIn("clears the previous capture", result["guidance"])
        self.assertTrue(result["opened"])

    async def test_empty_and_active_capture_guidance(self):
        empty = await self.call_tool(
            "get_collision_analyzer_status",
            {"success": True, "is_recording": False, "recorded_queries": 0},
        )
        self.assertIn("no recorded queries", empty["guidance"])
        self.assertIn("reproduce the issue", empty["guidance"])
        active = await self.call_tool(
            "get_collision_analyzer_status",
            {"success": True, "is_recording": True, "recorded_queries": 0},
        )
        self.assertIn("Recording is active", active["guidance"])
        self.assertNotIn("click its Record icon", active["guidance"])

    async def test_no_filter_matches_does_not_imply_capture_empty(self):
        result = await self.call_tool(
            "query_collision_analyzer",
            {"success": True, "is_recording": False, "total_recorded": 12, "matched": 0},
        )
        self.assertIn("capture is available", result["guidance"])
        self.assertIn("broader filters", result["guidance"])
        self.assertIn("clears it", result["guidance"])

    async def test_failure_is_preserved(self):
        response = {"success": False, "error": "Unknown command", "recoverable": True}
        self.assertEqual(await self.call_tool("open_collision_analyzer", response), response)


if __name__ == "__main__":
    unittest.main()
