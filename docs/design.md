# How the port works

## What comes from the original

The PC demo was made with Still's Tooll2, and its archive holds the whole project: 120 operators, with their animation curves,
images and shader sources. `tools/mkdata.py` reads those and writes `src/data.h`: the curves as key points, the letters
and symbols as outlines traced from the original's images. The scenes in `src/show.c` and `src/colours.h` were written by hand
after the operators' graphs and shaders; their units are the original's.

Every scene was then compared side by side with a video capture of the original. (That capture runs 0.46 % too fast; the times here are the
original's own.) Known differences:

- Glow and motion blur over a whole picture were done by the graphics card. Here a moving shape is drawn up to nine times along its way, and
  the glow is part of the colour curve. The colour wheel's overlaps are a little paler for that.
- The cubes at 0:40 have one shade a side while they turn, not a gradient.
- The smeared ribbons (from 2:23) are worked out at 320x180 and scaled up.
- The original ends in black at 3:26 while the music fades; the end card with the credits is an addition, as is the start card.

## The renderer (`src/draw.c`, `src/ammx.S`)

A shape is its outline. Each edge adds, in every line it crosses, its colour times the part of the pixel to its right; a running sum
along the line then gives the shape, with exact soft edges. So shapes only add up, whatever their size, and a picture is one sum of four
numbers a pixel. A mode turns the sum into light at the end of the line: 1 + 1 = 0 for the black and white scenes, where the original
used an inverting blend, or a curve for each colour.

- Edges hang in lists by bands of 8 lines (4 with HIRES), so that the sums of a band stay in the data cache.
- A mark for each 8 pixels tells where something was added. Between marks the colour is constant.
- What there are thousands of is worked out in fixed point: grids of dots (`blur_cells()`, `blur_dot()` in `src/show.c`), the
  sunflower. Floats in a row make this core wait for each result.
- The sunflower's triangles are no outlines. They are small and black, and black where they overlap, so `am_tri` works out from the distances to
  the three sides how much of each pixel one covers, 8 pixels at a time, and takes that off a band of brightness, a byte a pixel.
  Only the corners differ from the exact picture, by some grey levels. The middle one is an outline once it is large.
- A dot of up to 7.5 pixels is drawn once for each size (in 1/16 pixel) and place within a pixel (in 1/8) and kept as the numbers it adds; from
  then on it is only added in (`new_stamp()`, `am_stamp`). The grids turn, zoom and change their dots' sizes, so whole tiles do not repeat, but
  dots do. The stamps take 1.5 MB in the end; when their 2 MB are full, or at the edge of the screen, a dot is drawn as before.
- The stripes are the same turned half round, so half the picture is drawn and the other half is its mirror (`draw_half()`).
- The torus of the halftone leaves out the triangles that face away, and steps from row to row in whole numbers.
  It turns for 6.3 s only: a map for each 1/15 s is made while the start card stands (`show_ahead()`), 1.5 MB.
- The ZIP has to fit on a floppy: tables are made on the Amiga, not stored. The build stops above 880,000 bytes.
- The striped torus copies its pixels from a table (`shades()`), by their place in a stripe and by how fast the distance changes, which is the
  same for a whole triangle. Its slices are drawn from the far side to the near one, so it needs no depth map; only the outline is looked at again.
- An edge's rows in a band are one call (`am_edge`).
- Of a poster, the blocks of 8 pixels that nothing lets through are written black at once (`all_hidden` in `src/ammx.S`).
- The part of an edge left of the screen costs nothing a line: only its sum matters (`left_of()`).
- `src/copy.h`: blocks of 8 pixels in one colour that the screen shows already
  are not written to the card again.
- Without AMMX the loops in C add up only the channels that the mode, or the shape's colour, uses, and work out a colour only where
  the sum changes.
- `src/ammx.S` has the same loops as the C code, bit for bit. `tools/bench` checks that (below).

## The music (`music/mkmod.py`, `src/player.c`)

170 beats a minute, 16 rows a bar, 38 positions of 4 bars. The soundtrack repeats exactly enough that its layers can be cut out where they
stand alone: a kick, a snare, a bass line of eight bars, four hat loops of two bars. The pads and melodies are what is left of the recording
after the drums' usual spectrum is taken away.

| Channel | |
|---|---|
| 1 and 2 (left, right) | the same: kick, snare, and between them the bass, picked up at the row with 9xx |
| 3 (right) | pads and melodies, in phrases of four to eight bars |
| 4 (left) | hats |

`python3 tools/cmpaudio.py` compares the module with the recording: the levels by octave and section, and the rhythm. `tools/cmpplayer.py`
compares the player with libopenmpt.

## The speed

`STATS` tells it on the machine. `tools/bench/bench.sh` runs single pictures on the AP68080 core's RTL:

    tools/bench/bench.sh SIMULATOR 13,60            # clocks for the pictures at 13 and 60 seconds
    tools/bench/bench.sh SIMULATOR 13 -DHIRES=1     # at 1280x720
    tools/bench/bench.sh SIMULATOR 13,44 -DCHECK    # the AMMX loops against those in C: c0000000 = no difference
    tools/bench/bench.sh SIMULATOR -1,-2            # the start card, the end card
    PROFILE=1 tools/bench/bench.sh SIMULATOR 13     # where the clocks go
    IRQ=1 SEED=2 tools/bench/bench.sh SIMULATOR 13 -DCHECK    # with interrupts at random; OFF=8 moves the code by 8 bytes

The head of `bench.sh` tells how to build the simulator.

`make build/Steps` makes a program for the Amiga that runs each AMMX instruction and loop by itself, tells its name before it starts (in the
shell and on the serial port) and compares the result with the simulated core's (`tools/bench/steps_expected.h`). `Steps 12` starts at step 12.
