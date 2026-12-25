"""Localization tools: generate the GatherText config, run it, and read/write PO translations.

Pipeline (one commandlet run does all steps in order): gather text from Content -> manifest -> archive ->
import translated PO files -> compile <target>.locres per culture -> re-export PO files.
Translations are plain PO files under Content/Localization/<target>/<culture>/<target>.po.
"""

import asyncio
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

from mcp.types import Tool, TextContent, ImageContent

from .localization_po import apply_translations, parse_po, render_po, summarize, untranslated_entries
from .performance import _paths

_TARGET_RE = re.compile(r"^[A-Za-z0-9_]+$")
_CULTURE_RE = re.compile(r"^[A-Za-z]{2,3}(-[A-Za-z0-9]{2,8})*$")
GATHER_TIMEOUT_SECONDS = 1800


def _text(payload: dict) -> list[TextContent]:
    return [TextContent(type="text", text=json.dumps(payload, indent=2))]


def _check_target(target: str) -> None:
    if not _TARGET_RE.match(target):
        raise ValueError(f"Invalid target '{target}': use letters, digits and underscores (e.g. Game)")


def _check_culture(culture: str) -> None:
    if not _CULTURE_RE.match(culture):
        raise ValueError(f"Invalid culture '{culture}': use a BCP-47 code such as en, fr or zh-Hans")


def _project(args: dict) -> tuple[Path, Path, Path | None]:
    if args.get("project_file"):
        project_file = Path(args["project_file"])
        engine_dir = Path(args["engine_dir"]) if args.get("engine_dir") else None
        return project_file.parent, project_file, engine_dir
    info = _paths()
    return Path(info["project_dir"]), Path(info["project_file"]), Path(info["engine_dir"])


def _config_path(project_dir: Path, target: str) -> Path:
    return project_dir / "Config" / "Localization" / f"{target}.ini"


def _localization_root(project_dir: Path, target: str) -> Path:
    return project_dir / "Content" / "Localization" / target


def _config_text(target: str, native_culture: str, cultures: list[str]) -> str:
    root = f"Content/Localization/{target}"
    all_cultures = list(dict.fromkeys([native_culture, *cultures]))
    lines = [
        "[CommonSettings]",
        f"SourcePath={root}",
        f"DestinationPath={root}",
        f"ManifestName={target}.manifest",
        f"ArchiveName={target}.archive",
        f"PortableObjectName={target}.po",
        f"NativeCulture={native_culture}",
        *[f"CulturesToGenerate={c}" for c in all_cultures],
        "",
        "[GatherTextStep0]",
        "CommandletClass=GatherTextFromAssets",
        "IncludePathFilters=Content/*",
        "PackageFileNameFilters=*.umap",
        "PackageFileNameFilters=*.uasset",
        "bFixBroken=false",
        "ShouldGatherFromEditorOnlyData=true",
        "",
        "[GatherTextStep1]",
        "CommandletClass=GenerateGatherManifest",
        "",
        "[GatherTextStep2]",
        "CommandletClass=GenerateGatherArchive",
        "bPurgeOldEmptyEntries=true",
        "",
        "[GatherTextStep3]",
        "CommandletClass=InternationalizationExport",
        "bImportLoc=true",
        "",
        "[GatherTextStep4]",
        "CommandletClass=GenerateTextLocalizationResource",
        f"ResourceName={target}.locres",
        "",
        "[GatherTextStep5]",
        "CommandletClass=InternationalizationExport",
        "bExportLoc=true",
        "",
    ]
    return "\n".join(lines)


def _setup(target: str, native_culture: str, cultures: list[str], args: dict) -> dict:
    _check_target(target)
    _check_culture(native_culture)
    for culture in cultures:
        _check_culture(culture)
    project_dir, _, _ = _project(args)
    config = _config_path(project_dir, target)
    config.parent.mkdir(parents=True, exist_ok=True)
    config.write_text(_config_text(target, native_culture, cultures), encoding="utf-8")
    return {
        "success": True,
        "config": str(config),
        "cultures": list(dict.fromkeys([native_culture, *cultures])),
        "message": "Config written. Run run_localization to gather, export PO files and compile the .locres.",
    }


def _editor_cmd(engine_dir: Path) -> Path:
    if sys.platform == "win32":
        names = ["UE4Editor-Cmd.exe", "UnrealEditor-Cmd.exe"]
        subdir = "Win64"
    elif sys.platform == "darwin":
        names = ["UE4Editor-Cmd", "UnrealEditor-Cmd"]
        subdir = "Mac"
    else:
        names = ["UE4Editor-Cmd", "UnrealEditor-Cmd"]
        subdir = "Linux"
    for name in names:
        candidate = engine_dir / "Binaries" / subdir / name
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"No editor command binary found under {engine_dir / 'Binaries' / subdir}")


def _run(target: str, args: dict) -> dict:
    _check_target(target)
    project_dir, project_file, engine_dir = _project(args)
    if engine_dir is None:
        return {"success": False, "error": "engine_dir is required when no editor is connected (e.g. /Users/Shared/Epic Games/UE_4.27/Engine)"}
    config = _config_path(project_dir, target)
    if not config.exists():
        return {"success": False, "error": f"Missing {config}. Run setup_localization first."}
    log = project_dir / "Saved" / "Logs" / f"Localization-{target}.log"
    log.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(_editor_cmd(engine_dir)), str(project_file), "-run=GatherText", f"-config={config}",
        f"-abslog={log}", "-Unattended", "-NoPause", "-NoSplash",
    ]
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=GATHER_TIMEOUT_SECONDS)
    except subprocess.TimeoutExpired:
        return {"success": False, "error": f"GatherText timed out after {GATHER_TIMEOUT_SECONDS}s", "log": str(log)}
    tail = log.read_text(encoding="utf-8", errors="replace").splitlines()[-40:] if log.exists() else []
    return {
        "success": proc.returncode == 0,
        "exit_code": proc.returncode,
        "log": str(log),
        "log_tail": tail,
    }


def _po_files(project_dir: Path, target: str) -> list[tuple[str, Path]]:
    root = _localization_root(project_dir, target)
    if not root.exists():
        return []
    found: list[tuple[str, Path]] = []
    for path in sorted(root.rglob(f"{target}.po")):
        culture = path.parent.relative_to(root).as_posix()
        found.append((culture, path))
    return found


def _status(target: str, args: dict) -> dict:
    _check_target(target)
    project_dir, _, _ = _project(args)
    files = _po_files(project_dir, target)
    if not files:
        return {"success": False, "error": f"No {target}.po files under Content/Localization/{target}. Run run_localization first."}
    cultures = {}
    for culture, path in files:
        cultures[culture or "(root)"] = {"po": str(path), **summarize(parse_po(path.read_text(encoding="utf-8")))}
    return {"success": True, "target": target, "cultures": cultures}


def _find_po(project_dir: Path, target: str, culture: str) -> Path | None:
    for found_culture, path in _po_files(project_dir, target):
        if found_culture == culture:
            return path
    return None


def _untranslated(target: str, culture: str, limit: int, args: dict) -> dict:
    _check_target(target)
    _check_culture(culture)
    project_dir, _, _ = _project(args)
    path = _find_po(project_dir, target, culture)
    if path is None:
        return {"success": False, "error": f"No {target}.po for culture '{culture}'. Run run_localization first."}
    po = parse_po(path.read_text(encoding="utf-8"))
    entries = untranslated_entries(po, limit=limit)
    return {"success": True, "culture": culture, "count": len(entries), "entries": entries}


def _set(target: str, culture: str, translations: dict[str, Any], args: dict) -> dict:
    _check_target(target)
    _check_culture(culture)
    if not translations or not all(isinstance(v, str) for v in translations.values()):
        return {"success": False, "error": "'translations' must be a non-empty object of id -> translated string"}
    project_dir, _, _ = _project(args)
    path = _find_po(project_dir, target, culture)
    if path is None:
        return {"success": False, "error": f"No {target}.po for culture '{culture}'. Run run_localization first."}
    po = parse_po(path.read_text(encoding="utf-8"))
    result = apply_translations(po, translations)
    if result["applied"]:
        path.write_text(render_po(po), encoding="utf-8")
    return {
        "success": True,
        "applied": result["applied"],
        "missing_ids": result["missing"],
        "message": "Run run_localization to compile the updated .locres." if result["applied"] else "No ids matched.",
    }


_PROJECT_PROPS = {
    "project_file": {"type": "string", "description": "Optional .uproject path. Needed when no editor is connected."},
    "engine_dir": {"type": "string", "description": "Optional engine root (contains Binaries/). Needed by run_localization when no editor is connected."},
}


def _tool_definitions() -> list[Tool]:
    return [
        Tool(
            name="setup_localization",
            description=(
                "Write the GatherText config for a localization target (Config/Localization/<target>.ini). "
                "Gathers text from Content/*.uasset and *.umap, exports PO files per culture, and compiles <target>.locres. "
                "Default target 'Game' matches the engine's runtime path Content/Localization/Game."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "target": {"type": "string", "description": "Localization target name (default: Game)"},
                    "native_culture": {"type": "string", "description": "Culture the source text is written in (default: en)"},
                    "cultures": {"type": "array", "items": {"type": "string"}, "description": "Target cultures, e.g. [\"fr\", \"de\", \"ja\"]"},
                },
            },
        ),
        Tool(
            name="run_localization",
            description=(
                "Run the GatherText commandlet with the target's config (UE4Editor-Cmd / UnrealEditor-Cmd, headless). "
                "Gathers text, imports translated PO files, compiles per-culture .locres, and re-exports PO files. "
                "Save open assets first. Can take minutes on large projects."
            ),
            inputSchema={
                "type": "object",
                "properties": {"target": {"type": "string", "description": "Localization target name (default: Game)"}},
            },
        ),
        Tool(
            name="get_translation_status",
            description="Count total, translated, untranslated and fuzzy PO entries per culture for a localization target.",
            inputSchema={
                "type": "object",
                "properties": {"target": {"type": "string", "description": "Localization target name (default: Game)"}},
            },
        ),
        Tool(
            name="get_untranslated_texts",
            description=(
                "List PO entries with an empty translation for one culture. Each entry has id (use it as the key in set_translations), "
                "and source (the native text to translate)."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "target": {"type": "string", "description": "Localization target name (default: Game)"},
                    "culture": {"type": "string", "description": "Culture code, e.g. fr"},
                    "limit": {"type": "integer", "description": "Maximum entries to return (default: 200)"},
                },
                "required": ["culture"],
            },
        ),
        Tool(
            name="set_translations",
            description=(
                "Write translations into a culture's PO file. translations maps each entry id (from get_untranslated_texts) to the translated text. "
                "Other entries, comments and the header are left unchanged. Run run_localization afterwards to compile the .locres."
            ),
            inputSchema={
                "type": "object",
                "properties": {
                    "target": {"type": "string", "description": "Localization target name (default: Game)"},
                    "culture": {"type": "string", "description": "Culture code, e.g. fr"},
                    "translations": {"type": "object", "additionalProperties": {"type": "string"}, "description": "Map of entry id -> translated text"},
                },
                "required": ["culture", "translations"],
            },
        ),
    ]


def get_tools() -> list[Tool]:
    tools = _tool_definitions()
    for tool in tools:
        tool.inputSchema["properties"].update(_PROJECT_PROPS)
    return tools


async def handle_tool(name: str, arguments: dict[str, Any]) -> list[TextContent | ImageContent]:
    args = dict(arguments or {})
    target = args.get("target", "Game")
    try:
        if name == "setup_localization":
            payload = await asyncio.to_thread(_setup, target, args.get("native_culture", "en"), list(args.get("cultures", [])), args)
        elif name == "run_localization":
            payload = await asyncio.to_thread(_run, target, args)
        elif name == "get_translation_status":
            payload = await asyncio.to_thread(_status, target, args)
        elif name == "get_untranslated_texts":
            payload = await asyncio.to_thread(_untranslated, target, args["culture"], int(args.get("limit", 200)), args)
        elif name == "set_translations":
            payload = await asyncio.to_thread(_set, target, args["culture"], dict(args.get("translations", {})), args)
        else:
            payload = {"success": False, "error": f"Unknown tool: {name}"}
    except (ValueError, KeyError, RuntimeError, FileNotFoundError, OSError) as exc:
        payload = {"success": False, "error": str(exc)}
    return _text(payload)


TOOL_HANDLERS: dict[str, str] = {
    "setup_localization": "setup_localization",
    "run_localization": "run_localization",
    "get_translation_status": "get_translation_status",
    "get_untranslated_texts": "get_untranslated_texts",
    "set_translations": "set_translations",
}
