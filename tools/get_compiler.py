"""Stage portable Windows Pi32v2 LLVM without running it. --check is offline and read-only."""

import argparse
import hashlib
import io
import stat
from http.client import HTTPException
from pathlib import Path
from tempfile import TemporaryDirectory
from urllib.request import Request, urlopen
from zipfile import ZipFile

BUILD = Path(__file__).resolve().parents[1] / 'build'
ROOT = BUILD / 'pi32tool'
CACHE = BUILD / 'pi32tool.zip'
PACKAGE = 'pi32v2-llvm-23.1.8-3-windows-x64'
URLS = (
    'https://github.com/jvitkauskas/pi32v2-llvm/releases/download/'
    f'pi32v2-23.1.8-3/{PACKAGE}.zip',
    'https://api.github.com/repos/jvitkauskas/pi32v2-llvm/releases/assets/911015609',
)
SIZE = 111105523
PIN = '9a8da4483a57195947df411df7d65fb61abac1d4387d576c55ea2700818c6673'


def verified(stream):
    data = stream.read(SIZE + 1)
    digest = hashlib.sha256(data).hexdigest()
    if len(data) != SIZE or digest != PIN:
        raise ValueError(f'wrong archive: {len(data)} bytes, SHA-256 {digest}')
    return data


def archive(check):
    if check or CACHE.exists():
        with CACHE.open('rb') as stream:
            return verified(stream)
    for url in URLS:
        print(url, flush=True)
        try:
            request = Request(url, headers={'Accept': 'application/octet-stream'})
            with urlopen(request, timeout=90) as response:
                data = verified(response)
        except (OSError, HTTPException, ValueError) as error:
            print(error, flush=True)
            continue
        with TemporaryDirectory(prefix='pi32tool-', dir=BUILD) as tmp:
            path = Path(tmp) / CACHE.name
            path.write_bytes(data)
            path.rename(CACHE)
        return data
    raise SystemExit('No verified download')


def inventory(path):
    info = path.lstat()
    if getattr(info, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise ValueError(f'reparse point: {path}')
    if stat.S_ISDIR(info.st_mode):
        yield path, True
        for child in path.iterdir():
            yield from inventory(child)
    elif stat.S_ISREG(info.st_mode) and info.st_nlink == 1:
        yield path, False
    else:
        raise ValueError(f'unexpected file type or link: {path}')


def check_tree(z, root):
    expected = {('.', True)}
    files = {}
    for entry in z.infolist():
        name = entry.filename.rstrip('/')
        if name == PACKAGE and entry.is_dir():
            continue
        if not name.startswith(PACKAGE + '/'):
            raise ValueError(f'unexpected ZIP root: {name}')
        relative = name[len(PACKAGE) + 1:]
        if any(part in ('', '.', '..') or ':' in part or '\\' in part
               for part in relative.split('/')):
            raise ValueError(f'unsafe ZIP path: {name}')
        expected.add((relative, entry.is_dir()))
        expected.update((p.as_posix(), True) for p in Path(relative).parents)
        if not entry.is_dir():
            files[relative] = entry
    actual = {(p.relative_to(root).as_posix(), directory) for p, directory in inventory(root)}
    if actual != expected:
        raise ValueError(f'tree mismatch: {min(actual ^ expected)[0]}')
    if 'bin/clang.exe' not in files:
        raise ValueError('missing clang.exe')
    for name, entry in files.items():
        with z.open(entry) as source, (root / name).open('rb') as local:
            digest = hashlib.sha256()
            while block := source.read(1024 * 1024):
                if local.read(len(block)) != block:
                    raise ValueError(f'changed bytes: {name}')
                digest.update(block)
            if local.read(1):
                raise ValueError(f'extra bytes: {name}')
        if name == 'bin/clang.exe' or name.endswith(('.a', '.lib')):
            print(f'{digest.hexdigest()}  {ROOT / name}')
    print(f'Checked {len(files)} files, {sum(e.file_size for e in files.values())} bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='verify local files only')
    check = parser.parse_args().check
    if not check:
        BUILD.mkdir(exist_ok=True)
    # Parse only the immutable bytes that passed the pin, never a reopened ZIP.
    with ZipFile(io.BytesIO(archive(check))) as z:
        print(f'{PIN}  {CACHE}')
        if check or ROOT.exists():
            check_tree(z, ROOT)
        else:
            with TemporaryDirectory(prefix='pi32tool-', dir=BUILD) as tmp:
                z.extractall(tmp)
                stage = Path(tmp) / PACKAGE
                check_tree(z, stage)
                stage.rename(ROOT)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error)) from error
