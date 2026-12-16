"""Install or remove only the local Vanilla HD pack's loose textures."""
import argparse
import hashlib
from pathlib import Path

PACK = Path(__file__).resolve().parents[1] / 'build/Vanilla-HD-2x'
DEFAULT = Path.home() / 'Library/Application Support/Wine/Wizardry8/drive_c/Games/Wizardry 8 Vanilla ZHTW'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def manage(action, game, pack=PACK):
    if not (game / 'Wiz8.exe').is_file():
        raise SystemExit(f'Missing Wiz8.exe in {game}')
    marker = game / '.vanilla-hd-2x.sha256'
    if action == 'remove':
        remaining = []
        for line in marker.read_text().splitlines():
            checksum, name = line.split('  ', 1)
            path = game / name
            if not path.resolve().is_relative_to(game.resolve()) or path.suffix.lower() != '.tga':
                raise SystemExit(f'Invalid path: {path}')
            if path.exists():
                if path.is_symlink() or digest(path) != checksum:
                    remaining.append(line)
                    continue
                path.unlink()
        if remaining:
            marker.write_text(''.join(line + '\n' for line in remaining))
            raise SystemExit(f'Preserved {len(remaining)} changed files. See {marker}')
        marker.unlink()
        return
    files = sorted(p.relative_to(pack) for p in pack.rglob('*') if p.suffix.lower() == '.tga')
    if len(files) != 6851:
        raise SystemExit(f'Incomplete pack: {len(files)}')
    for name in files:
        dest = game / name
        if dest.exists() or dest.is_symlink() or not dest.resolve().is_relative_to(game.resolve()):
            raise SystemExit(f'Conflict: {dest}')
    if marker.exists():
        raise SystemExit(f'Already installed: {marker}')
    if action == 'check':
        print(f'{len(files)} files ready')
        return
    with marker.open('x') as log:
        for name in files:
            dest = game / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            data = (pack / name).read_bytes()
            with dest.open('xb') as out:
                log.write(f'{hashlib.sha256(data).hexdigest()}  {name}\n')
                log.flush()
                out.write(data)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['check', 'install', 'remove'])
    parser.add_argument('--game', type=Path, default=DEFAULT)
    args = parser.parse_args()
    manage(args.action, args.game)
