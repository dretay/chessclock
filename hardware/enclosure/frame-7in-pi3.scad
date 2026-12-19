// The 7" enclosure (frame-7in.scad) with a Raspberry Pi 3 B and an Adafruit
// DPI Kippah (product 2453) on the back instead of the protoboard, as
// frame-pi3.scad does for the 5" one. Same frame as frame-7in.scad (print
// frame-7in.stl); this file gives the back plate, the carrier and a wider
// cradle.
//
//   openscad -D 'part="back"'    -o back-7in-pi3.stl    frame-7in-pi3.scad
//   openscad -D 'part="carrier"' -o carrier-7in-pi3.stl frame-7in-pi3.scad
//   openscad -D 'part="cradle"'  -o cradle-7in-pi3.stl  frame-7in-pi3.scad
//
// The Pi hangs upside down from the carrier's roof as in frame-pi3.scad, lined
// up under the 7" panel's ribbon tail. Check kippah_fpc_u and the ribbon slack
// the console prints before printing.

include <frame-7in.scad>

back_style = "pi";
// The Pi carrier reaches about 70 mm from the centre on one side, past where
// frame-7in.scad's cradle arms start (64), so the arms move out to 73.
cradle_w = 178;
