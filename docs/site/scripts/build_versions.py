"""Build every version of the site into one folder, with the version selector.

    .venv/bin/python docs/site/scripts/build_versions.py [--out DIR] [--site-url URL] [--tree-release NAME]
    python3 -m http.server -d docs/site/versions 8000     # then open http://127.0.0.1:8000

What it builds, each with `mkdocs build --strict`:

- `dev`: the working tree with mkdocs.yml, internal pages included;
- one release per minor version: the newest git tag `vX.Y` or `vX.Y.Z` of it,
  checked out in a temporary worktree and built with that tag's
  mkdocs.release.yml, as `X.Y`;
- with --tree-release NAME, also the working tree with mkdocs.release.yml as
  NAME, to look at a release before tagging it.

The newest release is copied to `latest` and is where the root index.html
sends visitors (`dev` when there is no release). `versions.json` lists the
versions as `mike` writes it, which is what Material's version selector reads
(one level above each version's root), so the folder can also be published as
is. The selector needs a server: it does not work from file://.

Each version is built with `site_url` set to `<--site-url>/<version>/` (the
address the folder is served at; http://127.0.0.1:8000/ by default), and its
sitemap.xml gains an entry for that root: with plain .html links MkDocs lists
the root as index.html, and the selector needs the root itself to find the
current page in the version it switches to.

Standard library only; mkdocs runs from the same Python (the site's venv).
"""

from __future__ import annotations

import argparse
import gzip
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import docs_common  # noqa: E402

DEFAULT_OUT = docs_common.SITE_DIR / "versions"
DEV_CONFIG = Path("docs/site/mkdocs.yml")  # relative to a checkout's root
RELEASE_CONFIG = Path("docs/site/mkdocs.release.yml")
TAG = re.compile(r"^v(\d+)\.(\d+)(?:\.(\d+))?$")
NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]*$")


def git(*args: str) -> str:
    return subprocess.run(["git", "-C", str(docs_common.REPO_DIR), *args], check=True, capture_output=True, text=True).stdout


def release_tags() -> list[tuple[str, str]]:
    """(version, tag) for the newest tag of each minor version, newest first."""
    newest: dict[tuple[int, int], tuple[int, str]] = {}
    for tag in git("tag", "--list", "v*").split():
        m = TAG.match(tag)
        if m:
            minor = (int(m.group(1)), int(m.group(2)))
            patch = int(m.group(3) or 0)
            if minor not in newest or patch > newest[minor][0]:
                newest[minor] = (patch, tag)
    return [(f"{a}.{b}", newest[(a, b)][1]) for a, b in sorted(newest, reverse=True)]


def add_root_to_sitemap(dest: Path, root: str) -> None:
    sitemap = dest / "sitemap.xml"
    text = sitemap.read_text(encoding="utf-8")
    entry = f"    <url>\n        <loc>{root}</loc>\n    </url>\n"
    text = text.replace("</urlset>", entry + "</urlset>", 1)
    sitemap.write_text(text, encoding="utf-8")
    with gzip.open(dest / "sitemap.xml.gz", "wt", encoding="utf-8") as f:
        f.write(text)


def build(checkout: Path, config: Path, dest: Path, site_url: str) -> None:
    if not (checkout / config).is_file():
        raise SystemExit(f"build_versions: {checkout / config} does not exist")
    print(f"build_versions: {config} -> {dest}", flush=True)
    env = dict(os.environ, EQUINE_DOCS_SITE_URL=site_url)
    command = [sys.executable, "-m", "mkdocs", "build", "--strict", "-q", "-f", str(checkout / config), "-d", str(dest)]
    subprocess.run(command, check=True, env=env)
    add_root_to_sitemap(dest, site_url)


def build_tag(tag: str, dest: Path, site_url: str) -> None:
    with tempfile.TemporaryDirectory(prefix="equine-docs-") as tmp:
        tree = Path(tmp) / "tree"
        git("worktree", "add", "--detach", "--quiet", str(tree), tag)
        try:
            build(tree, RELEASE_CONFIG, dest, site_url)
        finally:
            git("worktree", "remove", "--force", str(tree))


def redirect(target: str) -> str:
    return (
        "<!doctype html>\n<html><head><meta charset=\"utf-8\">\n"
        f"<title>Redirecting</title>\n<meta http-equiv=\"refresh\" content=\"0; url={target}\">\n"
        f"<link rel=\"canonical\" href=\"{target}\">\n"
        f"</head><body><a href=\"{target}\">{target}</a></body></html>\n"
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build every version of the EquineRI site, with the version selector.")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help=f"output folder (default {DEFAULT_OUT})")
    parser.add_argument("--site-url", default="http://127.0.0.1:8000/", help="where the folder is served (default %(default)s)")
    parser.add_argument("--tree-release", metavar="NAME", help="also build the working tree as release NAME")
    args = parser.parse_args(argv)
    base = args.site_url if args.site_url.endswith("/") else args.site_url + "/"

    out: Path = args.out.resolve()
    if out.exists():
        if any(out.iterdir()) and not (out / "versions.json").is_file():
            raise SystemExit(f"build_versions: {out} is not empty and holds no versions.json; not deleting it")
        shutil.rmtree(out)
    out.mkdir(parents=True)

    releases: list[str] = []
    if args.tree_release:
        if not NAME.match(args.tree_release) or args.tree_release in ("dev", "latest"):
            raise SystemExit(f"build_versions: bad release name '{args.tree_release}'")
        build(docs_common.REPO_DIR, RELEASE_CONFIG, out / args.tree_release, f"{base}{args.tree_release}/")
        releases.append(args.tree_release)
    for version, tag in release_tags():
        if version not in releases:
            build_tag(tag, out / version, f"{base}{version}/")
            releases.append(version)
    build(docs_common.REPO_DIR, DEV_CONFIG, out / "dev", f"{base}dev/")

    versions = [{"version": v, "title": v, "aliases": ["latest"] if i == 0 else []} for i, v in enumerate(releases)]
    versions.append({"version": "dev", "title": "dev", "aliases": []})
    (out / "versions.json").write_text(json.dumps(versions, indent=2) + "\n")
    if releases:
        shutil.copytree(out / releases[0], out / "latest")
    default = "latest" if releases else "dev"
    (out / "index.html").write_text(redirect(f"{default}/index.html"))
    print(f"build_versions: {', '.join(releases + ['dev'])} in {out}; the root opens {default}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
