"""The BGFX branch must not build or retain Graphite's legacy OpenGL renderer."""
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1])
files = [root / "CMakeLists.txt"]
for directory in ("modules", "apps", "cmake", "benchmarks", "tests"):
    files.extend(p for p in (root / directory).rglob("*") if p.suffix in (".h", ".cpp", ".cmake", ".txt"))
pattern = re.compile(r"\b(?:glad(?:LoadGL|_gl_core)?|ImGui_ImplOpenGL3_\w+|GLWrappers|gl(?:Get|Bind|Tex|Draw|Viewport|Finish|Clear|Uniform)[A-Z]\w*)\b")
found = [(path.relative_to(root), match.group()) for path in files
         for match in pattern.finditer(path.read_text(encoding="utf-8"))]
assert not found, "\n".join(f"{path}: {token}" for path, token in found)
