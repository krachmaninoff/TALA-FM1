"""Build and validate an FM-1 release on Windows or Linux."""
import argparse
import re
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import tarfile
from urllib.request import urlopen


BASE = "290bd39f75600e425d662f7c448562bc080bf5a1"
BSP = "033f8279df35af942973964fae01872be12759a1"
ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT/'build'
TC = BUILD/'pi32tool'
SDK = BUILD/'tala-sdk'
UNITS = ('tala','catalog','ensemble','transport','screen','display','ingress','runtime','room','exchange')


def git(repo, *args, stdout=subprocess.PIPE):
    # Don't follow replacement objects or fetch missing objects in partial clones.
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env.update(GIT_ALLOW_PROTOCOL="", GIT_NO_LAZY_FETCH="1")
    return subprocess.run(
        ["git", "--no-replace-objects", *args], cwd=repo, env=env,
        stdout=stdout, check=True,
    ).stdout


def check_head(repo, expected):
    # An empty submodule directory would otherwise resolve to the parent's HEAD.
    if git(repo, "rev-parse", "--show-prefix").strip():
        raise SystemExit(f"{repo}: expected a Git worktree root")
    head = git(repo, "rev-parse", "--verify", "HEAD^{commit}").decode().strip()
    if head != expected:
        raise SystemExit(f"{repo}: expected {expected}, found {head}")
    print(f"{repo}: {head}", flush=True)


def export(repo, revision, dest):
    dest.mkdir(exist_ok=True)
    with tempfile.TemporaryFile(dir=dest) as archive:
        git(repo, "archive", "--format=tar", revision, stdout=archive)
        archive.seek(0)
        subprocess.run(["tar", "-xf", "-"], cwd=dest, stdin=archive, check=True)


def windows_host(env, root):
    import ziglang

    # build.py accepts one executable for CC. Its arguments include absolute
    # temporary paths, which cmd.exe would otherwise interpret as shell input.
    wrapper = Path(__file__).resolve().with_name("zig_cc.cmd")
    if any(c in str(path) for path in (root, wrapper) for c in '&|<>^%!()'):
        raise SystemExit("Use checkout and temporary paths without cmd.exe metacharacters.")
    env.update(CC=str(wrapper), ZIG_EXE=str(Path(ziglang.__file__).with_name("zig.exe")),
               ZIG_GLOBAL_CACHE_DIR=str(root / "zig-global"),
               ZIG_LOCAL_CACHE_DIR=str(root / "zig-local"),
               TMP=str(root), TEMP=str(root), PYTHONUTF8="1")



def identity(version):
    if not re.fullmatch(r'(?:0|[1-9][0-9]?)(?:\.(?:0|[1-9][0-9]?)){2}', version):
        raise SystemExit('Expected X.Y.Z with each number between 0 and 99')
    return 'FM-1_8252' + ''.join(part.zfill(2) for part in version.split('.'))


VERSION = '1.3.0'


def stage(dest, version=VERSION):
    shutil.copytree(ROOT/'platform/device',dest)
    (dest/'art').mkdir()
    shutil.copyfile(ROOT/'art/title.png',dest/'art/title.png')
    # Keep credentials and local checkout paths out of the release metadata.
    origin = git(ROOT, 'remote', 'get-url', 'origin').decode().strip().removesuffix('.git')
    match = re.fullmatch(r'(?:https://(?:[^/]+@)?github\.com/|git@github\.com:)([\w-]+/[\w.-]+)', origin)
    if not match:
        raise SystemExit('Build from a GitHub clone with an HTTPS or SSH origin.')
    url = 'https://github.com/' + match[1]
    with (dest/'fm1.toml').open('a', encoding='utf8') as f:
        f.write(f'\nrepo = "{url}"\ninstall = "{url}#installation"\n')
    core = dest/'core'
    core.mkdir()
    for name in UNITS:
        shutil.copyfile(ROOT/'src'/f'{name}.c',core/f'{name}.c')
    for header in (ROOT/'src').glob('*.h'):
        shutil.copyfile(header,core/header.name)
    identity(version)
    visible = 'v' + (version.rsplit('.',1)[0] if version.endswith('.0') else version)
    header = core/'tala.h'
    header.write_bytes(f'#define TALA_VERSION "{visible}"\n'.encode('ascii') + header.read_bytes())

    private = dest/'private'
    shutil.copytree(ROOT/'platform/runtime',private)
    (private/'midi_hz.inc').write_text(''.join(
        f'{440*2**((i-69)/12):.10e}f,\n' for i in range(128)),encoding='ascii')
    with (dest/'fm1.toml').open('a', encoding='utf8') as f:
        f.write('\no2_cflags = ["-std=c99", "-ffreestanding", "-DTALA_RUNTIME_PITCH", '
                '"-DTALA_PI32_SINGLE_CORE", "-Itala/private"]\n')


def prepare_fastmath(root):
    # Soft strikes use negative exponents. Shift the exponent bits as unsigned
    # in the temporary fm1-base export, and test that exact header on the host.
    header = root/'include/fastmath.h'
    source = header.read_bytes()
    old = b'b.i += n << 23;'
    if source.count(old) != 1:
        raise SystemExit('Review fm1-base exponent handling')
    header.write_bytes(source.replace(old, b'b.i += (uint32_t)n << 23;'))
    shutil.copyfile(header, BUILD/'fastmath.h')


def windows_tools(root):
    # Only the temporary export changes. Keep all upstream eligibility checks.
    p = root/'tools/build.py'
    text = p.read_text(encoding='utf8')
    for tool in ('clang','ld.lld','llvm-objcopy','llvm-objdump','llvm-ar'):
        for prefix in ('b','d'):
            old = f'{prefix} / "{tool}"'
            text = text.replace(old, f'{prefix} / "{tool}.exe"')
    p.write_text(text,encoding='utf8')


def linux_toolchain(root):
    package = 'pi32v2-llvm-23.1.8-3-linux-x64'
    url = f'https://github.com/jvitkauskas/pi32v2-llvm/releases/download/pi32v2-23.1.8-3/{package}.tar.xz'
    archive = root/'compiler.tar.xz'
    with urlopen(url, timeout=90) as response:
        data = response.read(64479168 + 1)
    if hashlib.sha256(data).hexdigest() != '8d4a54492e2bff33bc9418750c7beba26faa4363df3eb2faab69240d8273488a':
        raise SystemExit('Unexpected Linux Pi32v2 LLVM archive')
    archive.write_bytes(data)
    with tarfile.open(archive) as tar:
        tar.extractall(root, filter='data')
    return root/package


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--release', default=VERSION, metavar='X.Y.Z')
    parser.add_argument('--ensemble', action='store_true', help='experimental Wi-Fi AP/station build')
    args = parser.parse_args()
    version = args.release
    expected = identity(version)
    base = BUILD/'fm1-base'
    bsp = base / "bsp"
    check_head(base, BASE)
    link = git(base, "ls-tree", BASE, "--", "bsp").decode().rstrip("\n")
    if link != f"160000 commit {BSP}\tbsp":
        raise SystemExit(f"Unexpected bsp gitlink: {link!r}")
    check_head(bsp, BSP)
    if sys.platform == 'linux':
        import get_sdk
        sdk = Path(os.environ['AC79_SDK']).resolve(strict=True)
        check_head(sdk, get_sdk.COMMIT)
        for name in get_sdk.PINS:
            get_sdk.verify(name, (sdk/get_sdk.TOOLS/name).read_bytes())
    elif os.name == 'nt':
        sdk = SDK
        for tool in ('get_sdk','get_compiler'):
            subprocess.run([sys.executable,'-I',f'tools/{tool}.py','--check'],cwd=ROOT,check=True)
    else:
        raise SystemExit('Use Windows or Linux x86-64')
    for script in ('tools/gen_partials.py', 'tools/jawari.py', 'art/pack.py'):
        subprocess.run([sys.executable,script],cwd=ROOT,check=True)
    with tempfile.TemporaryDirectory(prefix='tala-') as tmp:
        root = Path(tmp).resolve()
        export(base,BASE,root)
        export(bsp,BSP,root/'bsp')
        prepare_fastmath(root)
        app = root/'tala'
        stage(app,version)
        if args.ensemble:
            conf=app/'fm1.toml'
            profile=conf.read_text(encoding='utf8').replace('ble = false','ble = true\nble_stack = "own"').replace('wifi = false','wifi = true\nwifi_stack = "own"\nwifi_ap = true')
            conf.write_text(profile+'\nram_layout = "packed"\nunity_opt = "z"\n',encoding='utf8')
        env = {k:v for k,v in os.environ.items() if not k.startswith(('FM1','GIT_','JIELI_','AC79_'))}
        env.update(PYTHONUTF8='1',GIT_CEILING_DIRECTORIES=str(root.parent))
        if os.name == 'nt':
            windows_host(env,root)
            windows_tools(root)
            compiler = TC
        else:
            compiler = linux_toolchain(root)
        shutil.copyfile(compiler/'lib/clang/23/lib/pi32v2/libclang_rt.builtins.a',root/'builtins.a')
        env.update(FM1B_TOOLCHAIN='open',FM1B_OPEN_TC=str(compiler/'bin'),FM1B_OPEN_LDFLAGS='builtins.a')
        cmd = [sys.executable,'tools/build.py','tala','--release',version,'--sdk',str(sdk)]
        run = subprocess.run(cmd,cwd=root,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                             encoding='utf8',errors='replace')
        print(run.stdout)
        if run.returncode:
            raise SystemExit(run.returncode)
        out = app/'build'
        (out/f'tala-{version}.fwsc').rename(out/'tala.fwsc')
        if 'no 64-bit multiply inlined beside a load' not in run.stdout:
            raise SystemExit('Review Pi32v2 wide multiply/load hazard before using this package')
        subprocess.run([sys.executable,'-B','tools/check_mflasher.py',out/'tala.fwsc',
                        '--identity',expected],cwd=ROOT,check=True)
        data = (out/'tala.fwsc').read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        dest = BUILD/'candidates'/sha[:16]
        if not dest.exists():
            shutil.copytree(out,dest)
        if (dest/'tala.fwsc').read_bytes()!=data:
            raise SystemExit('Existing output differs; refusing overwrite')
        print(dest/'tala.fwsc',sha)
        if sys.platform == 'linux':
            release = BUILD/'release'
            release.mkdir(exist_ok=True)
            if list(release.glob('*.fwsc')):
                raise SystemExit('Use an empty build/release directory for each release')
            (release/f'TALA-{version}.fwsc').write_bytes(data)


if __name__=='__main__':
    main()
