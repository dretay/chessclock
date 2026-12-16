# Voxel Workshop

A hands-off 800×480 app with a 315-build rotation. The 15 handcrafted projects
are interleaved with 300 generated builds from ten designs. Each generated
design comes in 30 layouts with different widths, depths, and heights. Six
regional palettes provide different materials and terrain.

The workshop previews a finished model beside its recipes on a 3×3 grid.
It then assembles the model one block at a time. The 16 recipes show the output per batch and
ingredient totals for the project. Each finished project stays on screen for
ten seconds.

Hold the screen for two seconds to open Settings. You can skip to the next
project or use the usual device settings and app picker.

The recipe data follows the Minecraft Wiki's [crafting guide] and material pages,
including [planks], [stone bricks], [blocks of copper], and [sea lanterns]. The app works offline.

The native app and Python preview share `fx/voxelfx.c`. It fits the camera to
the plan, generates material textures, traces shadows against the placed blocks
and animates each new block separately. The miniature sits on a generated
workbench background. Run `python3 apps/voxel/tools/pack.py` with Pillow to
rebuild `fx/bench.bin` from `tools/bench.png`.

The app on the frame is C: `c/voxel.c`, on the kit (`kit/`), one program, which `install.sh` builds; `voxel.py` is the
reference it was ported from. `c/make_projects.py` makes `c/projects_gen.h` (the build plans) from `projects.py`.

Run the desktop preview with `tools/preview/preview.py voxel --native` (the C app; without `--native`, voxel.py). The app ID on
the board is `voxel`.

[planks]: https://minecraft.wiki/w/Planks#Crafting
[stone bricks]: https://minecraft.wiki/w/Stone_Bricks#Crafting
[blocks of copper]: https://minecraft.wiki/w/Block_of_Copper#Crafting
[crafting guide]: https://minecraft.wiki/w/Crafting
[sea lanterns]: https://minecraft.wiki/w/Sea_Lantern#Crafting
