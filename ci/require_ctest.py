"""Fail the Linux CI gate if any CTest required results are absent or skipped."""
import sys
import xml.etree.ElementTree as ET

REQUIRED = {
    "editor-accessibility-settings",
    "editor-printroom-proof",
    "editor-blueprint-rulers",
    "editor-canvas-projection",
    "editor-navigator-geometry",
    "editor-brush-studio-catalog",
    "repository-hygiene",
    "vector-document",
    "vector-svg",
    "vector-raster",
    "vector-workflow-opengl",
    "vector-workflow-vulkan",
    "editor-x11-tablet-adapter",
    "editor-core",
    "editor-bgfx-opengl",
    "editor-bgfx-vulkan",
    "graphics-bgfx-only",
    "graphics-bgfx-cross-backend",
    "project-integrity",
    "recovery-worker",
    "agent-protocol",
    "agent-contract",
    "agent-output-jobs",
    "agent-output-jobs-bgfx",
    "document-only",
    "architecture-boundaries",
    "paint-SelectionFill",
    "paint-Gradient",
    "paint-BrushPath",
    "paint-Smudge",
    "paint-BrushTipTexture",
    "paint-BrushDynamics",
    "paint-BrushLibrary",
    "agent-brush-studio",
    "agent-brush-studio-opengl",
    "agent-brush-studio-vulkan",
    "editor-paint-preview-parity-opengl",
    "editor-paint-preview-parity-vulkan",
    "agent-paint-tools",
    "agent-paint-tools-opengl",
    "agent-paint-tools-vulkan",
}


def validate(path):
    cases = list(ET.parse(path).iter("testcase"))
    names = [case.get("name", "<unnamed>") for case in cases]
    missing = REQUIRED.difference(names)
    nonpassing = {
        name for name, case in zip(names, cases)
        if any(case.find(tag) is not None for tag in ("skipped", "failure", "error"))
        or case.get("status", "run") != "run"
    }
    if missing or nonpassing or len(set(names)) != len(names):
        raise SystemExit(f"CTest gate failed: missing={sorted(missing)}, "
                         f"nonpassing={sorted(nonpassing)}, duplicate_names={len(set(names)) != len(names)}")
    print(f"Required Linux CTest gate: {len(cases)} passed; none missing or skipped.")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(f"Usage: {sys.argv[0]} CTEST-JUNIT")
    validate(sys.argv[1])
