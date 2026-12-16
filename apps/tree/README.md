# Seed to tree

One of the [apps](../../docs/apps.md), for children: one tree growing from a seed, in real time, over two
weeks (or one, or a month). The screen is half sky, half soil: the seed swells and puts down a root, a
shoot breaks through, seed leaves open, then a seedling, a sapling, a tree with branches (the roots
spreading below as far), blossom with bees, fruit that ripens and falls; then a seed from it starts the
next tree (an apple tree, then a cherry, then an oak). The sun and moon cross the sky with the time of
day, clouds drift, it rains now and then, a worm wanders in the soil. The clock and card show the day and what's happening now. The strip below the roots marks the current growth stage.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how long a tree takes, facts,
plant a new seed; Device settings, Apps). Settings are in `APP_DATA/tree.conf` (`DAYS=week|fortnight|month`,
`FACTS=1|0`); the tree (its kind, when it was planted) in `APP_DATA/tree.json`.

| File | |
|---|---|
| `c/tree.c` | **the app on the frame** (and the STM32): `tree.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. It keeps the tree in `tree.json`, as tree.py does |
| `tree.py` | Python preview with the same saved state and garden renderer |
| `fx/treefx.c` | Builds tapered limbs and root hairs from the saved seed, shades leaves and fruit, and animates wildlife and wind. The light follows local time. |
| `tools/pack.py` | Packs the generated `tools/meadow.png` background into `fx/meadow.bin`. Run with Python, Pillow and NumPy to rebuild the texture. |
| `appkit.py`, `fx/kidfx.c` | what the kids' apps share (the same files in each) |
| `tools/snap.py` | pictures of it on a desktop (`TREE_AGE=0.7`: that far through its life) |
