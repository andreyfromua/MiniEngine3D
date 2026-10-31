"""Remove project-generated outputs without following symlinks or deleting assets."""

import argparse
from pathlib import Path
import shutil
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dry-run', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    tracked = set(subprocess.check_output(
        ['git', '-C', str(root), 'ls-files', '-z']
    ).decode().split('\0'))
    targets = []
    for path in sorted(root.iterdir()):
        if path.is_symlink() or not path.is_dir():
            continue
        if path.name == 'build' or path.name.startswith('build-'):
            # Only recognize configured CMake build trees, never arbitrary folders.
            if (path / 'CMakeCache.txt').is_file():
                targets.append(path)
    testing = root / 'Testing'
    if testing.is_dir() and not testing.is_symlink():
        targets.append(testing)
    for path in root.rglob('*'):
        if '.git' in path.relative_to(root).parts or path.is_symlink():
            continue
        if any(parent in targets for parent in path.parents):
            continue
        if path.is_file() and (path.name in {'.DS_Store', 'imgui.ini'}
                               or path.suffix in {'.o', '.pyc', '.pyo'}):
            targets.append(path)
    # Refuse to delete tracked source inside an unexpectedly named build tree.
    for path in targets:
        rel = path.relative_to(root).as_posix()
        if path.is_dir() and any(p.startswith(rel + '/') for p in tracked):
            raise SystemExit(f'Refusing to remove directory containing tracked files: {rel}')
    for path in targets:
        print(('Would remove ' if args.dry_run else 'Removing ') + str(path.relative_to(root)))
        if not args.dry_run:
            if path.is_dir():
                shutil.rmtree(path)
            else:
                path.unlink()
    if not targets:
        print('No generated outputs to remove.')


if __name__ == '__main__':
    main()
