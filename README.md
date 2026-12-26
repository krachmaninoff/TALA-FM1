# TĀLA for M-VAVE FM-1

[![Play on SloppyLoops](https://sloppyloops.io/badge/tala.svg)](https://sloppyloops.io/hub/m-vave/fm-1/tala)

<img align="right" src="art/title.png" width="240" alt="TĀLA title screen with sitar and tabla beneath a crescent moon">

**[Play in your browser](https://krachmaninoff.github.io/TALA-FM1/) · [Cheat sheet (PDF)](TALA-Cheat-Sheet.pdf) · [Installation](#installation) · [Controls](#controls) · [Build from source](#build-on-windows-x64)**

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

### Expression · hold LFO for 0.6 seconds

Start in **Live** or **Riyaz**. Choose Bansuri with PRESET, turn K1 to Slide, set K2 to 180 ms and overlap two notes. Lift the newer finger to glide back to the earlier pitch. Lift both between notes for a fresh attack. Tap LFO or HOME to exit. Outside the editor a short LFO tap still toggles motion.

| Control | Expression page |
|---|---|
| K1 | Poly for chords, Legato for connected notes, Slide for timed meend |
| K2 | Slide time, 0–1,000 ms in 10 ms steps |
| SELECT | Off, Andolan (slow asymmetric sway), Gamak (stronger oscillation) or Vibrato |
| K3 / K4 | Ornament depth / rate; pitch response varies by instrument |
| ALGO | Normal, Soft, Firm or fixed velocity 100 on panel keys |
| PRESET | Change instrument. Hold ENV and turn K1 for the usual bend range. |

Legato and Slide use last-note priority on the panel in Riyaz and Live. Compose keeps its chord entry; keys on its Expression page audition without writing. Drone latches and Explore rolls keep their own behavior. MIDI notes stay polyphonic with their original velocity. The ornaments are synthesized gestures, not a model of any specific raga.

### Sessions · hold SAVE for 0.6 seconds

Tap SAVE during ordinary Compose editing for one-gesture undo. Hold it and release to manage sessions. **EDIT** cycles between the following pages; **HOME** exits. Stop playback, release all notes and turn down MASTER before saving or loading. Explicit recall can bring in a backing drone.

| Page | How to use it |
|---|---|
| Sessions | SELECT chooses one of three slots. K1 moves the name cursor and K2 changes a character. Tap SAVE twice within 3.5 seconds to write, or SEL twice to recall. Check for SAVED or LOADED. |
| Favorites | SELECT chooses one of four scale/rhythm pairs. Tap SAVE to pin the current pair or SEL to recall. **Save the session** to keep your pins after power-off. |
| Factory | SELECT chooses Practice, Air, Pluck or Bowed. SEL twice applies a setup, keeping your compositions and favorites. Save to a session to keep it. |

Each slot includes all 20 patterns’ notes, velocities, chords, ties, recorded bends and drum mutes, plus the active instrument, FX, expression, scale, rhythm, favorites and backing settings. The last **saved** session loads at startup with transport and drones off. Recall the slot explicitly for its saved backing. Unsaved changes, held notes and undo history are temporary.

**Backups:** the simulator keeps its own slots in browser storage. Download a JSON backup before clearing site data. Restore replaces the browser slots. The separate **Hardware USB backup** page uses the FM-1’s backup protocol for its saved sessions and requires confirmation for restore. The two formats are separate. A session backup does not replace a full flash backup.

## Installation

**v1.1 · Sessions & Expression** — [Release and checksums](https://github.com/krachmaninoff/TALA-FM1/releases/tag/v1.1). Physical save, power-cycle, USB restore, installation and recovery tests are pending for both FM-1 flash revisions (Puya P25Q80 and UC25HQ80). The new session storage uses flash offsets `0x97000–0xD2FFF`, which may contain data from other firmware. Page 5 of the cheat sheet covers the new controls.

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

### Browser build

With the same fm1-base and BSP checkouts, uv and FriBiDi, run `uv run --no-project --with ziglang==0.14.1 --with pillow==13.0.0 python tools/web.py`, then `python -m http.server 8765 --bind 127.0.0.1 --directory build/site`. Open `http://127.0.0.1:8765/`. Hold **L** for Expression or **Backspace** for Sessions.

### GitHub builds

The [release workflow](.github/workflows/release.yml) builds and attests `TALA-X.Y.Z.fwsc` through [fm1-build](https://github.com/zvenson/fm1-build). Builds on `main` and `release/X.Y.Z` save the firmware and `SHA256SUMS` under Actions. A `vX.Y.Z` tag publishes both files on GitHub Releases. Two-part tags use patch zero: `v1.1` builds `TALA-1.1.0.fwsc`. Both platforms use Pi32v2 LLVM 23.1.8-3.

## Credits and licence

Original code, synthesized sounds and artwork are licensed under [MPL-2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp). See [third-party notices](licenses/) for the framework, board support, Barlow, LLVM and JieLi SDK. The SDK binaries are fetched separately; redistribution of packages containing them awaits confirmation.
