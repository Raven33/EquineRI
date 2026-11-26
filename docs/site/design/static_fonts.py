"""Static copies of the site's Google Fonts, at exactly the weights the pages use.

Chromium can only put a variable font into a PDF as Type 3 glyphs, which
Affinity cannot edit as text. export.mjs lists the faces the pages use
(family, style, weight) and this script answers with @font-face rules whose
fonts are fixed instances of the variable fonts at those weights, made with
fontTools, as data URLs. A weight outside a font's range is clamped to it.

Input (stdin): {"faces": [{"family": "Aleo", "style": "normal", "weight": 296}, ...]}
Output (stdout): the CSS. Families Google Fonts does not have are skipped.

Run with fontTools and brotli, e.g.:
  uv run --with fonttools --with brotli python docs/site/design/static_fonts.py < faces.json
"""

from __future__ import annotations

import base64
import io
import json
import re
import sys
import urllib.error
import urllib.parse
import urllib.request

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

# A browser user agent: Google Fonts then serves the variable fonts (woff2),
# split in subsets, instead of fixed instances.
UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0 Safari/537.36"
SUBSETS = {"latin", "latin-ext"}  # English and French
RANGES = ["100..900", "200..900", "100..800", "200..800", "300..900", "300..800", "100..1000", "1..1000",
          "300..700", "400..900", "400..800", "400..700", "200..700", "100..700"]
BLOCK = re.compile(r"/\* ([\w-]+) \*/\s*@font-face\s*{([^}]*)}")


def get(url: str) -> bytes | None:
    try:
        return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": UA}), timeout=30).read()
    except urllib.error.HTTPError:
        return None


def variable_css(family: str) -> str | None:
    """The family's stylesheet with its whole weight range, italics when it has them."""
    name = urllib.parse.quote_plus(family)
    for r in RANGES:
        for axes in (f"ital,wght@0,{r};1,{r}", f"wght@{r}"):
            css = get(f"https://fonts.googleapis.com/css2?family={name}:{axes}")
            if css:
                return css.decode()
    css = get(f"https://fonts.googleapis.com/css2?family={name}")  # a static family
    return css.decode() if css else None


def faces_of(css: str):
    """(subset, style, unicode-range, font url) for the kept subsets."""
    for subset, body in BLOCK.findall(css):
        if subset not in SUBSETS:
            continue
        style = re.search(r"font-style:\s*(\w+)", body)[1]
        rng = re.search(r"unicode-range:\s*([^;]+);", body)[1]
        url = re.search(r"src:\s*url\(([^)]+)\)", body)[1]
        yield subset, style, rng, url


def instance(data: bytes, family: str, style: str, weight: int) -> tuple[bytes, int]:
    font = TTFont(io.BytesIO(data))
    used = weight
    if "fvar" in font:
        axes = {a.axisTag: a for a in font["fvar"].axes}
        pins = {tag: a.defaultValue for tag, a in axes.items()}
        if "wght" in axes:
            used = max(axes["wght"].minValue, min(axes["wght"].maxValue, weight))
            pins["wght"] = used
        font = instancer.instantiateVariableFont(font, pins)
    # One name per weight, so each instance is its own font in the PDF.
    italic = "Italic" if style == "italic" else ""
    ps = f"{family.replace(' ', '')}-W{weight}{italic}"
    names = {1: family, 2: italic or "Regular", 4: f"{family} W{weight} {italic}".strip(), 6: ps, 16: family, 17: f"W{weight} {italic}".strip()}
    for record in font["name"].names:
        if record.nameID in names:
            record.string = names[record.nameID]
    font.flavor = None
    out = io.BytesIO()
    font.save(out)
    return out.getvalue(), int(used)


def main() -> int:
    faces = json.load(sys.stdin)["faces"]
    families = sorted({f["family"] for f in faces})
    rules = []
    for family in families:
        css = variable_css(family)
        if not css:
            print(f"static_fonts: {family} is not on Google Fonts, skipped", file=sys.stderr)
            continue
        files = {}
        for face in (f for f in faces if f["family"] == family):
            used = int(face["weight"])
            for subset, style, rng, url in faces_of(css):
                if style != face["style"]:
                    continue
                data = files.setdefault(url, get(url))
                ttf, used = instance(data, family, style, int(face["weight"]))
                rules.append(
                    f'@font-face {{ font-family: "{family}"; font-style: {style}; font-weight: {face["weight"]}; '
                    f"unicode-range: {rng}; src: url(data:font/ttf;base64,{base64.b64encode(ttf).decode()}) format(\"truetype\"); }}"
                )
            print(f"static_fonts: {family} {face['style']} {face['weight']}"
                  + (f" (font's nearest: {used})" if used != int(face["weight"]) else ""), file=sys.stderr)
    sys.stdout.write("\n".join(rules))
    return 0


if __name__ == "__main__":
    sys.exit(main())
