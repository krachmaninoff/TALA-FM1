# TĀLA for M-VAVE FM-1

[![Play on SloppyLoops](https://sloppyloops.io/badge/tala.svg)](https://sloppyloops.io/hub/m-vave/fm-1/tala)

<img align="right" src="art/title.png" width="240" alt="TĀLA title screen with sitar and tabla beneath a crescent moon">

**[Play in your browser (stable)](https://krachmaninoff.github.io/TALA-FM1/) · [Cheat sheet (PDF)](TALA-Cheat-Sheet.pdf) · [Installation](#installation) · [Controls](#controls) · [Build from source](#build-on-windows-x64)**

TĀLA turns the FM-1 into a shruti box, tanpura and tabla accompaniment instrument. Play a melody over a drone or record a phrase with its pitch bends. All sounds are synthesized on the FM-1.

**Riyaz** pairs 20 practice rhythms with a tunable drone. **Drone** lets you latch four notes independently of the backing. **Live** offers 13 lead sounds and an optional seven-pad percussion split. **Compose** combines step entry with clocked recording and overdubs. **Explore** turns held notes into ascending arpeggios.

The 97 pitch choices include the chromatic scale and all 72 Melakarta scales. They constrain notes without modelling the full grammar of a raga.

**v1.3 · local review.** The public links above are for stable play. To try Ensemble, [build the browser player](#browser-build) and [rehearse with two players](#two-player-rehearsal). See page 7 of the [v1.3 cheat sheet (PDF)](TALA-Cheat-Sheet.pdf). The Wi-Fi build starts offline. Hold GLO to set up a room.

<br clear="right">

## Controls

| Control | Riyaz | Drone |
| --- | --- | --- |
| K1 | Sa (tonic) | Sa (tonic) |
| K2 | Rhythm | Latched note level |
| K3 | Tempo | Backing drone level |
| K4 | Drum level | Tanpura pluck rate |

In Drone, tap keys to latch notes, use **EDIT** to change the backing interval and press **SEL** to clear the latched notes. K4 sets the repeat rate for plucked latches. **PLAY + REC** silences the instrument immediately in any mode. Outside the main Compose screen, REC alone still silences it.

1. Use **SELECT** to choose Riyaz and **PRESET** to pick a voice. Set Sa (the tonic), rhythm, tempo and drum level with **K1–K4**.
2. Press **ARP** to cycle through reed, tanpura, both or silence. Start with **PLAY**. Hold **ENV** to bend upward; turn **K1** while holding it to set the range.
3. During solo playback, tap **SEQ** to cue a one-shot fill. Tap again to cancel. In Compose, **EDIT** changes lanes; **SEQ** also changes lanes when stopped.

### Compose

**Stopped (STEP):** tap for one count, overlap up to three keys within 90 ms for a chord, hold to extend, or use SEL for a rest or manual tie. In the drum lane, tap the corresponding key to toggle a count mute.

**Playing (PLAY):** play along without writing melody steps. Tap **REC** to punch in. Alternatively, tap and release REC while stopped (ARM), then press PLAY. The default count-in is one cycle. When REC appears, play to the beat: wait three counts in Rupak, play on four and the note returns on four. Tap REC again to loop the take or PLAY to stop. With an external clock, start from the sender.

**Overdub (DUB):** record a second pass over an existing phrase. A matching pitch, sound and grid position updates that attack. Live notes remember their instruments, so changing PRESET lets you play a different lead over them. SAVE undoes the last pass. Note lengths can cross the cycle boundary and are limited to one cycle. A pattern holds up to 96 live notes and 96 shared bend points; five melodic voices sound at once. Very dense sessions can reach the shared storage limit. If a save fails, the previous saved copy is retained.

**Hold EDIT** in Compose to set K1 grid (Off, quarter, eighth, sixteenth or eighth triplet), K2 count-in (Off, four clicks or cycle), K3 loop instrument (Auto or a fixed voice) and K4 erase target. Auto uses the captured voice on live notes; step notes follow PRESET. Off uses the internal 24-pulse-per-count resolution. To clear melody or drum edits, stop first and press SEL twice. Exit with HOME; SAVE undoes the erase.

### Accompaniment · hold ARP

Turn SELECT to change pages, EDIT to cycle Pa / Ma / Ni / Sa and ALGO for global fine tuning (±100 cents). The screen shows the tuned Sa frequency. HOME exits.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| Mix | Tanpura level | Reed level | Tanpura pan | Reed pan |
| Tanpura | Pluck speed | Jawari | Decay | Humanization |
| Shruti | Bellows speed | Depth | Beating | Brightness |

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

## Two-player rehearsal

Open `http://127.0.0.1:8765/rehearsal.html` after the [browser build](#browser-build). Both players run in one tab with separate saves and sound engines. They exchange timing, cues and selected phrases locally. No Wi-Fi, MIDI or audio streaming is involved.

1. Click **Enable both players**, then **1 Host** (A) → **2 Join** (B) → **3 Confirm** (A) → **4 Ready** (B) → **5 Play / stop** (A).
2. Click A or B to direct the keyboard. **Home** closes the menu without leaving. In the default Jugalbandi round, play a short melody on A, then answer on B in the next cycle.
3. After the cycle ends, click **Share…** on the sender and confirm. While still playing, click **Audition inbox** on the other player to hear the phrase next cycle. Use **5 Play / stop** on A to queue the ending. Hiding the tab sends panic to both players.

### Ensemble controls

<img src="docs/stage.png" alt="P2 listening with keys muted until the next turn" width="240"> <img src="docs/signals.png" alt="Signals: a fill queued for cycle two" width="240">

**Your first duet:** choose different voices before joining, for example bansuri on the host and sitar on P2. Start in Riyaz with Rupak. Stay in Lobby after **STARTING TOGETHER**: the live stage opens automatically. Play a short call on **YOUR TURN**. Count **3 + 2 + 2**. On **ANSWER**, repeat the rhythm with a different ending. The lead changes on sam without adding drum strokes. Only an explicit FILL cue changes the last two counts.

**LISTEN** releases held notes and blocks new keys, pads and incoming MIDI notes. Press a key again when your turn starts. The assigned tabla and drone keep playing. Both FM-1s need audible outputs: the link carries timing and phrases, not live audio. To play together at any time, the host selects **Free** on Practice and presses **SEL**.

**Change the roles:** the host opens Circle with EDIT. Assign K1 tabla to P2, leave K2 drone on HOST, then press SEL. Turn on the host drone with ARP on the instrument. Hold GLO to return to the stage. Tap SEL on stage to pass the next full turn, or SEQ to cue a fill. For a faster exchange, choose Complete on Practice and press SEL. The lead changes halfway through each cycle.

Stop on **INT** (tap **GLO** to change clock), disarm REC and release the keys. Hold **GLO** for 0.6 seconds (**P** in the browser) for Lobby. **EDIT** (**K**) cycles pages; **HOME** returns to the instrument. The host applies group settings with **SEL**.

| Page | Controls |
| --- | --- |
| Lobby | Guest **PLAY** signals READY; host **PLAY** starts or queues END. **PLAY on an active guest leaves the group.** Tap **SAVE** twice here to leave. **PLAY + REC** silences and disconnects. |
| Circle | **K1/K2** assign tabla and drone, **K3** locks the scale. **K4** adds a local guide; leave it off on shared speakers to avoid doubling the backing. |
| Signals | Tap **SEQ** (`]`) for a fill or hold it for Signals. **SELECT** chooses Fill, Break, Return, Solo, Swap or End (host only). **K1** targets Solo or Swap; **SEL** sends the cue. Watch the cycle number. |
| Phrases | **K1** picks YOUR TURN or INBOX. Choose an action with **SELECT** and press **SEL** to share, listen, repeat or capture an answer. |
| Practice | **SELECT** chooses the style. **K1** sets a span of 1, 2 or 4 cycles, **K2** toggles local automatic capture, **K3** sets tempo and **K4** chooses the tāla. |
| Sections | **SELECT** chooses A–D. Map a local pattern of the same cycle length with **K1** and **SAVE**. Host **SEL** cues the section. |

**Practice and capture**

- **Jugalbandi:** trade the lead every 1, 2 or 4 cycles. Automatic capture keeps one cycle: the **last nonempty melodic cycle** of your turn. A silent cycle doesn’t erase it.
- **Complete:** the host plays the first half of each cycle and a guest answers in the second. Automatic capture keeps each player’s own half. On replay, the answer still starts halfway through the cycle.
- **Rhythm:** answer manually on Live’s seven pads (**SEL** toggles the split). Pad hits sound locally and are neither captured nor shared.

**Keep a phrase before leaving.** After the host’s END, stay linked and switch to stopped Compose with a matching cycle length. In Phrases choose **KEEP** to replace the live take or **LAYER** to add to it. Press **SEL** twice within 3.5 seconds, then leave and save the session. Turns and inbox contents are temporary.

### Experimental FM-1 Wi-Fi

Use the **same `--ensemble` build on both FM-1s**. No router is needed. Open Lobby on both units with a long press of **GLO**.

1. **Host:** choose HOST with SELECT and press SEL. Hold **ARP** to see the four-character room code.
2. **Guest:** choose JOIN, tap SEL, select the matching `TALA-` network and tap SEL. Set the four characters from left to right with **K1, K2, K3 and K4**. Press **SEL once** to join.
3. **Host:** select the seat marked **ASK** and tap **SEL**. To remove a guest, select their seat and tap ENV twice.
4. **Guest:** once approved, tap **PLAY** once. Watch **SYNC** advance to **CLOCK SYNCED**. Wait for your seat to say **READY**.
5. **Host:** when you see **READY TO START**, tap **PLAY** once. Both units show **STARTING TOGETHER**, then the stage. **HOME** shows the instrument. On a playing guest, PLAY leaves the group.

The code is temporary and intended for nearby players in a trusted room. Only its four characters are secret; the firmware supplies the public network name automatically for WPA2. Approve only expected guests. **NO REPLY** means the selected peer has stopped answering. If the host tried PLAY too early, press it again **on the host** once the guest is READY. If the connection drops, note both displays (hide the code) and rejoin from Lobby. The new code and stage await a two-device test.

## Installation

**TĀLA v1.3 is for local review only.** Back up v1.1 and v1.2 sessions before upgrading. Both formats can be read; newly written records require v1.2 or later. Physical save, power-cycle, USB restore, installation and recovery tests are pending for both FM-1 flash revisions (Puya P25Q80 and UC25HQ80). Session storage uses flash offsets `0x97000–0xD2FFF`, which may contain data from other firmware.

Switching firmware can destroy existing projects. TĀLA does not import other firmware's storage, and first boot can erase OTA staging sectors. Before any update, make two full flash backups of your own unit, compare their hashes and verify the recovery procedure with [M-Flasher](https://github.com/jvitkauskas/m-flasher). Use only the normal FM-1 firmware update path with a verified release package. Never select **Flash Bootloader**. For recovery, use only a verified backup from that same unit.

## Build on Windows x64

Use a GitHub clone with an HTTPS or SSH `origin` for the release links. Install Git, tar, Python 3.14, uv and `fribidi-0.dll` on PATH for Pillow's RAQM support. Start both builds with the same pinned framework from the repository root:

```powershell
git clone https://github.com/charlesvestal/fm1-base.git build/fm1-base
git -C build/fm1-base checkout --detach 290bd39f75600e425d662f7c448562bc080bf5a1
git -C build/fm1-base submodule update --init bsp
```

### Browser build

```powershell
uv run --no-project --with ziglang==0.14.1 --with pillow==13.0.0 python tools/web.py
python -m http.server 8765 --bind 127.0.0.1 --directory build/site
```

Open `http://127.0.0.1:8765/` for solo play or choose **2-player rehearsal**. Hold **L** for Expression or **Backspace** for Sessions.

### Firmware builds

Install Rust with a host linker (edition 2024). For the default **solo** build, with Wi-Fi and BLE disabled:

```powershell
git clone https://github.com/jvitkauskas/m-flasher.git build/m-flasher
git -C build/m-flasher checkout --detach 018e3de02f7395f576a5b49f183102e045d09535
python -I tools/get_sdk.py
python -I tools/get_compiler.py
python -B tools/check_mflasher.py --self-test
uv run --no-project --with ziglang==0.14.1 --with pillow==13.0.0 python tools/device.py
```

The scripts verify pinned inputs, including the unsigned Pi32v2 compiler, generate the graphics and wavetables, then check the package with M-Flasher's parser. Output: `build/candidates/<hash-prefix>/tala.fwsc`. The builder runs offline after dependencies are cached and never connects to a device.

For a separate **experimental Wi-Fi** candidate, opt in explicitly:

```powershell
uv run --no-project --with ziglang==0.14.1 --with pillow==13.0.0 python tools/device.py --ensemble
```

### Host tests

Build the browser or firmware first to generate the headers. For example, run the group playback and phrase tests from the repository root:

```powershell
$flags = '-std=c11','-O1','-fsanitize=undefined','-fno-sanitize-recover=all','-Isrc','-Ibuild','-Ibuild/fm1-base/lib','-Ibuild/fm1-base/include'
uv run --no-project --with ziglang==0.14.1 python -m ziglang cc @flags tests/group.c src/catalog.c src/transport.c src/ensemble.c -o build/group.exe
if ($LASTEXITCODE -eq 0) { .\build\group.exe }
```

The [workflow’s `test` block](.github/workflows/release.yml) lists all 14 host checks, including room timing, conductor controls, phrase exchange and three radio configurations (mock Wi-Fi, web and radio off).

### GitHub builds

The v1.3 [release workflow](.github/workflows/release.yml) selects `--ensemble` for the firmware (`TALA-X.Y.Z.fwsc`) built and attested through [fm1-build](https://github.com/zvenson/fm1-build). Builds on `main` and `release/X.Y.Z` save the firmware and `SHA256SUMS` under Actions. A `vX.Y.Z` tag publishes both files on GitHub Releases. Two-part tags use patch zero: `v1.3` builds `TALA-1.3.0.fwsc`. Both platforms use Pi32v2 LLVM 23.1.8-3.

## Credits and licence

Original code, synthesized sounds and artwork are licensed under [MPL-2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp). See [third-party notices](licenses/) for the framework, board support, Barlow, LLVM and JieLi SDK. The SDK binaries are fetched separately; redistribution of packages containing them awaits confirmation.
