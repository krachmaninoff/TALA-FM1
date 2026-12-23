"""Offline TALA FWSC test with M-Flasher v0.13.0's standalone formats module."""

import argparse
import hashlib
import os
import re
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'build/m-flasher/src/formats.rs'
# git rev-parse 018e3de02f7395f576a5b49f183102e045d09535:src/formats.rs
BLOB = '4a875495675dba8228b2c5ffb8db073c6759d51a'
FIXTURE = SOURCE.parents[1] / 'web/assets/stage-fm1.fwsc'
FIXTURE_BLOB = 'd1772fbc0c803373c992b59e802e81133f27d4bb'
TESTS_BLOB = '686f93ba22fad42e4708924d82d2a63ca4bfe7e4'

TESTS = r'''
use formats::enc;

#[test]
fn stage_is_not_a_firmware_image() {
    let raw = std::fs::read("candidate.fwsc").unwrap();
    assert!(matches!(Package::parse(&raw), Err(e) if e.0.contains("no flash image")));
}

#[test]
fn tala_package_envelopes() {
    for id in ["FM-1_825200", "FM-1_8252000100", "FM-1_8252010000"] {
        let flash = vec![0x7d; 0x93000];
        let raw = package_with(id, &flash, &[(100, 0, "ota.bin", b"fixture")]);
        let pkg = Package::parse(&raw).unwrap();
        assert_eq!(pkg.model(), "FM-1");
        assert_eq!(pkg.identity, id);
        assert_eq!(pkg.flash, flash);
        assert_eq!(pkg.files["ota.bin"].0, 100);
        assert_eq!(app_files_status(&flash, 0x980f), AppStatus::NotFound);
    }
}
'''

PROBE = r'''
mod formats;
use formats::{Package, BOOT_AREA, AppStatus, app_files_status, app_table, crc16};

fn main() {
    let raw = std::fs::read("candidate.fwsc").unwrap();
    let pkg = Package::parse(&raw).expect("M-Flasher rejected FWSC");
    assert_eq!(pkg.model(), "FM-1");
    assert_eq!(pkg.identity, std::env::args().nth(1).unwrap());
    assert_eq!(pkg.flash.len(), 0x93000);
    assert!(pkg.resources.is_empty());
    assert_eq!(pkg.files.len(), 2);
    let (kind, crc, ota) = &pkg.files["ota.bin"];
    assert_eq!(*kind, 100);
    assert!(!ota.is_empty());
    assert_eq!(crc16(ota), *crc);

    // Reproduce the package-side checks of ops.rs::plan_firmware.
    let mut image = pkg.flash;
    image.resize(0x100000, 0xff);
    let key = 0x980f;
    assert_eq!(app_files_status(&image, key), AppStatus::Ok);
    let table = app_table(&image, key);
    assert!(table.iter().any(|e| e.name == "app.bin" && e.attr == 0x82 && e.len > 0));
    assert!(table.iter().any(|e| e.name == "PRCT" && e.addr == 0 && e.len == 0x93000));
    for e in table {
        if e.attr == 0x82 {
            assert!(BOOT_AREA + e.addr as usize + e.len as usize <= 0x93000);
        } else if e.name == "PRCT" {
            assert!(e.addr as usize + e.len as usize <= 0x93000);
        }
    }
    // Negative control: corrupt the first flash byte after the 20 markers.
    let mut bad = raw;
    bad[0x400 + 20] ^= 1;
    assert!(matches!(Package::parse(&bad), Err(e) if e.0.contains("flash.bin CRC")));
    println!("M-Flasher 0.13.0 parser OK: {}, app CRC OK, OTA {} bytes", pkg.identity, ota.len());
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package', nargs='?', type=Path)
    parser.add_argument('--identity')
    parser.add_argument('--self-test', action='store_true', help='parse pinned upstream fixture as data')
    args = parser.parse_args()
    if args.self_test:
        if args.package or args.identity:
            parser.error('--self-test takes no package or identity')
        args.package, args.identity = FIXTURE, 'self-test'
    elif not args.package or not args.identity:
        parser.error('specify package and --identity')
    elif not re.fullmatch(r'FM-1_8252(?:00|[0-9]{6})', args.identity):
        parser.error('expected a TALA firmware identity')
    if not SOURCE.is_file():
        parser.error('missing build/m-flasher checkout; see README.md')
    source = SOURCE.read_bytes().replace(b'\r\n', b'\n')
    blob = f'blob {len(source)}\0'.encode() + source
    if hashlib.sha1(blob).hexdigest() != BLOB:
        parser.error('unexpected formats.rs; refusing to compile')
    portable = ROOT / 'build/rust-1.100.1/bin/rustc.exe'
    rustc = portable if os.name == 'nt' and portable.is_file() else shutil.which('rustc')
    if not rustc:
        parser.error('requires a trusted local rustc and host linker')
    if args.package.suffix.lower() != '.fwsc' or not args.package.is_file():
        parser.error('expected a local .fwsc file')
    data = args.package.read_bytes()
    if args.self_test and hashlib.sha1(f'blob {len(data)}\0'.encode() + data).hexdigest() != FIXTURE_BLOB:
        parser.error('unexpected upstream fixture')
    probe = PROBE
    if args.self_test:
        tests = SOURCE.with_name('tests.rs').read_bytes().replace(b'\r\n', b'\n')
        if hashlib.sha1(f'blob {len(tests)}\0'.encode() + tests).hexdigest() != TESTS_BLOB:
            parser.error('unexpected tests.rs; refusing to compile')
        # Only the package builders and marker/CRC test from v0.13.0 lines 214-274.
        probe += TESTS + '\n'.join(tests.decode().splitlines()[213:274])
    else:
        print('FWSC SHA-256:', hashlib.sha256(data).hexdigest(), flush=True)
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='rust-probe-') as tmp:
        work = Path(tmp).resolve()
        (work / 'formats.rs').write_bytes(source)
        (work / 'probe.rs').write_text(probe, encoding='utf-8')
        (work / 'candidate.fwsc').write_bytes(data)
        exe = work / 'probe.exe'
        env = dict(os.environ, TEMP=tmp, TMP=tmp, TMPDIR=tmp)
        cmd = [rustc, '--edition=2024', '-Adead_code', 'probe.rs', '-o', exe]
        subprocess.run(cmd + (['--test'] if args.self_test else []), cwd=work, env=env, check=True)
        subprocess.run([exe] if args.self_test else [exe, args.identity], cwd=work, check=True)


if __name__ == '__main__':
    main()
