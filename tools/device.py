"""Build the FM-1 release on Windows without opening a device."""
import re
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


BASE = "290bd39f75600e425d662f7c448562bc080bf5a1"
BSP = "033f8279df35af942973964fae01872be12759a1"
PROJECT = Path(__file__).resolve().parents[1]
ROOT = PROJECT
BUILD = ROOT/'build'
TC = BUILD/'pi32tool'
SDK = BUILD/'tala-sdk'
UNITS = ('tala','catalog','ensemble','transport','screen','display','ingress','runtime')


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



def stage(dest):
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

    private = dest/'private'
    shutil.copytree(ROOT/'platform/runtime',private)
    (private/'midi_hz.inc').write_text(''.join(
        f'{440*2**((i-69)/12):.10e}f,\n' for i in range(128)),encoding='ascii')
    with (dest/'fm1.toml').open('a', encoding='utf8') as f:
        f.write('\no2_cflags = ["-std=c99", "-ffreestanding", "-DTALA_RUNTIME_PITCH", '
                '"-DTALA_PI32_SINGLE_CORE", "-Itala/private"]\n')
def windows_tools(root):
    # Only the temporary export changes. Keep all upstream eligibility checks.
    p = root/'tools/build.py'
    text = p.read_text(encoding='utf8')
    for tool in ('clang','ld.lld','llvm-objcopy','llvm-objdump','llvm-ar'):
        for prefix in ('b','d'):
            old = f'{prefix} / "{tool}"'
            text = text.replace(old, f'{prefix} / "{tool}.exe"')
    p.write_text(text,encoding='utf8')


def main():
    repo = BUILD/'fm1-base'
    base = repo
    bsp = base / "bsp"
    check_head(base, BASE)
    link = git(base, "ls-tree", BASE, "--", "bsp").decode().rstrip("\n")
    if link != f"160000 commit {BSP}\tbsp":
        raise SystemExit(f"Unexpected bsp gitlink: {link!r}")
    check_head(bsp, BSP)
    for tool in ('get_sdk','get_compiler'):
        subprocess.run([sys.executable,'-I',f'tools/{tool}.py','--check'],cwd=ROOT,check=True)
    for script in ('tools/gen_partials.py', 'tools/jawari.py', 'art/pack.py'):
        subprocess.run([sys.executable,script],cwd=ROOT,check=True)
    with tempfile.TemporaryDirectory(prefix='tala-') as tmp:
        root = Path(tmp).resolve()
        export(repo,BASE,root)
        export(repo/'bsp',BSP,root/'bsp')
        app = root/'tala'
        stage(app)
        env = {k:v for k,v in os.environ.items() if not k.startswith(('FM1','GIT_','JIELI_','AC79_'))}
        env.update(PYTHONUTF8='1',GIT_CEILING_DIRECTORIES=str(root.parent))
        windows_host(env,root)
        cmd = [sys.executable,'tools/build.py','tala','--release','1.0.0']
        windows_tools(root)
        shutil.copyfile(TC/'lib/clang/23/lib/pi32v2/libclang_rt.builtins.a',root/'builtins.a')
        env.update(FM1B_TOOLCHAIN='open',FM1B_OPEN_TC=str(TC/'bin'),FM1B_OPEN_LDFLAGS='builtins.a')
        cmd += ['--sdk',str(SDK)]
        run = subprocess.run(cmd,cwd=root,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                             encoding='utf8',errors='replace')
        print(run.stdout)
        if run.returncode:
            raise SystemExit(run.returncode)
        out = app/'build'
        (out/'tala-1.0.0.fwsc').rename(out/'tala.fwsc')
        if 'no 64-bit multiply inlined beside a load' not in run.stdout:
            raise SystemExit('Review Pi32v2 wide multiply/load hazard before using this package')
        subprocess.run([sys.executable,'-B','tools/check_mflasher.py',out/'tala.fwsc',
                        '--identity','FM-1_8252010000'],cwd=ROOT,check=True)
        data = (out/'tala.fwsc').read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        dest = BUILD/'candidates'/sha[:16]
        if not dest.exists():
            shutil.copytree(out,dest)
        if (dest/'tala.fwsc').read_bytes()!=data:
            raise SystemExit('Existing output differs; refusing overwrite')
        print(dest/'tala.fwsc',sha)


if __name__=='__main__':
    main()
