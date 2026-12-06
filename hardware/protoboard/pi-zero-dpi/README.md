# Pi Zero W DPI carrier (rev A)

A 120 x 52 mm board that mounts behind Adafruit's 7" 800x480 40-pin panel (product 2354, ChengHao
CH700WV03A-T: 164.9 x 100 mm). The Raspberry Pi Zero W plugs into its 2x20 female socket, and the panel's
FFC folds behind the LCD into the 40-pin connector at the bottom edge. Like Adafruit's DPI kit, plus the
protoboard's touch controller, backlight boost and speaker amplifier. Open `PiZeroDPI.kicad_pro` in KiCad 10.

## Placement behind the panel

The board is centred left-to-right on the panel (silkscreen "PANEL CENTRE" at the middle of the bottom
edge). The panel's FFC tail is off-centre: in the datasheet's front view its 20.5 mm-wide end is 34.08 mm
from the panel's left edge (pin 1 at that outer end). Folded behind the panel and seen from the back, which
is this board's top side, its centre is 38.12 mm right of the panel centre. J1 sits there, at
x = 60 + 38.12 mm. Before ordering, check against the real panel: from the back, FFC at the bottom,
the tail should be on the right half.

Vertically, the 65 mm tail decides where the board sits: after the fold (~8 mm round the 4.9 mm-thick
panel) and the rise to the board's top surface, its end is about 50-55 mm up the back of the panel. J1 is
at the board's bottom edge, so the board covers roughly the upper half of the panel, with its top edge near
the panel's top edge. To sit it lower, the ribbon needs slack or an FFC extension.

## What's on it

| Block | Parts | Notes |
|---|---|---|
| Panel | J1 AFC07-S40ECA-00 (0.5 mm, 40P, **upper contact**) | FFC goes in **contacts facing up**. Pinout identical to the protoboard's J1. R0-1/G0-1/B0-1 grounded |
| Pi | J2 2x20 female socket | **Pi component side up** (its header soldered on its underside). The footprint is a mirrored copy of KiCad's socket (`PinSocket_2x20_P2.54mm_Vertical_PiFaceUp`). A Pi plugged in face-down would get every pin swapped |
| Display | DPI RGB666 "padhi" | The GPIO map is `docs/pi-zero-w.md`'s (`board/pi0w/display-lcd.txt`); R1 (33 Ω) in series with PCLK |
| Backlight | U2 TPS61169, L1 4.7 µH, D1 SS14, R2 1.47 Ω 1%, C4 2.2 µF/50 V | 140 mA (0.204 V / R2), the panel's rating (7 strings of 3 LEDs, ~9.9 V). CTRL pulled up (R4), so it is on unless a GPIO drives it low |
| Touch | U3 NS2009 (I2C 0x48) | SDA GPIO26, SCL GPIO27, 4.7k pull-ups on board (i2c-gpio, `config.txt`) |
| Audio | U4 PAM8403, 2x JST-PH speaker connectors | Pi PWM audio on GPIO18/19 → 270/150 Ω divider + 33 nF low-pass → 470 nF / 47k → PAM8403 |
| Mounting | 4x M3 (board corners), 4x M2.5 (Pi Zero standoff pattern) | |
| Power in | J5, 1x2 0.1" header (pin 1 +5V, pin 2 GND), right edge, marked "5V IN" | optional, see below |

**Why not the protoboard's PT4103:** its switch limit is 400 mA and it is specified for 5-20 mA LED
strings, so it can't drive this panel's 140 mA. The TPS61169 has a 1.2 A minimum switch limit and
overvoltage protection on SW at 37.5 V typical. At worst case (4.75 V in, 10.7 V out, 85% efficient) the
inductor peaks at about 0.6 A, so L1 needs Isat ≥ 1 A. The footprint is the 4 x 4 mm MPN4020; the
datasheet recommends 4.7-10 µH, e.g. Coilcraft LPS4018-472ML (1.9 A). CTRL turns PWM at 5-100 kHz into
an analogue LED current. The overlay's backlight PWM is 5 kHz (period 200000 ns in vc4-kms-dpi-generic),
so brightness works as it does today. With JP2 (GPIO10, on/off) it is full on or off. The backlight
draws about 0.37 A from 5 V.

Passives are 0805, as on the protoboard (the bulk capacitors are 1206/1210).

**Power:** 5 V 2.5 A, either into the Pi's PWR micro-USB or into J5, **never both at once**. J5 is the
same 5 V rail as header pins 2/4, so it powers the Pi through its GPIO header and skips the Pi's input
protection. There is no reverse-polarity protection, so check the polarity before connecting. The 3.3 V
rail always comes from the Pi's regulator.

## Audio and the backlight share GPIO18

There is no room for an I2S DAC: the Pi's I2S pins (GPIO18-21) clash with the 18-bit display (GPIO20/21
are R2/R3). PWM audio works, but the firmware's audio then owns both PWM pins, GPIO18 and GPIO19, and
GPIO18 is the backlight's PWM today. The jumpers choose:

| | JP1 (GPIO18) | JP2 | Software |
|---|---|---|---|
| **As shipped** (no sound) | 1-2 bridged: backlight PWM | open | today's `display-lcd.txt`, unchanged |
| **With sound** | cut 1-2, bridge 2-3: left audio | bridge: backlight EN from GPIO10 | below |

With sound, the right channel (GPIO19) is always wired. The backlight on GPIO10 is on/off only: no
brightness setting or night dimming. The software for the "with sound" setting isn't done yet. Both
overlays are in the Pi firmware the build ships:

```
dtparam=audio=on
dtoverlay=audremap,pins_18_19
# in display-lcd.txt, instead of the backlight-pwm,... line (vc4-kms-dpi-generic's gpio-backlight):
dtparam=backlight-gpio=10
```

## Checks

ERC: 0 errors and 0 warnings. DRC: 0 violations, 0 unconnected, schematic parity OK. Routed with
Freerouting: 2 layers, GND pours on both sides with stitching vias, 0.15 mm track and clearance (signals),
0.5 mm (power and speakers).
Not yet built or tried on hardware.
