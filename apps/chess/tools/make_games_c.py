#!/usr/bin/env python3
"""The games the chess clock replays (games.pgn), as a C string (c/games.c): built into the program, for a board
without files (a microcontroller). On the frame the program reads games.pgn itself, when it's there.

    apps/chess/tools/make_games_c.py      (after changing games.pgn)
"""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
text = open(os.path.join(APP, "games.pgn"), encoding="utf-8").read()
with open(os.path.join(APP, "c", "games.c"), "w") as f:
    f.write("/* games.pgn, built in. Made by apps/chess/tools/make_games_c.py: don't edit. */\n")
    f.write("const char CHESS_GAMES[] =\n")
    for line in text.splitlines():
        f.write('    "%s\\n"\n' % "".join(c if c.isascii() and c not in '"\\' and c.isprintable() else "\\%03o" % b
                                         for c in line for b in c.encode()))
    f.write(";\n")
print("apps/chess/c/games.c")
