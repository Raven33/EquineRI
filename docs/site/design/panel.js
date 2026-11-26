// Design tweak panel, added to every page by hooks/design_panel.py under
// `mkdocs serve` only. The graphist changes colors, fonts, sizes and spacing
// and sees them at once; every change is saved by server.py to tweaks.json
// (current values) and tweaks-log.jsonl (history), which is how they are read
// back. The interface is always in French, for the graphist, whatever the
// site's language; saved keys are CSS variables and selectors.
//
// State, all values optional (only what was changed is stored):
//   colors:      { light: { "--css-var": value }, dark: { ... } }
//   fonts:       { "--md-text-font" | "--md-code-font": family }
//   styles:      { "<selector>|<property>": value }, both themes
//                A key may start with "@desktop ", "@tablet " or "@mobile ": that
//                value applies on that screen format only (FORMATS), over the
//                one without a prefix. styleColors keys likewise.
//   styleColors: { light: { "<selector>|color" | "|background-color": value }, dark: { ... } }
//   customStyles: { id: name }, styled through the selector .equine-style-<id>
//   marks:       { id: { page, quote, prefix, suffix, style } }, passages a custom
//                style is applied to, found again by their text and its context
//   note:        free text from the graphist
(() => {
  const SERVER = window.EQUINE_DESIGN_SERVER;
  // Same order as export.mjs's COLORS and TYPES, so the panel and the PDF match.
  const COLORS = [
    ["Fond de l'en-tête", "--md-primary-fg-color"],
    ["Texte de l'en-tête", "--md-primary-bg-color"],
    ["Accent (survol, focus)", "--md-accent-fg-color"],
    ["Fond de page", "--md-default-bg-color"],
    ["Texte courant", "--md-default-fg-color"],
    ["Texte secondaire", "--md-default-fg-color--light"],
    ["Liens", "--md-typeset-a-color"],
    ["Fond de la colonne de navigation", "--equine-nav-bg-color"],
    ["Fond du code", "--md-code-bg-color"],
    ["Texte du code", "--md-code-fg-color"],
    ["Fond du pied de page", "--md-footer-bg-color"],
  ];
  const FONTS = [
    ["Police du texte", "--md-text-font"],
    ["Police du code", "--md-code-font"],
  ];
  // [label, selector, generic family, has spacing, has hover color, has box
  // (background, left border, corners, padding: to mark the current page)]. "Texte
  // courant" is the whole content area, so headings, lists and tables follow it
  // unless set themselves. When two styles match the same element (a link and
  // the active link), the later one is the more specific.
  const TEXT_STYLES = [
    ["Titre de l'en-tête", ".md-header__topic", "sans-serif", false, false],
    ["Titre de page (H1)", ".md-typeset h1", "sans-serif", true, false],
    ["Titre de section (H2)", ".md-typeset h2", "sans-serif", true, false],
    ["Sous-titre (H3)", ".md-typeset h3", "sans-serif", true, false],
    ["Texte courant", ".md-content .md-typeset", "sans-serif", false, false],
    ["Liens du texte", ".md-content .md-typeset a", "sans-serif", false, true],
    ["Code en ligne", ".md-typeset :not(pre) > code", "monospace", false, false],
    ["Bloc de code", ".md-typeset pre > code", "monospace", false, false],
    ["Titre des encadrés", ".md-typeset .admonition-title, .md-typeset summary", "sans-serif", false, false],
    ["Texte des encadrés", ".md-typeset .admonition, .md-typeset details", "sans-serif", false, false],
    ["Titre de la navigation", ".md-sidebar--primary .md-nav--primary > .md-nav__title", "sans-serif", true, false],
    ["Lien de navigation", ".md-sidebar--primary .md-nav__link", "sans-serif", false, true],
    ["Titre de section (navigation)", ".md-sidebar--primary .md-nav__item--section > .md-nav__link", "sans-serif", true, true],
    ["Lien de navigation actif (page courante)", ".md-sidebar--primary .md-nav__link--active", "sans-serif", false, true, true],
    ["Lien de la table des matières", ".md-sidebar--secondary .md-nav__link", "sans-serif", false, true],
    ["Lien actif de la table des matières", ".md-sidebar--secondary .md-nav__link--active", "sans-serif", false, true, true],
  ];
  // Message boxes (Material admonitions), by type: the types the pages use.
  const ADMONITION_TYPES = [
    ["note", "Note"],
    ["info", "Info"],
    ["warning", "Avertissement"],
  ];
  const BOX = ".md-typeset .admonition, .md-typeset details";
  const BOX_TITLE = ".md-typeset .admonition-title, .md-typeset summary";
  const ADMONITION_SHAPE = [
    ["Épaisseur de la bordure", BOX, "border-width"],
    ["Arrondi des angles", BOX, "border-radius"],
    ["Espace au-dessus et en dessous", BOX, "margin-block"],
    ["Marges intérieures", BOX, "padding"],
    ["Marges intérieures du titre", BOX_TITLE, "padding"],
  ];
  // [label, selector for a type, property], all colors per theme.
  const boxOf = (t) => `.md-typeset .admonition.${t}, .md-typeset details.${t}`;
  const titleOf = (t) => `.md-typeset .${t} > .admonition-title, .md-typeset .${t} > summary`;
  const ADMONITION_COLORS = [
    ["Bordure", boxOf, "border-color"],
    ["Fond", boxOf, "background-color"],
    ["Texte", boxOf, "color"],
    ["Fond du titre", titleOf, "background-color"],
    ["Texte du titre", titleOf, "color"],
    ["Icône", (t) => `.md-typeset .${t} > .admonition-title::before, .md-typeset .${t} > summary::before`, "background-color"],
  ];
  const px = { kind: "number", unit: "px", step: 1 };
  // [label, property, control]. Colors are per theme; the rest apply to both.
  const FONT_PROPS = [
    ["Police", "font-family", { kind: "font" }],
    ["Taille (px)", "font-size", px],
    ["Graisse", "font-weight", { kind: "weight" }],
    ["Graisse du gras", "font-weight", { kind: "weight", within: "strong, b" }],
    ["Chasse (largeur, %)", "font-stretch", { kind: "number", unit: "%", step: 1 }],
    ["Italique", "font-style", { kind: "select", options: [["normal", "non"], ["italic", "oui"]] }],
    ["Interligne (× taille)", "line-height", { kind: "number", unit: "", step: 0.05 }],
    ["Espacement des lettres (em)", "letter-spacing", { kind: "number", unit: "em", step: 0.01 }],
    ["Casse", "text-transform", { kind: "select", options: [["none", "telle quelle"], ["uppercase", "MAJUSCULES"], ["lowercase", "minuscules"], ["capitalize", "Initiales"]] }],
    ["Couleur (ce thème)", "color", { kind: "color" }],
  ];
  // Box around a text style, for the current page's link.
  const BOX_PROPS = [
    ["Fond (ce thème)", "background-color", { kind: "color" }],
    ["Bordure gauche (px)", "border-left-width", px],
    ["Couleur de la bordure gauche (ce thème)", "border-left-color", { kind: "color" }],
    ["Arrondi des angles (px)", "border-radius", px],
    ["Marges intérieures (px)", "padding", { kind: "sides" }],
  ];
  const SPACING_PROPS = [
    ["Espace au-dessus (px)", "margin-top", px],
    ["Espace en dessous (px)", "margin-bottom", px],
  ];
  // [group, [[label, selector, property]]], all in px. A selector may list
  // several elements separated by commas. "padding" is one control for its
  // four sides, saved as padding-top, -right, -bottom and -left.
  const LAYOUT = [
    ["Colonne de navigation (gauche)", [
      ["Largeur", ".md-sidebar--primary", "width"],
      ["Marges intérieures de la colonne", ".md-sidebar--primary .md-sidebar__inner", "padding"],
      ["Marges intérieures des liens", ".md-sidebar--primary .md-nav__link", "padding"],
      ["Marges intérieures des titres de section", ".md-sidebar--primary .md-nav__item--section > .md-nav__link", "padding"],
      ["Espace entre les liens", ".md-sidebar--primary .md-nav__link", "margin-top"],
      ["Espace avant une section", ".md-sidebar--primary .md-nav__item--section", "margin-top"],
      ["Retrait des sous-niveaux", ".md-sidebar--primary .md-nav__item .md-nav__item", "padding-left"],
    ]],
    ["Table des matières (droite)", [
      ["Largeur", ".md-sidebar--secondary", "width"],
      ["Marges intérieures de la colonne", ".md-sidebar--secondary .md-sidebar__inner", "padding"],
      ["Marges intérieures des liens", ".md-sidebar--secondary .md-nav__link", "padding"],
      ["Espace entre les liens", ".md-sidebar--secondary .md-nav__link", "margin-top"],
      ["Retrait des sous-niveaux", ".md-sidebar--secondary .md-nav__item .md-nav__item", "padding-left"],
    ]],
    ["Contenu", [
      ["Largeur maximale de la page", ".md-grid", "max-width"],
      ["Marges latérales", ".md-content__inner", "margin-inline"],
      ["Marges intérieures", ".md-content__inner", "padding"],
      ["Espace entre paragraphes", ".md-typeset p, .md-typeset ul, .md-typeset ol", "margin-block"],
      ["Espace entre éléments de liste", ".md-typeset li", "margin-bottom"],
    ]],
    ["En-tête", [
      ["Marges intérieures", ".md-header__inner", "padding"],
    ]],
    ["Blocs de code", [
      ["Marges intérieures", ".md-typeset pre > code", "padding"],
      ["Arrondi des angles", ".md-typeset pre > code", "border-radius"],
    ]],
  ];
  const SIDES = [["top", "haut"], ["right", "droite"], ["bottom", "bas"], ["left", "gauche"]];
  const SCHEMES = { default: "light", slate: "dark" };
  const THEME_NAMES = { light: "clair", dark: "sombre" };
  // Custom styles: the text style controls plus a background, both colors per theme.
  const CUSTOM_PROPS = [...FONT_PROPS, ["Fond (ce thème)", "background-color", { kind: "color" }]];
  const THEMED = new Set(["color", "background-color", "border-color", "border-left-color"]);
  // `selector`'s descendants matching `inner`, e.g. the bold text inside a style.
  const within = (selector, inner) =>
    selector.split(",").flatMap((s) => inner.split(",").map((i) => `${s.trim()} ${i.trim()}`)).join(", ");
  // Elements a style's text properties also reach, besides its own selector: a
  // navigation section with an index page has its title as a link inside a
  // container, and that link's own nav link rules would win over the section's.
  const TEXT_PROPERTY = /^(color|font-[a-z-]+|letter-spacing|text-transform|line-height)$/;
  const ALSO = {
    ".md-sidebar--primary .md-nav__item--section > .md-nav__link": ".md-sidebar--primary .md-nav__item--section > .md-nav__container > .md-nav__link",
  };
  function targets(selector, property) {
    const base = selector.replace(/:hover$/, "");
    const also = ALSO[base];
    if (!also || !TEXT_PROPERTY.test(property)) return selector;
    return `${selector}, ${also}${selector.endsWith(":hover") ? ":hover" : ""}`;
  }
  const HOVERABLE = new Set(TEXT_STYLES.filter((t) => t[4]).map((t) => t[1]));
  const notHovered = (selector) => selector.split(",").map((s) => `${s.trim()}:not(:hover):not(:focus)`).join(", ");
  const hoverOf = (selector) => selector.split(",").map((s) => `${s.trim()}:hover`).join(", ");
  const customSelector = (id) => `.equine-style-${id}`;
  const newId = (prefix) => prefix + Math.random().toString(36).slice(2, 9);
  const empty = () => ({ colors: { light: {}, dark: {} }, fonts: {}, styles: {}, styleColors: { light: {}, dark: {} }, customStyles: {}, marks: {}, note: "" });

  let state = empty();
  let saved = empty(); // the server's state as last seen; saves send the difference
  let saveTimer = 0;
  const openGroups = new Set();

  const style = document.createElement("style");
  document.head.appendChild(style);
  const fontFaces = document.createElement("div");
  document.head.appendChild(fontFaces);

  const scheme = () => SCHEMES[document.body.dataset.mdColorScheme] ?? "light";
  const generic = (selector) => TEXT_STYLES.find(([, s]) => s === selector)?.[2] ?? "sans-serif";
  const scoped = (prefix, selector) => selector.split(",").map((s) => `${prefix} ${s.trim()}`).join(", ");

  // Screen formats, at Material's breakpoints: the left navigation becomes a
  // drawer under 1220 px, the table of contents goes under 960 px.
  const FORMATS = [
    ["all", "Tous les formats", null],
    ["desktop", "Ordinateur", "(min-width: 1220px)"],
    ["tablet", "Tablette", "(min-width: 720px) and (max-width: 1219.98px)"],
    ["mobile", "Mobile", "(max-width: 719.98px)"],
  ];
  const FORMAT_NAMES = Object.fromEntries(FORMATS.map(([f, n]) => [f, n]));
  let format = "all"; // the format the panel edits
  try {
    format = sessionStorage.getItem("equine-design-format") || "all";
  } catch {}
  const windowFormat = () => FORMATS.find(([f, , q]) => q && matchMedia(q).matches)?.[0] ?? "desktop";
  // A saved key for the edited format, and a saved key split into its parts.
  const fkey = (key) => (format === "all" ? key : `@${format} ${key}`);
  const splitKey = (key) => {
    const m = key.match(/^@(desktop|tablet|mobile) (.*)$/);
    return m ? { format: m[1], key: m[2] } : { format: "all", key };
  };
  const inMedia = (fmt, rule) => {
    const query = FORMATS.find(([f]) => f === fmt)[2];
    return query ? `@media ${query} { ${rule} }` : rule;
  };

  // Overrides beat Material's rules by one extra element in the selector.
  function apply() {
    const css = [];
    for (const [attr, name] of Object.entries(SCHEMES)) {
      const vars = Object.entries(state.colors[name]).map(([v, value]) => `${v}: ${value};`);
      if (vars.length) css.push(`:root body[data-md-color-scheme="${attr}"] { ${vars.join(" ")} }`);
    }
    const fonts = Object.entries(state.fonts).map(([v, family]) => `${v}: "${family}";`);
    if (fonts.length) css.push(`:root:root { ${fonts.join(" ")} }`);
    for (const [fmt] of FORMATS) {
      const rules = [];
      for (const [attr, name] of Object.entries(SCHEMES)) {
        for (const [saved, value] of Object.entries(state.styleColors[name])) {
          const { format: f, key } = splitKey(saved);
          if (f !== fmt) continue;
          const [selector, property] = key.split("|");
          // A link's color leaves hover and focus to Material or to its hover color.
          const target = property === "color" && HOVERABLE.has(selector) ? notHovered(targets(selector, property)) : targets(selector, property);
          rules.push(`${scoped(`:root body[data-md-color-scheme="${attr}"]`, target)} { ${property}: ${value}; }`);
        }
      }
      const styles = {};
      for (const [saved, value] of Object.entries(state.styles)) {
        const { format: f, key } = splitKey(saved);
        if (f !== fmt) continue;
        styles[key] = value;
        const [selector, property] = key.split("|");
        const cssValue = property === "font-family" ? `"${value}", ${generic(selector)}` : value;
        const extra = property === "border-left-width" ? " border-left-style: solid;" : "";
        rules.push(`${scoped("body", targets(selector, property))} { ${property}: ${cssValue};${extra} }`);
      }
      // Material pulls box titles out to the box's edges with negative margins
      // equal to its padding; follow a changed padding.
      const pad = (side) => styles[`${BOX}|padding-${side}`];
      if (pad("top") || pad("left") || pad("right")) {
        const m = [pad("top") && `margin-top: -${pad("top")};`, pad("left") && `margin-left: -${pad("left")};`, pad("right") && `margin-right: -${pad("right")};`];
        rules.push(`${scoped("body", ".md-typeset .admonition > .admonition-title, .md-typeset details > summary")} { ${m.filter(Boolean).join(" ")} }`);
      }
      css.push(...rules.map((rule) => inMedia(fmt, rule)));
    }
    style.textContent = css.join("\n");
    wrapMarks();
    const families = new Set([
      ...Object.values(state.fonts),
      ...Object.entries(state.styles).filter(([k]) => k.endsWith("|font-family")).map(([, v]) => v),
    ]);
    families.forEach(loadFont);
  }

  // Google Fonts by family name. A variable font is asked for its weight range
  // (the API refuses a range wider than the font's, so common ranges are tried
  // in turn); a static font for its usual weights. CSS matches family names
  // without case, so "aleo" finds "Aleo". Results last for the browser session.
  // Fonts offered for code, suggested as the graphist types. Monaspace is not
  // on Google Fonts: its variable fonts are in design/fonts/ (fonts/README.md),
  // served by the design server, with all three axes: weight, width (font-stretch)
  // and slant (italic is its real slant).
  const CODE_FONTS = ["Geist Mono", "Monaspace Neon", "Monaspace Argon", "Monaspace Xenon", "Monaspace Radon", "Monaspace Krypton"];
  const LOCAL_FONTS = Object.fromEntries(
    ["Neon", "Argon", "Xenon", "Radon", "Krypton"].map((v) => [`monaspace ${v.toLowerCase()}`, { file: `monaspace-${v.toLowerCase()}.woff2`, found: `Monaspace ${v}` }]),
  );
  function localFontInfo(name) {
    const f = LOCAL_FONTS[name.trim().toLowerCase()];
    if (!f) return null;
    // Declared under the name the graphist typed, so the family in the CSS matches.
    const face = (style) =>
      `@font-face { font-family: "${name}"; src: url("${SERVER}/fonts/${f.file}") format("woff2"); font-weight: 200 800; font-stretch: 100% 125%; font-style: ${style}; font-display: swap; }`;
    return {
      css: `${face("normal")}\n${face("oblique 0deg 11deg")}`,
      kind: "variable, graisse 200 à 800, chasse 100 à 125 %, inclinaison",
      found: f.found,
      local: true,
    };
  }
  const RANGES = ["100..900", "200..900", "100..800", "200..800", "300..900", "300..800", "100..1000", "1..1000", "300..700", "400..900", "400..800", "400..700", "200..700", "100..700"];
  const fontInfo = new Map(); // name -> Promise<{ css, kind, found } | null>
  function loadFont(name) {
    if (!fontInfo.has(name)) {
      fontInfo.set(name, findFont(name).then((info) => {
        if (info) fontFaces.insertAdjacentHTML("beforeend", `<style>${info.css}</style>`);
        document.querySelectorAll(`#equine-design .hint[data-font="${CSS.escape(name)}"]`).forEach((h) => showFont(h, info));
        return info;
      }));
    }
    return fontInfo.get(name);
  }
  async function findFont(name) {
    const local = localFontInfo(name);
    if (local) return local;
    const key = `equine-font:${name}`;
    try {
      const cached = sessionStorage.getItem(key);
      if (cached) return JSON.parse(cached);
    } catch {}
    const get = async (family, axes) => {
      try {
        const r = await fetch(`https://fonts.googleapis.com/css2?family=${encodeURIComponent(family).replace(/%20/g, "+")}${axes}&display=swap`);
        return r.ok ? r.text() : null;
      } catch {
        return null;
      }
    };
    const titled = name.replace(/(^|\s)\S/g, (c) => c.toUpperCase());
    let info = null;
    for (const family of [...new Set([name, titled])]) {
      if (!(await get(family, ""))) continue;
      for (const r of RANGES) {
        const css = (await get(family, `:ital,wght@0,${r};1,${r}`)) ?? (await get(family, `:wght@${r}`));
        if (css) {
          info = { css, kind: `variable, graisse ${r.replace("..", " à ")}`, found: family };
          break;
        }
      }
      if (!info) {
        for (const axes of [":ital,wght@0,300;0,400;0,700;1,400;1,700", ":wght@300;400;700", ":wght@400;700", ""]) {
          const css = await get(family, axes);
          if (css) {
            const weights = axes.match(/\d00/g);
            info = { css, kind: `statique, graisses ${weights ? [...new Set(weights)].join(", ") : "400"}`, found: family };
            break;
          }
        }
      }
      break;
    }
    try {
      if (info) sessionStorage.setItem(key, JSON.stringify(info));
    } catch {}
    return info;
  }
  function showFont(hint, info) {
    hint.classList.toggle("bad", !info);
    hint.textContent = !info
      ? "Introuvable sur Google Fonts : vérifiez le nom."
      : `${info.local ? "" : "Google Fonts "}« ${info.found} » : ${info.kind}.`;
  }

  // Settings as { '["colors","light","--x"]': value }, to compare two states.
  function flat(st) {
    const out = new Map();
    const walk = (node, path) => {
      for (const [k, v] of Object.entries(node)) {
        if (v && typeof v === "object") walk(v, [...path, k]);
        else out.set(JSON.stringify([...path, k]), v);
      }
    };
    walk(st, []);
    return out;
  }
  function setPath(st, path, value) {
    const last = path.at(-1);
    const parent = path.slice(0, -1).reduce((node, k) => (node[k] ??= {}), st);
    if (value === undefined || value === null) delete parent[last];
    else parent[last] = value;
  }
  function diff(from, to) {
    const a = flat(from), b = flat(to);
    return [...new Set([...a.keys(), ...b.keys()])].filter((k) => a.get(k) !== b.get(k)).map((k) => ({ path: JSON.parse(k), value: b.get(k) ?? null }));
  }
  function adopt(server) {
    const base = empty();
    return { ...base, ...server, colors: { ...base.colors, ...server.colors }, styleColors: { ...base.styleColors, ...server.styleColors } };
  }

  // Only what this tab changed is sent; the server merges it into the saved
  // file, so several tabs or people never overwrite each other's work.
  function save() {
    clearTimeout(saveTimer);
    saveTimer = setTimeout(async () => {
      const ops = diff(saved, state);
      if (!ops.length) return;
      const sent = flat(state);
      try {
        const r = await fetch(`${SERVER}/tweaks`, {
          method: "PUT",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ ops, page: location.pathname }),
        });
        if (!r.ok) throw new Error(await r.text());
        saved = adopt(await r.json());
        // Take changes made elsewhere, unless this tab changed the same value meanwhile.
        const theirs = flat(saved), now = flat(state);
        let others = false;
        for (const k of new Set([...theirs.keys(), ...sent.keys()])) {
          if (theirs.get(k) !== sent.get(k) && now.get(k) === sent.get(k)) {
            setPath(state, JSON.parse(k), theirs.get(k));
            others = true;
          }
        }
        if (others) (apply(), render());
        status(`Enregistré à ${new Date().toLocaleTimeString("fr-FR")}`);
        if (diff(saved, state).length) save();
      } catch (e) {
        status(`Non enregistré (${e.message}). Le serveur de design est-il lancé ?`, true);
      }
    }, 600);
  }

  // Coming back to a tab shows what was changed elsewhere in the meantime.
  async function refresh() {
    if (diff(saved, state).length) return; // unsaved edits here; the next save merges
    let changed = !panel.querySelector("details"); // first call: build the panel
    const local = structuredClone(state);
    try {
      const server = adopt(await (await fetch(`${SERVER}/tweaks`)).json());
      if (diff(local, state).length) return; // edited while loading; the next save merges
      changed ||= diff(saved, server).length > 0;
      saved = server;
      // The controls write into `state`'s objects: replace it only when they are rebuilt.
      if (changed) state = structuredClone(saved);
      status("Les changements s'enregistrent automatiquement.");
    } catch {
      status("Serveur de design injoignable : les changements s'affichent mais ne sont pas enregistrés.", true);
    }
    if (changed) (apply(), render());
  }
  window.addEventListener("focus", refresh);
  document.addEventListener("visibilitychange", () => document.visibilityState === "visible" && refresh());

  // `row` is marked as changed; a reset re-renders instead, to show the site's value again.
  function change(update, row) {
    update();
    apply();
    save();
    if (row) {
      row.classList.add("changed");
      row.closest("details")?.classList.add("changed");
    } else render();
  }

  // Current value as #rrggbb for the color picker; alpha is kept in the text field.
  const probe = document.createElement("span");
  function toHex(value) {
    document.body.appendChild(probe);
    probe.style.color = "";
    probe.style.color = value;
    const m = getComputedStyle(probe).color.match(/\d+(\.\d+)?/g) ?? [0, 0, 0];
    probe.remove();
    return "#" + m.slice(0, 3).map((c) => (+c).toString(16).padStart(2, "0")).join("");
  }
  const current = (v) => getComputedStyle(document.body).getPropertyValue(v).trim();
  // A color on this page, for a selector that may end in ::before; "" when the
  // page has no such element.
  function siteColor(selector, property) {
    for (const part of selector.split(",")) {
      const [base, pseudo] = part.trim().split("::");
      const el = document.querySelector(base);
      if (el) return getComputedStyle(el, pseudo ? `::${pseudo}` : null).getPropertyValue(property);
    }
    return "";
  }
  // The site's value, in the unit the control shows.
  function currentStyle(selector, property) {
    const el = document.querySelector(selector);
    if (!el) return "";
    const s = getComputedStyle(el);
    const size = parseFloat(s.fontSize);
    const value = s.getPropertyValue(property);
    if (property === "font-family") return value.split(",")[0].replace(/"/g, "").trim();
    if (property === "line-height") return value === "normal" ? "1.2" : (parseFloat(value) / size).toFixed(2);
    if (property === "letter-spacing") return value === "normal" ? "0" : (parseFloat(value) / size).toFixed(2);
    if (property === "font-style") return value === "italic" ? "italic" : "normal";
    return value;
  }

  const panel = document.createElement("div");
  panel.id = "equine-design";
  panel.lang = "fr";
  panel.innerHTML = `<style>
    #equine-design { position: fixed; right: 16px; bottom: 16px; z-index: 1000; font: 13px/1.4 system-ui, sans-serif; color: #222; }
    #equine-design > .toggle { padding: 8px 14px; border-radius: 20px; border: 0; background: #222; color: #fff; cursor: pointer; box-shadow: 0 2px 8px #0005; }
    #equine-design.open > .toggle { display: none; }
    #equine-design .box { display: none; width: 400px; max-height: calc(100vh - 32px); overflow: auto; background: #fff; border-radius: 8px; box-shadow: 0 4px 24px #0006; padding: 0 14px 12px; }
    #equine-design.open .box { display: block; }
    #equine-design .head { position: sticky; top: 0; background: #fff; display: flex; justify-content: space-between; align-items: center; padding: 10px 0 6px; z-index: 1; }
    #equine-design .close { border: 0; background: none; font-size: 20px; line-height: 1; cursor: pointer; color: #666; padding: 2px 6px; }
    #equine-design .close:hover { color: #000; }
    #equine-design h3 { margin: 14px 0 6px; font-size: 12px; text-transform: uppercase; letter-spacing: .04em; color: #666; }
    #equine-design .row { display: grid; grid-template-columns: 1fr 34px 110px 18px; gap: 6px; align-items: center; margin: 3px 0; }
    #equine-design .row.wide { grid-template-columns: 1fr 160px 18px; }
    #equine-design .weight { display: flex; gap: 6px; align-items: center; }
    #equine-design .weight input[type=range] { flex: 1; min-width: 0; }
    #equine-design .weight input[type=number] { width: 58px; flex: none; }
    #equine-design .sides-row { grid-template-columns: 1fr 200px 18px; }
    #equine-design .sides { display: grid; grid-template-columns: repeat(4, 1fr); gap: 3px; }
    #equine-design .sides label { display: flex; flex-direction: column; align-items: center; }
    #equine-design .sides input { padding: 2px 3px !important; }
    #equine-design .sides small { color: #999; font-size: 10px; line-height: 1.1; }
    #equine-design .hint { grid-column: 1 / -1; color: #2a7; font-size: 12px; margin-top: -2px; }
    #equine-design .hint.bad { color: #c33; }
    #equine-design input[type=text], #equine-design input[type=number], #equine-design select, #equine-design textarea { width: 100%; box-sizing: border-box; padding: 3px 5px; border: 1px solid #bbb; border-radius: 4px; font: inherit; background: #fff; color: #222; }
    #equine-design input[type=color] { width: 34px; height: 24px; padding: 0; border: 1px solid #bbb; border-radius: 4px; }
    #equine-design .reset { border: 0; background: none; cursor: pointer; color: #999; visibility: hidden; }
    #equine-design .changed > .reset { visibility: visible; }
    #equine-design .changed > span:first-child, #equine-design details.changed > summary { font-weight: 600; }
    #equine-design details { border-top: 1px solid #eee; padding: 4px 0; }
    #equine-design summary { cursor: pointer; padding: 2px 0; }
    #equine-design details > div { padding: 2px 0 6px 12px; }
    #equine-design .sub { margin: 8px 0 2px; color: #888; font-size: 12px; }
    #equine-design .status { margin-top: 10px; color: #2a7; }
    #equine-design .status.bad { color: #c33; }
    #equine-design .actions { display: flex; justify-content: flex-end; margin-top: 10px; }
    #equine-design .help { color: #888; font-size: 12px; margin: 4px 0; }
    #equine-design .formats { display: grid; grid-template-columns: repeat(4, 1fr); gap: 0; border: 1px solid #bbb; border-radius: 6px; overflow: hidden; margin: 2px 0 6px; }
    #equine-design .formats button { border: 0; border-left: 1px solid #bbb; background: #fff; color: #222; padding: 5px 2px; cursor: pointer; font: inherit; font-size: 12px; }
    #equine-design .formats button:first-child { border-left: 0; }
    #equine-design .formats button.on { background: #222; color: #fff; }
    #equine-design .formats button.used:not(.on)::after { content: " •"; color: #e5484d; }
    #equine-design .format-note { font-size: 12px; color: #555; margin-bottom: 4px; }
    #equine-design .format-note.warn { color: #b45309; }
    #equine-design details.flash > summary { background: #ffe58a; transition: background 0s; }
    #equine-design details > summary { transition: background 1.2s; border-radius: 3px; }
    #equine-design .marks { margin: 6px 0; }
    #equine-design .mark { display: grid; grid-template-columns: 1fr 18px; gap: 6px; color: #555; font-size: 12px; margin: 2px 0; }
    #equine-design .mark.missing { color: #c33; }
    #equine-design .danger { border: 0; background: none; color: #c33; cursor: pointer; padding: 0; margin-top: 6px; }
    #equine-design-outline { position: fixed; z-index: 999; pointer-events: none; outline: 2px dashed #e5484d; outline-offset: 2px; display: none; }
    #equine-design-outline span { position: absolute; left: -2px; top: -24px; background: #e5484d; color: #fff; font: 12px/1.6 system-ui, sans-serif; padding: 0 6px; border-radius: 3px; white-space: nowrap; }
    #equine-design-bar { position: fixed; z-index: 1001; display: none; gap: 6px; align-items: center; background: #222; color: #fff; padding: 6px 8px; border-radius: 6px; box-shadow: 0 2px 12px #0006; font: 13px/1.4 system-ui, sans-serif; }
    #equine-design-bar select, #equine-design-bar input { font: inherit; padding: 2px 4px; border-radius: 4px; border: 0; }
    #equine-design-bar button { font: inherit; border: 0; border-radius: 4px; padding: 2px 8px; cursor: pointer; background: #fff; color: #222; }
    #equine-design-bar button:hover { background: #ddd; }
    #equine-design-bar .msg { color: #ffb4b4; }
  </style>
  <div class="box">
    <datalist id="equine-code-fonts">${CODE_FONTS.map((f) => `<option value="${f}"></option>`).join("")}</datalist>
    <div class="head"><strong>Réglages de design</strong><button class="close" title="Fermer (Échap)">×</button></div>
    <div class="formats">${FORMATS.map(([f, n]) => `<button data-format="${f}">${n}</button>`).join("")}</div>
    <div class="format-note"></div>
    <div class="scheme"></div>
    <div class="help">Cliquez sur un élément de la page pour ouvrir ses réglages. Pour suivre un lien, fermez le panneau (ou Ctrl+clic).</div>
    <h3>Couleurs</h3><div class="colors"></div>
    <h3>Polices</h3><div class="fonts"></div>
    <h3>Styles de texte</h3><div class="text-styles"></div>
    <h3>Encadrés</h3>
    <div class="help">Les blocs de message (note, info, avertissement). Leur police : Styles de texte, « Titre des encadrés » et « Texte des encadrés ».</div>
    <div class="admonitions"></div>
    <h3>Styles personnalisés</h3>
    <div class="help">Sélectionnez un passage du texte pour lui appliquer un style personnalisé.</div>
    <div class="custom-styles"></div>
    <h3>Mise en page</h3><div class="layout"></div>
    <h3>Notes pour le développeur</h3><textarea rows="4" class="note" placeholder="Pourquoi ces choix, ce qu'il faudrait changer ailleurs..."></textarea>
    <div class="actions"><button class="reset-all">Tout réinitialiser</button></div>
    <div class="status"></div>
  </div><button class="toggle">Design</button>`;
  document.body.appendChild(panel);
  const $ = (s) => panel.querySelector(s);
  const status = (text, bad = false) => {
    $(".status").textContent = text;
    $(".status").classList.toggle("bad", bad);
  };

  // Open or closed is remembered while moving between pages.
  function setOpen(open) {
    panel.classList.toggle("open", open);
    try {
      sessionStorage.setItem("equine-design-open", open ? "1" : "");
    } catch {}
  }
  $(".toggle").onclick = () => setOpen(true);
  $(".close").onclick = () => setOpen(false);
  document.addEventListener("keydown", (e) => e.key === "Escape" && panel.classList.contains("open") && setOpen(false));
  try {
    setOpen(sessionStorage.getItem("equine-design-open") === "1");
  } catch {}

  function el(html) {
    const t = document.createElement("template");
    t.innerHTML = html.trim();
    return t.content.firstChild;
  }
  const RESET = `<button class="reset" title="Revenir à la valeur du site">×</button>`;

  // One row: a label, a control bound to `store[key]`, and a reset button. The
  // key gets the edited format's prefix unless `global` (theme colors, fonts);
  // a format without its own value shows the all-formats one.
  function row(label, store, baseKey, siteValue, control, global = false) {
    const key = global ? baseKey : fkey(baseKey);
    const changed = key in store;
    const value = store[key] ?? store[baseKey] ?? siteValue;
    let r;
    if (control.kind === "color") {
      r = el(`<div class="row"><span>${label}</span><input type="color"><input type="text">${RESET}</div>`);
      const [picker, text] = r.querySelectorAll("input");
      picker.value = toHex(value);
      text.value = value;
      picker.oninput = () => change(() => (store[key] = text.value = picker.value), r);
      text.onchange = () => change(() => ((store[key] = text.value.trim()), (picker.value = toHex(text.value))), r);
    } else if (control.kind === "weight") {
      // Any weight from 1 to 1000: variable fonts show it exactly, static
      // fonts the nearest weight they have.
      r = el(`<div class="row wide"><span>${label}</span><span class="weight"><input type="range" min="1" max="1000" step="1"><input type="number" min="1" max="1000" step="1"></span>${RESET}</div>`);
      const [range, num] = r.querySelectorAll("input");
      range.value = num.value = parseFloat(value) || 400;
      range.oninput = () => change(() => (store[key] = num.value = range.value), r);
      num.oninput = () => num.value !== "" && change(() => (store[key] = range.value = num.value), r);
    } else {
      const input =
        control.kind === "select"
          ? `<select>${control.options.map(([v, text]) => `<option value="${v}">${text}</option>`).join("")}</select>`
          : control.kind === "number"
            ? `<input type="number" step="${control.step}">`
            : `<input type="text" placeholder="Nom sur Google Fonts"${control.code ? ` list="equine-code-fonts"` : ""}>`;
      r = el(`<div class="row wide"><span>${label}</span>${input}${RESET}</div>`);
      const field = r.querySelector("input, select");
      const unit = control.unit ?? "";
      field.value = control.kind === "number" ? parseFloat(value) || 0 : value;
      const commit = () => field.value !== "" && change(() => (store[key] = `${field.value.trim()}${unit}`), r);
      if (control.kind === "font") {
        const hint = el(`<div class="hint"></div>`);
        r.appendChild(hint);
        field.onchange = () => {
          hint.dataset.font = field.value.trim();
          hint.textContent = "Recherche sur Google Fonts...";
          hint.classList.remove("bad");
          commit();
        };
        if (changed) {
          hint.dataset.font = value;
          loadFont(value).then((info) => showFont(hint, info));
        } else hint.textContent = "Police actuelle du site.";
      } else field.oninput = commit;
    }
    r.classList.toggle("changed", changed);
    r.querySelector(".reset").onclick = () => change(() => delete store[key]);
    return r;
  }

  // Four sides of one box property in one row: haut, droite, bas, gauche.
  function sidesRow(label, selector, base) {
    const baseKeys = SIDES.map(([side]) => `${selector}|${base}-${side}`);
    const keys = baseKeys.map(fkey);
    const r = el(`<div class="row wide sides-row"><span></span><span class="sides">${SIDES.map(([, name]) => `<label title="${name}"><input type="number" step="1"><small>${name[0].toUpperCase()}</small></label>`).join("")}</span>${RESET}</div>`);
    r.firstChild.textContent = label;
    const first = selector.split(",")[0];
    r.querySelectorAll("input").forEach((input, i) => {
      input.value = parseFloat(state.styles[keys[i]] ?? state.styles[baseKeys[i]] ?? currentStyle(first, `${base}-${SIDES[i][0]}`)) || 0;
      input.oninput = () => input.value !== "" && change(() => (state.styles[keys[i]] = `${input.value}px`), r);
    });
    r.classList.toggle("changed", keys.some((k) => k in state.styles));
    r.querySelector(".reset").onclick = () => change(() => keys.forEach((k) => delete state.styles[k]));
    return r;
  }
  const layoutRow = (label, selector, property) =>
    property === "padding"
      ? sidesRow(`${label} (px)`, selector, "padding")
      : row(`${label} (px)`, state.styles, `${selector}|${property}`, currentStyle(selector.split(",")[0], property), px);

  // `key` names the group for click-to-focus and keeps it open across re-renders.
  function group(label, rows, key) {
    const g = el(`<details><summary></summary><div></div></details>`);
    g.querySelector("summary").textContent = label;
    g.dataset.key = key;
    g.open = openGroups.has(key);
    g.ontoggle = () => (g.open ? openGroups.add(key) : openGroups.delete(key));
    g.classList.toggle("changed", rows.some((r) => r.classList.contains("changed")));
    g.querySelector("div").replaceChildren(...rows);
    return g;
  }

  function renderFormat() {
    const used = new Set([...Object.keys(state.styles), ...Object.values(state.styleColors).flatMap(Object.keys)].map((k) => splitKey(k).format));
    panel.querySelectorAll(".formats button").forEach((b) => {
      b.classList.toggle("on", b.dataset.format === format);
      b.classList.toggle("used", used.has(b.dataset.format) && b.dataset.format !== "all");
    });
    const win = windowFormat();
    const note = $(".format-note");
    const width = `${innerWidth} px`;
    if (format === "all") {
      note.textContent = `Les réglages s'appliquent à tous les formats, sauf là où un format a sa propre valeur. Fenêtre actuelle : ${FORMAT_NAMES[win]} (${width}).`;
    } else if (format === win) {
      note.textContent = `Réglages pour ${FORMAT_NAMES[format]} seulement (ils l'emportent sur « Tous les formats »). Couleurs du thème et polices : communes à tous les formats.`;
    } else {
      note.textContent = `Vous réglez ${FORMAT_NAMES[format]}, mais la fenêtre est en format ${FORMAT_NAMES[win]} (${width}) : redimensionnez-la, ou utilisez le mode adaptatif du navigateur (Ctrl+Maj+M), pour voir l'effet.`;
    }
    note.classList.toggle("warn", format !== "all" && format !== win);
  }
  panel.querySelectorAll(".formats button").forEach((b) => {
    b.onclick = () => {
      format = b.dataset.format;
      try {
        sessionStorage.setItem("equine-design-format", format);
      } catch {}
      render();
    };
  });
  addEventListener("resize", () => panel.classList.contains("open") && renderFormat());

  function render() {
    renderFormat();
    const name = scheme();
    $(".scheme").textContent = `Les couleurs s'appliquent au thème ${THEME_NAMES[name]} (changez de thème avec l'icône soleil/lune de l'en-tête).`;
    $(".colors").replaceChildren(
      ...COLORS.map(([label, v]) => row(label, state.colors[name], v, current(v), { kind: "color" }, true)),
    );
    $(".fonts").replaceChildren(
      ...FONTS.map(([label, v]) => row(label, state.fonts, v, current(v).replace(/"/g, ""), { kind: "font", code: v === "--md-code-font" }, true)),
    );
    $(".text-styles").replaceChildren(
      ...TEXT_STYLES.map(([label, selector, family, spacing, hover, box]) => {
        const rows = FONT_PROPS.map(([propLabel, property, baseControl]) => {
          const control = property === "font-family" && family === "monospace" ? { ...baseControl, code: true } : baseControl;
          const store = property === "color" ? state.styleColors[name] : state.styles;
          const target = control.within ? within(selector, control.within) : selector;
          return row(propLabel, store, `${target}|${property}`, currentStyle(target, property) || "700", control);
        });
        if (hover) {
          rows.push(row("Couleur au survol (ce thème)", state.styleColors[name], `${hoverOf(selector)}|color`, current("--md-accent-fg-color"), { kind: "color" }));
        }
        if (box) {
          rows.push(el(`<div class="sub">Encadrement</div>`));
          for (const [propLabel, property, control] of BOX_PROPS) {
            if (control.kind === "sides") rows.push(sidesRow(propLabel, selector, property));
            else {
              const store = THEMED.has(property) ? state.styleColors[name] : state.styles;
              const site = THEMED.has(property) ? siteColor(selector, property) : currentStyle(selector, property);
              rows.push(row(propLabel, store, `${selector}|${property}`, site, control));
            }
          }
        }
        if (spacing) {
          rows.push(el(`<div class="sub">Espacement</div>`));
          for (const [propLabel, property, control] of SPACING_PROPS) {
            rows.push(row(propLabel, state.styles, `${selector}|${property}`, currentStyle(selector, property), control));
          }
        }
        return group(label, rows, `text:${label}`);
      }),
    );
    $(".admonitions").replaceChildren(
      group("Forme", ADMONITION_SHAPE.map(([label, selector, property]) => layoutRow(label, selector, property)), "admonition:shape"),
      ...ADMONITION_TYPES.map(([type, label]) =>
        group(`Encadré « ${label} »`, ADMONITION_COLORS.map(([colorLabel, selectorOf, property]) => {
          const selector = selectorOf(type);
          return row(`${colorLabel} (ce thème)`, state.styleColors[name], `${selector}|${property}`, siteColor(selector, property), { kind: "color" });
        }), `admonition:${type}`),
      ),
    );
    $(".custom-styles").replaceChildren(...Object.entries(state.customStyles).map(([id, styleName]) => customGroup(id, styleName, name)));
    $(".layout").replaceChildren(
      ...LAYOUT.map(([label, items]) =>
        group(label, items.map(([itemLabel, selector, property]) => layoutRow(itemLabel, selector, property)), `layout:${label}`),
      ),
    );
    $(".note").value = state.note ?? "";
  }

  $(".note").oninput = () => {
    state.note = $(".note").value;
    save();
  };
  let armed = false;
  $(".reset-all").onclick = () => {
    if (!armed) {
      armed = true;
      $(".reset-all").textContent = "Cliquez encore pour tout réinitialiser";
      setTimeout(() => ((armed = false), ($(".reset-all").textContent = "Tout réinitialiser")), 3000);
      return;
    }
    armed = false;
    $(".reset-all").textContent = "Tout réinitialiser";
    change(() => (state = { ...empty(), note: state.note }));
  };
  new MutationObserver(render).observe(document.body, { attributes: true, attributeFilter: ["data-md-color-scheme"] });

  // ---- Custom styles and the passages they are applied to ----

  function customGroup(id, styleName, theme) {
    const selector = customSelector(id);
    const nameRow = el(`<div class="row wide"><span>Nom</span><input type="text" maxlength="64"><span></span></div>`);
    const nameField = nameRow.querySelector("input");
    nameField.value = styleName;
    nameField.onchange = () => nameField.value.trim() && change(() => (state.customStyles[id] = nameField.value.trim()));
    const rows = [nameRow];
    for (const [propLabel, property, control] of CUSTOM_PROPS) {
      const store = THEMED.has(property) ? state.styleColors[theme] : state.styles;
      const target = control.within ? within(selector, control.within) : selector;
      const site = property === "background-color" ? "transparent" : currentStyle(control.within ? ".md-typeset strong" : ".md-content .md-typeset", property) || "700";
      rows.push(row(propLabel, store, `${target}|${property}`, site, control));
    }
    const marks = Object.entries(state.marks).filter(([, m]) => m.style === id);
    const list = el(`<div class="marks"><div class="sub">Passages (${marks.length})</div></div>`);
    for (const [markId, m] of marks) {
      const item = el(`<div class="mark"><span></span><button class="reset" style="visibility:visible" title="Retirer ce style de ce passage">×</button></div>`);
      const here = m.page === location.pathname;
      item.classList.toggle("missing", here && !document.querySelector(`[data-equine-mark="${markId}"]`));
      item.firstChild.textContent = `« ${m.quote.length > 60 ? m.quote.slice(0, 60) + "…" : m.quote} »${here ? "" : ` (${m.page})`}${item.classList.contains("missing") ? " : introuvable sur cette page" : ""}`;
      item.querySelector("button").onclick = () => change(() => delete state.marks[markId]);
      list.appendChild(item);
    }
    rows.push(list);
    const del = el(`<button class="danger">Supprimer ce style</button>`);
    let armed = false;
    del.onclick = () => {
      if (!armed) {
        armed = true;
        del.textContent = "Cliquez encore pour supprimer le style et ses passages";
        setTimeout(() => ((armed = false), (del.textContent = "Supprimer ce style")), 3000);
        return;
      }
      change(() => {
        delete state.customStyles[id];
        for (const [k, m] of Object.entries(state.marks)) if (m.style === id) delete state.marks[k];
        const ours = (k) => splitKey(k).key.startsWith(`${selector}|`);
        for (const k of Object.keys(state.styles)) if (ours(k)) delete state.styles[k];
        for (const c of Object.values(state.styleColors)) for (const k of Object.keys(c)) if (ours(k)) delete c[k];
      });
    };
    rows.push(del);
    return group(styleName, rows, `custom:${id}`);
  }

  // Passages are found in the page's text (all text nodes of the content, the
  // same string Range.toString gives): first with their surrounding text, then
  // alone. Each text node inside is wrapped in its own span, so a passage may
  // cross paragraphs or formatting.
  const content = () => document.querySelector(".md-content");
  let wrapped = "";
  function wrapMarks(force = false) {
    const root = content();
    if (!root) return;
    const here = Object.entries(state.marks).filter(([, m]) => m.page === location.pathname);
    const signature = JSON.stringify(here);
    if (signature === wrapped && !force) return;
    wrapped = signature;
    root.querySelectorAll("span[data-equine-mark]").forEach((s) => s.replaceWith(...s.childNodes));
    root.normalize();
    for (const [id, m] of here) {
      const text = root.textContent;
      let start = text.indexOf(m.prefix + m.quote + m.suffix);
      start = start >= 0 ? start + m.prefix.length : text.indexOf(m.quote);
      if (start < 0) continue;
      wrapRange(root, start, start + m.quote.length, id, m.style);
    }
  }
  function wrapRange(root, start, end, id, styleId) {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    const pieces = [];
    for (let pos = 0, node; (node = walker.nextNode()); pos += node.data.length) {
      const a = Math.max(start, pos), b = Math.min(end, pos + node.data.length);
      if (a < b) pieces.push([node, a - pos, b - pos]);
    }
    for (const [node, a, b] of pieces) {
      if (!node.data.slice(a, b).trim() || node.parentElement.closest("script, style, svg")) continue;
      const middle = node.splitText(a);
      middle.splitText(b - a);
      const span = document.createElement("span");
      span.className = `equine-style-${styleId}`;
      span.dataset.equineMark = id;
      middle.replaceWith(span);
      span.appendChild(middle);
    }
  }
  // Offset of a selection boundary in the content's text.
  function textOffset(root, node, offset) {
    const r = document.createRange();
    r.setStart(root, 0);
    r.setEnd(node, offset);
    return r.toString().length;
  }

  // ---- Clicking on the page: open the related settings ----

  const outline = el(`<div id="equine-design-outline"><span></span></div>`);
  document.body.appendChild(outline);
  // The most specific thing a click means: a styled passage, then the
  // innermost text style, then the layout area around it.
  const LAYOUT_AREAS = [
    [".md-sidebar--primary", "layout:Colonne de navigation (gauche)"],
    [".md-sidebar--secondary", "layout:Table des matières (droite)"],
    [".md-header", "layout:En-tête"],
    [".md-typeset pre", "layout:Blocs de code"],
    [".md-content", "layout:Contenu"],
  ];
  function target(node, x, y) {
    // Material lets clicks pass through the navigation's section titles; a
    // click on a title's area still means the title.
    for (const title of document.querySelectorAll(".md-sidebar--primary .md-nav__item--section > .md-nav__link")) {
      const r = title.getBoundingClientRect();
      if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) node = title;
    }
    const mark = node.closest("[data-equine-mark]");
    if (mark) {
      const id = mark.className.replace("equine-style-", "");
      return { key: `custom:${id}`, el: mark, label: state.customStyles[id] ?? "Style personnalisé" };
    }
    let best = null;
    for (const [label, selector] of TEXT_STYLES) {
      const hit = node.closest(targets(selector, "color"));
      if (hit && (!best || best.el.contains(hit))) best = { key: `text:${label}`, el: hit, label };
    }
    if (best?.key === "text:Texte des encadrés") {
      const type = ADMONITION_TYPES.find(([t]) => best.el.classList.contains(t));
      if (type) return { key: `admonition:${type[0]}`, el: best.el, label: `Encadré « ${type[1]} »` };
    }
    if (best) return best;
    for (const [selector, key] of LAYOUT_AREAS) {
      const hit = node.closest(selector);
      if (hit) return { key, el: hit, label: key.slice(7) };
    }
    return null;
  }
  const isOurs = (node) => node.closest?.("#equine-design, #equine-design-bar");
  // Material's own controls keep working: theme switch, search, section toggles.
  // The navigation's title and section titles are labels too, but show text.
  const isControl = (node) => {
    const control = node.closest?.("label, button, input, select, textarea, form, .md-search");
    return !!control && !control.matches(".md-nav__item--section > label.md-nav__link, label.md-nav__title");
  };
  const inspecting = () => panel.classList.contains("open");

  function focusGroup(key) {
    const g = panel.querySelector(`details[data-key="${CSS.escape(key)}"]`);
    if (!g) return;
    openGroups.add(key); // a re-render right after (the click focused the window) keeps it open
    g.open = true;
    g.scrollIntoView({ block: "start", behavior: "smooth" });
    g.classList.add("flash");
    setTimeout(() => g.classList.remove("flash"), 50);
  }
  document.addEventListener("mousemove", (e) => {
    const t = inspecting() && !isOurs(e.target) && !isControl(e.target) && target(e.target, e.clientX, e.clientY);
    if (!t) return void (outline.style.display = "none");
    const r = t.el.getBoundingClientRect();
    Object.assign(outline.style, { display: "block", left: `${r.left}px`, top: `${r.top}px`, width: `${r.width}px`, height: `${r.height}px` });
    outline.firstChild.textContent = t.label;
  }, true);
  document.addEventListener("click", (e) => {
    if (!inspecting() || isOurs(e.target) || isControl(e.target) || e.ctrlKey || e.metaKey) return;
    if (!getSelection().isCollapsed) return void e.preventDefault(); // a text selection, handled by the bar
    const t = target(e.target, e.clientX, e.clientY);
    if (!t) return;
    e.preventDefault();
    e.stopPropagation();
    focusGroup(t.key);
  }, true);

  // ---- Selecting text: the bar to apply a custom style ----

  const bar = el(`<div id="equine-design-bar" lang="fr">Style :
    <select></select><button class="apply">Appliquer</button>
    <span>ou</span><input type="text" placeholder="Nouveau style" maxlength="64"><button class="create">Créer</button>
    <span class="msg"></span></div>`);
  document.body.appendChild(bar);
  let selection = null; // { start, end } in the content's text
  function hideBar() {
    bar.style.display = "none";
    selection = null;
  }
  document.addEventListener("mouseup", (e) => {
    if (isOurs(e.target)) return;
    setTimeout(() => {
      const sel = getSelection();
      const root = content();
      if (!inspecting() || !root || sel.isCollapsed || !root.contains(sel.anchorNode) || !root.contains(sel.focusNode)) return hideBar();
      const range = sel.getRangeAt(0);
      selection = { start: textOffset(root, range.startContainer, range.startOffset), end: textOffset(root, range.endContainer, range.endOffset) };
      const styles = Object.entries(state.customStyles);
      bar.querySelector("select").innerHTML = styles.map(([id, n]) => `<option value="${id}"></option>`).join("");
      styles.forEach(([, n], i) => (bar.querySelector("select").options[i].textContent = n));
      bar.querySelector("select").style.display = bar.querySelector(".apply").style.display = bar.querySelector("span").style.display = styles.length ? "" : "none";
      bar.querySelector(".msg").textContent = "";
      const r = range.getBoundingClientRect();
      bar.style.display = "flex";
      bar.style.left = `${Math.max(8, Math.min(r.left, innerWidth - bar.offsetWidth - 8))}px`;
      bar.style.top = `${r.bottom + 8 + bar.offsetHeight > innerHeight ? r.top - bar.offsetHeight - 8 : r.bottom + 8}px`;
    });
  });
  document.addEventListener("keydown", (e) => e.key === "Escape" && hideBar());
  function applyStyle(styleId, newName) {
    if (!selection) return;
    const text = content().textContent;
    const quote = text.slice(selection.start, selection.end);
    if (!quote.trim()) return hideBar();
    if (quote.length > 500) return void (bar.querySelector(".msg").textContent = "500 caractères au plus.");
    const markId = newId("m");
    change(() => {
      if (newName) state.customStyles[styleId] = newName;
      state.marks[markId] = {
        page: location.pathname,
        quote,
        prefix: text.slice(Math.max(0, selection.start - 32), selection.start),
        suffix: text.slice(selection.end, selection.end + 32),
        style: styleId,
      };
    });
    getSelection().removeAllRanges();
    hideBar();
    focusGroup(`custom:${styleId}`);
  }
  bar.querySelector(".apply").onclick = () => applyStyle(bar.querySelector("select").value);
  bar.querySelector(".create").onclick = () => {
    const name = bar.querySelector("input").value.trim();
    if (!name) return void (bar.querySelector(".msg").textContent = "Donnez un nom au style.");
    bar.querySelector("input").value = "";
    applyStyle(newId("s"), name);
  };

  refresh();
})();
