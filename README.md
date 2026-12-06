# GENER8-FM1

A firmware for the M-VAVE FM-1 that carries the feel of [Gener8](https://github.com/gcoulby/gener8), generative
music where layout is the patch, onto the device: its screen, keys and encoders.

Status: early. Several pages run together on a master canvas. Each page is a small Gener8 canvas: a pulse
generator, a probability transformer, an xy map (pitch up the screen, pan across) and FM sounds; every note sends
a ripple out that plays the sounds it reaches. On the master canvas each page is a disc; the loudest note of a
page sends a ripple out from it, and a listening page it reaches turns its generators one step. All pages share
one voice pool (16 voices). The header shows the audio render's load, average and peak.

## Controls

| Control | What it does |
| --- | --- |
| SELECT | Step through the objects of the layer shown (on the master: the pages) |
| ALGORITHM | Show the next or previous page |
| HOME | Place the selected object: K1 x, K2 y, K3 size, K4 ripple reach (a sound) or first value (a field) |
| EDIT | The selected object's own values: a field's handles, a sound's operators |
| ENV | Sounds: their envelope (attack, decay, sustain, release) |
| ARP / SEQ | Generators / transformers: their values |
| SEL | The map and key: K1 key, K2 scale, K3 lowest and K4 highest pitch |
| GLO | The master canvas: K1 x, K2 y, K3 reach, K4 mode (off, run, listen) of the page; again: tempo and seed |
| LFO / FX | Motion and effects (not yet) |
| Keys | Play the selected sound; their notes ripple too |
| PLAY | Start or stop the generators |
| OCT- / OCT+ | Octave down / up |
| SAVE | Keep everything across power-off |
| MASTER | Volume |

Colour shows role: generators amber, transformers teal, maps steel blue, effects violet; each sound has its own
colour, and so do its ripples. On the master canvas running pages are amber, listening pages teal.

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
