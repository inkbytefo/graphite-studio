"""Compare the editor compositor output, not a parallel renderer, across BGFX APIs."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


with tempfile.TemporaryDirectory() as tmp:
    results = {}
    for backend in ("opengl", "vulkan"):
        path = Path(tmp) / backend
        result = subprocess.run([sys.argv[1], "--gpu-parity", str(path)],
                                env={**os.environ, "GRAPHITE_BACKEND": backend}, timeout=40)
        if result.returncode == 77:
            sys.exit(77)
        result.check_returncode()
        results[backend] = path.read_bytes()
    opengl, vulkan = results.values()
    assert len(opengl) == len(vulkan) == 67 * 45 * 4
    if opengl != vulkan:
        offsets = [index for index, (a, b) in enumerate(zip(opengl, vulkan)) if a != b]
        first = offsets[0]
        raise AssertionError(f"{len(offsets)} differing channels, first byte {first}: "
                             f"OpenGL={opengl[first]}, Vulkan={vulkan[first]}")
    print("3,015 identical RGBA8 pixels: masked affine, nested groups, Multiply/Screen, clipping and tone")
