import json
import unittest
from unittest.mock import AsyncMock, patch

from mcp.types import TextContent

from ue_blueprint_mcp.tools import umg


def _response(success: bool) -> list[TextContent]:
    return [TextContent(type="text", text=json.dumps({"success": success}))]


class WidgetDefaultTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        umg._last_widget_name = None

    async def call_tool(self, name, arguments, success=True):
        send = AsyncMock(return_value=_response(success))
        with patch.object(umg, "_send_command", new=send):
            await umg.handle_tool(name, arguments)
        return send.call_args.args[1]

    async def test_omitted_widget_name_reuses_last_successful_blueprint(self):
        await self.call_tool("rename_widget", {"widget_name": "WBP_Hud", "target_widget": "A", "new_name": "B"})
        params = await self.call_tool("remove_widget", {"target_widget": "B"})
        self.assertEqual(params["widget_name"], "WBP_Hud")

    async def test_failed_call_does_not_replace_default(self):
        await self.call_tool("rename_widget", {"widget_name": "WBP_Hud", "target_widget": "A", "new_name": "B"})
        await self.call_tool("rename_widget", {"widget_name": "WBP_Typo", "target_widget": "A", "new_name": "B"}, success=False)
        params = await self.call_tool("remove_widget", {"target_widget": "B"})
        self.assertEqual(params["widget_name"], "WBP_Hud")

    async def test_create_never_uses_default(self):
        await self.call_tool("rename_widget", {"widget_name": "WBP_Hud", "target_widget": "A", "new_name": "B"})
        params = await self.call_tool("create_umg_widget_blueprint", {})
        self.assertNotIn("widget_name", params or {})

    def test_widget_name_is_optional_except_for_create(self):
        tools = {t.name: t for t in umg.get_tools()}
        self.assertNotIn("widget_name", tools["remove_widget"].inputSchema["required"])
        self.assertIn("widget_name", tools["create_umg_widget_blueprint"].inputSchema["required"])


if __name__ == "__main__":
    unittest.main()
