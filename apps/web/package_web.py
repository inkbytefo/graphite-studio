"""Stage the browser release alongside the Emscripten JS and WASM output."""
import hashlib
import json
import math
from pathlib import Path
import shutil
import struct
import sys
import zlib


def icon(size, maskable=False):
    """Use the same split G cue and dark chrome as the editor."""
    def sample(x, y):
        x, y = x - .5, y - .5
        if maskable and max(abs(x), abs(y)) > .30:
            return (25, 27, 31)
        r = math.hypot(x, y)
        if .195 <= r <= .275 and not (x > 0 and -.12 < y < .03):
            return (219, 229, 240)
        if .02 <= x <= .254 and .015 <= y <= .082:
            return (141, 193, 244)
        return (34, 38, 45)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))

    raw = bytearray()
    for y in range(size):
        raw.append(0)
        for x in range(size):
            samples = [sample((x + dx) / size, (y + dy) / size)
                       for dx in (.25, .75) for dy in (.25, .75)]
            raw.extend(sum(pixel[k] for pixel in samples) // 4 for k in range(3))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', size, size, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def stage(site):
    public = Path(__file__).with_name('public')
    assets = ['graphite-core.js', 'graphite-core.wasm']
    for path in sorted(public.iterdir()):
        if not path.is_file() or path.name == 'sw.js':
            continue
        shutil.copyfile(path, site / path.name)
        assets.append(path.name)
    for name, size, maskable in [
            ('icon-192.png', 192, False), ('icon-512.png', 512, False), ('icon-maskable.png', 512, True)]:
        (site / name).write_bytes(icon(size, maskable))
        assets.append(name)
    worker = (public / 'sw.js').read_text()
    digest = hashlib.sha256(worker.encode())
    for name in sorted(assets):
        digest.update(name.encode())
        digest.update((site / name).read_bytes())
    (site / 'sw.js').write_text(worker.replace('@@VERSION@@', digest.hexdigest()[:20])
                               .replace('@@ASSETS@@', json.dumps(assets)))
    (site / '.nojekyll').touch()


if __name__ == '__main__':
    stage(Path(sys.argv[1]))
