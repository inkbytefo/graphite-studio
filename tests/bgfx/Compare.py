"""Compare actual GPU output in independent processes (no shared graphics state)."""
from pathlib import Path
import subprocess
import sys
import tempfile


def main(binary, shaders, renderer):
    with tempfile.TemporaryDirectory() as directory:
        for fixture in ("orientation", "straight-alpha", "masked-offset-multiply"):
            expected, actual = (Path(directory) / name for name in ("legacy", renderer))
            for backend, path in (("legacy", expected), (renderer, actual)):
                result = subprocess.run([binary, backend, fixture, shaders, str(path)],
                                        capture_output=True, text=True, timeout=45)
                if result.returncode:
                    raise AssertionError(f"{backend}/{fixture}: exit {result.returncode}\n{result.stdout}\n{result.stderr}")
            want, got = expected.read_bytes(), actual.read_bytes()
            if len(want) != len(got) or len(want) != 7 * 5 * 4:
                raise AssertionError(f"{renderer}/{fixture}: incorrect readback size")
            if want != got:
                p = next(i for i, (a, b) in enumerate(zip(want, got)) if a != b)
                pixel = p // 4
                raise AssertionError(
                    f"{renderer}/{fixture}: pixel ({pixel % 7},{pixel // 7}), channel {p % 4}, "
                    f"expected {want[p]}, got {got[p]}; "
                    f"max delta {max(abs(a-b) for a,b in zip(want,got))}"
                )
            print(f"{renderer}/{fixture}: {len(got) // 4} pixels identical")


if __name__ == "__main__":
    main(*sys.argv[1:])
