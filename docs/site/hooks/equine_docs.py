"""MkDocs hook for the EquineRI site.

1. on_config: points pymdownx.snippets at docs/site with an absolute path, so
   the build works from any current directory.
2. on_pre_build: runs the generators (scripts/generate.py): signatures from the
   headers, the decision log page, the coverage report.
3. on_page_markdown: replaces every include that does not resolve (missing
   file or missing section) with a visible placeholder, before pymdownx.snippets
   runs. A missing snippet never breaks the build (docs/DocsProposal.md); it
   shows "Vulkan example not written yet" and is listed in the coverage report.

   Recognised forms: a fenced code block whose only line is the include, and a
   bare include line (e.g. a generated signature). Escaped includes (;--8<--)
   are left alone.
4. Release builds (mkdocs.release.yml sets extra.equine.release): on_config
   drops the nav entries of the pages `exclude_docs` leaves out, and
   on_page_markdown takes out what refers to them (scripts/release.py).
   Development builds only drop the `<!-- internal -->` marker lines.
"""

from __future__ import annotations

import os
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
import docs_common  # noqa: E402
import generate as equine_generate  # noqa: E402
import release as equine_release  # noqa: E402

FENCE_OPEN = re.compile(r"^(?P<indent>[ \t]*)(?P<fence>`{3,}|~{3,})")

TITLES = {
    "ri": "RI example not written yet",
    "vulkan": "Vulkan example not written yet",
    "d3d12": "D3D12 example not written yet",
    "hlsl": "Shader example not written yet",
    "signature": "Signature not generated yet",
    "other": "Include not written yet",
}


release = False
left_out = None  # the release build's exclude_docs, as a predicate on a page path


def without_left_out(nav):
    """`nav` without the entries of left-out pages, and without sections left empty."""
    out = []
    for item in nav:
        if isinstance(item, str):
            if not left_out(item):
                out.append(item)
            continue
        ((title, value),) = item.items()
        if isinstance(value, list):
            value = without_left_out(value)
            if value:
                out.append({title: value})
        elif not left_out(value):
            out.append({title: value})
    return out


def on_config(config, **kwargs):
    global release, left_out
    snippets = config["mdx_configs"].setdefault("pymdownx.snippets", {})
    snippets["base_path"] = [str(docs_common.SITE_DIR)]
    release = bool(config["extra"].get("equine", {}).get("release"))
    if release:
        spec = config["exclude_docs"]
        if spec is None:
            from mkdocs.exceptions import PluginError

            raise PluginError("a release build needs exclude_docs (mkdocs.release.yml)")
        left_out = spec.match_file
        config["nav"] = without_left_out(config["nav"])
    return config


def on_pre_build(config, **kwargs):
    if equine_generate.main() != 0:
        from mkdocs.exceptions import PluginError

        raise PluginError("a documentation generator or check failed (see the messages above)")


def coverage_link(page) -> str:
    src = Path(page.file.src_uri)
    return Path(os.path.relpath(docs_common.COVERAGE_PAGE.relative_to(docs_common.DOCS_DIR), src.parent or ".")).as_posix()


def placeholder(indent: str, ref: docs_common.SnippetRef, reason: str, link: str | None) -> list[str]:
    where = f"`{ref.path}`" + (f", section `{ref.section}`" if ref.section else "")
    lines = [f'{indent}!!! warning "{TITLES[ref.kind]}"', ""]
    if link is None:  # release build: no coverage report
        lines.append(f"{indent}    This will come from {where}.")
    else:
        lines += [
            f"{indent}    This will come from {where}: {reason}. Missing pieces are listed in the",
            f"{indent}    [coverage report]({link}).",
        ]
    return lines + [""]


def is_fence_close(line: str, fence: str) -> bool:
    s = line.strip()
    return len(s) >= len(fence) and set(s) == {fence[0]}


def replace_missing(markdown: str, link: str | None) -> str:
    lines = markdown.split("\n")
    out: list[str] = []
    i = 0
    while i < len(lines):
        line = lines[i]
        m = FENCE_OPEN.match(line)
        if m:
            fence = m.group("fence")
            j = i + 1
            while j < len(lines) and not is_fence_close(lines[j], fence):
                j += 1
            inner = [x for x in lines[i + 1 : j] if x.strip()]
            if len(inner) == 1:
                sm = docs_common.SNIPPET_LINE.match(inner[0])
                if sm and not sm.group("escape"):
                    ref = docs_common.parse_ref(sm.group("ref"))
                    reason = docs_common.missing_reason(ref)
                    if reason:
                        out += placeholder(m.group("indent"), ref, reason, link)
                        i = j + 1
                        continue
            out += lines[i : j + 1]
            i = j + 1
            continue
        sm = docs_common.SNIPPET_LINE.match(line)
        if sm and not sm.group("escape"):
            ref = docs_common.parse_ref(sm.group("ref"))
            reason = docs_common.missing_reason(ref)
            if reason:
                out += placeholder(sm.group("indent"), ref, reason, link)
                i += 1
                continue
        out.append(line)
        i += 1
    return "\n".join(out)


def on_page_markdown(markdown, page, config, files, **kwargs):
    if release:
        markdown = equine_release.strip_internal(markdown, page.file.src_uri, left_out)
        return replace_missing(markdown, None)
    return replace_missing(equine_release.keep_internal(markdown), coverage_link(page))
