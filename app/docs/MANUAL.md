# GENER8

GENER8 turns the M-VAVE FM-1 into a generative instrument. You don't play notes into a sequencer: you place
things on a canvas, and where they sit is the patch. Instruments float on a master canvas. Fields of colour play
them, change their notes and colour their sound, and instruments set each other off with ripples. Move something
and the music changes with it. This manual starts with a short walk through making a patch, then describes every
control, sound and field.

![CHOIR on the FM-1's screen: the header names the selected instrument, I1 ADDITIVE, with PLACE and the load; on the canvas a pentagon, two hexagons and a ring drift under three large circles; the footer shows the voices, the load's parts, the tempo 50 and D LYDIAN; the four cards along the bottom read X, Y, SIZE and REACH](img/choir.png "CHOIR, the canvas GENER8 starts on")

---

## Contents

1. Install
2. First listen
3. The screen
4. How it works
5. Your first patch
6. Moving things
7. Saving and presets
8. Controls
9. Sounds
10. Generators
11. Transformers
12. Maps
13. Effects
14. The presets
15. Keys and MIDI
16. When it runs hot
17. Troubleshooting

---

## 1. Install

To try GENER8 first, open the **Emulator**. It runs the same code in your browser, with sound, so you can follow
this manual without an FM-1. Play it with a mouse, a touch screen or your computer keyboard.

GENER8 works on every FM-1, including the newer ones with the 0xB36014 flash chip. You install it at your own risk.

### With M-Flasher (recommended)

[M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/) is a free desktop app for Windows, macOS and Linux. It
saves a full backup of your FM-1 before it writes anything, so you can always go back to the firmware you had, and
it works even if a firmware won't start.

1. Get M-Flasher from its [download page](https://jvitkauskas.github.io/m-apps/flasher/).
2. Download [{{PKG}}](../firmware/{{PKG}}), the GENER8 package.
3. Connect the FM-1 with a USB data cable, straight into the computer rather than through a hub, and open M-Flasher.
4. Press **DOWNLOAD MODE**.
5. Press **BACKUP FULL FLASH**, then **SAVE FULL BACKUP**, and keep the file.
6. Press **FLASH FIRMWARE**, then **CHOOSE FILE**, and pick the `.fwsc` file.
7. Press **REVIEW & FLASH**, then **WRITE … SECTORS**. It takes about ten seconds. Don't unplug the FM-1 until it
   says it's done.
8. Unplug the FM-1 and switch it on again. GENER8 starts on CHOIR.

To go back, press **RESTORE FULL FLASH** in M-Flasher and pick your backup. Its
[guide](https://jvitkauskas.github.io/m-apps/flasher/guide/) covers the rest. M-Flasher is a community tool, not
part of GENER8 and not made by M-VAVE.

### In the browser

In Chrome or Edge, connect the FM-1 by USB, open the **Install** page and press Install. The browser asks once to
allow MIDI, so allow it. Don't unplug the cable while it writes. To go back to M-VAVE's own firmware, use the
installer page's last section.

### From a terminal

fm1-base's installer does the same as the Install page: `python3 tools/fm1_install.py {{PKG}}`.

---

## 2. First listen

GENER8 starts on **CHOIR**, and it plays by itself: a slow cloud of drones and pads that drift and swell. You don't
need to press anything. Turn **MASTER** for the volume.

Turn **PRESETS** to hear the other canvases. Each is a whole piece, with its own tempo and key. Some play in a
few seconds; the slower ones take a while to open up, so give each one time.

Press **PLAY** to stop the canvas, and again to start it. When it stops, the sustained sounds fade out.

---

## 3. The screen

| Part | What it shows |
| --- | --- |
| Header | The selected thing's name in its colour, then the knob page you're on (PLACE, EDIT, FX and so on). Inside an instrument it starts with the instrument's number, I1 to I16. On the right, the load: average / peak, in % of the time the FM-1 has to make each block of sound. The peak turns amber over 90%. After a change, a message shows here for a moment. |
| Canvas | The master or an instrument's own canvas. The selected thing has a white ring round it. |
| Footer | The voices sounding and the most allowed (amber when GENER8 has lowered it to keep up), then where the time goes (section 16), then the tempo, key and scale. STOP shows in amber while the canvas is stopped. |
| Cards | What K1 to K4 turn on this knob page: a name, a value and a bar. |

Colour shows what a field does: **generators** are amber, **transformers** teal, **maps** steel blue and
**effects** violet. Each instrument has its own colour on the master, and so do its ripples.

A sound's shape shows its type: **FM** a disc, **SUB** a triangle, **PAD** a hexagon, **ADDITIVE** a pentagon and
**DRONE** a ring. On the master, an instrument takes the shape of its first sound, with a dot for each other sound
it holds.

The buttons light to help: the knob page's button, **GLO** while you're inside an instrument, **SAVE** while there
are changes to save and **PLAY** while the canvas runs.

---

## 4. How it works

GENER8 has two levels: the **master canvas**, and each **instrument's own canvas**.

**The master** is the main screen. Instruments sit on it. Where an instrument sits sets its pan (left to right),
and its size sets its level. The master has fields of its own, up to eight: master generators play the
instruments inside them, master transformers change those notes, and master effects colour whatever passes
through them. There are 16 instrument slots.

**An instrument** is a small canvas of its own. Press **GLO** to go inside the selected one. In there, a **map**
decides what position means: by default, higher up plays higher notes and left to right pans. An instrument holds
up to four **sounds** and six **fields**, its own generators, transformers, maps and a filter, which act on it
alone. Press **GLO** again to come back out.

**Fields** act on what is inside them, and how much depends on **depth**: nothing at the edge, fully at the
centre. A sound near the middle of a reverb is wetter than one at its rim. Fields always work in the same order:
generators make notes, transformers change them, the sound plays them and effects colour the result.

**Ripples** are how instruments play each other. When an instrument plays, it sends a ripple out across the
master, and an instrument the ripple reaches plays too, unless a generator already drives it. An instrument's **reach**
sets how far its ripples go. Inside an instrument, ripples run from sound to sound in the same way.

**Sustained sounds** (DRONE, PAD and ADDITIVE) need no notes. They sound while the canvas runs, and a note only
accents them. FM and SUB play only when something plays them: a generator, a ripple, a key or MIDI.

---

## 5. Your first patch

This walk through builds a small patch from the blank canvas, one step at a time. Each step's picture is the
FM-1's screen just after it.

**1. Start from INIT.** From CHOIR, turn **PRESETS** one step back to **INIT**. It's one FM instrument in the
middle of the master, and it's silent, because nothing plays it yet. Press a key to hear it: a ripple spreads
out from it as it plays.

![INIT: the header reads I1 FM, PLACE; a grey disc sits in the middle of an empty canvas inside its ripple; the cards read X 0, Y 0, SIZE 48, REACH x6.0](img/tut-init.png "1. INIT, with a key just played")

**2. Change its voice.** Hold **GLO** and turn **ALGORITHM** one step. The instrument's voice becomes **SUB**, a
subtractive synth. Turning further steps through FM, SUB, DRONE, PAD and ADDITIVE; turning back past the first
gives NONE, which removes it. Let go of GLO.

![While GLO is held: the header reads VOICE SUB, and the disc has become a triangle](img/tut-voice.png "2. GLO held, ALGORITHM turned: VOICE SUB")

**3. Go inside.** Tap **GLO**. This is the instrument's own canvas. The lines marked C3, C4 and C5 are its map:
the higher a sound sits, the higher it plays. GLO stays lit while you're inside.

![Inside the instrument: I1 SUB 1 in the header, lines marked C3, C4 and C5 across the canvas, the triangle on the C4 line](img/tut-inside.png "3. Inside instrument 1: its map and its SUB")

**4. Add a generator.** Press **ARP** for the generators. There are none yet, so ARP picks the **+** slot. Hold
**GLO** and turn **ALGORITHM** one step to make a **PULSE**. Let go. The pulse is a Euclidean rhythm that turns
like a music box: its steps go round the rim, and the SUB plays each time a hit passes.

![An amber circle round the triangle with dots on its rim: the cards read HITS 5/16 and LENGTH 16](img/tut-pulse.png "4. ARP, then GLO held and ALGORITHM: a PULSE")

**5. Shape the rhythm.** Press **EDIT** for the selected field's own values. **K1** sets **HITS** and **K2**
**LENGTH**. Turn K1 up for a busier rhythm.

![The PULSE on EDIT: HITS now 7/16, LENGTH 16](img/tut-edit.png "5. EDIT: K1 turned up to 7 hits")

**6. Move the sound.** Press **HOME** to place things, then turn **SELECT** to pick the SUB. **K1** moves it left
and right, **K2** up and down, **K3** sets its size (its level) and **K4** its reach. Turn K2 to move it up the
map, and it plays higher.

![HOME with the SUB selected: Y is 96 and the triangle sits above the C4 line, still inside the pulse](img/tut-move.png "6. HOME, SELECT to the SUB, K2 turned: higher")

**7. Add a filter.** Press **FX**, then on the **+** slot hold **GLO** and turn **ALGORITHM** one step for a
**FILTER**. Turn **K1** down for a lower cutoff. It closes more towards its centre, so moving the sound through it
makes a sweep.

![A violet circle labelled FIL over the triangle: CUTOFF 104 HZ, RES 40%](img/tut-filter.png "7. FX, then GLO held and ALGORITHM: a FILTER")

**8. Add a second instrument.** Tap **GLO** to come back out to the master. Press **HOME**, turn **SELECT** past
the last instrument to the **+** slot, then hold **GLO** and turn **ALGORITHM** four steps for a **PAD**. Move it
with **K1** and **K2**. A pad is sustained, so it sounds straight away, and it swells when the SUB's ripples reach
it.

![The master: I2 PAD in the header, a red hexagon up and to the right of the grey triangle, X 240, Y 96](img/tut-second.png "8. Back on the master, a PAD made on the + slot")

**9. Set it moving.** Press **LFO** for motion and turn **K1** to **ORBIT**. **K2** sets how many beats a circle
takes and **K3** its radius. The dotted line shows where it travels. As it moves, its pan and its distance from
the SUB change.

![I2 PAD on MOTION: the cards read ORBIT, 32 BT, RADIUS 80, PHASE 0%, and a dotted circle shows its path](img/tut-motion.png "9. LFO: the pad orbits")

**10. Add a reverb.** Press **FX**. On the master's **+** slot, hold **GLO** and turn **ALGORITHM** two steps for
a **REVERB**. Every instrument inside it is sent to it: the deeper inside, the wetter. **K1** sets its **SIZE** and
**K2** its **DAMPING**. To make it bigger, press **HOME** and turn **K3**.

![A large violet circle labelled REV round the triangle, the hexagon at its edge: SIZE 12.8S, DAMPING 40%](img/tut-reverb.png "10. A REVERB on the master")

**11. Save it.** Tap **SAVE**. The patch goes into the first empty slot, **USER 1**, and SAVE's light goes out.
You'll find it after the presets when you turn PRESETS.

![The header reads SAVED USER 1](img/tut-saved.png "11. SAVE: into USER 1")

From here, try a different generator: on the pulse, hold **GLO** and turn **ALGORITHM** to step through all 20.
Add a transformer with **SEQ**, or a second sound inside the instrument with **EDIT** or **HOME** on its **+**
slot.

---

## 6. Moving things

Instruments, sounds and fields can move (maps stay where they are). Motion follows the tempo and repeats exactly.
Select the thing, then press **LFO**.

| Knob | What it sets |
| --- | --- |
| K1 MOTION | NONE, ORBIT, DRIFT, SHUTTLE, PENDULUM or LISSAJOUS |
| K2 BEATS | How long one cycle takes, from 1 to 128 beats |
| K3 | How far it goes: the orbit's RADIUS, the drift's AMOUNT, the shuttle's REACH, the pendulum's LENGTH, the figure's SIZE |
| K4 | Its shape: where an orbit starts (PHASE), the shuttle's ANGLE, the pendulum's SWING, the Lissajous figure's RATIO (1:2 to 4:5). A drift has none. |

| Motion | How it moves |
| --- | --- |
| ORBIT | Circles its home spot. |
| DRIFT | Wanders smoothly round home, the same way every time for the same seed. |
| SHUTTLE | Back and forth along a line. |
| PENDULUM | Swings from a pivot above home, slowing at each end. |
| LISSAJOUS | Sideways and up and down at different speeds, tracing a figure. |

Press **LFO** again for **breathing**: the thing grows and shrinks. **K1** sets how much and **K2** how many beats a
breath takes. A breathing instrument swells louder and softer. A breathing field changes its depth on everything
inside it, so a filter opens and closes and a reverb swells.

On the master, motion moves an instrument through the master's fields and across the stereo field. Inside an
instrument, a sound that moves up and down its map changes pitch as it goes.

---

## 7. Saving and presets

**PRESETS** steps through the 13 presets, then your saved patches, USER 1 to USER 16. Each brings its own tempo
and key.

**SAVE**, tapped, saves the canvas. If you loaded a saved patch, it saves over it. If you started from a preset,
it goes into the first empty slot. SAVE stays lit while there are changes to save.

To choose the slot yourself, hold **SAVE** and turn **PRESETS**. The header shows the slot and whether it's EMPTY
or you'd REPLACE what's there. Let go of SAVE to save.

If you turn PRESETS with changes that aren't saved, the first turn only warns: NOT SAVED, TURN AGAIN: LEAVE. Turn
again within three seconds to leave them.

Saved patches stay on the FM-1 when it's switched off.

---

## 8. Controls

| Control | On the master | Inside an instrument |
| --- | --- | --- |
| SELECT | The next or previous thing on this knob page, then its **+** slot | The same |
| GLO (tap) | Go into the selected instrument | Back out to the master |
| GLO (hold) + ALGORITHM | What the selected thing is: an instrument's voice, or a field's type within its role. On a **+** slot, make one. Turn back past the first for NONE, which removes it | The same, for its sounds and fields |
| ALGORITHM | Zoom: ALL of the canvas, HALF or CLOSE | The next or previous instrument |
| PRESETS | The next or previous canvas: the presets, then your saved patches | The same |
| SAVE (tap) | Save the canvas | The same |
| SAVE (hold) + PRESETS | Pick the slot to save into, saved when you let go | The same |
| HOME | Place: K1 x, K2 y, K3 size, K4 reach (an instrument) or the first value (a field). **+** adds an instrument | The same, for its sounds and fields. **+** adds a sound |
| EDIT | A field's own values. For an instrument, its first sound's values, four at a time: press EDIT again for the next four. **+** adds an instrument | A field's or sound's values, and a sequencer's steps. **+** adds a sound |
| ENV | An instrument's first sound's envelope | A sound's envelope |
| ARP | The master's generators. **+** adds one | Its generators. **+** adds one |
| SEQ | The master's transformers. **+** adds one | Its transformers. **+** adds one |
| SEL | K1 key, K2 scale, K3 tempo, K4 seed | K1 key, K2 scale, K3 lowest and K4 highest note of its map. **+** adds a map |
| LFO | Motion; again for breathing | The same |
| FX | The master's effects. **+** adds one | Its own effects (a filter). **+** adds one |
| Keys | Play the selected instrument's first sound | Play the selected sound |
| OCT− · OCT+ | The keys' octave, from −2 to +2 | The same |
| PLAY | Start or stop the canvas | The same |
| MASTER | Volume | The same |
| REC | Not used yet | |

**The seed** (SEL, K4) decides every random choice the generators make. The same seed plays the same way each
time; another seed gives the same patch a different performance.

**The key and scale** (SEL, K1 and K2) are shared by the whole canvas. The scales are MAJOR, LYDIAN, MIXOLYD,
DORIAN, MINOR, PHRYGIAN, MAJ PENT, MIN PENT, WHOLE and CHROMA. The tempo runs from 20 to 300.

**Size and reach** (HOME, K3 and K4): an instrument or sound at size 48 plays at full level, smaller is softer
and bigger is louder. Its reach sets how far its ripples travel, as a multiple of its size. A reach of 0 sends no
ripples. A field's size sets how much of the canvas it covers.

---

## 9. Sounds

Each instrument holds up to four sounds. On the master, **EDIT** and **ENV** turn the instrument's first sound;
inside, they turn the selected sound.

| Sound | What it is | EDIT | ENV |
| --- | --- | --- | --- |
| **FM** | Two-operator FM: bells, plucks and keys | RATIO, INDEX, I.DECAY (how fast the brightness falls), I.FLOOR (how much stays) | ATTACK, DECAY, SUSTAIN, RELEASE |
| **SUB** | Subtractive: two detuned oscillators through a resonant filter, in stereo | SHAPE, DETUNE, WOBBLE, CUTOFF; EDIT again: RES, ENV AMT, F.DECAY, F.SUS (the filter's envelope) | ATTACK, DECAY, SUSTAIN, RELEASE |
| **DRONE** | A sustained, slowly drifting stereo drone | TONE, SPREAD, DRIFT, SUB | |
| **PAD** | A sustained open chord of detuned saws, its filter breathing | TONE, BREATH, DETUNE | ATTACK, RELEASE, FLOOR (how quiet it gets between accents) |
| **ADDITIVE** | A sustained tone built from up to 16 partials | PARTIALS, DARKNESS, HOLLOW, SHIMMER | |

FM and SUB play notes. DRONE, PAD and ADDITIVE sound all the time while the canvas runs; a note makes them swell.

---

## 10. Generators

Generators play notes on the sounds inside them. Most play each sound in its own register, so moving a sound
changes what it plays. On the master, a generator plays the instruments inside it. **EDIT** turns their values
(**HOME**'s K4 turns the first one too).

| Generator | What it does | Values |
| --- | --- | --- |
| **PULSE** | A Euclidean rhythm that turns like a music box. A sound plays when a hit passes its angle round the centre. | HITS out of LENGTH steps (16ths) |
| **ARP** | An up-and-down arpeggio of chord tones. Each sound's angle offsets where it starts. | RATE, SPAN (how many chord tones) |
| **DRIFT** | A wandering random melody for each sound. Deeper sounds play more often. | RATE, ENTROPY (how far it wanders) |
| **RAIN** | Sparse droplets off the beat, near the sound's own note. | DENSITY, RANGE |
| **STRUM** | Every few beats, a slow strummed chord on each sound. | EVERY (beats), STRUM (the gap between strings) |
| **GRID** | Conway's Game of Life. A sound plays when a cell is born under it. | RATE, ENTROPY (random births) |
| **PHASE** | Each sound loops a short motif; the further from the centre, the longer its loop, so the loops drift in and out of step. | MOTIF, SPREAD |
| **CHORDS** | A chord progression in the key. Each sound takes a chord tone by its angle, so the voices move smoothly. | EVERY (bars a chord), COLOUR (triads, 7ths, 9ths) |
| **TURING** | A looping register of bits that may change as they come round, after the Turing Machine module. Drawn round the rim. | LENGTH, CHANGE (0 locks the loop) |
| **TOPO** | A map of drum patterns. Where a sound sits blends between them, so moving it changes its groove. | DENSITY, CHAOS |
| **PLINKO** | The sounds are pegs. Balls drop in, fall and bounce off them, and each peg hit plays. | DROP (how often), SNAP (onto the beat or free) |
| **WAVE** | A line sweeps across the field and plays each sound it passes. | PERIOD, SWEEP (one way, or there and back) |
| **BOUNCE** | Every few beats, each sound plays a bouncing ball: faster, softer hits until it settles. | EVERY, BOUNCE |
| **POLY** | One cycle divided differently for each sound: deeper sounds get more hits, so 3 plays against 4 against 5. | CYCLE, UP TO |
| **SEQUENCER** | 16 steps you write. Each step is a scale degree from the sound's own note, or a rest. Sounds round the circle start at different steps, as a round. | RATE, LENGTH; EDIT again for the steps |
| **L-SYSTEM** | A short rule rewritten into itself grows a long, self-similar melody. | RULE, GENS (generations) |
| **BELLS** | Change ringing: the sounds are bells, and each change rings every bell once in a new order. | METHOD, RATE |
| **AUTOMATON** | A row of cells, each generation worked out from the one before. A sound plays when its column lights. | RULE, RATE |
| **PENDULUM** | A double pendulum swings from the centre, calm or chaotic. A sound plays when the lower bob passes its angle. | SPEED, ENERGY |
| **FLOCK** | A flock of birds wheels round the field. A sound plays when a bird flies into it. | BOIDS (how many), COHESION |

GRID, TURING, PLINKO, AUTOMATON, PENDULUM and FLOCK draw what they're doing on the canvas.

**Writing a sequence.** Select a SEQUENCER and press **EDIT** for its RATE and LENGTH. Press **EDIT** again for
steps 1 to 4, and again for each next four. Each knob sets one step: +2 is two notes up the scale from the sound's
own note, and turning below the lowest gives REST.

---

## 11. Transformers

Transformers change notes on their way from a generator to the sound. Press **SEQ** for them.

| Transformer | What it does | Values |
| --- | --- | --- |
| **PROB** | Drops a share of the notes. | THINNING |
| **TRANSPOSE** | Shifts notes up or down. | INTERVAL |
| **QUANTISE** | Snaps notes to another scale and root. | SCALE, ROOT |
| **HARMONY** | Adds voices in the key above each note: one at the edge, three at the centre. | STACK, LEVEL |
| **HUMANISE** | Pushes notes late and varies how hard they play. | TIMING, DYNAMICS |
| **HOLD** | Stretches notes into long swells. | LENGTH |
| **RATCHET** | Repeats each note as a fading burst. | RATE |
| **EVERY NTH** | Keeps only every Nth note. | N, OFFSET |
| **CANON** | Each note comes back later, moved by an interval in the key and softer each time. | DELAY, INTERVAL |
| **MIRROR** | Turns melodies upside down round an axis note, in the key. | AXIS, SHARE |
| **SWING** | Pushes every second 8th or 16th late. | AMOUNT, GRID |
| **ACCENT** | Makes every Nth 16th louder and the rest softer. | EVERY, STRENGTH |
| **THROTTLE** | Lets each sound play only so many notes in a window. | MAX, PER |
| **SCATTER** | Throws a share of the notes up or down by octaves. | RANGE, CHANCE |
| **SMOOTH** | Keeps lines singable: big leaps are folded back or squeezed. | MAX LEAP, MODE |
| **GLIDE** | A share of the notes slide in from the sound's last note. | TIME, SHARE |
| **ECHO** | Each note repeats at the same pitch, fading. | GAP, DECAY |
| **RETROGRADE** | Plays each window of notes backwards in the next. | WINDOW, SHARE |

CANON and ECHO make real notes, so their repeats send ripples too.

---

## 12. Maps

Inside an instrument, a map decides what position means. Every instrument starts with one big **XY** map: up is
higher, left to right is the pan. Press **SEL** inside an instrument: **K3** and **K4** set the lowest and highest
note of its map. On the **+** slot, hold **GLO** and turn **ALGORITHM** to add another.

| Map | What position means |
| --- | --- |
| **XY** | Up and down, left and right. |
| **RADIAL** | Distance from the centre. |
| **SWEEP** | The angle, once round clockwise from the top. An orbiting sound plays a rising line. |
| **TRI** | A triangle that blends three ways, one from each corner. |
| **SPIRAL** | A pitch spiral: going round changes the note, the next arm out is an octave up. |
| **TONNETZ** | Hexes of notes: the neighbour to the right is a fifth away, and neighbouring sounds play in harmony. |

Where maps overlap, the one on the highest layer wins. Notes are always snapped to the key and scale.

---

## 13. Effects

| Effect | Where | What it does | Values |
| --- | --- | --- | --- |
| **FILTER** | Master or instrument | Filters what's inside it: open at the edge, closing towards the centre | CUTOFF, RES |
| **REVERB** | Master | A long reverb | SIZE, DAMPING |
| **SHIMMER** | Master | A reverb that blooms an octave up | SIZE, SHIMMER |
| **CHORUS** | Master | Widens and thickens | RATE, DEPTH |
| **DELAY** | Master | A tape delay with a little wow and flutter, its time in note lengths (1/8 to 1 BAR) | TIME, FEEDBACK |

A FILTER works on each instrument or sound inside it. REVERB, SHIMMER, CHORUS and DELAY are shared by every
instrument, so they live on the master: each instrument inside one sends to it, more the deeper it sits.

---

## 14. The presets

![AMBIENT on the master](img/preset-ambient.png "AMBIENT")
![CELLS on the master](img/preset-cells.png "CELLS")
![PEGS on the master](img/preset-pegs.png "PEGS")

| Preset | What it is |
| --- | --- |
| **CHOIR** | A slow cloud of drones and pads: an additive orbiting, two pads moving and a drone, under a shimmer, a breathing filter and a chorus. |
| **AMBIENT** | Plucks on an arp, a slow line wandering on a drift, a pad swelling on a slow pulse, a drone in its own breathing filter, and a bright pluck played only by the others' ripples. |
| **LOOPS** | Four loops of different lengths, each a sound on its own pulse, drifting in and out of step. |
| **BELLS** | Two bells on a thinned pulse, whose ripples ring the others. |
| **CELLS** | Life on a grid plays four voices; a pad swells on a slow pulse, and a high bell sounds only when the others' ripples reach it. |
| **BLOOM** | A strum held long on an FM and a soft SUB, rain on a bell stacked into harmony, an additive under it all, opening into chorus and shimmer. |
| **GEARS** | Interlocking rhythms: polyrhythms on three FM plucks, two SUB plucks drifting out of phase, a bouncing bell and a drone. |
| **SWARM** | A flock wheels over four soft bells, with an additive and a pad beneath. |
| **PEGS** | Balls drop through a board of four FM pegs; a sequencer walks a SUB bass, with a pad above. |
| **BELFRY** | Change ringing on four FM bells, a drone under them and a tenor bell the ripples ring. |
| **SPROUT** | A melody grown by an L-system and answered in canon; an automaton picks out three plucks, swung and accented. |
| **SIGNAL** | A Turing machine's slowly changing line on two FM voices, mirrored; slow chords on three soft SUBs, and a drone. |
| **INIT** | The blank canvas: one FM instrument in the middle, silent until played. |

---

## 15. Keys and MIDI

The 27 keys play the selected sound: on the master, the selected instrument's first sound; inside, the selected
sound. They play harder the harder you press. **OCT−** and **OCT+** move them by octaves.

The keys' notes also go out over USB MIDI on channel 1. MIDI notes coming in over USB or the TRS jack, on any
channel, play the same sound as the keys.

---

## 16. When it runs hot

The header's load shows how much of the FM-1's time each block of sound takes, as average / peak. Over 100%, the
sound would break up. When the load runs high, GENER8 lowers how many voices may sound at once, and the footer
shows the limit in amber, for example 9/12. It lets more back in once things calm down.

The footer also shows where the time goes, in %:

| Letter | Part |
| --- | --- |
| N | The fields and the notes |
| V | The voices playing notes (FM and SUB) |
| S | The sustained sounds (DRONE, PAD, ADDITIVE) |
| M | Mixing the instruments |
| B | The effects shared on the master (reverb, shimmer, chorus, delay) |

A `*` after them means the FM-1's second core is running the effects, so B is the second core's load, not the
first's.

If a patch runs hot, try fewer sustained sounds, shorter releases, or thinning a busy generator with PROB or
THROTTLE.

---

## 17. Troubleshooting

| What happens | What to do |
| --- | --- |
| No sound at all | Check MASTER. If the footer shows STOP, press PLAY. |
| An instrument is silent | FM and SUB need something to play them: put it inside a generator, add one inside it with ARP, or move it where another instrument's ripples reach it. |
| ALGORITHM says NOTHING TO MAKE | Select a thing or a **+** slot first. |
| A layer says FULL | It has no room for another: remove something with GLO held and ALGORITHM turned to NONE. |
| SAVE says NO EMPTY SLOT | Hold SAVE and turn PRESETS to pick a slot to replace. |
| PRESETS says NOT SAVED | Your changes aren't saved. Turn again to leave them, or SAVE first. |
