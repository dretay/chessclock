# Enclosure

A 3D-printable picture-frame enclosure for the clock: a slim front frame for
the 5" screen, a back plate, a carrier box for the protoboard that screws onto
it, and a desk cradle. Everything is in one parametric OpenSCAD file,
[`frame.scad`](frame.scad); the `.stl` files are exports of its defaults.

| Part | Size | Print |
|---|---|---|
| `frame.stl` | 141.5 x 100.6 x 10.5 mm | front face down |
| `back.stl` | 137.5 x 96.6 x 4.5 mm (plate 1.6 mm + pads) | outside face down (pads up) |
| `carrier.stl` | 110 x 90 x 23.5 mm | roof down |
| `cradle.stl` | 140 x 62 x 43 mm | base down |

There is also a [7" version](#7-version-adafruit-2354) with the same parts.

No supports needed. PLA, 0.2 mm layers, 3+ walls (so the screws bite), ~20%
infill.

## Assembly

* The screen drops into the frame from the back, against the front lip; its
  bottom edge rests on two shelves either side of a gap for the ribbon cable.
* **Back plate** (`back`): sits flush in a recess in the frame's back and is
  held by 4 countersunk **M3 x 6 mm self-tapping** screws. Instead of foam,
  pads on its inner face (3 mm wide, just inside the panel's outline, clear of
  the ribbon) reach 0.4 mm past the panel's back face, so screwing it down
  clamps the panel's rim against the front lip. Change `pad_press` if it's too
  loose or too tight. It has an opening for the carrier, kept inside the pads.
* **Board carrier** (`carrier`): a box for a 90 x 70 mm protoboard with M3
  holes in its corners, up to 15 mm tall with parts on. The board screws to 5
  mm standoffs on the roof with 4 **M3 x 6** self-tapping screws, parts facing
  the panel; the ribbon comes up through the plate's opening to it. Its tail
  lands about 11-32 mm from the board's right edge (seen from the back), at
  the bottom. The carrier is held by 4 **M3 x 8** countersunk self-tapping
  screws put in from the panel side of the plate, so fit it before the plate
  goes in. There's a notch for the power cable at the top of the opening, and
  vent slots in the roof.
* The frame stands in the cradle, tilted back 15 degrees; nothing attaches,
  so it lifts straight out. The cradle's arms sit either side of the carrier,
  and its base has a shallow pocket under the carrier's lower edge.

`back_style = "pod"` (with `press_pads = false` and `cradle_w = 84`) gives the
older one-piece cover instead: a small pod for the Lichee Pi Nano itself,
foam behind the screen, and the USB cable through the pod's top opening.

## Before printing

The screen dimensions come from the F50GLQ24E22 panel's listing (120.7 x 75.8
mm outline, 108 x 64.8 mm visible area) and the ribbon/board positions from
measurements of this build. Check them against your parts and adjust the
values at the top of `frame.scad`:

* `panel_w`, `panel_h`, `panel_t` - screen outline and thickness (with touch layer)
* `active_dx`, `active_dy` - if the visible area isn't centred on the glass
* `ribbon_left`, `ribbon_wide`, `tail_w`, `tail_left` - where the ribbon leaves
  the bottom edge (measured from the left edge as seen from the **back**)
* `ribbon_free` - ribbon length from the panel edge to the copper contacts
* `foam_gap` - room behind the screen for the parts on the folded ribbon
* `pcb_hole_inset` - 2.5 mm from the protoboard's edges to its hole centres;
  `carrier_x`/`carrier_y` move the carrier, `cable_side` moves the cable notch

Printing the frame alone first and test-fitting the screen is the cheapest
check.

If the clock will run upside down (Settings > Rotate), the cable notch ends
up at the bottom; set `cable_side = "bottom"`.

## Exporting

```sh
openscad -D 'part="frame"'   -o frame.stl   frame.scad
openscad -D 'part="back"'    -o back.stl    frame.scad
openscad -D 'part="carrier"' -o carrier.stl frame.scad
openscad -D 'part="cradle"'  -o cradle.stl  frame.scad
```

`part="assembly"` shows everything in place, for checking.

## Raspberry Pi 3 version (5" screen)

[`frame-pi3.scad`](frame-pi3.scad) swaps the protoboard for a Raspberry Pi 3 B
with an [Adafruit DPI Kippah](https://www.adafruit.com/product/2453) on it.
Print `frame.stl` and `cradle.stl` as above, plus:

| Part | Size | Print |
|---|---|---|
| `back-pi3.stl` | 137.5 x 96.6 x 4.5 mm (plate 1.6 mm + pads) | outside face down (pads up) |
| `carrier-pi3.stl` | 93.5 x 83 x 23.9 mm (with lugs) | roof down |

* The Pi hangs upside down from the carrier's roof: Kippah, USB and Ethernet
  face the panel, the HDMI edge faces down and the USB/Ethernet end faces the
  middle. The panel's ribbon comes up through the plate straight into the
  Kippah's connector.
* Screw the Pi to the roof's standoffs with 4 **M2.5 x 6** self-tapping screws
  *before* putting the Kippah on (the Kippah covers the holes). Then fit the
  Kippah, screw the carrier to the plate (4 **M3 x 8** from the panel side, as
  for the protoboard carrier), plug the ribbon in through the plate's opening,
  and screw the plate into the frame.
* Openings: the whole USB/Ethernet end; two notches in the bottom wall for
  the power micro-USB and the Kippah's touch micro-USB (a short cable from
  there to one of the Pi's USB ports); a slot for the microSD card; vents in
  the roof.
* The plate's pads are notched around the carrier's screw heads.

Check before printing:

* `kippah_fpc_u` - the centre of the Kippah's 40-pin connector, 29 mm from the
  Pi's SD-card end (from Adafruit's board file and their photo). The carrier
  is placed so that it lines up with the panel's ribbon tail.
* The ribbon: by the estimates it needs about 25 of its 37 usable mm, so
  there's about 12 mm of slack to loop in the space below the Pi. If yours
  comes up short, raise the Pi with `pi_y` (it's at -21; up to about -19
  before the top screws run off the plate).
* `pi_tall` (16 mm, the USB stack) and `kippah_fpc_z` (13.6 mm, the
  connector's contacts above the Pi) set how deep the carrier is.

```sh
openscad -D 'part="back"'    -o back-pi3.stl    frame-pi3.scad
openscad -D 'part="carrier"' -o carrier-pi3.stl frame-pi3.scad
```

## 7" version (Adafruit 2354)

[`frame-7in.scad`](frame-7in.scad) includes `frame.scad` and overrides it for
Adafruit's [7" 800x480 TFT with resistive touch](https://www.adafruit.com/product/2354).
Same parts as the 5" one, bigger:

| Part | Size | Print |
|---|---|---|
| `frame-7in.stl` | 188.7 x 125.8 x 11 mm | front face down |
| `back-7in.stl` | 184.7 x 121.8 x 4.9 mm (plate 2 mm + pads) | outside face down (pads up) |
| `carrier-7in.stl` | 110 x 90 x 23.5 mm | roof down |
| `cradle-7in.stl` | 160 x 75 x 54 mm | base down |

* **Back plate** (`back-7in`): screws into the frame's recess with **6** M3 x 6
  mm countersunk self-tapping screws, like the 5" cover. Instead of foam, pads
  on its inner face (3 mm wide, just inside the panel's outline, clear of the
  ribbon) reach 0.4 mm past the panel's back face, so screwing it down clamps
  the panel's rim against the front lip. Change `pad_press` if it's too loose
  or too tight. It has an opening for the carrier.
* **Board carrier** (`carrier-7in`): a box for a 90 x 70 mm protoboard with M3
  holes in its corners, up to 15 mm tall with parts on. The board screws to 5
  mm standoffs on the roof with 4 **M3 x 6** self-tapping screws, parts facing
  the panel; the ribbon comes up through the plate's opening to it. Its tail
  lands about 3-23 mm from the board's right edge (seen from the back), at the
  bottom. The carrier is held by 4 **M3 x 8** countersunk self-tapping screws
  put in from the panel side of the plate, so fit it before the plate goes in.
  There's a notch for the power cable at the top of the opening, and vent
  slots in the roof.
* The cradle's arms sit either side of the carrier.

Check `pcb_hole_inset` (2.5 mm from the board's edges to the hole centres)
against your protoboard before printing the carrier; `carrier_x`/`carrier_y`
move it, `cable_side` moves the cable notch, and `pcb_w`/`pcb_h` swapped
stand it portrait (it then reaches the cradle's arms; move them with
`cradle_w`).

It needs a print bed bigger than 189 mm (it doesn't fit a 180 mm one). The
visible area is 1.5 mm off-centre on this panel, so the frame is wider on one
side of it to keep the left and right borders even.

The dimensions come from the [panel's datasheet](https://cdn-shop.adafruit.com/product-files/2354/Datasheet+.pdf)
(page 5), not from a panel in hand, and Adafruit changed supplier in January
2023. Before printing, measure the outline, where the ribbon's tail is (34.08
mm from the left edge, seen from the front) and its length (65 mm); then fold
the ribbon and plug the board in, to check the board ends up where the pod is
and that the contacts face the right way.

**Backlight:** this panel is rated for about 9.9 V at 140 mA, far more than a
5" panel. Expect it to be dim on a backlight driver set for around 20 mA, as
the protoboard's is (5.1 ohm sense resistor).

Export as above, with `-7in` on the file names:

```sh
openscad -D 'part="frame"'  -o frame-7in.stl  frame-7in.scad
openscad -D 'part="back"'   -o back-7in.stl   frame-7in.scad
openscad -D 'part="carrier"' -o carrier-7in.stl frame-7in.scad
openscad -D 'part="cradle"' -o cradle-7in.stl frame-7in.scad
```

### Raspberry Pi 3 version (7" screen)

[`frame-7in-pi3.scad`](frame-7in-pi3.scad) does for the 7" enclosure what
[`frame-pi3.scad`](frame-pi3.scad) does for the 5" one: a Raspberry Pi 3 B
with an Adafruit DPI Kippah instead of the protoboard. Print `frame-7in.stl`
as above, plus:

| Part | Size | Print |
|---|---|---|
| `back-7in-pi3.stl` | 184.7 x 121.8 x 4.9 mm (plate 2 mm + pads) | outside face down (pads up) |
| `carrier-7in-pi3.stl` | 93.5 x 83 x 23.9 mm (with lugs) | roof down |
| `cradle-7in-pi3.stl` | 178 x 75 x 54 mm | base down |

Assembly, openings and screws are the same as for the
[5" Pi version](#raspberry-pi-3-version-5-screen). Differences:

* The cradle is wider (`cradle_w = 178`): the Pi carrier, lined up under this
  panel's ribbon tail, reaches about 70 mm from the centre on one side, past
  where `cradle-7in.stl`'s arms start (64 mm). Its arms start at 73 mm.
* The ribbon is longer, so by the estimates it needs about 37 of its 54.5
  usable mm, leaving about 17 mm of slack (12 on the 5"). If that's too much
  to loop below the Pi, raise it with `pi_y` (at -21; about -16 matches the
  5"'s slack).
* As for the protoboard, check the backlight current: this panel wants about
  140 mA.

```sh
openscad -D 'part="back"'    -o back-7in-pi3.stl    frame-7in-pi3.scad
openscad -D 'part="carrier"' -o carrier-7in-pi3.stl frame-7in-pi3.scad
openscad -D 'part="cradle"'  -o cradle-7in-pi3.stl  frame-7in-pi3.scad
```

## 10.1" Guition JC8012P4A1 shelf stand

The ESP32-P4 board comes in its own housing, so it only needs a stand:
[`stand-10in.scad`](stand-10in.scad). The panel stands on its long edge in a
slot, tilted back 12 degrees, against two arms near its ends. Nothing
attaches, so it lifts straight out.

| Part | Size | Print |
|---|---|---|
| `stand-10in.stl` | 200 x 50.6 x 43.7 mm | flat side down, no supports |
| `stand-10in-gauge.stl` | 192 x 14 x 12 mm | test strip with 9-16 mm slots |

* The spec sheet doesn't give the housing's thickness. Print the gauge first,
  or measure the bottom edge outside the raised back box, then set `panel_t`
  (10 mm, measured; the slot is `panel_t + slot_play`).
* The arms sit outside the back box and below the USB-C ports on the side
  edge. The front lip covers 7 mm of the 11.7 mm bottom bezel.
* There are 10 mm recesses underneath for stick-on rubber feet (`foot_d = 0`
  turns them off). `tilt` changes the angle.

```sh
openscad -D 'part="stand"' -o stand-10in.stl       stand-10in.scad
openscad -D 'part="gauge"' -o stand-10in-gauge.stl stand-10in.scad
```
