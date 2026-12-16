"""Build loose 2x TGA overrides from a local Wizardry 8 installation."""
import argparse
import hashlib
import io
import struct
import threading
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

local = threading.local()


def textures(game):
    for folder, archive in [('Levels', 'LEVELS.SLF'), ('Data/MONSTERS', 'MONSTERS.SLF')]:
        with (game / folder / archive).open('rb') as src:
            src.seek(512)
            count, = struct.unpack('<I', src.read(4))
            src.seek(-280 * count, 2)
            table = src.read()
            for i in range(0, len(table), 280):
                entry = table[i:i+280]
                name = entry[:256].split(b'\0')[0].decode('latin1').replace('\\', '/')
                offset, length, state = struct.unpack_from('<IIB', entry, 256)
                if state or not name.lower().endswith('.tga'):
                    continue
                if Path(name).is_absolute() or '..' in Path(name).parts:
                    raise ValueError(name)
                if length < 18:
                    print('Skipped', name, length, flush=True)
                    continue
                src.seek(offset)
                yield Path(folder) / name, src.read(length)


def upscale(job):
    model, raw, paths = job
    if not hasattr(local, 'sr'):
        local.sr = cv2.dnn_superres.DnnSuperResImpl_create()
        local.sr.readModel(str(model))
        local.sr.setModel('fsrcnn', 2)
    im = Image.open(io.BytesIO(raw), formats=['TGA'])
    size = tuple(v * 2 for v in im.size)
    if im.mode == 'L':
        out = im.resize(size, Image.Resampling.BILINEAR)
    else:
        rgb = np.asarray(im.convert('RGB'))
        bgr = cv2.cvtColor(rgb, cv2.COLOR_RGB2BGR)
        result = local.sr.upsample(bgr)
        out = Image.fromarray(cv2.cvtColor(result, cv2.COLOR_BGR2RGB))
        if 'A' in im.getbands():
            out.putalpha(im.getchannel('A').resize(size, Image.Resampling.BILINEAR))
    data = io.BytesIO()
    out.save(data, format='TGA')
    check = Image.open(io.BytesIO(data.getvalue()))
    if check.size != size or check.mode != out.mode or check.tobytes() != out.tobytes():
        raise ValueError(paths)
    for path in paths:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data.getvalue())
    return len(paths)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('game', 'model', 'output'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    if hashlib.sha256(args.model.read_bytes()).hexdigest() != '366b33f0084c7b3f2bf6724f0a2c77bca94fcec9d7b6d72389d330073b380d5c':
        parser.error('Expected FSRCNN_x2.pb')
    args.output.mkdir(parents=True)
    cv2.setNumThreads(1)
    groups = {}
    for path, raw in textures(args.game):
        groups.setdefault(raw, []).append(args.output / path)
    with ProcessPoolExecutor(max_workers=6) as pool:
        jobs = ((args.model, raw, paths) for raw, paths in groups.items())
        print('Verified textures:', sum(pool.map(upscale, jobs)))


if __name__ == '__main__':
    main()
