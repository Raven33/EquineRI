"""The release build of the site: what a page loses there.

A release build (mkdocs.release.yml) leaves out the pages meant for RI's
contributors, listed in its `exclude_docs`: the decision log, the design notes
and the pages about the site itself. Every other page is published, after
strip_internal takes out what refers to them:

1. blocks between `<!-- internal -->` and `<!-- /internal -->` lines;
2. "Related decisions" sections (a level-2 heading, up to the next one);
3. citations of left-out pages: parentheses that hold nothing else, such as
   "([P75](../design-notes/decisions.md#p75))", with the space or line break
   before them;
   and in parentheses that hold more, the citation with its comma, so that
   "(validation builds, [P24](...))" becomes "(validation builds)" and
   "([P70](...): RI keeps ...)" becomes "(RI keeps ...)";
4. any other link to a left-out page, which keeps its text and loses the link.

Code fences are left alone. Standard library only.
"""

from __future__ import annotations

import posixpath
import re
from collections.abc import Callable

INTERNAL_OPEN = re.compile(r"^\s*<!--\s*internal\s*-->\s*$")
INTERNAL_CLOSE = re.compile(r"^\s*<!--\s*/internal\s*-->\s*$")
RELATED_HEADING = re.compile(r"^##\s+(Related decisions|Décisions liées)\s*$")
LEVEL2_HEADING = re.compile(r"^##\s")
FENCE = re.compile(r"^\s*(`{3,}|~{3,})")
LINK = re.compile(r"\[(?P<text>[^\]\n]*)\]\((?P<target>[^)\s]+)\)")

# One left-out link after step 4's marking, with an optional item number such
# as "(5)", and an optional "see" before it.
_MARK = r"\x00[^\x00]*\x00"
_ITEM = rf"(?:see\s+)?{_MARK}(?:\s*\(\d+\))?"
CITATION_GROUP = re.compile(rf"(?:\n[ \t]*|[ \t])?\(\s*{_ITEM}(?:(?:\s*,\s*|\s*;\s*|\s+and\s+){_ITEM})*\s*\)")
CITATION_AFTER = re.compile(rf"\s*[,;]\s*{_ITEM}(?=\s*[),;:])")  # "(text, P24)"
CITATION_FIRST = re.compile(rf"(?<=\()\s*{_ITEM}\s*[,;:]\s*")  # "(P70: text)"
MARKED = re.compile(r"\x00(?P<text>[^\x00]*)\x00")


def link_is_internal(target: str, page_src: str, is_left_out: Callable[[str], bool]) -> bool:
    if re.match(r"^[a-z][a-z0-9+.-]*:", target) or target.startswith(("#", "/")):
        return False
    path = target.split("#", 1)[0]
    if not path:
        return False
    resolved = posixpath.normpath(posixpath.join(posixpath.dirname(page_src), path))
    return is_left_out(resolved)


def _strip_text(text: str, page_src: str, is_left_out: Callable[[str], bool]) -> str:
    def mark(m: re.Match) -> str:
        if link_is_internal(m.group("target"), page_src, is_left_out):
            return "\x00" + m.group("text") + "\x00"
        return m.group(0)

    text = LINK.sub(mark, text)
    text = CITATION_GROUP.sub("", text)
    while True:
        stripped = CITATION_FIRST.sub("", CITATION_AFTER.sub("", text))
        if stripped == text:
            break
        text = stripped
    return MARKED.sub(lambda m: m.group("text"), text)


def keep_internal(markdown: str) -> str:
    """The page as a development build publishes it: everything, without the
    internal markers (a marker line inside a list would end the list)."""
    lines = markdown.split("\n")
    return "\n".join(x for x in lines if not (INTERNAL_OPEN.match(x) or INTERNAL_CLOSE.match(x)))


def strip_internal(markdown: str, page_src: str, is_left_out: Callable[[str], bool]) -> str:
    """The page as the release build publishes it (see the module comment)."""
    out: list[str] = []
    prose: list[str] = []
    fence: str | None = None
    internal = False
    related = False

    def flush() -> None:
        if prose:
            out.append(_strip_text("\n".join(prose), page_src, is_left_out))
            prose.clear()

    for line in markdown.split("\n"):
        if fence is None:
            if INTERNAL_OPEN.match(line):
                internal = True
                continue
            if internal:
                internal = not INTERNAL_CLOSE.match(line)
                continue
            if RELATED_HEADING.match(line):
                related = True
                continue
            if related:
                if not LEVEL2_HEADING.match(line):
                    continue
                related = False
        m = FENCE.match(line)
        if fence is not None:
            out.append(line)
            if m and line.strip().startswith(fence) and set(line.strip()) == {fence[0]}:
                fence = None
            continue
        if m:
            flush()
            fence = m.group(1)
            out.append(line)
            continue
        prose.append(line)
    flush()
    return "\n".join(out).rstrip("\n") + "\n"
