"""BPL log monitoring and the optional scripted packaged-build runner.

The monitor supports real-input tests of editor-launched standalone games.
The packaged runner requires a game-side -bpltest driver; it does not supply one.
"""

import asyncio
import json
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

from mcp.types import TextContent, ImageContent, Tool

from . import performance

E2E_FLAG = "-bpltest"
DEFAULT_TIMEOUT_SECONDS = 1200
MIN_TIMEOUT_SECONDS = 60
MAX_TIMEOUT_SECONDS = 7200
LOG_GLOB = "Saved/Logs/UniversalLogging_*.log"
# "<timestamp> [<Category>] <Object> <CLT|SRV> <Event> | <Details>"
LOG_LINE = re.compile(
    r"^\S+ \[(?P<category>[^\]]*)\] \S+ (?:CLT |SRV | )?"
    r"(?P<event>.*?)\s*\|(?: ?(?P<details>.*))?$"
)
ARG_PATTERN = re.compile(r"-[A-Za-z0-9_=,\.\-/]+")
E2E_LOG_DIR = Path.home() / ".ue-blueprint-mcp" / "e2e"

_RUN: dict[str, Any] | None = None
_MONITOR: dict[str, Any] | None = None


def parse_log_records(lines: list[str]) -> list[dict[str, str]]:
    """Return BPL events in file order, including their details."""
    events = []
    for line in lines:
        match = LOG_LINE.match(line)
        if match:
            events.append(
                {
                    "category": match["category"].strip(),
                    "event": match["event"].strip(),
                    "details": match["details"] or "",
                }
            )
    return events


def parse_log_events(lines: list[str]) -> list[tuple[str, str]]:
    """Return (category, event) for each BPL_Logging line, in file order."""
    return [(record["category"], record["event"]) for record in parse_log_records(lines)]


def match_expected_in_order(
    events: list[tuple[str, str]], expected: list[str]
) -> tuple[list[str], str | None]:
    """Greedy ordered match. Each expectation is "Event" or "Category:Event" and must occur after the previous one.

    Other events may appear in between. Returns (matched expectations, first missing expectation or None).
    """
    matched: list[str] = []
    position = 0
    for expectation in expected:
        category, event = expectation.split(":", 1) if ":" in expectation else (None, expectation)
        for index in range(position, len(events)):
            event_category, event_name = events[index]
            if event_name == event and (category is None or event_category == category):
                matched.append(expectation)
                position = index + 1
                break
        else:
            return matched, expectation
    return matched, None


def _validate_expectations(expected: Any) -> bool:
    if not isinstance(expected, list):
        return False
    for item in expected:
        if isinstance(item, str):
            if not item.strip() or (
                ":" in item and not all(part.strip() for part in item.split(":", 1))
            ):
                return False
        elif isinstance(item, dict):
            if set(item) - {"event", "category", "details_contains"}:
                return False
            if not isinstance(item.get("event"), str) or not item["event"].strip():
                return False
            if any(
                not isinstance(item[key], str) or not item[key].strip()
                for key in ("category", "details_contains")
                if key in item
            ):
                return False
        else:
            return False
    return True


def _match_records_in_order(
    records: list[dict[str, str]], expected: list
) -> tuple[list, str | dict | None]:
    matched = []
    position = 0
    for expectation in expected:
        if isinstance(expectation, str):
            category, event = (
                expectation.split(":", 1) if ":" in expectation else (None, expectation)
            )
            criteria = {"event": event}
            if category is not None:
                criteria["category"] = category
        else:
            criteria = expectation
        for index in range(position, len(records)):
            record = records[index]
            if (
                record["event"] == criteria["event"]
                and ("category" not in criteria or record["category"] == criteria["category"])
                and (
                    "details_contains" not in criteria
                    or criteria["details_contains"] in record["details"]
                )
            ):
                matched.append(expectation)
                position = index + 1
                break
        else:
            return matched, expectation
    return matched, None


def monitor_standalone_log(args: dict) -> dict:
    """Monitor a new BPL log without launching, controlling, or stopping the game."""
    global _MONITOR
    action = args.get("action", "status")
    if action == "begin":
        if _MONITOR is not None:
            return {"success": False, "error": "A log monitor is active; stop it first."}
        log_dir = Path(args.get("log_dir", "")).expanduser()
        if not args.get("log_dir") or not log_dir.is_dir():
            return {"success": False, "error": "log_dir must be an existing log directory."}
        expected = args.get("expect", [])
        if not _validate_expectations(expected):
            return {
                "success": False,
                "error": "expect must contain non-empty event names or objects with event, category and/or details_contains.",
            }
        _MONITOR = {
            "directory": log_dir.resolve(),
            "existing": {p.name for p in log_dir.glob("UniversalLogging_*.log")},
            "expect": expected,
            "selected": None,
        }
        return {
            "success": True,
            "state": "waiting_for_log",
            "log_dir": str(_MONITOR["directory"]),
            "message": "Snapshot taken; launch the standalone game now.",
        }
    if _MONITOR is None:
        return {"success": False, "error": "No log monitor is active; call action=begin first."}
    if action == "stop":
        _MONITOR = None
        return {"success": True, "state": "stopped"}
    if action != "status":
        return {"success": False, "error": "action must be begin, status or stop."}

    candidates = sorted(
        p
        for p in _MONITOR["directory"].glob("UniversalLogging_*.log")
        if p.name not in _MONITOR["existing"] and p.is_file()
    )
    selected = args.get("log_file") or _MONITOR["selected"]
    if len(candidates) > 1 and not selected:
        return {
            "success": False,
            "error": "Multiple new logs found; select the standalone session explicitly using log_file.",
            "candidates": [str(path) for path in candidates],
        }
    if selected:
        selected_path = Path(selected).expanduser().resolve()
        if selected_path not in candidates:
            return {"success": False, "error": "log_file must be a new log from this monitor."}
    elif not candidates:
        return {
            "success": True,
            "state": "waiting_for_log",
            "matched": [],
            "missing": _MONITOR["expect"][0] if _MONITOR["expect"] else None,
        }
    else:
        selected_path = candidates[0]
    if args.get("log_file"):
        _MONITOR["selected"] = str(selected_path)
    lines = selected_path.read_text(encoding="utf-8", errors="replace").splitlines()
    records = parse_log_records(lines)
    matched, missing = _match_records_in_order(records, _MONITOR["expect"])
    return {
        "success": True,
        "state": "monitoring",
        "log": str(selected_path),
        "selection": "explicit" if _MONITOR["selected"] else "only_new_log",
        "matched": matched,
        "missing": missing,
        "expectations_met": bool(_MONITOR["expect"]) and missing is None,
        "recent_events": [
            (
                record
                if args.get("include_details", False)
                else {"category": record["category"], "event": record["event"]}
            )
            for record in records[-25:]
        ],
    }


def _find_session_log(roots: list[Path], since: float) -> Path | None:
    """Newest BPL log written at or after `since` (the launch time) under any root."""
    candidates = [
        p for root in roots for p in root.rglob(LOG_GLOB) if p.stat().st_mtime >= since - 1.0
    ]
    return max(candidates, key=lambda p: p.stat().st_mtime, default=None)


def _read_lines(path: Path) -> list[str]:
    try:
        return path.read_text(errors="replace").splitlines()
    except OSError:
        return []


def _steam_running() -> bool:
    if sys.platform == "win32":
        out = subprocess.run(
            ["tasklist", "/FI", "IMAGENAME eq steam.exe", "/NH"],
            capture_output=True,
            text=True,
            timeout=15,
        ).stdout
        return "steam.exe" in out.lower()
    pattern = ["-f", "Steam.app/Contents/MacOS/"] if sys.platform == "darwin" else ["-x", "steam"]
    return subprocess.run(["pgrep", *pattern], capture_output=True, timeout=15).returncode == 0


def _resolve_build(args: dict) -> tuple[Path | None, dict, str | None]:
    """Executable from `executable`, else the last package_project output. Returns (exe, package info, error)."""
    package = performance._JOBS.get("package", {}).get("info", {})
    exe_arg = args.get("executable")
    if not exe_arg and package.get("archive_dir"):
        exes = performance._find_executables(Path(package["archive_dir"]))
        exe_arg = exes[0] if exes else None
    if not exe_arg:
        return (
            None,
            package,
            "Pass executable (.app on Mac, .exe on Windows) or run package_project first.",
        )
    exe = performance._resolve_executable(Path(str(exe_arg)).expanduser())
    if not exe:
        return None, package, f"Executable not found: {exe_arg}"
    return exe, package, None


def _run_status() -> dict:
    run = _RUN
    if run is None:
        return {"success": False, "error": "No e2e run has been started in this MCP session."}
    if run.get("final"):
        return run["final"]

    code = run["process"].poll()
    elapsed = round(time.time() - run["started"])
    session_log = _find_session_log(run["roots"], run["started"])
    lines = _read_lines(session_log) if session_log else []
    matched, missing = match_expected_in_order(parse_log_events(lines), run["expect"])
    result: dict[str, Any] = {
        "success": True,
        "matched": matched,
        "missing": missing,
        "elapsed_seconds": elapsed,
        "log": str(session_log) if session_log else None,
        "searched": [str(r) for r in run["roots"]],
        "build_log": run["build_log"],
    }

    if missing is None:
        state = "passed"
    elif code is not None:
        state = "failed"
        result["error"] = (
            f"Game exited (code {code}) before the expected event '{missing}' was logged."
        )
    elif elapsed > run["timeout"]:
        state = "timeout"
        result["error"] = (
            f"Timed out after {run['timeout']}s waiting for '{missing}'. The game was terminated."
        )
    else:
        return {**result, "state": "running", "message": "Poll run_standalone_e2e action=status."}

    if run["process"].poll() is None:
        run["process"].terminate()
        result["terminated_by_runner"] = True
    result.update({"state": state, "exit_code": code, "log_tail": lines[-25:]})
    run["final"] = result
    return result


def _start_run(args: dict) -> dict:
    global _RUN
    if _RUN is not None and _RUN["process"].poll() is None and not _RUN.get("final"):
        return {
            "success": False,
            "error": "An e2e run is already in progress. Use action=status or action=cancel.",
        }

    expect = args.get("expect")
    if (
        not isinstance(expect, list)
        or not expect
        or not all(isinstance(e, str) and e.strip() for e in expect)
    ):
        return {
            "success": False,
            "error": 'expect must be a non-empty list of BPL events, e.g. ["Match:MatchStarted", "Match:MatchEnded"]',
        }
    timeout = int(args.get("timeout_seconds", DEFAULT_TIMEOUT_SECONDS))
    if not MIN_TIMEOUT_SECONDS <= timeout <= MAX_TIMEOUT_SECONDS:
        return {
            "success": False,
            "error": f"timeout_seconds must be between {MIN_TIMEOUT_SECONDS} and {MAX_TIMEOUT_SECONDS}",
        }
    extra_args = [str(a) for a in args.get("extra_args") or []]
    if not all(ARG_PATTERN.fullmatch(a) for a in extra_args):
        return {"success": False, "error": f"Invalid extra arg in {extra_args}"}
    if args.get("require_steam", True) and not _steam_running():
        return {
            "success": False,
            "error": "Steam is not running. Start Steam and log in first (or pass require_steam=false for a non-Steam build).",
        }

    exe, package, error = _resolve_build(args)
    if error:
        return {"success": False, "error": error}
    project_name = package.get("project_name") or exe.name.split("-")[0].replace(".exe", "")
    roots = performance._packaged_csv_roots(exe, project_name)
    roots += [
        Path(p).expanduser() for p in args.get("log_dirs") or [] if Path(p).expanduser().exists()
    ]

    E2E_LOG_DIR.mkdir(parents=True, exist_ok=True)
    build_log = E2E_LOG_DIR / f"e2e_{int(time.time())}.log"
    command = [str(exe), E2E_FLAG, "-nosplash", "-windowed", *extra_args]
    started = time.time()
    with open(build_log, "w") as log_file:
        process = subprocess.Popen(
            command, stdout=log_file, stderr=subprocess.STDOUT, start_new_session=True
        )
    _RUN = {
        "process": process,
        "started": started,
        "timeout": timeout,
        "expect": expect,
        "roots": roots,
        "build_log": str(build_log),
    }
    return {
        "success": True,
        "state": "running",
        "executable": str(exe),
        "command": command,
        "steam_required": bool(args.get("require_steam", True)),
        "searched": [str(r) for r in roots],
        "message": "Launched the standalone build with -bpltest. Poll run_standalone_e2e action=status until state is "
        "passed, failed or timeout. Logs are read from UniversalLogging_<GUID>.log, not the Output Log.",
    }


def _cancel_run() -> dict:
    if _RUN is None or _RUN.get("final") or _RUN["process"].poll() is not None:
        return {"success": False, "error": "No running e2e run."}
    _RUN["process"].terminate()
    _RUN["final"] = {"success": True, "state": "cancelled", "build_log": _RUN["build_log"]}
    return _RUN["final"]


def run_standalone_e2e(args: dict) -> dict:
    action = args.get("action", "start")
    if action == "status":
        return _run_status()
    if action == "cancel":
        return _cancel_run()
    if action == "start":
        return _start_run(args)
    return {"success": False, "error": "action must be start, status or cancel"}


def _text(payload: dict) -> list[TextContent]:
    return [TextContent(type="text", text=json.dumps(payload, indent=2))]


def get_tools() -> list[Tool]:
    return [
        Tool(
            name="run_standalone_e2e",
            description=(
                "Run a scripted test on a packaged build with Steam running. Requires a game-side "
                "-bpltest driver; does not drive real UI inputs. Launches the build, then checks the BPL_Logging file "
                "(UniversalLogging_<GUID>.log) "
                "for the expected events in order. Not PIE, no Output Log. action=start, then poll action=status until "
                "state is passed, failed or timeout. Use action=cancel to stop a run."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "action": {
                        "type": "string",
                        "enum": ["start", "status", "cancel"],
                        "default": "start",
                    },
                    "expect": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": 'Ordered BPL events to wait for, e.g. ["Match:MatchStarted", "Match:MatchEnded"]. '
                        "Use Event or Category:Event. Required for start.",
                    },
                    "executable": {
                        "type": "string",
                        "description": "Packaged .app (Mac) or .exe (Windows). Default: last package_project output.",
                    },
                    "timeout_seconds": {"type": "integer", "default": DEFAULT_TIMEOUT_SECONDS},
                    "require_steam": {
                        "type": "boolean",
                        "default": True,
                        "description": "Refuse to start unless Steam is running.",
                    },
                    "extra_args": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": "Extra command-line args, e.g. -ResX=1920.",
                    },
                    "log_dirs": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": "Extra folders to search for UniversalLogging_*.log.",
                    },
                },
            },
        ),
        Tool(
            name="monitor_standalone_log",
            description=(
                "Monitor BPL_Logging events from an editor-launched standalone game. Call begin "
                "before launch to snapshot the log directory, then status while driving the "
                "game using real input. This tool neither launches nor controls the game. It "
                "does not read the PIE Output Log. If multiple new logs appear, specify log_file."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "action": {
                        "type": "string",
                        "enum": ["begin", "status", "stop"],
                        "default": "status",
                    },
                    "log_dir": {
                        "type": "string",
                        "description": "Existing directory containing UniversalLogging_*.log; required for begin.",
                    },
                    "expect": {
                        "type": "array",
                        "items": {
                            "oneOf": [
                                {"type": "string"},
                                {
                                    "type": "object",
                                    "properties": {
                                        "event": {"type": "string"},
                                        "category": {"type": "string"},
                                        "details_contains": {"type": "string"},
                                    },
                                    "required": ["event"],
                                    "additionalProperties": False,
                                },
                            ]
                        },
                        "description": "Ordered Event, Category:Event or event/category/details_contains expectations.",
                    },
                    "log_file": {
                        "type": "string",
                        "description": "Explicit new log file to monitor if more than one appears.",
                    },
                    "include_details": {
                        "type": "boolean",
                        "description": "Include event details in status results; details can contain sensitive data.",
                        "default": False,
                    },
                },
            },
        ),
    ]


TOOL_HANDLERS: dict[str, str] = {
    "run_standalone_e2e": "run_standalone_e2e",
    "monitor_standalone_log": "monitor_standalone_log",
}


async def handle_tool(name: str, arguments: dict[str, Any]) -> list[TextContent | ImageContent]:
    if name not in TOOL_HANDLERS:
        return [
            TextContent(type="text", text=f'{{"success": false, "error": "Unknown tool: {name}"}}')
        ]
    try:
        handler = monitor_standalone_log if name == "monitor_standalone_log" else run_standalone_e2e
        result = await asyncio.to_thread(handler, arguments or {})
    except (
        Exception
    ) as exc:  # surface any failure as a tool error instead of killing the MCP server
        result = {"success": False, "error": f"{type(exc).__name__}: {exc}"}
    return _text(result)
