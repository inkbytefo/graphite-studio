"""Generate test fixtures deterministically; this test uses no display or external data."""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def run(probe, mode, path, expected_exit=0):
    result = subprocess.run(
        [probe, mode, str(path)], capture_output=True, text=True, timeout=5, check=False
    )
    if result.returncode != expected_exit:
        raise AssertionError(f"{mode}: got {result.returncode}, expected {expected_exit}: {result.stderr}")


def bad_value(data, offset, value):
    return data[:offset] + struct.pack("<I", value) + data[offset + 4:]


def main(probe):
    with tempfile.TemporaryDirectory(prefix="graphite-bütünlük-") as directory:
        root = Path(directory)
        checkpoint = root / "checkpoint.gsp"
        run(probe, "save", checkpoint)
        good = checkpoint.read_bytes()
        assert good.startswith(b"GRAPHITE\x06\x00\x00\x00"), "fixture must exercise GSP v6 crop"
        run(probe, "recover", checkpoint)

        # Match the serialized header: magic, five uint32s, name length, name, PPI.
        name_length = struct.unpack_from("<I", good, 28)[0]
        crop_offset = 36 + name_length
        broken = {
            "magic": b"NOTGRAPH" + good[8:],
            "future-version": bad_value(good, 8, 0xFFFFFFFF),
            "source-width": bad_value(good, 12, 0xFFFFFFFF),
            "oversized-name": bad_value(good, 28, 1025),
            "invalid-crop-origin": bad_value(good, crop_offset, 8),
            "invalid-crop-width": bad_value(good, crop_offset + 8, 0),
            "truncated-raster": good[:-1],
            "trailing-data": good + b"unexpected",
        }
        for kind, data in broken.items():
            fixture = root / f"{kind}.gsp"
            fixture.write_bytes(data)
            run(probe, "reject", fixture)

        # _Exit leaves the real temporary file behind, as a mid-write process death would.
        run(probe, "interrupt", checkpoint, expected_exit=86)
        assert checkpoint.read_bytes() == good, "interruption replaced the last valid checkpoint"
        remnants = list(root.glob(".graphite-save-*/checkpoint.gsp"))
        assert len(remnants) == 1 and remnants[0].read_bytes() == b"GRAPHITE"
        run(probe, "reject", remnants[0])
        run(probe, "recover", checkpoint)
        print("8 corrupt variants rejected; interrupted publication left the prior checkpoint recoverable.")


if __name__ == "__main__":
    main(sys.argv[1])
