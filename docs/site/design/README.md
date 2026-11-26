# Design tools for the docs site

Two ways for a graphist to work on the site's look, both readable back by a developer or
an agent.

## 1. Affinity: a PDF round trip

`export.mjs` turns the site into one vector PDF (`out/EquineRI-design.pdf`, not tracked):

1. **Design tokens, light** and **dark**: one labeled swatch per site color and one
   labeled sample per text style, measured from the site.
2. **Screens**: home, a concept page and a reference page, each in light then dark, one
   full-height page each.

```text
.venv/bin/mkdocs serve -f docs/site/mkdocs.yml        # or serve a built site
node docs/site/design/export.mjs http://127.0.0.1:8000 docs/site/design/out/EquineRI-design.pdf
```

Needs Node 22+, Chromium, `pdfunite` (poppler) and `uv`. Chromium can only embed a
variable font as uneditable Type 3 glyphs, so the export first lists the faces the
pages use, and `static_fonts.py` cuts fixed instances of those Google Fonts at exactly
those weights (fontTools); the PDF names them by weight (`Aleo-W296`, `Geist-W350`).

**For the graphist:**

- Install the site's fonts before opening the PDF: [Aleo](https://fonts.google.com/specimen/Aleo),
  [Geist](https://fonts.google.com/specimen/Geist) and
  [Roboto Mono](https://fonts.google.com/specimen/Roboto+Mono).
- On the token pages, change a swatch's fill, or a sample's font, size, weight or color.
  Leave the labels in the left column as they are; the grey notes need no updating.
- On the screens, redesign freely: layout, spacing, new elements.
- Keep the page order. Export as PDF in RGB, with text kept as text (not converted to
  curves).

**Reading it back:**

```text
uv run --with pymupdf python docs/site/design/read_back.py returned.pdf \
    --against docs/site/design/out/EquineRI-design.pdf
pdftoppm -r 60 -png returned.pdf /tmp/page           # then look at the screens
```

`read_back.py` prints each token's old -> new value, and for the screens the colors and
text styles that appeared or disappeared. Layout changes on the screens are read by
looking at the pages.

## 2. The tweak panel: live on the site

Under `mkdocs serve`, every page has a **Design** button (bottom right; × or Esc closes
the panel). The panel is always in French, for the graphist. It has:

- the site's colors, per theme;
- the text and code fonts: any Google Fonts name, in any case; the panel says whether
  it found the font and, for a variable font, its weight range. Code font fields suggest
  Geist Mono (Google Fonts) and the five Monaspace variable fonts, which the design
  server serves from `fonts/` (weight 200 to 800, width 100 to 125 %, real slant for
  italic; see `fonts/README.md`);
- per text style (the same list as the PDF's token pages): font, size, weight (any value
  from 1 to 1000, exact with a variable font), the weight of bold text inside it, width
  (for fonts with a width axis), italic, line height, letter spacing,
  capitals, color per theme, and for headings the space above and below;
- layout, in px: both side columns (width, inner margins, space between links, space
  before sections, indent of sub-levels), the content (page width, side margins, top
  space, space between paragraphs and list items), the header height, and code blocks
  (inner margins, corner radius);
- custom styles: the graphist selects a passage of text, and a bar offers to apply an
  existing style or create one (the text style controls plus a background);
- a notes box.

A **format selector** at the top (Tous les formats, Ordinateur from 1220 px, Tablette
from 720 to 1219 px, Mobile under 720 px, Material's breakpoints) chooses where the
changes apply. A format's value wins over the all-formats one on that format; theme
colors and the two global fonts are shared by all formats. In `tweaks.json`, a
format's values are the keys starting with `@desktop `, `@tablet ` or `@mobile `
(`@mobile .md-typeset h1|font-size`), each one a rule in that `@media` query.

While the panel is open, clicking an element of the page opens its settings (a styled
passage, else the innermost text style, else the layout area), and an outline shows
what a click would pick. Links are not followed then: close the panel, or Ctrl+click.

A custom style is saved as `customStyles` (id -> name), its values under
`.equine-style-<id>` in `styles`/`styleColors`, and its passages in `marks` (page, quote,
and the text just before and after, to find it again). Adopting one means a CSS class
in `extra.css` and wrapping the passages in the Markdown pages.

A change shows at once and is saved; the built site never contains the panel
(`hooks/design_panel.py`). Each save sends only what changed and the server merges it,
so several tabs or people can work at once; a tab picks up the others' changes when it
gets the focus again.

```text
.venv/bin/mkdocs serve -f docs/site/mkdocs.yml -a 0.0.0.0:8000
python3 docs/site/design/server.py                    # saves on port 8001
```

The graphist opens `http://<this machine>:8000/`. What they did is in:

- `tweaks.json`: the current overrides (CSS variables per theme, fonts, `selector|property`
  values) and their notes;
- `tweaks-log.jsonl`: one line per save, with the time, the page, and each value's
  old -> new.

Adopting a result means moving those values into
`docs/site/docs/assets/stylesheets/extra.css`. The color labels are the same in the panel,
the PDF and `read_back.py`.
