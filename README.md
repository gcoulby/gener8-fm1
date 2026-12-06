# GENER8-FM1

A firmware for the M-VAVE FM-1 that carries the feel of [Gener8](https://github.com/gcoulby/gener8), generative
music where layout is the patch, onto the device: its screen, keys and encoders.

Status: early. The first build plays an FM sound from the keys, with its parameters on the four knobs, a page
frame on the screen, and the audio render's load (average and peak) in the header.

## Controls

| Control | What it does |
| --- | --- |
| Keys | Play the FM sound (8 voices), with velocity |
| HOME | Knob page OPERATORS: K1 ratio, K2 index, K3 index decay, K4 index floor |
| ENV | Knob page AMP: K1 attack, K2 decay, K3 sustain, K4 release |
| OCT- / OCT+ | Octave down / up |
| SAVE | Keep the settings across power-off |
| MASTER | Volume |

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
