# Enclosure

A 3D-printable picture-frame enclosure for the clock: a slim front frame for
the 5" screen, a back cover with a pod for the Lichee Pi Nano, and a desk
cradle. Everything is in one parametric OpenSCAD file,
[`frame.scad`](frame.scad); the `.stl` files are exports of its defaults.

| Part | Size | Print |
|---|---|---|
| `frame.stl` | 141.5 x 100.6 x 10.5 mm | front face down |
| `back.stl` | 137.5 x 96.6 mm, pod 6.5 mm deep | inside face down (the pod's roof bridges ~28 mm) |
| `cradle.stl` | 84 x 62 x 43 mm | base down |

There is also a [7" version](#7-version-adafruit-2354).

No supports needed. PLA, 0.2 mm layers, 3+ walls (so the screws bite), ~20%
infill.

## Assembly

* The screen drops into the frame from the back, against the front lip; its
  bottom edge rests on two shelves either side of a gap for the ribbon cable.
* Stick ~2.5 mm foam on the inside of the back cover (keeping it off the strip
  the ribbon runs up) so it gently presses the screen forward.
* The back cover sits flush in a recess and is held by 4 countersunk
  **M3 x 6 mm self-tapping** screws. Unscrew them to reach the board's SD card.
* The board sits in the pod, held by its ribbon cable (a dab of foam on the
  pod's roof stops it rattling). The USB power cable plugs in through the
  pod's top opening - a right-angle micro-USB plug keeps it flat against the
  back.
* The frame stands in the cradle, tilted back 15 degrees; nothing attaches,
  so it lifts straight out.

## Before printing

The screen dimensions come from the F50GLQ24E22 panel's listing (120.7 x 75.8
mm outline, 108 x 64.8 mm visible area) and the ribbon/board positions from
measurements of this build. Check them against your parts and adjust the
values at the top of `frame.scad`:

* `panel_w`, `panel_h`, `panel_t` - screen outline and thickness (with touch layer)
* `active_dx`, `active_dy` - if the visible area isn't centred on the glass
* `ribbon_left`, `ribbon_wide`, `tail_w`, `tail_left` - where the ribbon leaves
  the bottom edge (measured from the left edge as seen from the **back**)
* `ribbon_free` - ribbon length from the panel edge to the copper contacts,
  which sets where the board ends up behind the screen
* `foam_gap` - room behind the screen for the parts on the folded ribbon

Printing the frame alone first and test-fitting the screen is the cheapest
check.

If the clock will run upside down (Settings > Rotate), the pod ends up near
the bottom edge and the cradle's support arms need moving clear of it.

## Exporting

```sh
openscad -D 'part="frame"'  -o frame.stl  frame.scad
openscad -D 'part="back"'   -o back.stl   frame.scad
openscad -D 'part="cradle"' -o cradle.stl frame.scad
```

`part="assembly"` shows everything in place, for checking.

## 7" version (Adafruit 2354)

[`frame-7in.scad`](frame-7in.scad) includes `frame.scad` and overrides it for
Adafruit's [7" 800x480 TFT with resistive touch](https://www.adafruit.com/product/2354).
Same parts and assembly, except the back cover takes **6** screws.

| Part | Size | Print |
|---|---|---|
| `frame-7in.stl` | 188.7 x 125.8 x 11 mm | front face down |
| `back-7in.stl` | 184.7 x 121.8 mm, pod 6.1 mm deep | inside face down |
| `cradle-7in.stl` | 110 x 75 x 54 mm | base down |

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
openscad -D 'part="cradle"' -o cradle-7in.stl frame-7in.scad
```
