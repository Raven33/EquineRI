// Exports the docs site to one vector PDF for the graphist, who edits it in
// Affinity and sends a PDF back (read it with read_back.py, README.md).
//
// Pages, in order: a design-tokens page per theme (one labeled swatch per
// color, one labeled sample per text style, measured from the live site),
// then full-height screens of SCREENS in light, then in dark.
//
// Usage, from the repository root, with the site served (built or `mkdocs serve`):
//   node docs/site/design/export.mjs http://127.0.0.1:8000 docs/site/design/out/EquineRI-design.pdf
// Needs Chromium (CHROME=<path> to override) and pdfunite (poppler).

import { spawn, execFileSync } from "node:child_process";
import { mkdtempSync, writeFileSync, mkdirSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, dirname } from "node:path";

const WIDTH = 1300; // CSS px; desktop layout with both side columns
const SCREENS = [
  ["Home", "index.html"],
  ["Concept page: Timeline points", "concepts/timeline.html"],
  ["Reference page: RI::createBuffer", "reference/buffer.html"],
];
const SCHEMES = [
  ["Light", "light"],
  ["Dark", "dark"],
];
// [label, CSS variable]. Labels are how read_back.py names what changed.
const COLORS = [
  ["Header background", "--md-primary-fg-color"],
  ["Header text", "--md-primary-bg-color"],
  ["Accent (hover, focus)", "--md-accent-fg-color"],
  ["Page background", "--md-default-bg-color"],
  ["Body text", "--md-default-fg-color"],
  ["Secondary text", "--md-default-fg-color--light"],
  ["Links", "--md-typeset-a-color"],
  ["Navigation column background", "--equine-nav-bg-color"],
  ["Code background", "--md-code-bg-color"],
  ["Code text", "--md-code-fg-color"],
  ["Footer background", "--md-footer-bg-color"],
];
// [label, selector on the timeline page].
const TYPES = [
  ["Header title", ".md-header__topic"],
  ["Page title (H1)", ".md-content .md-typeset h1"],
  ["Section heading (H2)", ".md-content .md-typeset h2"],
  ["Subsection heading (H3)", ".md-content .md-typeset h3"],
  ["Body text", ".md-content .md-typeset p"],
  ["Inline code", ".md-content .md-typeset p code"],
  ["Code block", ".md-content .md-typeset pre code"],
  ["Navigation link", ".md-sidebar--primary .md-nav__link"],
  ["Navigation section title", ".md-sidebar--primary .md-nav__item--section > .md-nav__link"],
  ["Current page link", ".md-sidebar--primary a.md-nav__link--active"],
  ["Table of contents link", ".md-sidebar--secondary .md-nav__link"],
];
// Chromium can only put a variable font in a PDF as Type 3 glyphs, which
// Affinity cannot edit as text. So the pages are first loaded with their real
// fonts to list the faces they use (family, style, weight); static_fonts.py
// makes fixed instances of those Google Fonts at exactly those weights; then
// every Google Fonts stylesheet request is answered with them while printing.
// The graphist needs the same fonts installed to edit the text.
const GENERIC = /^(-|serif$|sans-serif$|monospace$|system-ui$|cursive$|fantasy$|ui-)/;
const STATIC_FONTS = join(dirname(new URL(import.meta.url).pathname), "static_fonts.py");

const [siteArg, outArg] = process.argv.slice(2);
if (!siteArg || !outArg) {
  console.error("usage: node export.mjs <site url> <out.pdf>");
  process.exit(2);
}
const site = siteArg.replace(/\/$/, "");
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// Minimal Chrome DevTools Protocol client over Node's built-in WebSocket.
class Cdp {
  constructor(ws) {
    this.ws = ws;
    this.next = 0;
    this.pending = new Map();
    this.waiters = [];
    this.handlers = new Map();
    ws.onmessage = (e) => {
      const m = JSON.parse(e.data);
      if (m.id && this.pending.has(m.id)) {
        const { resolve, reject } = this.pending.get(m.id);
        this.pending.delete(m.id);
        m.error ? reject(new Error(m.error.message)) : resolve(m.result);
      } else if (m.method) {
        this.handlers.get(m.method)?.(m.params);
        this.waiters = this.waiters.filter((w) => !(w.method === m.method && (w.resolve(m.params), true)));
      }
    };
  }
  send(method, params = {}) {
    const id = ++this.next;
    this.ws.send(JSON.stringify({ id, method, params }));
    return new Promise((resolve, reject) => this.pending.set(id, { resolve, reject }));
  }
  on(method, handler) {
    this.handlers.set(method, handler);
  }
  once(method) {
    return new Promise((resolve) => this.waiters.push({ method, resolve }));
  }
  async eval(expression) {
    const r = await this.send("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description ?? "evaluate failed");
    return r.result.value;
  }
}

async function launch(profile) {
  const chrome = spawn(process.env.CHROME ?? "chromium", [
    "--headless=new",
    "--remote-debugging-port=0",
    `--user-data-dir=${profile}`,
    "--hide-scrollbars",
    "about:blank",
  ]);
  const port = await new Promise((resolve, reject) => {
    let err = "";
    chrome.stderr.on("data", (d) => {
      err += d;
      const m = err.match(/DevTools listening on ws:\/\/[^:]+:(\d+)\//);
      if (m) resolve(m[1]);
    });
    chrome.on("exit", (code) => reject(new Error(`chromium exited (${code}):\n${err}`)));
  });
  const target = await (await fetch(`http://127.0.0.1:${port}/json/new?about:blank`, { method: "PUT" })).json();
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((r, j) => ((ws.onopen = r), (ws.onerror = j)));
  const cdp = new Cdp(ws);
  await cdp.send("Page.enable");
  return { chrome, cdp };
}

// From now on, Google Fonts stylesheets are answered with `css`.
async function serveFonts(cdp, css) {
  // The first pass loaded the real stylesheets: keep the cache from serving them.
  await cdp.send("Network.enable");
  await cdp.send("Network.setCacheDisabled", { cacheDisabled: true });
  cdp.on("Fetch.requestPaused", ({ requestId }) =>
    cdp.send("Fetch.fulfillRequest", {
      requestId,
      responseCode: 200,
      responseHeaders: [{ name: "Content-Type", value: "text/css" }],
      body: Buffer.from(css).toString("base64"),
    }),
  );
  await cdp.send("Fetch.enable", { patterns: [{ urlPattern: "*://fonts.googleapis.com/*" }] });
}

// The faces the open page's text uses: [family, style, weight].
function usedFaces(cdp) {
  return cdp.eval(`(() => {
    const faces = new Set();
    for (const el of document.querySelectorAll("body *")) {
      if (![...el.childNodes].some((n) => n.nodeType === 3 && n.data.trim())) continue;
      const s = getComputedStyle(el);
      const family = s.fontFamily.split(",")[0].replace(/["']/g, "").trim();
      faces.add(JSON.stringify([family, s.fontStyle === "normal" ? "normal" : "italic", s.fontWeight]));
    }
    return [...faces].map((f) => JSON.parse(f));
  })()`);
}

async function open(cdp, url, scheme) {
  await cdp.send("Emulation.setEmulatedMedia", {
    media: "screen",
    features: [{ name: "prefers-color-scheme", value: scheme }],
  });
  await cdp.send("Emulation.setDeviceMetricsOverride", { width: WIDTH, height: 900, deviceScaleFactor: 1, mobile: false });
  const loaded = cdp.once("Page.loadEventFired");
  await cdp.send("Page.navigate", { url });
  await loaded;
  await cdp.eval("document.fonts.ready.then(() => true)");
  await sleep(1500); // Mermaid renders after load
  // Printing re-opens the collapsed navigation sections (their 0fr grid rows
  // grow back), leaving gaps; pin them at their on-screen height.
  await cdp.eval(`document.querySelectorAll(".md-nav__item--nested > .md-nav").forEach((n) => {
    n.style.height = n.getBoundingClientRect().height + "px";
    n.style.overflow = "hidden";
  })`);
}

// One PDF page as tall as the whole screen, so nothing is cut by pagination.
async function printFullHeight(cdp, file) {
  const height = async () => cdp.eval("Math.ceil(document.documentElement.scrollHeight)");
  let h = await height();
  await cdp.send("Emulation.setDeviceMetricsOverride", { width: WIDTH, height: h, deviceScaleFactor: 1, mobile: false });
  await sleep(500);
  h = Math.max(h, await height());
  const { data } = await cdp.send("Page.printToPDF", {
    printBackground: true,
    paperWidth: WIDTH / 96,
    paperHeight: h / 96,
    marginTop: 0,
    marginBottom: 0,
    marginLeft: 0,
    marginRight: 0,
    pageRanges: "1",
  });
  writeFileSync(file, Buffer.from(data, "base64"));
}

// Reads the token values from the page currently open, colors as rgb()/rgba().
function measureTokens(cdp) {
  return cdp.eval(`(() => {
    const probe = document.createElement("span");
    document.body.appendChild(probe);
    const resolve = (value) => { probe.style.color = ""; probe.style.color = value; return getComputedStyle(probe).color; };
    const body = getComputedStyle(document.body);
    const colors = ${JSON.stringify(COLORS)}.map(([label, v]) => ({ label, variable: v, value: resolve(body.getPropertyValue(v).trim()) }));
    probe.remove();
    const types = ${JSON.stringify(TYPES)}.map(([label, sel]) => {
      const el = document.querySelector(sel);
      if (!el) return { label, selector: sel, missing: true };
      const s = getComputedStyle(el);
      // The sample is drawn on the background the text sits on, found by
      // walking up to the first ancestor that paints one.
      let bg = "rgba(0, 0, 0, 0)";
      const clear = (c) => c === "transparent" || (c.startsWith("rgba") && c.endsWith(", 0)"));
      for (let a = el; a && clear(bg); a = a.parentElement) bg = getComputedStyle(a).backgroundColor;
      return { label, selector: sel, family: s.fontFamily, size: s.fontSize, weight: s.fontWeight,
               style: s.fontStyle, lineHeight: s.lineHeight, color: s.color, background: bg };
    });
    return { colors, types };
  })()`);
}

const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);

function tokensHtml(schemeName, tokens, contents) {
  const swatches = tokens.colors
    .map((c) => `<div class="row"><div class="label">${esc(c.label)}</div>
      <div class="swatch" style="background:${c.value}"></div>
      <div class="note">${esc(c.variable)} &nbsp; ${esc(c.value)}</div></div>`)
    .join("");
  const types = tokens.types
    .filter((t) => !t.missing)
    .map((t) => `<div class="row"><div class="label">${esc(t.label)}</div>
      <div class="sample" style="background:${t.background};font-family:${esc(t.family)};font-size:${t.size};font-weight:${t.weight};font-style:${t.style};color:${t.color}">${esc(t.label)} sample, 0123</div>
      <div class="note">${esc(t.family.split(",")[0].replace(/"/g, ""))} ${t.weight}, ${t.size}</div></div>`)
    .join("");
  return `<!doctype html><html><head><meta charset="utf-8"><link rel="stylesheet" href="${site}/assets/stylesheets/extra.css">
  <style>
    body { margin: 48px 64px; font: 14px/1.4 var(--md-text-font), sans-serif; color: #222; background: #fff; }
    h1 { font-weight: 400; font-size: 28px; margin: 0 0 4px; }
    h2 { font-weight: 400; font-size: 20px; margin: 36px 0 12px; }
    .intro { color: #555; max-width: 900px; margin-bottom: 8px; }
    .row { display: flex; align-items: center; gap: 24px; min-height: 64px; border-top: 1px solid #ddd; }
    .label { width: 260px; flex: none; }
    .swatch { width: 160px; height: 48px; flex: none; outline: 1px solid #ccc; }
    .sample { min-width: 640px; flex: none; padding: 8px 16px; white-space: nowrap; } /* one line: read back by row */
    .note { color: #888; font-size: 12px; }
    ol { color: #555; }
  </style></head><body>
  <h1>EquineRI design tokens: ${esc(schemeName)} theme</h1>
  <p class="intro">Change a swatch's fill or a sample's font, size, weight or color, and the site
  will follow. Keep the labels on the left as they are: they are how the changes are read back.
  The grey notes are the current values; they don't need updating.</p>
  <h2>Colors</h2>${swatches}
  <h2>Text styles</h2>${types}
  <h2>Pages in this file</h2><ol>${contents.map((c) => `<li>${esc(c)}</li>`).join("")}</ol>
  </body></html>`;
}

const work = mkdtempSync(join(tmpdir(), "equine-design-"));
const { chrome, cdp } = await launch(join(work, "profile"));
try {
  const contents = [
    ...SCHEMES.map(([name]) => `Design tokens, ${name.toLowerCase()} theme`),
    ...SCHEMES.flatMap(([name]) => SCREENS.map(([title]) => `${title}, ${name.toLowerCase()} theme`)),
  ];
  // Every page to print, as [url, scheme, label], the token pages first.
  const toPrint = [];
  for (const [name, scheme] of SCHEMES) {
    await open(cdp, `${site}/concepts/timeline.html`, scheme);
    const html = join(work, `tokens-${scheme}.html`);
    writeFileSync(html, tokensHtml(name, await measureTokens(cdp), contents));
    toPrint.push([`file://${html}`, "light", `tokens, ${scheme}`]);
  }
  for (const [, scheme] of SCHEMES) for (const [, path] of SCREENS) toPrint.push([`${site}/${path}`, scheme, `${path}, ${scheme}`]);

  const faces = new Map();
  for (const [url, scheme] of toPrint) {
    await open(cdp, url, scheme);
    for (const [family, style, weight] of await usedFaces(cdp)) {
      if (!GENERIC.test(family)) faces.set(`${family.toLowerCase()}|${style}|${weight}`, { family, style, weight: Number(weight) });
    }
  }
  console.log(`making static fonts for ${faces.size} faces`);
  const css = execFileSync("uv", ["run", "-q", "--with", "fonttools", "--with", "brotli", "python", "-I", STATIC_FONTS], {
    input: JSON.stringify({ faces: [...faces.values()] }),
    stdio: ["pipe", "pipe", "inherit"],
    maxBuffer: 512 * 1024 * 1024,
  }).toString();
  await serveFonts(cdp, css);

  const pages = [];
  for (const [url, scheme, label] of toPrint) {
    await open(cdp, url, scheme);
    pages.push(join(work, `${pages.length}.pdf`));
    await printFullHeight(cdp, pages.at(-1));
    console.log(label);
  }
  mkdirSync(dirname(outArg), { recursive: true });
  execFileSync("pdfunite", [...pages, outArg]);
  console.log(`wrote ${outArg} (${pages.length} pages)`);
} finally {
  chrome.kill();
  rmSync(work, { recursive: true, force: true });
}
