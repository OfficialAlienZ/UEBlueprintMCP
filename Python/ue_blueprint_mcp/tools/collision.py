"""
Collision tools - read the queries recorded by Unreal's Collision Analyzer.

The Collision Analyzer records collision queries (raycasts, sweeps and overlaps) and their results while recording
is active. The user starts and stops recording in its window; these tools open it and inspect the captured queries.

Only available on UE 4.27 editor builds (the engine does not export the analyzer's start/stop API).
"""

import asyncio
import json
from typing import Any
from mcp.types import Tool, TextContent

from ..connection import get_connection


WORKFLOW = (
    "Guide the user through this UE 4.27 editor-only workflow in plain language: check "
    "get_collision_analyzer_status, call open_collision_analyzer, then ask the user to click the window's "
    "Record icon (hover for 'Start/stop recording collision data') only if not already recording. Starting a new "
    "recording clears the previous capture: warn the user first and don't ask them to start if they need those "
    "queries. Ask them to reproduce the collision issue in the editor or Play In Editor, click the same icon "
    "again to stop, and tell you when done. Check status and inspect the capture with query_collision_analyzer. "
    "The MCP cannot start or stop recording itself. Explain results and limitations rather than assuming every "
    "collision event is captured: the analyzer records scene queries, not every physics contact or hit event."
)


def _send(command_type: str, params: dict | None = None) -> dict:
    conn = get_connection()
    if not conn.is_connected:
        conn.connect()
    return conn.send_command(command_type, params).to_dict()


def _text(payload: dict) -> list[TextContent]:
    return [TextContent(type="text", text=json.dumps(payload, indent=2))]


def _add_guidance(name: str, result: dict) -> dict:
    if result.get("success") is not True:
        return result

    guidance = None
    if name == "open_collision_analyzer" and result.get("opened") is True:
        guidance = (
            "The Collision Analyzer window is open. Check recording status before clicking its Record icon: "
            "the same icon starts and stops recording. Starting a new recording clears the previous capture. "
            "If stopped, click Record, reproduce the issue in the editor or Play In Editor, then click the icon "
            "again to stop and tell the assistant you are done."
        )
    elif name in ("get_collision_analyzer_status", "query_collision_analyzer"):
        recording = result.get("is_recording")
        total = result.get("recorded_queries" if name == "get_collision_analyzer_status" else "total_recorded")
        if recording is True:
            guidance = (
                "Recording is active. Reproduce the issue, then click the same Record/Stop icon in the "
                "Collision Analyzer window to stop and tell the assistant you are done."
            )
        elif recording is False and total == 0:
            guidance = (
                "There are no recorded queries. Open the Collision Analyzer window, click its Record icon, "
                "reproduce the issue in the editor or Play In Editor, then click the icon again to stop. "
                "Starting a recording clears any previous capture."
            )
        elif recording is False and isinstance(total, int) and total > 0:
            guidance = (
                "Recording is stopped and a capture is available to inspect. Starting a new recording clears "
                "it, so inspect it first or confirm with the user before recording again."
            )
        if name == "query_collision_analyzer" and isinstance(total, int) and total > 0 and result.get("matched") == 0:
            guidance = (guidance + " " if guidance else "") + (
                "No queries matched these filters. Try fewer or broader filters before recording again."
            )
    return {**result, "guidance": guidance} if guidance else result


def get_tools() -> list[Tool]:
    """Get all collision analyzer tools."""
    return [
        Tool(
            name="get_collision_analyzer_status",
            description=(
                "Report whether the Collision Analyzer is recording and how many queries it holds. "
                "Recording itself is started and stopped by the user with the Record button in the Collision Analyzer "
                "window. " + WORKFLOW
            ),
            inputSchema={"type": "object", "properties": {}},
        ),
        Tool(
            name="query_collision_analyzer",
            description=(
                "Read the collision, overlap and hit queries recorded by the Collision Analyzer during editor or PIE "
                "sessions. Each query has its type (raycast, geom_sweep, geom_overlap), shape, mode, trace channel, "
                "start/end, CPU time, frame, and hits (actor, component, blocking, time, distance). Use it to answer "
                "questions like 'why does this trace hit nothing', 'which queries hit BP_Door', or 'which queries are "
                "slow'. Filters are combined with AND. Paged with limit/offset (queries come back in recording order). "
                "Set summary=true for aggregate counts and CPU totals over the matched queries instead of the list. "
                + WORKFLOW
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "type": {
                        "type": "string",
                        "enum": ["raycast", "geom_sweep", "geom_overlap"],
                        "description": "Only queries of this type",
                    },
                    "channel": {
                        "type": "string",
                        "description": "Only queries on this trace channel, e.g. ECC_Visibility or Visibility",
                    },
                    "actor": {
                        "type": "string",
                        "description": "Only queries with a hit on an actor whose label or name contains this text (case-insensitive)",
                    },
                    "has_hits": {
                        "type": "boolean",
                        "description": "true = only queries with at least one hit; false = only queries with no hit",
                    },
                    "min_cpu_ms": {
                        "type": "number",
                        "description": "Only queries that took at least this many milliseconds",
                    },
                    "frame_min": {"type": "integer", "description": "First recorded frame to include (inclusive)"},
                    "frame_max": {"type": "integer", "description": "Last recorded frame to include (inclusive)"},
                    "limit": {"type": "integer", "minimum": 1, "maximum": 500, "description": "Queries to return (default 50)"},
                    "offset": {"type": "integer", "minimum": 0, "description": "Matched queries to skip (default 0)"},
                    "max_hits": {
                        "type": "integer",
                        "minimum": 0,
                        "maximum": 256,
                        "description": "Hits to return per query (default 8). hit_count always reports the full number",
                    },
                    "summary": {
                        "type": "boolean",
                        "description": "Return aggregates (count by type and channel, queries with hits, total/max CPU ms, frame range) instead of the query list",
                    },
                },
            },
        ),
        Tool(
            name="open_collision_analyzer",
            description=(
                "Open or focus the Collision Analyzer window in the editor. " + WORKFLOW
            ),
            inputSchema={"type": "object", "properties": {}},
        ),
    ]


TOOL_HANDLERS = {
    "get_collision_analyzer_status": "get_collision_analyzer_status",
    "query_collision_analyzer": "query_collision_analyzer",
    "open_collision_analyzer": "open_collision_analyzer",
}


async def handle_tool(name: str, arguments: dict[str, Any]) -> list[TextContent]:
    """Handle a collision analyzer tool call."""
    command_type = TOOL_HANDLERS.get(name)
    if not command_type:
        return [TextContent(type="text", text=f'{{"success": false, "error": "Unknown tool: {name}"}}')]
    result = await asyncio.to_thread(_send, command_type, arguments or None)
    return _text(_add_guidance(name, result))
