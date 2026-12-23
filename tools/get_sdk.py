"""Stage only the three AC79 package inputs; rerun with --check for offline verification."""

import argparse
import hashlib
from pathlib import Path
from tempfile import TemporaryDirectory
from urllib.request import urlopen

# fm1-base/tools/toolchain.lock: AC79NN_SDK_V1.2.1_2023-12-13
COMMIT = 'd179b4484759423312073f5fbb232501aa491047'
SOURCE = f'https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK/raw/{COMMIT}'
TOOLS = 'cpu/wl82/tools'
BUILD = Path(__file__).resolve().parents[1] / 'build'
SDK = BUILD / 'tala-sdk'
# fm1-base/tools/build.py: SDK_SHA256
PINS = {
    'uboot.boot': '4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4',
    'cfg_tool.bin': '276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b',
    'cfg/eq_cfg_hw.bin': '41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d',
}


def verify(name, data):
    digest = hashlib.sha256(data).hexdigest()
    if digest != PINS[name]:
        raise SystemExit(f'{name}: SHA-256 {digest}, expected {PINS[name]}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='verify local files only')
    args = parser.parse_args()
    if not args.check and not SDK.exists():
        BUILD.mkdir(exist_ok=True)
        with TemporaryDirectory(dir=BUILD) as tmp:
            stage = Path(tmp) / 'sdk'
            for name in PINS:
                url = f'{SOURCE}/{TOOLS}/{name}'
                print(url, flush=True)
                with urlopen(url, timeout=45) as response:
                    data = response.read(1024 * 1024)
                verify(name, data)
                path = stage / TOOLS / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            stage.rename(SDK)
    for name, digest in PINS.items():
        path = SDK / TOOLS / name
        data = path.read_bytes()
        verify(name, data)
        print(f'{digest}  {len(data):6} B  {path}')


if __name__ == '__main__':
    main()
