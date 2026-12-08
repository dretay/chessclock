# Pi Zero W DPI HAT (rev B)

A 65 x 30 mm board in the Raspberry Pi Zero's own outline (pHAT size, the Pi's four M2.5 holes, its 2x20
header position), for Adafruit's 7" 800x480 40-pin panel (product 2354, ChengHao CH700WV03A-T). It carries
the panel's FFC connector, touch controller, backlight boost, speaker amplifier and an optional NeoPixel
output. Open `PiZeroDPI.kicad_pro` in KiCad 10. Rev A (in git history) was a 120 x 52 mm carrier centred
behind the panel, with M3 corner holes.

## On top of the Pi or below it

The J2 pad pattern matches the Pi's header **seen from above** (pin 1 square, at the SD-card end, inner
row). By default the board sits **on top of** the Pi, like a HAT, with an SMT socket on its bottom: JLCPCB
fits it, and it is the only part on that side. A through-hole socket also fits the same pads, on either side:

| Stack | Socket on | Pi |
|---|---|---|
| **HAT on top** (default) | the HAT's **bottom**: the SMT socket JLCPCB fits, or a through-hole one | header pins pointing up, as a Pi Zero WH |
| **HAT below** | the HAT's **top**: through-hole only (leave J2 out of the JLCPCB order) | component side up, its header soldered on its underside (the rev A setup) |

Never plug a Pi in face-down: every pin would be swapped. With the HAT below, its parts face the Pi's
underside: about 11 mm clearance with a standard 8.5 mm socket, and the tallest part (the JST speaker
connectors) is 6 mm. Fit J5/J6 as right-angle pins or wires, or solder them from the bottom side.

The panel FFC goes into J1 at the bottom edge (the Pi's USB/HDMI edge), contacts facing **away from the
board**. Mount the stack so the panel's 65 mm tail reaches it (with slack or an FFC extension).

## What's on it

| Block | Parts | Notes |
|---|---|---|
| Panel | J1 AFC07-S40ECA-00 (0.5 mm, 40P, **upper contact**) | FFC goes in **contacts facing up**. Pinout identical to the protoboard's J1. R0-1/G0-1/B0-1 grounded |
| Pi | J2 2x20 female socket on the **bottom**, **SMT by default** (C5249780), through-hole also fits | HAT on top of a Pi with its header pins up. Hybrid footprint `PinSocket_2x20_P2.54mm_Vertical_THT_SMD_HATBottom`, see below. A Pi plugged in face-down would get every pin swapped |
| Display | DPI RGB666 "padhi" | The GPIO map is `docs/pi-zero-w.md`'s (`board/pi0w/display-lcd.txt`); R1 (33 Ω) in series with PCLK |
| Backlight | U2 TPS61169, L1 4.7 µH, D1 SS16, R2 1.5 Ω 1%, C4 2.2 µF/50 V | 136 mA (0.204 V / R2), just under the panel's 140 mA rating (7 strings of 3 LEDs, ~9.9 V). CTRL pulled up (R4), so it is on unless a GPIO drives it low |
| Touch | U3 NS2009 (I2C 0x48) | SDA GPIO26, SCL GPIO27, 4.7k pull-ups on board (i2c-gpio, `config.txt`) |
| Audio | U4 PAM8403, 2x JST-PH speaker connectors | Pi PWM audio on GPIO18/19 → 270/150 Ω divider + 33 nF low-pass → 470 nF / 47k → PAM8403 |
| NeoPixel | J6 1x3 0.1" (pin 1 +5V, 2 DIN, 3 GND), right edge; U5 74AHCT1G125, R14 330 Ω, C14 100 nF, C15 10 µF | optional, see below |
| Mounting | 4x M2.5, the Pi Zero's hole pattern | |
| Power in | J5, 1x2 0.1" header (pin 1 +5V, pin 2 GND), right edge, marked "5V IN" on the bottom | optional, see below |

**Why not the protoboard's PT4103:** its switch limit is 400 mA and it is specified for 5-20 mA LED
strings, so it can't drive this panel's 140 mA. The TPS61169 has a 1.2 A minimum switch limit and
overvoltage protection on SW at 37.5 V typical. At worst case (4.75 V in, 10.7 V out, 85% efficient) the
inductor peaks at about 0.6 A, so L1 needs Isat ≥ 1 A: it is a YJYCOIN YNR4012-4R7M (4 x 4 x 1.2 mm, 1.05 A, 125 mΩ) on the
4 x 4 mm MPN4020 footprint (the datasheet recommends 4.7-10 µH). D1 is a 60 V SS16: with the panel
unplugged SW climbs to the overvoltage limit (37.5 V typical), too close to a 40 V SS14's rating. CTRL turns PWM at 5-100 kHz into
an analogue LED current. The overlay's backlight PWM is 5 kHz (period 200000 ns in vc4-kms-dpi-generic),
so brightness works as it does today. With JP2 (GPIO10, on/off) it is full on or off. The backlight
draws about 0.37 A from 5 V.

Passives are 0805, as on the protoboard (the bulk capacitors are 1206/1210).

**Power:** 5 V 2.5 A, either into the Pi's PWR micro-USB or into J5, **never both at once**. J5 is the
same 5 V rail as header pins 2/4, so it powers the Pi through its GPIO header and skips the Pi's input
protection. There is no reverse-polarity protection, so check the polarity before connecting. The 3.3 V
rail always comes from the Pi's regulator.

## J2: SMT socket on the bottom by default, through-hole also fits

J2 is by default a surface-mount 2x20 female socket on the board's bottom, like the Adafruit DPI
Kippah's (8.5 mm, LCSC C5249780, PM254VS-12-40-H85: 7.2 mm across the feet, no locating pegs). Each pad is the
through-hole pad stretched outward along the SMT foot. The plated hole sits 1.27 mm from the row centreline as
usual and the copper runs from 0.42 to 3.0 mm out. Solder paste is only on the outer 2.0-3.0 mm, clear of the
hole, so reflow doesn't wick into it. The pin pattern is the same as before (the Pi seen from above). The
footprint is drawn mirrored and flipped onto B.Cu, so its pads are exactly where the top-side version's were; the
copper is on both layers either way.

- **SMT socket: bottom side**, which means the HAT goes on top of a Pi with its pins up. Its paste is on B.Paste.
- **Through-hole socket:** either side, as before. For the HAT-below stack, solder one on the top side.
- A top-side SMT version of the footprint stays in the library (`PinSocket_2x20_P2.54mm_Vertical_PiFaceUp_THT_SMD`)
  if you ever want the HAT below the Pi with an SMT socket: swap it in, the pads line up.
- **Outer-row pads stop 0.6 mm short of the foot tips.** J2's centreline is 3.5 mm from the board edge (the Pi
  Zero's geometry) and copper stays 0.5 mm off the edge. The Kippah's centreline is 4 mm in, so its pads cover the
  whole foot. Here about 1.5 mm of each outer foot sits on copper, enough for a good joint (the paste covers the outer 1 mm).

JLCPCB places J2 on the bottom (it is in the BOM, and in the CPL as `Bottom`), so the order needs **two-sided
assembly**, for this one part. The socket is symmetric end to end, so only a 90° error matters: in JLCPCB's
bottom-side placement preview the socket must run along the long edge, over the 40 pads. For a through-hole
socket instead, delete the J2 rows from both files, assemble one side only, and solder it yourself.

## Audio and the backlight share GPIO18

There is no room for an I2S DAC: the Pi's I2S pins (GPIO18-21) clash with the 18-bit display (GPIO20/21
are R2/R3). PWM audio works, but the firmware's audio then owns both PWM pins, GPIO18 and GPIO19, and
GPIO18 is the backlight's PWM today. The jumpers choose:

| | JP1 (GPIO18) | JP2 | Software |
|---|---|---|---|
| **As shipped** (no sound) | 1-2 bridged: backlight PWM | open | today's `display-lcd.txt`, unchanged |
| **With sound** | cut 1-2, bridge 2-3: left audio | bridge: backlight EN from GPIO10 (no NeoPixels then) | below |

With sound, the right channel (GPIO19) is always wired. The backlight on GPIO10 is on/off only: no
brightness setting or night dimming. The software for the "with sound" setting isn't done yet. Both
overlays are in the Pi firmware the build ships:

```
dtparam=audio=on
dtoverlay=audremap,pins_18_19
# in display-lcd.txt, instead of the backlight-pwm,... line (vc4-kms-dpi-generic's gpio-backlight):
dtparam=backlight-gpio=10
```

## NeoPixels (J6)

For a few WS2812/SK6812 LEDs. Data comes from **GPIO10**, the SPI0 MOSI pin. GPIO10 and GPIO11 are the
only free header pins that the display, touch, backlight and audio don't use, and SPI gives the
hardware-timed bit stream these LEDs need. U5 (74AHCT1G125, powered from 5 V, TTL-level input) shifts the
3.3 V signal to 5 V logic; R14 is the series resistor at the strip's input. U5, C14, C15, R14 and J6 are
optional: leave them off if you don't use it.

Software (not done yet): SPI without chip selects and without MISO, because GPIO 7, 8 and 9 are display lines:

```
dtoverlay=spi0-0cs,no_miso
core_freq=250    # SPI's clock comes from the core clock: keep it fixed so the LED timing holds
```

and a driver that encodes the LED data as SPI (for example rpi_ws281x in SPI mode, or the
neopixel_spi Python library on /dev/spidev0.0).

**GPIO10 is also JP2** (the backlight enable in the "with sound" setting). Use one or the other: with sound
and NeoPixels, leave JP2 open, and the backlight stays on at full brightness (CTRL is pulled up).

Every LED draws up to 60 mA at full white, from the same 5 V supply as the Pi and backlight. Keep it to a
few LEDs or limit the brightness in software, and size the supply for it.

## Checks

ERC: 0 errors and 0 warnings. DRC: 0 violations, 0 unconnected, schematic parity OK. Routed with
Freerouting: 2 layers, all parts on the top side except J2 (bottom), GND pours on both sides with stitching vias, 0.15 mm
track and clearance (signals), 0.5 mm (power and speakers), tracks kept 0.6 mm off the board edge.
Not yet built or tried on hardware.

## Ordering (JLCPCB)

JLCPCB assembles only what the panel needs: the panel connector, backlight boost and touch controller
and the Pi socket J2 on the bottom (17 parts, two-sided assembly). The audio parts (U4, R7-R9, R11-R13, C6-C13, J3, J4) and the NeoPixel parts (U5, R14, C14,
C15) are marked DNP (do not populate) in the schematic and board; source and solder them yourself if
you want them. Every part keeps its LCSC number in the `LCSC` field, so the list of what to buy is
`jlcpcb/hand-solder-parts.csv`. J5 and J6 have no LCSC number: always solder them yourself.

`jlcpcb/` holds what JLCPCB's order form takes, exported from this board: `PiZeroDPI-gerbers.zip`
(Gerbers and drill), `PiZeroDPI-BOM-JLCPCB.csv` and `PiZeroDPI-CPL-JLCPCB.csv` (top-side assembly, DNP
parts left out). Regenerate them after any change to the board.

Without the audio parts JP1 stays as shipped (1-2, backlight PWM): nothing changes in software.
