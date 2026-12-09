# Pinball Workshop

A pinball machine to watch. It builds a new table piece by piece, launches the ball, and works the
flippers. After three balls, it builds another table.

Each table combines a pair of raised rear ramps, midfield targets and inserts, and a lower bumper
bank. The generator varies each group's arrangement and position while leaving space for shots from
the flippers. The shooter lane and paired slingshots stay in place. Before building the table, the app simulates three launches per candidate and favors layouts where
all three balls drain, a ramp is reached, and a flipper makes a save. In play, the flippers aim for
the lit signature shot: Boardwalk’s ramp, Copperworks’ target bank, Meteor Field’s bumper cluster,
or Jade Arcade’s spinner. Bumper caps and slingshot rubbers move when they kick the ball.

The rear shots draw on [Godzilla’s upper playfield](https://www.kineticist.com/news/godzilla-pinball-tutorial).
The lower layout uses the paired slingshots and right shooter lane shown in the
[Jurassic Park Home Edition switch map](https://www.sternpinball.com/wp-content/uploads/2024/08/JP-Home-Manual-Rev-A.pdf#page=35).
After assembly, a short recorded shot replay shows the layout in motion before live play begins.
The cabinet keeps local time and shows the current goal.

* Boardwalk lights **PIER** to open the ramp lock. The gate parks a ball and the plunger serves
  a replacement. The next ramp ride releases the parked ball for two-ball multiball.
* Copperworks has a three-target drop bank. A hit lowers the target until the entire bank is down,
  then all three reset together.
* Meteor Field starts a meteor shower every five bumper hits.
* Jade Arcade lights **JADE** to qualify the spinner jackpot.

Hold the screen for two seconds to open Settings, with access to Device settings and Apps.

Preview with `tools/preview/preview.py pinball` or install with `tools/board/deploy.py pinball`.
Set `APP_SEED` when previewing to reproduce a sequence of tables. The package includes the marble
run's C collision solver and its own copy of `appkit.py`.
