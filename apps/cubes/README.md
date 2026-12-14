# Cube school

One of the [apps](../../docs/apps.md): twisty puzzles solved step by step on the screen, with the
method explained as it goes. It plays by itself (scramble, solve, celebrate, the next one); a tap
pauses it and shows prev / play / next, which step back or on a part at a time (the turns run
backwards or forwards). Press and hold two seconds for Settings (speed; Device settings, Apps).

So far: the 3x3 and the 2x2, beginner (layer-by-layer) methods, a fresh random scramble each time, in
turn (Settings > Puzzles: all, or one). The 2x2's method is the 3x3's corner steps (it's a 3x3 with only
corners); with no centres, the first white corner placed is the reference the rest match. The 4x4 is
reduced: centres, then edges paired (3-cycles from tables4.py), then the 3x3's steps, with its two parity
algorithms when needed. The 5x5 likewise: centres (two sets: x and +) round its fixed middles, each
wing paired to its edge's middle piece, the parity fix when two wings are swapped, then the 3x3's steps.
The Pyraminx:
tips, centres, the green face's edges (tablesp.py), then the last three edges, one algorithm per case.
The Skewb:
white on top, the white layer a corner at a time, then over, the yellow corners and the last centres, one
algorithm each (tabless.py). Its turns are named by corner (UFR, DBL'...). The Megaminx: white star and
corners, over, the side layers a piece at a time, then the last face in four algorithm steps; its corners
aren't on a grid, so its turns, pieces and every step's table are worked out on the Mac (megaminx_data.py).
The Face Turning Octahedron (drawn corner up): white's corners, edges, triangles and the top layer, over,
the middle, the last layer, a piece at a time with commutators (fto_data.py, the same way). Its model
tracks which sticker is where, since its triangles of a colour look alike. The Square-1: cube shape (a table
of all 170 shapes), corners apart, edges apart, corners, edges with the middle, one algorithm each
(square1_tables.py, from slash sequences joined meet-in-the-middle, plus the published parity fix). Its
slots follow the standard notation, so published algorithms work; (a,b) is shown as the top's turn then
the bottom's. The time is top left, as a speedcube timer's display (Settings: 12- or 24-hour).

It is one C program (`c/cubes.c`, on the kit: `kit/`) drawing straight to the Linux framebuffer, the
puzzle with `fx/cubefx.c`. The Python beside it (`cubes.py`, the solvers) is what it was ported from, and
still the reference: every solver in `c/` gives the Python's lessons turn for turn (`tools/check_solve.c`
against `tools/check_solve.py`, on any number of scrambles). The tables the Python solvers load are made
into C by `tools/make_cubes_c.py`. The distance tables (`cfop_cross.bin`, `yau_cross.bin`, `roux.bin`) are
not embedded: the C builds them the first time it needs them, in well under a second. The next lesson is
worked out while this one plays, on a thread.

The STM32 board (`stm32/`, `APP=cubes`) runs the 3x3 beginner method only: built with `CUBES_ONLY3`, which
leaves out the other puzzles' code and tables (they don't fit its flash: it's there to check the port runs on
a microcontroller). 179 KB of flash, about 5 MB of its SDRAM; 20-30 frames a second.

| File | |
|---|---|
| `c/cubes.c` | **the app**: the lesson's timeline, the panel, the clock, touch, Settings, the wizard. `c/build.sh` builds it for this machine (`build/native/cubes`) |
| `c/puz.c` | the puzzles as the app sees them: turns for the drawing, in words, the way home, pieces for drawing, scrambles, lessons |
| `c/cube.c`, `c/solve3.c`, `c/big.c`, `c/small.c`, `c/more.c`, `c/methods.c` | the solvers, ported: the n-cube and the 3x3/2x2 beginner methods; the 4x4, 5x5 and Yau; the Pyraminx and Skewb; the Megaminx, FTO and Square-1; CFOP, Roux and Ortega |
| `c/tables*.c` | their tables, and the Megaminx's and FTO's pieces (generated from the Python's: `tools/make_cubes_c.py`) |
| `tools/check_solve.py`, `tools/check_solve.c` | the same scrambles solved by both: their output must be the same |
| `cubes.py` | the Python app it was ported from: the reference |
| `puzzle.py` | puzzles as geometry: stickers, moves in standard notation, the pieces for drawing |
| `solve3.py` | the 3x3's beginner method, solved the way a learner does it (`python3 solve3.py 500` tries 500 scrambles) |
| `solve2.py` | the 2x2's: solve3's corner steps, around a reference corner (`python3 solve2.py 500`) |
| `solve4.py` | the 4x4's: centres, edge pairing, then solve3 on the 3x3 it has become, plus parity (`python3 solve4.py 300`) |
| `tables4.py` | the 4x4's 3-cycles (generated: `tools/make_tables4.py`) |
| `pyraminx.py` | the Pyraminx: model (corners at (+-1, +-1, +-1): turns are exact), pieces for drawing, its method (`python3 pyraminx.py 3000`) |
| `tablesp.py` | its edge steps (generated: `tools/make_tablesp.py`) |
| `skewb.py` | the Skewb: model, pieces, method (`python3 skewb.py 3000`) |
| `tabless.py` | its steps (generated: `tools/make_tabless.py`, a few minutes) |
| `megaminx.py` | the Megaminx: stickers as a list, turns as lookups, its method (`python3 megaminx.py 500`) |
| `megaminx_data.py` | its turns, pieces and steps (generated: `tools/make_megaminx.py`, with `tools/poly.py`) |
| `fto.py` | the Face Turning Octahedron: stickers by identity, turns as lookups, its method (`python3 fto.py 3000`) |
| `fto_data.py` | its turns, pieces and steps (generated: `tools/make_fto.py`) |
| `square1.py` | the Square-1: slots of 30 degrees, its method (`python3 square1.py 3000`) |
| `square1_tables.py` | its shape table and step algorithms (generated: `tools/make_square1.py`, ~30 s) |
| `cfop.py` | the 3x3 by CFOP, as speedcubers do it: cross (fewest turns, from `cfop_cross.bin`), F2L pairs (searched on the board), OLL and PLL (one algorithm each, from `cfop_tables.py`) (`python3 cfop.py 1000`) |
| `roux.py` | the 3x3 by Roux: blocks (distance tables), CMLL, the last six edges with M and U (`python3 roux.py 1000`) |
| `roux_tables.py`, `roux.bin` | Roux's tables (generated: `tools/make_roux.py`, ~10 s; roux.bin is zlib-packed, 4 MB unpacked) |
| `ortega.py`, `ortega_tables.py` | the 2x2 by Ortega: a face, OLL, PBL (tables generated: `tools/make_ortega.py`, <1 s) |
| `yau.py`, `yau_cross.bin` | the 4x4 by Yau: two centres, three cross edges, four centres, the last cross edge, the other edges, then CFOP from F2L with the parities (`yau_cross.bin`: `tools/make_yau.py`) |
| `cfop_tables.py`, `cfop_cross.bin` | CFOP's OLL/PLL cases and cross distances (generated: `tools/make_cfop.py`, ~1 s) |
| `solve5.py` | the 5x5's: centres round the fixed middles, wings paired to their middle edge piece, the parity fix, then solve3 (`python3 solve5.py 300`) |
| `tables5.py` | the 5x5's 3-cycles (generated: `tools/make_tables5.py`, ~20 s) |
| `fx/cubefx.c` | the per-frame drawing: pieces as convex solids, a turn about any axis, antialiased fill (the C app's; cubes.py loads it with ctypes) |
| `tools/make_cross_table.py` | makes solve3.py's white-cross table (a search too slow for the board) |
| `tools/snap.py` | pictures of it on a desktop, on simulated time |

On a Mac: `sh apps/cubes/c/build.sh`, then `CUBES_FB=fb.raw APP_SIM=60 build/native/cubes` runs a minute of it on
simulated time (the screen in fb.raw: 800x480 XRGB). The Python: `tools/preview/preview.py cubes`, or
`python3 apps/cubes/tools/snap.py OUT 10 60` for PNGs.
Settings > Wizard: pick one puzzle (and, for the 2x2, 3x3 and 4x4, a method), then a speed (for this solve only), watch it solved, then Again
or Done (a minute; nothing picked on a wizard page for 30 s: back to the usual loop).

Settings are in `APP_DATA/cubes.conf` (`PUZZLES=all|3|2|4|5|P|S|M|O|Q`, `METHODS=beginner|advanced|both`: the beginner methods or the speedcubers' (Ortega, CFOP and Roux in turn, Yau), or both in turn, `SPEED=slow|normal|fast|veryfast`, `CLOCK_24H=0|1`).

Speed (Pi Zero W, 5 Dec 2026): a frame with a layer turning takes 23 ms (it runs at 25 fps); a
3x3 solve is made in about 0.6 s.
