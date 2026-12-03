"""Validate the maintained documentation and editor asset catalogue."""
import re
import sys
from pathlib import Path
from urllib.parse import unquote, urlsplit

root = Path(sys.argv[1]).resolve()
docs = [root / "README.md", *sorted((root / "docs").rglob("*.md"))]
references = re.compile(r"\[[^\]\n]+\]\(([^\s)]+)(?:\s+[\"'][^)]*[\"'])?\)")
catalog_re = re.compile(r'^GRAPHITE_ICON\((\w+), (\w+), "[^"]+"\)$', re.M)
errors = []

def check(condition, message):
    if not condition:
        errors.append(message)

for page in docs:
    content = page.read_text(encoding="utf-8")
    prose = re.sub(r"(?ms)^\s*```[^\n]*\n.*?^\s*```[^\n]*", "", content)
    for link in references.findall(prose):
        url = urlsplit(link)
        if url.scheme or url.netloc or not url.path:
            continue
        target = (page.parent / unquote(url.path)).resolve()
        check(target.is_relative_to(root) and target.exists(), f"{page.relative_to(root)}: missing {link}")

icons_dir = root / "resources/icons"
icons = catalog_re.findall((icons_dir / "catalog.inc").read_text(encoding="utf-8"))
names, stems = map(set, zip(*icons))
check(len(names) == len(stems) == len(icons), "Duplicate icon name or asset")
check(stems == {p.stem for p in icons_dir.glob("*.svg")}, "Icon catalog and SVGs diverged")
consumers = "\n".join(p.read_text(encoding="utf-8") for p in (root / "apps/editor/src").rglob("*.cpp")
                      if p.name != "BrandAssets.cpp")
check(names == set(re.findall(r"\bIcon::(\w+)", consumers)), "Icon catalogue does not match the editor's icon consumers")
if errors:
    raise SystemExit("\n".join(errors))
