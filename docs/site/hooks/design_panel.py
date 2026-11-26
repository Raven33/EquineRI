"""MkDocs hook: the design tweak panel (docs/site/design/panel.js).

Under `mkdocs serve` only, every page gets the panel, pointed at the design
server (design/server.py) on the same host, port EQUINE_DESIGN_PORT (8001).
`mkdocs build` output never contains it.
"""

from __future__ import annotations

import os
from pathlib import Path

PANEL = Path(__file__).resolve().parent.parent / "design" / "panel.js"
serving = False


def on_startup(command, **kwargs):
    global serving
    serving = command == "serve"


def on_post_page(output, page, config, **kwargs):
    if not serving:
        return output
    port = os.environ.get("EQUINE_DESIGN_PORT", "8001")
    script = (
        f"<script>window.EQUINE_DESIGN_SERVER = location.protocol + '//' + location.hostname + ':{port}';</script>\n"
        f"<script>{PANEL.read_text()}</script>\n"
    )
    return output.replace("</body>", script + "</body>", 1)
