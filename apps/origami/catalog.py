"""Additional fold-along models. The pattern grid runs from 0 to 8, top to bottom.

Edge folds narrow the working rectangle. Corner folds use distances along its
two edges. Lowercase folds show the reverse colour, uppercase folds tuck behind.
Finishing strokes use the same grid on the narrowed rectangle.
"""

COLOURS = {
    "red": (225, 90, 91), "orange": (238, 158, 79), "gold": (242, 200, 88),
    "green": (123, 187, 112), "teal": (105, 191, 180), "blue": (116, 169, 220),
    "pink": (235, 155, 184), "plum": (182, 147, 205), "brown": (192, 148, 110),
    "grey": (166, 178, 191), "cream": (244, 222, 177),
}

# Name, paper, folds, finishing instruction, drawn paths. A single grid point
# makes a dot. A path joins successive points without lifting the pencil.
PATTERNS = {
    "Garden": [
        ("Oak acorn", "brown", "tl22 tr22 BL41 BR41 t2", "Draw a little stalk on the cap.", "40-41"),
        ("Spring leaf", "green", "TL43 TR43 BL34 BR34", "Draw a midrib and veins pointing towards the tip.", "41-47 43-32 44-53 45-34 46-55"),
        ("Cactus pot", "orange", "BL24 BR24 t2", "Draw three little diamonds on the pot.", "24-35-26-15-24 44-55-46-35-44 64-75-66-55-64"),
        ("Seed packet", "cream", "L1 R1 tl32 tr32 b1", "Draw a seed with a shoot curling out of it.", "35-44-55-46-35 44-43-32-22"),
        ("Mushroom cap", "red", "TL43 TR43 BL21 BR21 b1", "Give the cap a scattering of white spots.", "33 54 25"),
        ("Water lily pad", "green", "TL22 TR22 BL22 BR22 tr43", "Draw veins spreading from the folded notch.", "44-16 44-26 44-46 44-65"),
        ("Fir tree", "green", "TL46 TR46 bl21 br21", "Add three rows of short branch tips.", "33-43-42 34-45-54 26-46-65"),
        ("Pear", "green", "TL34 TR34 BL22 BR22", "Draw a bent stalk and two seeds.", "42-41-51 45 55"),
        ("Strawberry", "red", "bl42 br42 tl22 tr22", "Dot the berry with seeds in staggered rows.", "23 43 63 34 54 45"),
        ("Flower bulb", "plum", "TL43 TR43 BL22 BR22 b1", "Draw three curved ribs around the bulb.", "42-34-36 42-44-46 42-54-56"),
    ],
    "Kitchen": [
        ("Pizza slice", "orange", "BL46 BR46 t1", "Add round toppings below the crust.", "23 53 44 45"),
        ("Rice ball", "cream", "TL45 TR45 BL11 BR11 b2", "Draw three grains above the wrapper.", "33-34 43-44 53-54"),
        ("French fries", "red", "BL23 BR23 t2", "Draw three golden chips peeking out of the carton.", "11-12 31-32 51-52"),
        ("Jam jar", "plum", "L1 R1 BL11 BR11 t1", "Draw a berry on the jam label.", "34-54-55-46-35-34 44-43-53"),
        ("Tea bag", "cream", "L1 R1 TL22 TR22 b1", "Draw the string curling down from the staple.", "32-52 42-43-54-55"),
        ("Ice cream cone", "orange", "BL46 BR46 tl21 tr21", "Draw crossed wafer lines on the cone.", "24-45-54 35-46-55"),
        ("Bread slice", "brown", "TL22 TR22 BL11 BR11", "Draw a smaller crust line and three air holes.", "16-12-21-61-72-76-16 33 54 45"),
        ("Milk carton", "blue", "L1 R1 TL32 TR32 t1", "Draw a droplet on the carton.", "43-55-46-35-43"),
        ("Popcorn tub", "red", "BL24 BR24 t1", "Stripe the tub from its rim to its base.", "23-36 43-46 63-56"),
        ("Sushi roll", "green", "TL22 TR22 BL22 BR22", "Draw a rice ring and a square of filling.", "23-32-52-63-65-56-36-25-23 34-44-45-35-34"),
    ],
    "Wardrobe": [
        ("Bow tie", "plum", "T2 B2 tl43 bl43 tr43 br43", "Outline the knot in the middle.", "33-53-55-35-33"),
        ("Winter mitten", "red", "TL23 TR32 BR12 b2", "Draw a curved thumb seam and rib the cuff.", "23-24-35 26-27 46-47 66-67"),
        ("Beanie", "blue", "TL33 TR33 b2", "Add ribs running down to the turned-up brim.", "32-25 42-45 52-65"),
        ("Necktie", "teal", "L2 R2 TL21 TR21 BL43 BR43 t1", "Give the tie two diagonal stripes.", "24-52 35-63"),
        ("Party hat", "plum", "TL47 TR47 b1", "Draw spots in widening rows.", "43 34 54 25 45 65"),
        ("Apron", "pink", "TL33 TR33 BL11 BR11", "Draw a pocket with a curved bottom.", "24-64-65-56-36-25-24"),
        ("Slipper", "teal", "B2 TL44 TR21 BL11 BR11 r2", "Draw the seam around the heel.", "54-65-75"),
        ("Handbag", "pink", "TL23 TR23 BL11 BR11 t2", "Draw the handle and the clasp.", "23-22-31-51-62-63 44"),
        ("Baseball jersey", "cream", "bl22 br22 tl32 tr32", "Draw a row of buttons down the jersey.", "43 44 45 46"),
        ("Knit scarf", "gold", "L2 R3 t1 b1", "Draw stripes and short fringe at each end.", "13-73 15-75 21-22 41-42 61-62 26-27 46-47 66-67"),
    ],
    "Travel": [
        ("Space capsule", "grey", "TL44 TR44 bl21 br21 b1", "Draw a round porthole and its rim.", "33-42-53-54-45-34-33 44"),
        ("Rocket nose", "red", "L1 R1 TL45 TR45 b2", "Draw a little window under the point.", "43-54-45-34-43"),
        ("Hot air balloon", "orange", "TL22 TR22 BL43 BR43", "Draw curved stripes down to the neck.", "41-23-25-46 41-63-65-46"),
        ("Rowboat", "brown", "T3 BL33 BR33 t1", "Draw two seats across the boat.", "32-35 52-55"),
        ("Rail carriage", "green", "T2 B1 TL11 TR11 b1", "Draw two windows and a door.", "12-32-34-14-12 42-62-64-44-42 65-67"),
        ("Camper van", "teal", "B2 TL33 TR11 bl11 br11", "Draw a windscreen and a camper window.", "33-24-44-43-33 53-73-75-55-53"),
        ("Suitcase", "brown", "T1 B1 TL11 TR11 BL11 BR11 l1 r1", "Draw a luggage label hanging from a strap.", "52-53-64-55-44-53"),
        ("Luggage tag", "gold", "L1 R2 TL33 TR33 b1", "Punch a pretend hole with a dot and add address lines.", "42 24-64 25-55"),
        ("Mountain tent", "orange", "TL46 TR46 b1", "Draw the triangular tent opening.", "26-43-66-26 43-46"),
    ],
    "Wildlife": [
        ("Barn owl", "brown", "tl32 tr32 BL32 BR32 b1", "Draw two round eyes and a pointed beak.", "23-32-43-34-23 43-52-63-54-43 44-45"),
        ("Ladybird", "red", "TL22 TR22 BL22 BR22 t2", "Draw a line down the wings and add six spots.", "43-47 24 64 35 55 26 66"),
        ("Honeybee", "gold", "TL23 TR23 BL42 BR42 t1", "Draw two eyes and stripes across the body.", "33 53 24-64 25-65 36-56"),
        ("Hedgehog", "brown", "TL44 TR22 BL41 BR11", "Dot an eye near the snout and zigzag the spines.", "24 35-44-45-54-55-64"),
        ("Turtle shell", "green", "L1 R1 TL23 TR23 BL23 BR23", "Draw the hexagonal plates on the shell.", "32-52-64-56-36-24-32 32-21 52-61 24-14 64-74 36-27 56-67"),
        ("Seal pup", "grey", "TL33 TR33 bl22 br22", "Add eyes, a nose and whiskers.", "33 53 44 35-15 35-26 55-75 55-66"),
        ("Tiger cub", "orange", "tl23 tr23 BL32 BR32", "Draw eyes, a nose and stripes on both cheeks.", "33 53 45 14-34 15-25 74-54 75-65"),
        ("Tree frog", "green", "tl22 tr22 BL32 BR32 b1", "Draw wide eyes and a smile.", "23 63 24-35-55-64"),
    ],
    "At home": [
        ("Cottage", "pink", "TL43 TR43 b1", "Draw two windows and a door under the eaves.", "24-34-35-25-24 54-64-65-55-54 36-46-47"),
        ("Lighthouse", "cream", "L2 R2 TL42 TR42 b1", "Draw a lantern room and two diagonal stripes.", "23-63-64-24-23 25-64 26-65"),
        ("Mantel clock", "brown", "TL33 TR33 b1", "Draw a clock face with the hands at three.", "33-42-53-54-45-34-33 43-44-54"),
        ("Table lamp", "gold", "TL24 TR24 b1", "Draw pleats fanning out across the lampshade.", "32-26 42-46 52-66"),
        ("Cushion", "plum", "tl11 tr11 bl11 br11", "Draw a tuft in the middle and four little stitches.", "44 33-34 53-54 35-36 55-56"),
        ("Picture frame", "brown", "t1 b1 l1 r1", "Draw a mountain scene inside the frame.", "25-34-45-53-65 32"),
        ("Bath tub", "teal", "T2 BL33 BR33 t1", "Draw three bubbles along the rim.", "22 42 62"),
        ("Armchair", "blue", "TL22 TR22 l1 r1 b2", "Draw the seat seam and two tufted buttons.", "25-65 33 53"),
        ("Front gate", "green", "TL32 TR32 b1", "Draw three pickets and a cross brace.", "23-26 42-46 63-66 26-63"),
        ("Bed quilt", "pink", "L1 R1 t2 bl11 br11", "Draw a diamond patch below the turned-down top.", "43-65-47-25-43"),
    ],
    "Underwater": [
        ("Clownfish", "orange", "TL33 BL33 tr43 br43", "Draw an eye and two wavy bands.", "24 32-43-34-45-36 52-63-54-65-56"),
        ("Angelfish", "gold", "TL44 BL44 TR23 br33", "Draw an eye near the nose and three slanted fin rays.", "24 43-52 44-62 45-63"),
        ("Pufferfish", "gold", "TL22 TR22 BL22 BR22 r1", "Draw a big eye and little V-shaped spines.", "33 44-54-53 35-45-44 55-65-64"),
        ("Jellyfish", "pink", "TL33 TR33 bl11 br11", "Draw a scalloped bell and three wavy tentacles.", "14-25-34-45-54-65-74 25-36-27 45-46-37 65-56-67"),
        ("Manta ray", "grey", "TL42 TR42 BL45 BR45", "Draw two eyes and lines spreading over the wings.", "33 53 34-24 54-64"),
        ("Scallop shell", "pink", "TL21 TR21 BL33 BR33 b1", "Fan five ribs out from the hinge.", "46-23 46-32 46-42 46-52 46-63"),
        ("Squid", "plum", "L1 R1 TL45 TR45 bl21 br21", "Draw two eyes and four curling arms.", "34 54 25-26-37 35-46 55-46 65-66-57"),
        ("Submarine", "gold", "T2 B1 TL22 TR22 BL22 BR22", "Draw three round portholes along the hull.", "24 44 64"),
        ("Treasure chest", "brown", "B1 TL22 TR22 t2 l1 r1", "Draw a square lock and a keyhole.", "34-54-56-36-34 45"),
        ("Message bottle", "teal", "L2 R2 TL33 TR33 BL11 BR11 t1", "Draw a rolled note at an angle inside.", "35-54-65-46-35"),
    ],
    "Playroom": [
        ("Spinning top", "red", "TL42 TR42 BL44 BR44", "Draw bands around the widest part.", "24-64 35-55"),
        ("Game die", "cream", "TL11 TR11 BL11 BR11", "Draw five pips in an X.", "22 62 44 26 66"),
        ("Domino", "cream", "L2 R2 TL11 TR11 BL11 BR11", "Divide the domino and draw a two and a three.", "14-74 32 53 35 46 57"),
        ("Handheld game", "teal", "L1 R1 BL12 BR22 t1", "Draw a screen, a direction pad and a button.", "22-62-64-24-22 25-27 16-36 65"),
        ("Toy drum", "red", "T1 B1 t1 b1", "Draw the zigzag cords between the rims.", "13-25-33-45-53-65-73"),
        ("Toy camera", "grey", "T1 B2 TL11 TR11 r1", "Draw a lens and a tiny viewfinder.", "33-42-53-54-45-34-33 22"),
        ("Robot head", "blue", "TL11 TR11 bl22 br22 t1", "Draw square eyes and a zigzag mouth.", "23-33-34-24-23 53-63-64-54-53 25-36-45-56-65"),
        ("Castle shield", "blue", "tl21 tr21 BL44 BR44", "Draw a cross on your shield.", "42-46 24-64"),
        ("Toy crown", "gold", "tl43 tr43 b2", "Draw three jewels above the band.", "24 43 64"),
    ],
    "Paper desk": [
        ("Pocket notebook", "teal", "R2 l1 tr11 br11", "Draw a title label and three binding stitches.", "33-63-64-34-33 12-22 14-24 16-26"),
        ("Pencil tip", "gold", "L2 R2 TL45 TR45 b1", "Shade the graphite point and draw two grooves.", "32-52 34-37 54-57"),
        ("Paint tube", "plum", "L1 R1 tl22 tr22 b1", "Draw a colour swatch and crimp lines at the base.", "34-54-55-35-34 26-27 46-47 66-67"),
        ("Paintbrush", "brown", "L2 R2 TL33 TR33 b2", "Draw individual bristles and the metal ferrule.", "32-34 42-44 52-54 15-75"),
        ("Postcard", "cream", "T1 B2 tr11 bl11", "Draw a stamp, a divider and address lines.", "61-71-72-62-61 42-46 54-74 55-75"),
        ("Desk calendar", "red", "T1 t2 bl11 br11", "Draw a grid of dates below the header.", "24-64 25-65 34-36 54-56"),
        ("Paper clip case", "blue", "L1 R1 TL11 TR11 b2", "Draw a paper clip on the case.", "34-33-42-53-55-46-35-34-43-44"),
        ("Artist palette", "brown", "TL33 TR22 BL22 BR32", "Dot in a thumb hole and a row of paint wells.", "25 32 52 63 64"),
        ("Gift card sleeve", "plum", "l2 r2 b2 tl11 tr11", "Draw a little bow where the flaps meet.", "44-33-23-34-44-53-63-54-44"),
    ],
    "Night sky": [
        ("Crescent moon", "gold", "TL33 BL33 TR21 BR21 r2", "Draw the moon's curved inner edge and a sleepy eye.", "61-43-34-45-67 24-34"),
        ("Ringed planet", "orange", "TL22 TR22 bl32 br22 tr32", "Draw the tilted rings across the planet.", "15-64-73 16-65-74"),
        ("Observatory", "blue", "TL33 TR33 b2", "Draw the telescope slit down the dome.", "41-34-35 51-44-45"),
    ],
}

FRACTIONS = ("0", "1/8", "1/4", "3/8", "1/2", "5/8", "3/4", "7/8")
EDGE_NAMES = {"T": "top", "B": "bottom", "L": "left", "R": "right"}
CORNER_NAMES = {"TL": "top left", "TR": "top right", "BL": "bottom left", "BR": "bottom right"}


def pattern_steps(pattern, finish, paths, fold, face, ink):
    left, right, top, bottom = -1., 1., 1., -1.
    steps = []
    for token in pattern.split():
        width, height = right - left, top - bottom
        code = token.rstrip("0123456789").upper()
        amounts = [int(n) / 8 for n in token[len(code):]]
        behind = token[0].isupper()
        direction = "behind" if behind else "onto the front"
        if code in EDGE_NAMES:
            depth = amounts[0]
            if code == "T":
                moves = (0, top)
                top -= height * depth
                line = ((left, top), (right, top))
            elif code == "B":
                moves = (0, bottom)
                bottom += height * depth
                line = ((left, bottom), (right, bottom))
            elif code == "L":
                moves = (left, 0)
                left += width * depth
                line = ((left, top), (left, bottom))
            else:
                moves = (right, 0)
                right -= width * depth
                line = ((right, top), (right, bottom))
            name = EDGE_NAMES[code]
            title = name.capitalize() + " edge"
            text = "Fold the %s edge %s. Make the flap %s of the way across the paper." % (name, direction, FRACTIONS[int(depth * 8)])
        else:
            x = left if "L" in code else right
            y = top if "T" in code else bottom
            dx = width if "L" in code else -width
            dy = -height if "T" in code else height
            moves = (x, y)
            line = ((x + amounts[0] * dx, y), (x, y + amounts[1] * dy))
            name = CORNER_NAMES[code]
            title = name.capitalize() + " corner"
            text = "Fold the %s corner %s. Place the crease %s across and %s down the side from that corner." % (
                name, direction, FRACTIONS[int(amounts[0] * 8)], FRACTIONS[int(amounts[1] * 8)])
            if "B" in code:
                text = text.replace("down the side", "up the side")
        steps.append(fold(title, text, line=line, moves=moves, mode="mountain" if behind else "valley"))

    def point(pair):
        return (left + int(pair[0]) * (right - left) / 8,
                top + int(pair[1]) * (bottom - top) / 8)

    marks = []
    for path in paths.split():
        pts = [point(pair) for pair in path.split("-")]
        if len(pts) == 1:
            marks.append(("dot", *pts[0], 0.052, ink))
        else:
            for start, end in zip(pts, pts[1:]):
                marks.append(("line", *start, *end, 0.032, ink))
    steps.append(face("Finishing touches", finish, marks))
    return steps


def extra_models(square, fold, face, ink):
    for group, patterns in PATTERNS.items():
        for name, colour, pattern, finish, paths in patterns:
            mark_colour = {"Mushroom cap": (255, 248, 231), "French fries": (244, 198, 80)}.get(name, ink)
            yield {"id": name.lower().replace(" ", "-"), "name": name, "group": group,
                   "colour": COLOURS[colour], "back": (249, 239, 215), "sheet": square,
                   "angle": 0, "front_up": True,
                   "intro": "Start with a square, coloured side up. Keep one edge level at the top.",
                   "steps": pattern_steps(pattern, finish, paths, fold, face, mark_colour)}
