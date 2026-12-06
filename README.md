# GENER8-FM1

A firmware for the M-VAVE FM-1 that carries the feel of [Gener8](https://github.com/gcoulby/gener8), generative
music where layout is the patch, onto the device: its screen, keys and encoders.

Status: early. Several pages run together on a master canvas. Each page is a small Gener8 canvas of fields and
sounds: generators make notes, transformers change them, an xy map gives pitch up the screen and pan across, and
effect fields colour whatever sounds sit inside them. Every note sends a ripple out that plays the sounds it
reaches. Sustained sounds (drone, pad, additive) need no notes at all: they sound for as long as the page runs,
and a ripple only accents them. Objects can move on their own (orbit, drift, shuttle, pendulum, lissajous), and
fields can breathe (grow and shrink).

On the master canvas each page is a disc. A page's loudest note sends a ripple out from it, and a listening page
that the ripple reaches turns its generators one step. All pages share one voice pool (16 voices) and the
effects' buses. The header shows the audio render's load, average and peak.

The first canvas starts with page 1 on CHOIR, a slow cloud of drones and pads. Pages 2 to 4 hold AMBIENT, LOOPS
and BELLS, switched off until GLO turns them on.

### What there is

| Kind | Types |
| --- | --- |
| Sounds | FM (two-operator bell), SUB (subtractive, stereo), DRONE, PAD, ADDITIVE (sustained, stereo) |
| Generators | PULSE, ARP, DRIFT |
| Transformers | PROB |
| Map | XY |
| Effects | FILTER (on what is inside it), REVERB, SHIMMER, CHORUS, DELAY (sends, by how deep inside a sound is) |
| Presets | CHOIR, AMBIENT, LOOPS, BELLS |

## Controls

| Control | What it does |
| --- | --- |
| SELECT | Step through the objects of the layer shown (on the master: the pages; in TYPE: every slot, empty ones too) |
| ALGORITHM | Show the next or previous page |
| PRESETS | Load the next or previous preset into the page shown, with its tempo and key |
| HOME | Place the selected object: K1 x, K2 y, K3 size, K4 ripple reach (a sound) or first value (a field) |
| EDIT | The selected object's own values, four at a time; EDIT again shows the next four |
| ENV | Sounds: their envelope |
| ARP / SEQ | Generators / transformers: their values |
| SEL | The map and key: K1 key, K2 scale, K3 lowest and K4 highest pitch |
| LFO | Motion of the selected object: K1 type, K2 beats per cycle, K3 size, K4 shape; LFO again: breathing (K1 depth, K2 beats) |
| FX | Effect fields: their values |
| REC | What the selected slot holds: K1 steps through the types and empty, so objects can be added and removed |
| GLO | The master canvas: K1 x, K2 y, K3 reach, K4 mode (off, run, listen) of the page; again: tempo and seed |
| Keys | Play the selected sound; their notes ripple too |
| PLAY | Start or stop the page (sustained sounds fade out) |
| OCT- / OCT+ | Octave down / up |
| SAVE | Keep everything across power-off |
| MASTER | Volume |

Colour shows role: generators amber, transformers teal, maps steel blue, effects violet; each sound has its own
colour, and so do its ripples. Sounds' shapes show their type: FM a disc, SUB a triangle, PAD a hexagon, ADDITIVE a
pentagon, DRONE a ring. On the master canvas running pages are amber, listening pages teal.

## Layout

```
core/     the engine: plain C99, no FM-1, compiled for the device and for host tests
app/      the firmware on fm1-base: app.c, app.h, fm1.toml, words.tsv, tests/ (host simulator scripts)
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

## Credits

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (Charles Vestal and contributors) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from [Felucca](https://github.com/hugelton/Felucca) by
Leo Kuroshita (Hügelton Instruments). Sound and ideas from Gener8.

## Licence

MPL-2.0. See `LICENSE` and `LICENSING.md`.
