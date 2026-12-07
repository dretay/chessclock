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
              line=((-2, 0.86), (2, 0.86)), moves=(0, 1.3), mode="mountain", layers="back"),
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
              bring=((S2, 0), (S2 - 2.0, 0.828))),
         fold("Left corner across", "Fold the left corner over to touch the right edge, on top.",
              bring=((-S2, 0), (2.0 - S2, 0.828))),
         fold("Front flap down", "Fold the front flap of the top point down, into the pocket in front.",
              line=((-2, 0.828), (2, 0.828)), moves=(0, 1.2), layers="front"),
         turn(),
         fold("Back flap down", "Fold the other flap down the same way.",
              line=((-2, 0.828), (2, 0.828)), moves=(0, 1.2), layers="front"),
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
         fold("The first wing", "Fold the front flap down, along the body, to make a wing.",
              line=((-2, 0.35), (2, 0.35)), moves=(0, 0.6), layers="front"),
         turn(),
         fold("The second wing", "Fold this flap down the same way, to make the other wing.",
              line=((-2, 0.35), (2, 0.35)), moves=(0, 0.6), layers="front"),
         face("Ready to fly", "Open the wings out flat, hold it under the middle and throw it gently!", []),
     ]},
]
