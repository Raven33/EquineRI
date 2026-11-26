"""Reads back a design PDF: what the graphist changed in Affinity.

On a design-tokens page (export.mjs), every label in the left column is paired
with what sits on its row: the swatch's fill for a color, the sample's font,
size, color and background for a text style. On the other pages (the screens)
it lists the colors and text styles used. With --against the original export,
only the differences are printed.

Usage, from the repository root:
  uv run --with pymupdf python docs/site/design/read_back.py returned.pdf \
      --against docs/site/design/out/EquineRI-design.pdf

Sizes are CSS px (the export prints 1 px as 0.75 pt). Look at the pages too:
  pdftoppm -r 60 -png returned.pdf /tmp/page
"""

from __future__ import annotations

import argparse
import sys
from collections import Counter

import pymupdf

PT_PER_PX = 0.75


def hex_color(rgb, alpha=1.0) -> str:
    if rgb is None:
        return "none"
    if isinstance(rgb, int):  # text spans store sRGB as one integer
        rgb = ((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255)
    else:
        rgb = tuple(round(c * 255) for c in rgb[:3])
    h = "#%02x%02x%02x" % rgb
    return h if alpha is None or alpha >= 0.995 else f"{h} at {round(alpha * 100)}%"


def spans(page):
    for block in page.get_text("dict")["blocks"]:
        for line in block.get("lines", []):
            for s in line["spans"]:
                if s["text"].strip():
                    yield s


def fills(page):
    """Filled shapes, largest last dropped if it is the page background."""
    area = page.rect.width * page.rect.height
    for d in page.get_drawings():
        r = d["rect"]
        if d.get("fill") is not None and r.height >= 6 and r.width * r.height < 0.5 * area:
            yield r, hex_color(d["fill"], d.get("fill_opacity"))


def text_style(s) -> str:
    weight = "bold " if s["flags"] & 16 else ""
    italic = "italic " if s["flags"] & 2 else ""
    return f'{s["font"]} {weight}{italic}{round(s["size"] / PT_PER_PX, 1)}px {hex_color(s["color"], s.get("alpha", 255) / 255)}'


def row_items(label, items, rect_of):
    """Items on the label's row, right of it, nearest first."""
    lx1 = label["bbox"][2]
    cy = (label["bbox"][1] + label["bbox"][3]) / 2
    hits = [i for i in items if rect_of(i).y0 <= cy <= rect_of(i).y1 and rect_of(i).x0 > lx1]
    return sorted(hits, key=lambda i: rect_of(i).x0)


def read_tokens(page) -> dict[str, str]:
    all_spans = list(spans(page))
    heads = {s["text"].strip(): s["bbox"][1] for s in all_spans}
    colors_y, types_y = heads.get("Colors"), heads.get("Text styles")
    end_y = heads.get("Pages in this file", page.rect.height)
    if colors_y is None or types_y is None:
        return {"(page)": "headings 'Colors' / 'Text styles' not found; compare visually"}
    label_x = min(s["bbox"][0] for s in all_spans if colors_y < s["bbox"][1] < end_y)
    labels = [s for s in all_spans if abs(s["bbox"][0] - label_x) < 4 and colors_y < s["bbox"][1] < end_y
              and s["text"].strip() != "Text styles"]
    shapes = list(fills(page))
    out = {}
    for label in labels:
        name = label["text"].strip()
        if label["bbox"][1] < types_y:
            hit = row_items(label, shapes, lambda f: f[0])
            out[f"color: {name}"] = hit[0][1] if hit else "swatch not found"
        else:
            samples = [s for s in row_items(label, all_spans, lambda s: pymupdf.Rect(s["bbox"])) if "sample" in s["text"]]
            if not samples:
                out[f"text: {name}"] = "sample not found"
                continue
            s = samples[0]
            bg = [f for f in shapes if pymupdf.Rect(s["bbox"]) in f[0] or f[0].contains(pymupdf.Rect(s["bbox"]))]
            back = f" on {min(bg, key=lambda f: f[0].width * f[0].height)[1]}" if bg else ""
            out[f"text: {name}"] = text_style(s) + back
    return out


def read_screen(page) -> dict[str, str]:
    styles = Counter(text_style(s) for s in spans(page))
    colors = Counter(c for _, c in fills(page))
    out = {f"text style: {k}": f"{n} runs" for k, n in styles.items()}
    out.update({f"fill: {k}": f"{n} shapes" for k, n in colors.items()})
    return out


def read(path) -> list[tuple[str, dict[str, str]]]:
    doc = pymupdf.open(path)
    pages = []
    for i, page in enumerate(doc, 1):
        first = next(spans(page), None)
        title = first["text"].strip() if first else ""
        if "design tokens" in title:
            pages.append((f"page {i}: {title}", read_tokens(page)))
        else:
            pages.append((f"page {i}: screen", read_screen(page)))
    return pages


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pdf")
    ap.add_argument("--against", help="the original export, to print only what changed")
    args = ap.parse_args()
    new = read(args.pdf)
    if not args.against:
        for title, values in new:
            print(f"\n== {title}")
            for k, v in values.items():
                print(f"  {k}: {v}")
        return 0
    old = read(args.against)
    if len(old) != len(new):
        print(f"page count changed: {len(old)} -> {len(new)}; pages are compared in order")
    for (title, nv), (_, ov) in zip(new, old):
        if "design tokens" in title:
            changed = [f"  {k}: {ov.get(k, 'absent')} -> {nv.get(k, 'absent')}" for k in {**ov, **nv} if ov.get(k) != nv.get(k)]
        else:
            added = [f"  new {k} ({nv[k]})" for k in nv if k not in ov]
            gone = [f"  gone {k}" for k in ov if k not in nv]
            changed = added + gone
        print(f"\n== {title}: {'no change' if not changed else f'{len(changed)} change(s)'}")
        print("\n".join(sorted(changed)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
