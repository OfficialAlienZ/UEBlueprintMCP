"""Pure helpers for Unreal-generated PortableObject (.po) files.

Entries are identified by msgctxt (Unreal format: the text identity) and fall back to msgid (Crowdin format).
Anything that is not modified is written back byte-for-byte, so header, comments and obsolete entries survive a round trip.
"""

from __future__ import annotations

from dataclasses import dataclass, field


@dataclass
class PoEntry:
    comments: list[str] = field(default_factory=list)
    msgctxt: str | None = None
    msgid: str = ""
    msgstr: str = ""
    raw: str = ""
    modified: bool = False

    @property
    def identity(self) -> str:
        return self.msgctxt if self.msgctxt is not None else self.msgid

    @property
    def fuzzy(self) -> bool:
        return any(line.startswith("#,") and "fuzzy" in line.split() for line in self.comments)


@dataclass
class PoFile:
    blocks: list[PoEntry | str]

    @property
    def entries(self) -> list[PoEntry]:
        return [b for b in self.blocks if isinstance(b, PoEntry)]


def _unescape(value: str) -> str:
    out: list[str] = []
    i = 0
    while i < len(value):
        ch = value[i]
        if ch == "\\" and i + 1 < len(value):
            nxt = value[i + 1]
            out.append({"n": "\n", "t": "\t", "r": "\r", '"': '"', "\\": "\\"}.get(nxt, nxt))
            i += 2
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def _escape(value: str) -> str:
    return value.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t").replace("\r", "\\r")


def _quoted(value: str) -> str:
    return f'"{value}"'


def _parse_block(raw: str) -> PoEntry | None:
    entry = PoEntry(raw=raw)
    field_name: str | None = None
    seen_msgid = False
    for line in raw.splitlines():
        stripped = line.strip()
        if not stripped:
            continue
        if stripped.startswith("#"):
            if stripped.startswith("#~") or seen_msgid:
                # Obsolete entries and anything after the message fields stay raw.
                return None
            entry.comments.append(stripped)
            field_name = None
            continue
        if stripped.startswith('"'):
            if field_name is None:
                return None
            text = _unescape(stripped[1:-1])
            if field_name == "msgctxt":
                entry.msgctxt = (entry.msgctxt or "") + text
            elif field_name == "msgid":
                entry.msgid += text
            else:
                entry.msgstr += text
            continue
        keyword, _, rest = stripped.partition(" ")
        if keyword not in ("msgctxt", "msgid", "msgstr") or not rest.startswith('"') or not rest.endswith('"'):
            return None
        value = _unescape(rest[1:-1])
        field_name = keyword
        if keyword == "msgctxt":
            entry.msgctxt = value
        elif keyword == "msgid":
            seen_msgid = True
            entry.msgid = value
        else:
            entry.msgstr = value
    if not seen_msgid or entry.msgid == "":
        return None
    return entry


def parse_po(text: str) -> PoFile:
    blocks: list[PoEntry | str] = []
    for raw in text.replace("\r\n", "\n").rstrip("\n").split("\n\n"):
        if not raw.strip():
            continue
        entry = _parse_block(raw)
        blocks.append(entry if entry is not None else raw)
    return PoFile(blocks=blocks)


def _render_entry(entry: PoEntry) -> str:
    lines = list(entry.comments)
    if entry.msgctxt is not None:
        lines.append(f"msgctxt {_quoted(_escape(entry.msgctxt))}")
    lines.append(f"msgid {_quoted(_escape(entry.msgid))}")
    lines.append(f"msgstr {_quoted(_escape(entry.msgstr))}")
    return "\n".join(lines)


def render_po(po: PoFile) -> str:
    parts = [_render_entry(b) if isinstance(b, PoEntry) and b.modified else (b.raw if isinstance(b, PoEntry) else b) for b in po.blocks]
    return "\n\n".join(parts) + "\n"


def summarize(po: PoFile) -> dict:
    entries = po.entries
    untranslated = [e for e in entries if e.msgstr == ""]
    fuzzy = [e for e in entries if e.fuzzy]
    return {
        "total": len(entries),
        "translated": len(entries) - len(untranslated),
        "untranslated": len(untranslated),
        "fuzzy": len(fuzzy),
    }


def untranslated_entries(po: PoFile, limit: int | None = None) -> list[dict]:
    out: list[dict] = []
    for entry in po.entries:
        if entry.msgstr != "":
            continue
        out.append({"id": entry.identity, "source": entry.msgid})
        if limit is not None and len(out) >= limit:
            break
    return out


def apply_translations(po: PoFile, translations: dict[str, str]) -> dict:
    """Set msgstr for entries whose identity is in translations. Returns applied count and ids not found."""
    applied = 0
    found: set[str] = set()
    for entry in po.entries:
        if entry.identity not in translations:
            continue
        found.add(entry.identity)
        entry.msgstr = translations[entry.identity]
        kept: list[str] = []
        for line in entry.comments:
            if line.startswith("#,") and "fuzzy" in line.split():
                flags = [f.strip() for f in line[2:].split(",") if f.strip() and f.strip() != "fuzzy"]
                if flags:
                    kept.append("#, " + ", ".join(flags))
            else:
                kept.append(line)
        entry.comments = kept
        entry.modified = True
        applied += 1
    missing = sorted(set(translations) - found)
    return {"applied": applied, "missing": missing}
