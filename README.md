# TĀLA for M-VAVE FM-1

[![Play on SloppyLoops](https://sloppyloops.io/badge/tala.svg)](https://sloppyloops.io/hub/m-vave/fm-1/tala)

<img align="right" src="art/title.png" width="240" alt="TĀLA title screen with sitar and tabla beneath a crescent moon">

**[Cheat sheet (PDF)](TALA-Cheat-Sheet.pdf) · [Installation](#installation) · [Controls](#controls) · [Build from source](#build-on-windows-x64)**

TĀLA turns the FM-1 into a shruti box, tanpura and tabla accompaniment instrument. Play a melody over a drone or record a phrase with its pitch bends. All sounds are synthesized on the FM-1.

**Riyaz** pairs 20 practice rhythms with a tunable drone. **Drone** lets you latch four notes independently of the backing. **Live** offers 13 lead sounds and an optional seven-pad percussion split. **Compose** records chords of up to three notes, ties and bends. **Explore** turns held notes into ascending arpeggios.

The 97 pitch choices include the chromatic scale and all 72 Melakarta scales. They constrain notes without modelling the full grammar of a raga.

<br clear="right">

## Controls

| Control | Riyaz | Drone |
| --- | --- | --- |
| K1 | Sa (tonic) | Sa (tonic) |
| K2 | Rhythm | Latched note level |
| K3 | Tempo | Backing drone level |
| K4 | Drum level | Tanpura pluck rate |

In Drone, tap keys to latch notes, use **EDIT** to change the backing interval and press **SEL** to clear the latched notes.

1. Use **SELECT** to choose Riyaz and **PRESET** to pick a voice. Set Sa (the tonic), rhythm, tempo and drum level with **K1–K4**.
2. Press **ARP** to cycle through reed, tanpura, both or silence. Start with **PLAY**. Hold **ENV** to bend upward; turn **K1** while holding it to set the range.
3. During playback, tap **SEQ** to cue a one-shot fill. Tap again to cancel. In Compose, **EDIT** changes lanes; **SEQ** also changes lanes when stopped. **REC** silences the instrument immediately.

Settings and compositions last for one session. **SAVE** undoes the last Compose gesture. MIDI input and clock are supported; Bluetooth, USB audio and an online screen-reader dictionary are unavailable.

## Installation

**1.0.1** keeps rapid key re-strikes distinct and smooths the velocity response of the built-in keys. External MIDI retains its full velocity range. Physical testing of key feel, installation and recovery is pending for both FM-1 flash revisions (Puya P25Q80 and UC25HQ80).

Switching firmware can destroy existing projects. TĀLA does not import other firmware's storage, and first boot can erase OTA staging sectors. Before any update, make two full flash backups of your own unit, compare their hashes and verify the recovery procedure with [M-Flasher](https://github.com/jvitkauskas/m-flasher). Use only the normal FM-1 firmware update path with a verified release package. Never select **Flash Bootloader**. For recovery, use only a verified backup from that same unit.

## Build on Windows x64

Use a GitHub clone with an HTTPS or SSH `origin` for the release links. Install Git, tar, Python 3.14, uv, Rust with a host linker (edition 2024) and `fribidi-0.dll` on PATH for Pillow's RAQM support. Run from the repository root:

```powershell
git clone https://github.com/charlesvestal/fm1-base.git build/fm1-base
git -C build/fm1-base checkout --detach 290bd39f75600e425d662f7c448562bc080bf5a1
git -C build/fm1-base submodule update --init bsp
git clone https://github.com/jvitkauskas/m-flasher.git build/m-flasher
git -C build/m-flasher checkout --detach 018e3de02f7395f576a5b49f183102e045d09535
python -I tools/get_sdk.py
python -I tools/get_compiler.py
python -B tools/check_mflasher.py --self-test
uv run --no-project --with ziglang==0.14.1 --with pillow==13.0.0 python tools/device.py
```

The scripts verify pinned inputs, including the unsigned Pi32v2 compiler, generate the graphics and wavetables, then check the package with M-Flasher's parser. Output: `build/candidates/<hash-prefix>/tala.fwsc`. The builder runs offline after dependencies are cached and never connects to a device.

### GitHub builds

The [release workflow](.github/workflows/release.yml) builds and attests `TALA-X.Y.Z.fwsc` through [fm1-build](https://github.com/zvenson/fm1-build). Builds on `main` and `release/X.Y.Z` save the firmware and `SHA256SUMS` under Actions. A `vX.Y.Z` tag builds and publishes both files on GitHub Releases. Use three numbers from 0 to 99 without leading zeros. Both platforms use Pi32v2 LLVM 23.1.8-3.

## Credits and licence

Original code, synthesized sounds and artwork are licensed under [MPL-2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp). See [third-party notices](licenses/) for the framework, board support, Barlow, LLVM and JieLi SDK. The SDK binaries are fetched separately; redistribution of packages containing them awaits confirmation.
