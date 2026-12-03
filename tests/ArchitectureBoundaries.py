"""Fail on dependencies that violate the direction of Graphite's modules."""
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1])
allowed = {
    "modules/document": {"core", "thirdparty"},
    "modules/graphics": {"gfx", "bgfx", "GLFW"},
    "modules/render2d": {"core", "gfx", "render2d", "bgfx", "blend2d"},
    "modules/platform": {"platform"},
    "modules/settings": {"core", "gfx"},
    "apps/agent": {"agent", "core", "gfx", "render2d", "GLFW", "nlohmann"},
    "apps/editor": {"gui", "agent", "core", "gfx", "render2d", "platform", "GLFW", "bgfx", "thirdparty", "imgui"},
}
includes = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE)
known = set.union(*allowed.values())
violations = []
for folder, imports in allowed.items():
    for path in (root / folder).rglob("*"):
        if path.suffix not in (".cpp", ".h"):
            continue
        for header in includes.findall(path.read_text(encoding="utf-8")):
            prefix = "imgui" if header.startswith("imgui") else header.partition("/")[0]
            if prefix in known - imports or any(part == ".." for part in header.split("/")):
                violations.append(f"{path.relative_to(root)}: {prefix} is not a permitted dependency")
if violations:
    sys.exit("\n".join(violations))
