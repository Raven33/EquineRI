"""Saves the design tweak panel's changes (panel.js) where they can be read back.

  tweaks.json        the current overrides; each save merges one tab's changes in,
                     so several tabs or people never overwrite each other;
  tweaks-log.jsonl   one line per save: time, page, and each value's old -> new.

Besides overrides, tweaks.json holds the graphist's custom styles
(customStyles: id -> name, their values under styles/styleColors with the
selector .equine-style-<id>) and the passages they are applied to (marks:
id -> page, quote, the text just before and after it, style id).

It also serves the panel's fonts (fonts/, see fonts/README.md) at /fonts/<file>.

Run it next to `mkdocs serve`, from the repository root:
  python3 docs/site/design/server.py            # port 8001, all interfaces

It writes only those two files, and only values the panel can produce (colors,
font names, numbers with a unit); anything else is refused.
"""

from __future__ import annotations

import argparse
import json
import re
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Lock

HERE = Path(__file__).resolve().parent
TWEAKS = HERE / "tweaks.json"
LOG = HERE / "tweaks-log.jsonl"
FONTS = HERE / "fonts"
FONT_FILE = re.compile(r"/fonts/([a-z0-9-]{1,64}\.woff2)")
LOCK = Lock()  # one save at a time: read, merge, write
EMPTY = {
    "colors": {"light": {}, "dark": {}},
    "fonts": {},
    "styles": {},
    "styleColors": {"light": {}, "dark": {}},
    "customStyles": {},
    "marks": {},
    "note": "",
}

CSS_VAR = re.compile(r"--[a-z0-9-]{1,64}")
COLOR = re.compile(r"[#a-zA-Z0-9(),.%/ -]{1,64}")
FONT = re.compile(r"[A-Za-z0-9 ]{1,64}")
# An optional screen format first (panel.js, FORMATS), then selector|property.
STYLE_KEY = re.compile(r"(@(desktop|tablet|mobile) )?[a-z0-9.\-_ >:(),]{1,256}\|[a-z-]{1,32}")
STYLE_VALUE = re.compile(r"-?\d{1,4}(\.\d+)?(px|em|%)?|[A-Za-z0-9 ]{1,64}")  # numbers, keywords, font names
ID = re.compile(r"[a-z0-9]{1,16}")
NAME = re.compile(r"[^<>{}|;\"\\]{1,64}")
PAGE = re.compile(r"/[\w\-./]{0,200}")


def valid_mark(mark, styles) -> bool:
    return (
        set(mark) == {"page", "quote", "prefix", "suffix", "style"}
        and all(isinstance(v, str) for v in mark.values())
        and PAGE.fullmatch(mark["page"])
        and 0 < len(mark["quote"]) <= 500
        and len(mark["prefix"]) <= 64
        and len(mark["suffix"]) <= 64
        and mark["style"] in styles
    )


def valid(state) -> bool:
    try:
        colors, fonts, styles, note = state["colors"], state["fonts"], state["styles"], state["note"]
        style_colors = state.get("styleColors", {})
        custom, marks = state.get("customStyles", {}), state.get("marks", {})
        return (
            set(colors) <= {"light", "dark"}
            and set(style_colors) <= {"light", "dark"}
            and all(
                STYLE_KEY.fullmatch(k) and k.endswith(("|color", "|background-color", "|border-color", "|border-left-color")) and COLOR.fullmatch(v)
                for c in style_colors.values()
                for k, v in c.items()
            )
            and all(ID.fullmatch(k) and NAME.fullmatch(v) for k, v in custom.items())
            and all(ID.fullmatch(k) and valid_mark(m, custom) for k, m in marks.items())
            and all(CSS_VAR.fullmatch(k) and COLOR.fullmatch(v) for c in colors.values() for k, v in c.items())
            and all(k in ("--md-text-font", "--md-code-font") and FONT.fullmatch(v) for k, v in fonts.items())
            and all(STYLE_KEY.fullmatch(k) and STYLE_VALUE.fullmatch(v) for k, v in styles.items())
            and isinstance(note, str)
            and len(note) <= 4000
        )
    except (KeyError, TypeError, AttributeError):
        return False


def flatten(state) -> dict[str, str]:
    out = {f"color {theme} {k}": v for theme, c in state["colors"].items() for k, v in c.items()}
    out.update({f"font {k}": v for k, v in state["fonts"].items()})
    out.update({f"style {k}": v for k, v in state["styles"].items()})
    out.update({f"style {theme} {k}": v for theme, c in state.get("styleColors", {}).items() for k, v in c.items()})
    out.update({f"custom style {k}": v for k, v in state.get("customStyles", {}).items()})
    out.update({f"passage {k} {f}": v for k, m in state.get("marks", {}).items() for f, v in m.items()})
    out["note"] = state["note"]
    return out


def load():
    return json.loads(TWEAKS.read_text()) if TWEAKS.exists() else json.loads(json.dumps(EMPTY))


# Where a change may go: (section, theme, key) or (section, key), or the note.
SHAPES = {"colors": 3, "styleColors": 3, "fonts": 2, "styles": 2, "customStyles": 2, "marks": 3, "note": 1}


def merge(state, ops) -> bool:
    """Applies [{path, value}] to state; value null removes. False if an op is malformed."""
    for op in ops:
        if not isinstance(op, dict):
            return False
        path, value = op.get("path"), op.get("value")
        if not (isinstance(path, list) and path and all(isinstance(p, str) for p in path)):
            return False
        if SHAPES.get(path[0]) != len(path) or not (value is None or isinstance(value, str)):
            return False
        if path[0] == "note":
            state["note"] = value or ""
            continue
        node = state.setdefault(path[0], {})
        if len(path) == 3:
            node = node.setdefault(path[1], {})
        if value is None:
            node.pop(path[-1], None)
            if path[0] == "marks" and not node:
                state["marks"].pop(path[1], None)  # a passage goes when its last field does
        else:
            node[path[-1]] = value
    return True


class Handler(BaseHTTPRequestHandler):
    def cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, PUT")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")

    def reply(self, code, body):
        data = body.encode()
        self.send_response(code)
        self.cors()
        self.send_header("Content-Type", "application/json" if code == 200 else "text/plain")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_OPTIONS(self):
        self.send_response(204)
        self.cors()
        self.end_headers()

    def do_GET(self):
        font = FONT_FILE.fullmatch(self.path)
        if font and (FONTS / font[1]).is_file():
            data = (FONTS / font[1]).read_bytes()
            self.send_response(200)
            self.cors()
            self.send_header("Content-Type", "font/woff2")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "max-age=3600")
            self.end_headers()
            return self.wfile.write(data)
        if self.path != "/tweaks":
            return self.reply(404, "not found")
        self.reply(200, json.dumps(load()))

    def do_PUT(self):
        if self.path != "/tweaks":
            return self.reply(404, "not found")
        length = int(self.headers.get("Content-Length", 0))
        if length > 65536:
            return self.reply(413, "too large")
        try:
            body = json.loads(self.rfile.read(length))
            ops, page = body["ops"], str(body.get("page", ""))[:200]
        except (ValueError, KeyError, TypeError):
            return self.reply(400, "bad request")
        with LOCK:
            current = load()
            state = json.loads(json.dumps(current))
            if not isinstance(ops, list) or not merge(state, ops) or not valid(state):
                return self.reply(400, "a value the panel cannot produce was refused")
            self.store(current, state, page)
        self.reply(200, json.dumps(state))

    def store(self, current, state, page):
        before, after = flatten(current), flatten(state)
        changes = [
            {"what": k, "from": before.get(k), "to": after.get(k)}
            for k in sorted(before.keys() | after.keys())
            if before.get(k) != after.get(k)
        ]
        TWEAKS.write_text(json.dumps(state, indent=2) + "\n")
        if changes:
            entry = {"time": datetime.now().isoformat(timespec="seconds"), "page": page, "changes": changes}
            with LOG.open("a") as f:
                f.write(json.dumps(entry) + "\n")

    def log_message(self, fmt, *args):
        pass  # the log file is the record; keep the terminal quiet


def main():
    ap = argparse.ArgumentParser(description="Save the design panel's tweaks.")
    ap.add_argument("--port", type=int, default=8001)
    ap.add_argument("--bind", default="0.0.0.0")
    args = ap.parse_args()
    print(f"design server on {args.bind}:{args.port}, saving to {TWEAKS}")
    ThreadingHTTPServer((args.bind, args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
