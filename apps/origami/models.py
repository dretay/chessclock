"""The models: each a sheet of paper and its steps, with what to say at each.

Coordinates are on the table, in paper units (a square sheet is 2 across; turned to a diamond, its
corners are 1.414 from the middle); y is up. A fold is given by its line (two points) and a point on
the side that moves, or by "bring": the point that moves and where it goes. Mountain folds go behind.
"""
S2 = 1.41421356

SQUARE = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
A4 = [(-0.7, -1), (0.7, -1), (0.7, 1), (-0.7, 1)]

BLACK, PINK, WHITE = (24, 22, 26), (236, 120, 140), (250, 250, 250)


def fold(title, text, line=None, moves=None, bring=None, mode="valley", layers="all", unfold=False):
    s = {"kind": "fold", "title": title, "text": text, "mode": mode, "layers": layers, "unfold": unfold}
    if bring: s["bring"] = bring
    else: s["line"], s["moves"] = line, moves
    return s


def turn(text="Turn the paper over, left to right."):
    return {"kind": "turn", "title": "Turn it over", "text": text}


def rotate(angle, text):
    return {"kind": "rotate", "title": "Turn it round", "text": text, "angle": angle}


def face(title, text, marks):
    return {"kind": "face", "title": title, "text": text, "marks": marks}


MODELS = [
    {"id": "dog", "name": "Dog", "colour": (196, 132, 78), "back": (246, 240, 228), "sheet": SQUARE, "angle": 45, "front_up": False,
     "intro": "A puppy with floppy ears, in four folds. Start with a square, white side up, turned like a diamond.",
     "steps": [
         fold("Make a triangle", "Fold the top corner down to the bottom corner. Press the fold flat.",
              line=((-2, 0), (2, 0)), moves=(0, 1)),
         fold("The left ear", "Fold the left corner down, so it hangs over the edge like a floppy ear.",
              bring=((-S2, 0), (-0.85, -0.95))),
         fold("The right ear", "Now the right corner, the same way, to match.",
              bring=((S2, 0), (0.85, -0.95))),
         fold("The nose", "Fold the bottom point up a little, behind, to make the nose flat.",
              line=((-2, -1.02), (2, -1.02)), moves=(0, -1.3), mode="mountain"),
         face("Draw the face", "Draw two eyes and a nose. Woof!",
              [("dot", -0.27, -0.42, 0.095, BLACK), ("dot", 0.27, -0.42, 0.095, BLACK), ("dot", 0, -0.84, 0.13, BLACK),
               ("dot", -0.24, -0.39, 0.032, WHITE), ("dot", 0.30, -0.39, 0.032, WHITE), ("line", 0, -0.92, 0, -0.98, 0.025, BLACK)]),
     ]},
    {"id": "cat", "name": "Cat", "colour": (240, 150, 60), "back": (246, 240, 228), "sheet": SQUARE, "angle": 45, "front_up": False,
     "intro": "A cat's face with pointy ears. Start with a square, white side up, turned like a diamond.",
     "steps": [
         fold("Make a triangle", "Fold the bottom corner up to the top corner. Press the fold flat.",
              line=((-2, 0), (2, 0)), moves=(0, -1)),
         fold("The left ear", "Fold the left corner up, so its point sticks out above the side of the head.",
              bring=((-S2, 0), (-0.62, 1.05))),
         fold("The right ear", "Now the right corner, the same way.",
              bring=((S2, 0), (0.62, 1.05))),
         fold("The top of the head", "Fold the top point down behind, between the ears (not the ears).",
              line=((-2, 0.86), (2, 0.86)), moves=(0, 1.3), mode="mountain", layers="back_pair"),
         face("Draw the face", "Eyes, a nose and whiskers. Meow!",
              [("dot", -0.3, 0.38, 0.08, BLACK), ("dot", 0.3, 0.38, 0.08, BLACK), ("dot", -0.28, 0.40, 0.025, WHITE), ("dot", 0.32, 0.40, 0.025, WHITE),
               ("tri", 0, 0.16, 0.08, PINK),
               ("line", -0.12, 0.12, -0.55, 0.2, 0.018, BLACK), ("line", -0.12, 0.08, -0.55, 0.04, 0.018, BLACK),
               ("line", 0.12, 0.12, 0.55, 0.2, 0.018, BLACK), ("line", 0.12, 0.08, 0.55, 0.04, 0.018, BLACK)]),
     ]},
    {"id": "cup", "name": "Cup", "colour": (70, 150, 220), "back": (246, 240, 228), "sheet": SQUARE, "angle": 45, "front_up": False,
     "intro": "A cup you can really drink from (for a little while)! Start with a square, white side up, turned like a diamond.",
     "steps": [
         fold("Make a triangle", "Fold the bottom corner up to the top corner.",
              line=((-2, 0), (2, 0)), moves=(0, -1)),
         fold("Right corner across", "Fold the right corner over to touch the left edge. Its top edge should be level.",
              bring=((S2, 0), (S2 - 2.0, 0.8284271247))),
         fold("Left corner across", "Fold the left corner over to touch the right edge, on top.",
              bring=((-S2, 0), (2.0 - S2, 0.8284271247))),
         fold("Front flap down", "Fold the front flap of the top point down, into the pocket in front.",
              line=((-2, 0.8284271247), (2, 0.8284271247)), moves=(0, 1.2), layers="front"),
         turn(),
         fold("Back flap down", "Fold the other flap down the same way.",
              line=((-2, 0.8284271247), (2, 0.8284271247)), moves=(0, 1.2)),
         face("Open it up", "Squeeze the sides to open the top. It holds water!", []),
     ]},
    {"id": "plane", "name": "Paper plane", "colour": (120, 190, 110), "back": (246, 240, 228), "sheet": A4, "angle": 0, "front_up": True,
     "intro": "A dart that flies far. Start with a long sheet, coloured side up.",
     "steps": [
         fold("A crease down the middle", "Fold it in half, long ways, and open it again. The crease is your guide.",
              line=((0, -2), (0, 2)), moves=(0.5, 0), unfold=True),
         fold("Left corner in", "Fold the top left corner in, so its edge lies along the middle crease.",
              line=((0, 1), (-0.7, 0.3)), moves=(-0.69, 0.99)),
         fold("Right corner in", "Now the top right corner, the same way.",
              line=((0, 1), (0.7, 0.3)), moves=(0.69, 0.99)),
         fold("Left edge in", "Fold the new slanted edge on the left in to the middle again.",
              line=((0, 1), (-0.7, -0.689)), moves=(-0.65, 0.0)),
         fold("Right edge in", "And the right one, to match. It's a pointy nose now.",
              line=((0, 1), (0.7, -0.689)), moves=(0.65, 0.0)),
         fold("In half", "Fold it in half along the middle crease: the left half goes behind.",
              line=((0, -2), (0, 2)), moves=(-0.3, 0), mode="mountain"),
         rotate(90, "Turn it so the nose points to the left."),
         fold("The first wing", "Fold the front flap down from the nose to a point a little above the bottom edge of the tail.",
              line=((-1, 0), (1, 0.2)), moves=(0, 0.6), layers="front"),
         turn(),
         fold("The second wing", "Fold this flap down the same way, to make the other wing.",
              line=((-1, 0.2), (1, 0)), moves=(0, 0.6)),
         face("Ready to fly", "Open the wings out flat, hold it under the middle and throw it gently!", []),
     ]},
    {"id": "tulip", "name": "Tulip", "colour": (222, 84, 125), "back": (255, 197, 201), "sheet": SQUARE, "angle": 45, "front_up": False,
     "intro": "A tulip with three petals. Start with a square, pale side up, with a corner pointing down.",
     "steps": [
         fold("Make a triangle", "Bring the bottom corner up to the top. Keep the long edge at the bottom.",
              bring=((0, -S2), (0, S2))),
         fold("Left petal", "Swing the left corner up. Let its tip stick out above the left sloping edge.",
              bring=((-S2, 0), (-0.66, 1.25))),
         fold("Right petal", "Swing the right corner up to match. Leave the middle petal showing.",
              bring=((S2, 0), (0.66, 1.25))),
     ]},
    {"id": "envelope", "name": "Envelope", "colour": (104, 168, 201), "back": (242, 239, 221), "sheet": SQUARE, "angle": 45, "front_up": False,
     "intro": "Fold a little envelope for a note. Start with a square, pale side up, turned like a diamond.",
     "steps": [
         fold("Find the middle", "Touch the left corner to the right one. Pinch the fold and open it again.",
              bring=((-S2, 0), (S2, 0)), unfold=True),
         fold("Left side in", "Bring the left tip to the middle of the crease.",
              bring=((-S2, 0), (0, 0))),
         fold("Right side in", "Fold the right tip in until the two tips touch.",
              bring=((S2, 0), (0, 0))),
         fold("Bottom flap", "Bring the bottom point up just past the two tips.",
              bring=((0, -S2), (0, 0.16))),
         fold("Close the envelope", "Fold the top point down over the bottom flap. Lift it again to slip a note inside.",
              bring=((0, S2), (0, -0.16))),
     ]},
    {"id": "house", "name": "House", "colour": (239, 182, 103), "back": (248, 232, 201), "sheet": SQUARE, "angle": 0, "front_up": True,
     "intro": "Build a little house with a peaked roof. Start with a square, coloured side up and one edge at the top.",
     "steps": [
         fold("Mark the roof peak", "Fold the left edge to the right edge. Pinch the top of the fold and open the paper.",
              line=((0, -1), (0, 1)), moves=(-1, 0), unfold=True),
         fold("Left roof slope", "Fold the top left corner behind. Run the fold from the top middle to halfway down the left edge.",
              bring=((-1, 1), (0, 0)), mode="mountain"),
         fold("Right roof slope", "Fold the top right corner behind in the same way. The two slopes meet at the peak.",
              bring=((1, 1), (0, 0)), mode="mountain"),
         face("Add a front door", "Draw a tall door and give it a round handle.",
              [("line", -0.24, -0.98, -0.24, -0.33, 0.025, BLACK),
               ("line", -0.24, -0.33, 0.24, -0.33, 0.025, BLACK),
               ("line", 0.24, -0.33, 0.24, -0.98, 0.025, BLACK),
               ("dot", 0.14, -0.67, 0.036, BLACK)]),
     ]},
]

from catalog import extra_models

MODELS.extend(extra_models(SQUARE, fold, face, BLACK))


def diamond_model(key, name, group, colour, steps):
    return {"id": key, "name": name, "group": group, "colour": colour, "back": WHITE,
            "sheet": SQUARE, "angle": 45, "front_up": False,
            "intro": "Start with a square, white side up. Turn it so one corner points towards you.",
            "steps": steps}


def kite_base():
    return [
        fold("Mark the spine", "Fold left to right, press the crease and open the diamond again.",
             bring=((-S2, 0), (S2, 0)), unfold=True),
        fold("First long edge", "Bring the lower left edge onto the middle crease. Keep the bottom tip still.",
             line=((0, -S2), (-1, 1)), moves=(-S2, 0)),
        fold("Second long edge", "Bring the lower right edge onto the same crease. Flatten the two flaps.",
             line=((0, -S2), (1, 1)), moves=(S2, 0)),
    ]


MODELS.extend([
    diamond_model("kite", "Kite", "Playroom", (178, 135, 204), kite_base() + [
        fold("Fold the cap", "Bring the top corner down over the two flaps until it touches the middle.",
             bring=((0, S2), (0, 0))),
        face("Add the spars", "Draw the long spine and the short crossbar of the kite.",
             [("line", 0, -1.36, 0, 0.69, 0.026, BLACK), ("line", -0.66, 0.63, 0.66, 0.63, 0.026, BLACK)]),
    ]),
    diamond_model("blue-whale", "Blue whale", "Wildlife", (112, 166, 218), kite_base() + [
        fold("Round the head", "Bring the short top point down to the middle.", bring=((0, S2), (0, 0))),
        fold("Close the body", "Fold the left half behind the right half along the spine.",
             line=((0, -2), (0, 2)), moves=(-0.5, 0), mode="mountain"),
        rotate(90, "Turn the whale so its long tail points to the right."),
        fold("Lift the tail", "Fold the narrow tip up at a slant to make the tail.", bring=((S2, 0), (0.95, 0.57))),
        face("Give it an eye", "Draw an eye near the blunt end of the whale.", [("dot", -0.45, 0.26, 0.06, BLACK)]),
    ]),
    diamond_model("corner-bookmark", "Corner bookmark", "Paper desk", (223, 140, 169), [
        fold("Make a triangle", "Bring the bottom point up to the top.", bring=((0, -S2), (0, S2))),
        fold("Mark the left flap", "Bring the left tip up to the peak. Crease and open it again.", bring=((-S2, 0), (0, S2)), unfold=True),
        fold("Mark the right flap", "Crease the right tip up to the peak and open it again.", bring=((S2, 0), (0, S2)), unfold=True),
        fold("Make the pocket", "Fold only the front tip down to the middle of the long bottom edge.",
             bring=((0, S2), (0, 0)), layers="front"),
        fold("Lift the left wing", "Bring the left point up along its crease.", bring=((-S2, 0), (0, S2))),
        fold("Lift the right wing", "Bring the right point up beside it.", bring=((S2, 0), (0, S2))),
        face("Tuck the tips", "Slip both loose tips inside the front pocket. Slide the pocket over the corner of a page.", []),
    ]),
    diamond_model("sailboat", "Sailboat", "Travel", (100, 167, 212), [
        fold("Fold the sail", "Bring the left point over to the right point. Keep the mast upright.",
             bring=((-S2, 0), (S2, 0))),
        fold("Raise the hull", "Fold the bottom tip up at a slant. Let it stick out past the mast to the left.",
             bring=((0, -S2), (-0.65, 0.26))),
        face("Mark the hull", "Draw a short stripe along the side of the boat.",
             [("line", 0.12, -0.35, 0.58, -0.15, 0.035, BLACK)]),
    ]),
    diamond_model("penguin-chick", "Penguin chick", "Wildlife", (110, 123, 141), [
        fold("Guide crease", "Bring the side points together and open the paper again.",
             bring=((-S2, 0), (S2, 0)), unfold=True),
        fold("Left flipper", "Fold the left point over, stopping just short of the middle crease.",
             bring=((-S2, 0), (-0.16, 0))),
        fold("Right flipper", "Fold the right point in to match. Leave a white stripe between the flippers.",
             bring=((S2, 0), (0.16, 0))),
        fold("Make the feet", "Fold the bottom point behind so the chick has a flat base.",
             bring=((0, -S2), (0, -0.42)), mode="mountain"),
        fold("Make the hood", "Bring the top tip down the middle to just above the flipper tips.",
             bring=((0, S2), (0, 0.08))),
        face("Eyes and beak", "Add two eyes and a small orange beak.",
             [("dot", -0.18, 0.52, 0.055, BLACK), ("dot", 0.18, 0.52, 0.055, BLACK),
              ("tri", 0, 0.30, 0.10, (239, 161, 68))]),
    ]),
])
