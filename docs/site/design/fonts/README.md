# Fonts for the design panel

`monaspace-{argon,krypton,neon,radon,xenon}.woff2`: Monaspace variable fonts v1.400 by
GitHub Next (https://github.com/githubnext/monaspace), converted from the release's
`Variable Fonts/*.ttf` to WOFF2 without other change. SIL Open Font License 1.1
(https://openfontlicense.org).

Axes: weight 200 to 800, width 100 to 125 %, slant 0 to -11 degrees.

`server.py` serves them at `/fonts/<file>` for the panel (`panel.js`, `LOCAL_FONTS`). A
font the site adopts moves to `docs/site/docs/assets/` with its `@font-face` in
`extra.css`.
