"""Build the actual TALA C engine as a local static browser preview.

uv run --with ziglang==0.14.1 --with pillow==13.0.0 python tools/web.py
python -m http.server 8765 --directory build/site
"""
from pathlib import Path
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import argparse
import device

ROOT = device.ROOT


def run(*args, **kwargs):
    subprocess.run(args, check=True, **kwargs)


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--assets-only', action='store_true', help='refresh page files after an initial build')
    options = args.parse_args()
    base = ROOT/'build/fm1-base'
    device.check_head(base, device.BASE)
    device.check_head(base/'bsp', device.BSP)
    site = ROOT/'build/site'
    site.mkdir(exist_ok=True)
    if options.assets_only:
        if not (site/'app.wasm').is_file():
            raise SystemExit('Build the instrument first')
        assets(site, base)
        return
    for script in ('tools/gen_partials.py', 'tools/jawari.py', 'art/pack.py'):
        run(sys.executable, script, cwd=ROOT)
    with tempfile.TemporaryDirectory(dir=ROOT/'build', prefix='web-') as tmp:
        root = Path(tmp).resolve()
        device.export(base, device.BASE, root)
        device.export(base/'bsp', device.BSP, root/'bsp')
        device.prepare_fastmath(root)
        app = root/'tala'
        device.stage(app)
        config = app/'fm1.toml'
        config.write_text(config.read_text(encoding='utf8').replace('"-DTALA_PI32_SINGLE_CORE", ', ''), encoding='utf8')
        with (app/'app.h').open('a') as f:
            f.write('\n#define APP_WEB\n')
        shutil.copyfile(ROOT/'web/exports.c', app/'web.c')
        # Generate the same config, glyphs and words with the pinned builder;
        # compile its portable host with Zig's WASI compiler, not Emscripten.
        builder = root/'tools/build.py'
        text = builder.read_text(encoding='utf8')
        old = 'return build_host() if a.host else build_web() if a.web else build_rfm1()'
        assert text.count(old) == 1
        builder.write_text(text.replace(old, 'return 0'), encoding='utf8')
        env = dict(os.environ, PYTHONUTF8='1')
        run(sys.executable, 'tools/build.py', 'tala', '--web', '--release', device.VERSION, cwd=root, env=env)
        sys.path.insert(0,str(root/'tools'))
        from make_site import tool_pages
        backup=site/'backup'
        backup.mkdir(exist_ok=True)
        (backup/'index.html').write_bytes(tool_pages(app)['backup/index.html'].encode('utf8'))
        shutil.copytree(root/'web/fonts',site/'fonts',dirs_exist_ok=True)
        inc = [f'-I{root/d}' for d in ('host','device','include','lib','tala','tala/build/gen')]
        cc = [sys.executable, '-m', 'ziglang', 'cc', '-target', 'wasm32-wasi', '-O2', '-g0', '-ffp-contract=off',
              '-std=gnu99', '-w', '-DPLAT_HOST', '-DPLAT_WEB', '-D__EMSCRIPTEN__', *inc]
        objs=[]
        for unit in device.UNITS:
            obj=root/f'{unit}.o'
            run(*cc, '-DTALA_RUNTIME_PITCH', f'-I{app}/private', '-c', str(app/f'core/{unit}.c'), '-o', str(obj),cwd=root)
            objs.append(str(obj))
        run(*cc, '-mexec-model=reactor', '-rdynamic', '-s', '-Wl,-z,stack-size=1048576',
            '-Wl,--initial-memory=33554432', str(root/'web/emu/emu_web.c'), *objs, '-o', str(site/'app.wasm'),cwd=root)
        wasm = (site/'app.wasm').read_bytes()
        if b'.debug_' in wasm or str(ROOT).encode() in wasm or ROOT.as_posix().encode() in wasm:
            raise SystemExit('Refusing to publish a browser build containing debug paths')
        for name in ('worklet.js', 'parts/parts_worklet.js', 'parts/resample_worklet.js', 'parts/midi_worklet.js'):
            dest=site/name
            dest.parent.mkdir(exist_ok=True)
            shutil.copyfile(root/'web/emu'/name,dest)
    assets(site, base)
    print(f'Preview: {site} ({(site/"app.wasm").stat().st_size} B WASM)')


def assets(site, base):
    from PIL import Image
    sys.path.insert(0, str(ROOT/'art'))
    from instruments import wordmark
    logo = Image.new('RGB', (240,240), '#211522')
    wordmark(logo)
    logo.crop((41,34,198,92)).save(site/'logo.png')
    for path in (ROOT/'web').iterdir():
        if path.suffix in ('.html','.css','.js','.svg'):
            shutil.copyfile(path,site/path.name)
    shutil.copyfile(ROOT/'art/title.png',site/'title.png')
    shutil.copyfile(ROOT/'TALA-Cheat-Sheet.pdf',site/'TALA-Cheat-Sheet.pdf')
    fonts=site/'fonts'
    fonts.mkdir(exist_ok=True)
    for weight in ('Medium','SemiBold','Bold'):
        shutil.copyfile(base/f'assets/fonts/BarlowSemiCondensed-{weight}.ttf',fonts/f'{weight}.ttf')
    for source in (ROOT/'LICENSE', ROOT/'licenses/Barlow-OFL.txt', ROOT/'licenses/fm1-base-NOTICE.txt'):
        shutil.copyfile(source,site/source.name)
    digest = hashlib.sha256()
    for name in ('style.css','app.js','saves.js','app_worklet.js','worklet.js','app.wasm'):
        digest.update((site/name).read_bytes())
    page = site/'index.html'
    page.write_text(page.read_text(encoding='utf8').replace('__BUILD__',digest.hexdigest()[:12]),encoding='utf8')


if __name__ == '__main__':
    main()
