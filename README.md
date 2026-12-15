# GENER8-FM1

A firmware for the M-VAVE FM-1 that carries the feel of [Gener8](https://github.com/gcoulby/gener8), generative
music where layout is the patch, onto the device: its screen, keys and encoders.

Status: early. The main screen is a master canvas of instruments. You place instruments on it, move them, and set
their motion. GLO goes into the selected instrument: its own canvas, with its own map (pitch up, pan across), its
own generators and transformers, its own effects (inserts) and up to four sounds, all acting on that instrument
alone. GLO again comes back out. The master has fields of its own too: a master generator plays whichever
instruments sit inside it, master transformers thin those notes, and master effects (filter, reverb, shimmer,
chorus, delay) colour whatever passes through them. Where an instrument sits on the master sets its pan, its size
sets its level.

Ripples are how instruments play each other. An instrument's loudest note sends a ripple out across the master, and
an instrument it reaches plays. Inside an instrument, ripples run from sound to sound as in Gener8. Sustained sounds
(drone, pad, additive) need no notes at all: they sound while the canvas runs, and a note only accents them.

There are 16 instrument slots and 8 master field slots. All instruments share one voice pool (16 voices) and the
effects' buses. The header shows the audio render's load, average and peak. When it runs high, fewer voices may sound
at once: the master's footer shows the voices sounding and the limit (amber when lowered), then where each block's
time goes, in %: N fields and notes, V voices, S sustained sounds, M mixing, B the effects' buses (`*`: on the second
core, which runs them a block behind).

The first canvas is CHOIR, a slow cloud of drones and pads: an additive voice orbiting, two pads moving, and a
drone, under a shimmer, a breathing filter and a chorus on the master. INIT is the blank canvas a patch starts
from: one FM instrument in the middle, silent until played. SAVE keeps the canvas as a patch, in one of 16 slots;
PRESETS steps through the presets and then the saved patches.

### What there is

| Kind | Types |
| --- | --- |
| Sounds | FM (two-operator bell), SUB (subtractive, stereo), DRONE, PAD, ADDITIVE (sustained, stereo) |
| Generators | PULSE, ARP, DRIFT, RAIN, STRUM, GRID (Life), PHASE, CHORDS, TURING, TOPO, PLINKO, WAVE, BOUNCE, POLY, SEQUENCER (16 steps you write), L-SYSTEM, BELLS (change ringing), AUTOMATON, PENDULUM, FLOCK |
| Transformers | PROB, TRANSPOSE, QUANTISE, HARMONY, HUMANISE, HOLD, RATCHET, EVERY NTH, CANON, MIRROR, SWING, ACCENT, THROTTLE, SCATTER, SMOOTH, GLIDE, ECHO, RETROGRADE |
| Maps | XY, RADIAL, SWEEP, TRI, SPIRAL, TONNETZ |
| Effects | FILTER (on what is inside it), REVERB, SHIMMER, CHORUS, DELAY (sends, by how deep inside a sound is) |
| Presets | CHOIR, AMBIENT, LOOPS, BELLS, CELLS, BLOOM, GEARS, SWARM, PEGS, BELFRY, SPROUT, SIGNAL, INIT (whole canvases) |

Every Gener8 field is here except MIDI and CC, which need MIDI input. Grid, Turing, Plinko, Automaton, Pendulum and
Flock draw what they are doing: the cells, the register, the balls, the rows, the arms and the boids.

## Controls

| Control | On the master | Inside an instrument |
| --- | --- | --- |
| SELECT | Step through the layer's fields and instruments, then its **+** slot | Step through its fields and sounds, then the **+** slot |
| GLO (tap) | Go into the selected instrument | Back out to the master |
| GLO (hold) + ALGORITHM | What the selected thing is: an instrument's voice, a field's type within its role. On a **+** slot, make one. Turn past the first for NONE, which removes it | The same, for its sounds and fields |
| ALGORITHM | Zoom: all of the canvas, half, close | The next or previous instrument |
| PRESETS | The next or previous canvas: the presets, then the saved patches, with their tempo and key. With changes not saved, the first turn warns and a second leaves them | The same |
| SAVE (tap) | Save the canvas: into the patch loaded, or from a preset into the first empty slot | The same |
| SAVE (hold) + PRESETS | Pick the slot to save into (USER 1 to 16, empty or replacing), saved on letting go | The same |
| HOME | Place: K1 x, K2 y, K3 size, K4 ripple reach (an instrument) or first value (a field). **+** adds an instrument | The same, for its fields and sounds. **+** adds a sound |
| EDIT | A field's values, or an instrument's first sound's values, four at a time; EDIT again shows the next four. A sequencer's steps follow its values, four a page: each a scale degree from the sound's own note, or below the lowest a rest. **+** adds an instrument | A field's or sound's values, and a sequencer's steps. **+** adds a sound |
| ENV | An instrument's first sound's envelope | A sound's envelope |
| ARP / SEQ | Master generators / transformers. **+** adds one | Its generators / transformers. **+** adds one |
| SEL | K1 key, K2 scale, K3 tempo, K4 seed | K1 key, K2 scale, K3 lowest and K4 highest pitch of its map. **+** adds a map |
| LFO | Motion: K1 type, K2 beats per cycle, K3 size, K4 shape; LFO again: breathing (K1 depth, K2 beats) | The same |
| FX | Master effects. **+** adds one | Its own effects. **+** adds one |
| Keys | Play the selected instrument's first sound | Play the selected sound |
| PLAY | Start or stop the canvas (sustained sounds fade out) | |
| REC | Kept for recording (not yet) | |
| OCT- / OCT+ | Octave down / up | |
| MASTER | Volume | |

A new patch from scratch: turn PRESETS to INIT, hold GLO and turn ALGORITHM to pick the instrument's voice, tap GLO to
go inside, press FX and on **+** hold GLO and turn ALGORITHM for a filter, press ARP and do the same for a pulse,
tap GLO to come out, press HOME, step to **+** and make a second instrument, press FX for a reverb on the master,
then SAVE.

An instrument's effects are inserts (the filter). The buses (reverb, shimmer, chorus, delay) are shared by every
instrument, so they live on the master.

Colour shows role: generators amber, transformers teal, maps steel blue, effects violet. Each instrument has its own
colour on the master, and so do its ripples. A sound's shape shows its type: FM a disc, SUB a triangle, PAD a
hexagon, ADDITIVE a pentagon, DRONE a ring. On the master an instrument takes its first sound's shape, with a dot
for each other sound it holds.

## Layout

```
core/     the engine: plain C99, no FM-1, compiled for the device and for host tests
app/      the firmware on fm1-base: app.c, app.h, fm1.toml, words.tsv, tests/ (host simulator scripts),
          docs/ (the manual and tutorial, with its screenshots), site/ (the site's front page)
base/     fm1-base (git submodule), with felucca-bsp in base/bsp (the platform)
tests/    host tests of the engine core (golden render hashes) and the test runner
tools/    build helpers
```

`base/` is [fm1-base](https://github.com/charlesvestal/fm1-base) as a git submodule, pinned at commit `4860f8c`,
with felucca-bsp as its own submodule in `base/bsp` (`7a9d4da`). Clone with the submodules:

```
git clone --recursive https://github.com/gcoulby/gener8-fm1
```

or, in a clone made without them, `git submodule update --init --recursive`.

## Install

Download `gener8-X.Y.fwsc` from the [latest release](https://github.com/gcoulby/gener8-fm1/releases/latest) and
install it with [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/) (Windows, macOS, Linux), which saves a
backup of the FM-1 first, or from Chrome or Edge on [The Firmware Hub](https://thefirmwarehub.com/#fw-gener8). The
site has no installer of its own: its Install page explains both and links to each. The
[manual](https://gcoulby.github.io/gener8-fm1/manual/) has the steps. You install it at your own risk.

- It runs on every FM-1, including the newer units with the 0xB36014 flash chip.
- Its package identity is `FM-1_83XXYYZZ` (0.1 is `FM-1_83000100`), and the package carries fm1-base's update
  loader, so you can install another firmware over it, or M-VAVE's own (the hub offers it).
- Back up first. GENER8 keeps its settings at 0xFC000 and its saved patches in the flash from 0x97000 to 0xCEFFF,
  where other firmwares may keep their own projects: installing it can lose them. It doesn't read other firmwares'
  projects, and they may not read its patches.
- Releases are built and signed on GitHub from their tag (`.github/workflows/release.yml`, the shared FM-1 builder),
  so the FM-1 Firmware Hub shows them as built from source.

## Build

Needs Linux x86-64 (WSL2 works), Python 3 with Pillow and fontTools, a C compiler, and:

- the JieLi toolchain in `~/.jieli/toolchain` (`base/tools/get_toolchain.sh`, or set `JIELI_TOOLCHAIN`);
- the JieLi AC79 SDK, branch `AC79NN_SDK_V1.2.1_2023-12-13` (`gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK`), in
  `~/fw-AC79_AIoT_SDK` or wherever `AC79_SDK` points. The build uses three of its files.

```
./build.sh                 # app/build/gener8.fwsc
./build.sh --host          # the host simulator
tests/run_tests.sh         # host tests: the engine core, then the app in the simulator
./test-local.sh            # build, then play it live in fm1-emu's fm1-live (--help for options)
```

`GOLDEN_UPDATE=1 tests/run_tests.sh` rewrites `tests/golden.txt`, only after an intended change of the sound.

Run the package in [fm1-emu](https://github.com/joakimeriksson/fm1-emu) before any hardware.

## Site

The site, at https://gcoulby.github.io/gener8-fm1/, has the manual (a tutorial, then every control, sound and field),
the firmware running in the browser and the package, and sends installs to The Firmware Hub.
`.github/workflows/pages.yml` builds it with fm1-base's tools (`base/tools/make_site.py`), gives it GENER8's dark
look and the manual a sidebar (`tools/site_theme.py`, which also replaces fm1-base's installer page with one that
explains M-Flasher and the hub), and deploys it to GitHub Pages; the repository's Pages source must be GitHub
Actions. It runs on every push to main and after every release. With a release published, its firmware is the latest
release's: the emulator is compiled from the release's tag and the download is the release's own signed package,
while the pages (the theme, the front page and the manual) come from main, so changes to them go live with the push.
Before the first release it is built from main, versioned from the newest `vX.Y` tag (that version with `-devN` after
it).

The manual is `app/docs/MANUAL.md` and the front page `app/site/landing.md`. The manual's screenshots come from the
host simulator (`app/tests/screens.txt`), which also runs them as a test. After a change to the screen, make them
again with `tools/shots.sh`.

## Releases

Push a tag `vX.Y` (`git tag v0.2 && git push origin v0.2`; `v0.2-beta` makes a prerelease).
`.github/workflows/release.yml` builds `gener8-X.Y.fwsc`, the app and `gener8-X.Y.rfm1` (for RemoteFM1) on GitHub with
the shared FM-1 builder (`zvenson/fm1-build@v1`), runs the tests, signs the files' build provenance, publishes the
release with `firmware.json`, and rebuilds the site from it. `fmhub.json` is the FM-1 Firmware Hub's card.

## Credits

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (Charles Vestal and contributors) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from [Felucca](https://github.com/hugelton/Felucca) by
Leo Kuroshita (Hügelton Instruments). Sound and ideas from Gener8.

## Licence

MPL-2.0. See `LICENSE` and `LICENSING.md`.
