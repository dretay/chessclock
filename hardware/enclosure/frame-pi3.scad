// The 5" enclosure with a Raspberry Pi 3 B and an Adafruit DPI Kippah
// (product 2453) on the back instead of the protoboard. Same frame as
// frame.scad, and its cradle fits too (print frame.stl and cradle.stl); this
// file gives the back plate and the carrier.
//
//   openscad -D 'part="back"'    -o back-pi3.stl    frame-pi3.scad
//   openscad -D 'part="carrier"' -o carrier-pi3.stl frame-pi3.scad
//
// The Pi hangs upside down from the carrier's roof, Kippah towards the panel,
// HDMI edge down, so the panel's ribbon goes straight up into the Kippah's
// connector; the USB/Ethernet end faces the middle of the panel. Check
// kippah_fpc_u (where the connector sits on your Kippah) and the ribbon slack
// the console prints before printing.

include <frame.scad>

back_style = "pi";
