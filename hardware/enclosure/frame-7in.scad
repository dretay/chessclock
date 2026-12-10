// Enclosure for Adafruit 2354: 7" 800x480 TFT with resistive touch (panel
// CH700WV03A-T). Same three parts as frame.scad, which this file includes; the
// values below override its 5" defaults.
//
//   openscad -D 'part="frame"'  -o frame-7in.stl  frame-7in.scad
//   openscad -D 'part="back"'   -o back-7in.stl   frame-7in.scad
//   openscad -D 'part="carrier"' -o carrier-7in.stl frame-7in.scad
//   openscad -D 'part="cradle"' -o cradle-7in.stl frame-7in.scad
//
// Dimensions are from the drawing on page 5 of the datasheet Adafruit links:
// https://cdn-shop.adafruit.com/product-files/2354/Datasheet+.pdf
// "scaled" values aren't given there and were measured off the drawing.
// Adafruit changed supplier in January 2023, so check them on the real panel.

include <frame.scad>

/* [Screen] */
panel_w = 164.9;
panel_h = 100.0;
panel_t = 4.9;       // 3.5 without the touch layer
active_w = 154.08;
active_h = 85.92;
// frame.scad's x runs the other way from its comments: with z going from the
// front face towards the back, +x is on your LEFT when you look at the front.
// So the values below are mirrored relative to what frame.scad describes; the
// 5" defaults there are left as they are.
//
// Drawing (front view): the visible area is 3.92 from the left edge and 6.9
// from the right, so its centre is 80.96 from the left, 1.49 left of the
// outline's centre. That is +x here.
active_dx = 1.49;
active_dy = 2.26;    // 47.74 from the top (seen from the front)
ribbon_room = 5;     // the touch film's tail folds round outside the ribbon here
// frame.scad measures these from the +x edge, which is the LEFT edge seen from
// the front, as on the drawing: the tail and the wide section both start 34.08
// from it. The panel end of the ribbon is narrower (39, scaled) than the wide
// section and lies within it.
ribbon_wide = 66.4;  // scaled
ribbon_left = 34.08;
tail_w = 20.5;
tail_left = 34.08;

/* [Frame] */
back_t = 2.0;        // a bigger cover needs to be stiffer
mid_screws = true;

/* [Back cover] */
// Two pieces: a plate that screws into the frame, with pads that clamp the
// panel's rim, and a carrier for a 90 x 70 protoboard that screws onto it.
back_style = "carrier";
press_pads = true;
carrier_x = 6;       // keeps the ribbon's tail under the board

/* [Lichee Pi Nano pod] */
ribbon_free = 61.5;  // 65 long, the last 3.5 is contacts

/* [Desk cradle] */
cradle_w = 160;      // arms either side of the board carrier
cradle_depth = 58;
arm_h = 54;
arm_w = 16;
