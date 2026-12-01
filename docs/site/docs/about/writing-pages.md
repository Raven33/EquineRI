# Writing pages

How this site is built and how to add to it. A feature is not done until its page exists;
its snippets may follow later.

## Build the site

From the repository root, create the Python virtual environment once:

```text
python3 -m venv .venv
.venv/bin/pip install -r docs/site/requirements.txt
```

Then start a live preview or build the site:

```text
.venv/bin/mkdocs serve -f docs/site/mkdocs.yml          # live preview at http://127.0.0.1:8000
.venv/bin/mkdocs build --strict -f docs/site/mkdocs.yml # the site, in docs/site/site/
```

Every build first runs `docs/site/scripts/generate.py`, which regenerates the signatures from
the headers, the [decision log](../design-notes/decisions.md), and the
[coverage report](coverage.md), and then runs the code-documentation check
(`docs/site/scripts/code_docs_check.py`). You can run the generators on their own with
`python3 docs/site/scripts/generate.py` (standard library only).

The built site works offline: open `docs/site/site/index.html` in a browser. The version
selector only appears when multiple versions are built and served over HTTP (see
[Versions](#versions)).

## Where things are

| Path | What |
|---|---|
| `docs/site/mkdocs.yml` | Site configuration and navigation. |
| `docs/site/mkdocs.release.yml` | The release build: `mkdocs.yml` without the internal pages ([below](#release-builds)). |
| `docs/site/docs/` | The pages. `page.md` is English; `page.fr.md` is its French translation. |
| `docs/site/templates/reference-page.md` | The template for a reference page. |
| `docs/site/snippets/{ri,vulkan,d3d12}/` | Code examples: complete, compilable source files. |
| `docs/site/snippets/hlsl/` | Shaders for the examples, compiled to SPIR-V and DXIL with RI's CMake shader rule. |
| `docs/site/scripts/` | Header extraction, decision log, coverage report, and code-documentation check. |
| `docs/site/hooks/equine_docs.py` | Runs `generate.py` before each build and replaces missing includes with placeholders. |
| `docs/site/generated/` | Generated includes (signatures, `api.json`). Not committed. |
| `docs/site/versions/` | Every version with the selector, from `scripts/build_versions.py` ([below](#versions)). Not committed. |
| `docs/site/docs/assets/` | The bundled Mermaid script and `extra.css` (the site's fonts and colors). |
| `docs/site/hooks/design_panel.py` | Adds the design tweak panel, under `mkdocs serve` only. |
| `docs/site/design/` | Design tools for the site's look: a PDF round trip and the tweak panel; see its `README.md`. |

## Add a reference page

1. Copy `docs/site/templates/reference-page.md` to `docs/site/docs/reference/<name>.md`.
2. List the symbols the page documents in its front matter, e.g.
   `symbols: [RI::createDevice, RI::destroyDevice]`. The coverage report uses this list.
3. Add the page to `nav` in `docs/site/mkdocs.yml`.
4. Write the prose for someone who has not used Vulkan or D3D12: plain words, one step at a
   time.
5. Reference the snippets in the page even before their files exist; missing snippets render
   as placeholders instead of failing the build.

## Snippets

A snippet is a **complete source file** (includes, `main`, cleanup) under
`docs/site/snippets/`, in the folder of the backend it is compiled against:

- `ri/`: RI code, compiled once per enabled backend.
- `vulkan/`: canonical Vulkan code, and code using `<RI/Vk/Native.hpp>`.
- `d3d12/`: canonical D3D12 code, and code using `<RI/D3D12/Native.hpp>`.
- `hlsl/`: shaders, compiled with `equine_add_shaders` into `EQUINE_SHADER_DIR` for the RI
  snippets.

A page shows only a **named section** of the file, between two marker comments:

```cpp
// ;--8<-- [start:create-device]
RI::Device device = RI::createDevice({.gpu = chosen});
// ;--8<-- [end:create-device]
```

(Omit the `;` in real files; it is only here to stop MkDocs from treating these lines as
snippet directives on this page.) Section names must start with a lowercase letter and may
contain lowercase letters, digits, `-`, and `_`. Sections may nest, and the shown lines are
dedented. In a page, include a section like this:

````markdown
```cpp
;--8<-- "snippets/ri/device.cpp:create-device"
```
````

and the native versions in linked tabs, labelled exactly `RI`, `Vulkan`, `D3D12` so that
choosing one switches every tab group on the site:

```markdown
=== "Vulkan"

    ```cpp
    ;--8<-- "snippets/vulkan/device.cpp:create-device"
    ```
```

**The native code is canonical**: how a student would do the same thing in their own
renderer with the native API alone, with notes on what to watch for. It is not a copy of
RI's backend.

### Missing snippets

A missing file or section never breaks the build. The hook replaces the code block or bare
include with a visible warning admonition such as *"Vulkan example not written yet"*, and
the [coverage report](coverage.md) lists it. The same applies to a signature include for a
symbol that is not in the headers.

### Compile the snippets

Compile snippets locally rather than in CI (because compiling snippets requires the graphics
SDKs and is heavy):

```text
cmake --preset clang-debug -DEQUINE_BUILD_DOC_SNIPPETS=ON
cmake --build --preset clang-debug
```

Every file is compiled as an object file and never run. D3D12 snippets are compiled only
when the D3D12 backend is enabled (Windows, `clangcl-debug`). The usual clang-tidy checks
apply, so every `if` body needs braces.

## Diagrams

Draw a diagram as a `mermaid` code block; the [timeline page](../concepts/timeline.md) has a
sequence diagram. Mermaid ships with the site (`assets/javascripts/`), so diagrams render
offline too.

````markdown
```mermaid
sequenceDiagram
    participant CPU
    participant Queue as Graphics queue
    CPU->>Queue: submit(A) returns {1}
```
````

## Signatures

`docs/site/scripts/extract_headers.py` reads the public headers (`src/RI/*.hpp`,
`backends/*/RI/*/*.hpp`) and writes one include per symbol into
`docs/site/generated/signatures/`: the declaration, the header comment, and a table of fields
or enumerators. Portable symbols use their `RI::` name (`RI.createDevice.md`); native ones
keep the backend (`RI.Vk.DeviceFeatures.md`):

```markdown
;--8<-- "generated/signatures/RI.createDevice.md"
```

## Decisions

Cite decisions with a link to the generated decision log, relative to the page—for example,
from `docs/site/docs/reference/`: `[P60](../design-notes/decisions.md#p60)`. The strict
build checks the anchor, so a decision number that does not exist fails the build; the
coverage report also lists unknown numbers.

## Translations

A translation of `page.md` is `page.fr.md` next to it. Untranslated pages fall back to
English. Navigation titles are translated in `docs/site/mkdocs.yml` (`nav_translations`).
The coverage report lists stale translations: pages whose English text changed after the
translation (by git history).

## Release builds

A release build publishes the pages for people using RI and leaves out the pages for RI's
contributors: the decision log, the design notes, and these pages about the site. It is
`docs/site/mkdocs.release.yml`, which inherits `mkdocs.yml`, lists the left-out folders in
`exclude_docs`, and sets `extra.equine.release`:

```text
.venv/bin/mkdocs build --strict -f docs/site/mkdocs.release.yml
```

The hook takes the left-out pages out of the navigation, and out of every other page
(`scripts/release.py`):

- each **Related decisions** section;
- each decision citation: `([P75](../design-notes/decisions.md#p75))` disappears with the
  space or line break before it, and in parentheses that hold more, only the citation and
  its comma go, so `(validation builds, [P24](...))` becomes `(validation builds)`;
- any other link to a left-out page, which keeps its text;
- anything between an `<!-- internal -->` line and an `<!-- /internal -->` line. Use these
  markers around a sentence or list item that only makes sense with the left-out pages, such
  as one that points to the coverage report. Development builds keep the content and drop the
  marker lines.

So write citations in parentheses, as above, and the sentence still reads well without
them. Decision numbers inside code (header comments, RI's error messages) stay: they are
what users see in the headers and at run time.

## Versions

The version selector lists the versions built by `scripts/build_versions.py`, each a full
copy of the site in its own folder:

- `dev`: the working tree, built with `mkdocs.yml` (internal pages included);
- one release per minor version: the newest tag `vX.Y` or `vX.Y.Z`, built from a temporary
  worktree of that tag with its own `mkdocs.release.yml`, as `X.Y`;
- `latest`: a copy of the newest release, where the root of the folder sends visitors
  (`dev` while there is no release).

```text
.venv/bin/python docs/site/scripts/build_versions.py                    # into docs/site/versions/
.venv/bin/python docs/site/scripts/build_versions.py --tree-release 0.1 # also the working tree as release 0.1
python3 -m http.server -d docs/site/versions 8000                        # http://127.0.0.1:8000
```

Each version is built with `site_url` set to `<--site-url>/<version>/`
(`http://127.0.0.1:8000/` by default): the selector finds the current page in the version
it switches to through that version's `sitemap.xml`, which needs absolute addresses. To
publish, build with the address the folder will be served at, for example
`--site-url https://docs.example.org/`, and upload the folder: its `versions.json` has the
layout `mike` writes, so moving to `mike` later changes nothing for readers. The selector
needs a server; it does not work from `file://`.

Every run rebuilds every tag with the current toolchain (`requirements.txt`). If a newer
toolchain stops building an old tag, publish that version's folder from an earlier run
instead of rebuilding it.
