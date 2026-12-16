/*
 * Origami's models: models.py and catalog.py in C, in the same order (the app's list and Settings' collections are in
 * it). A fold is given by its line (two points) and a point on the side that moves, or by "bring": the point that
 * moves and where it goes. Mountain folds go behind. catalog.py's designs are made from their patterns here, as there.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "models.h"

#define S2 1.41421356
#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

static const double SQUARE[8] = { -1, -1, 1, -1, 1, 1, -1, 1 };
static const double A4[8] = { -0.7, -1, 0.7, -1, 0.7, 1, -0.7, 1 };
static const uint32_t BLACK = RGB(24, 22, 26), PINK = RGB(236, 120, 140), WHITE = RGB(250, 250, 250);

#define MAXMODELS 110
Model *MODELS;
int NMODELS;

static Model *model(const char *id, const char *name, const char *group, uint32_t colour, uint32_t back, const double *sheet,
                    double angle, bool front_up, const char *intro)
{
    if (NMODELS >= MAXMODELS) { fprintf(stderr, "origami: too many models\n"); exit(1); }
    Model *m = &MODELS[NMODELS++];
    memset(m, 0, sizeof *m);
    m->id = id; m->name = name; m->group = group; m->colour = colour; m->back = back;
    m->sheet = sheet; m->nsheet = 4; m->angle = angle; m->front_up = front_up; m->intro = intro;
    return m;
}
static Step *step(Model *m, int kind, const char *title, const char *text)
{
    if (m->nsteps >= MAXSTEPS) { fprintf(stderr, "origami: %s: too many steps\n", m->name); exit(1); }
    Step *s = &m->steps[m->nsteps++];
    memset(s, 0, sizeof *s);
    s->kind = kind; s->title = title; s->text = text;
    return s;
}
/* fold(title, text, line=(x0, y0, x1, y1), moves=(x, y), mountain, layers, unfold) */
static void fold(Model *m, const char *title, const char *text, double x0, double y0, double x1, double y1, double mx, double my,
                 bool mountain, int layers, bool unfold)
{
    Step *s = step(m, FOLD, title, text);
    s->line[0] = x0; s->line[1] = y0; s->line[2] = x1; s->line[3] = y1; s->moves[0] = mx; s->moves[1] = my;
    s->mountain = mountain; s->layers = layers; s->unfold = unfold;
}
/* fold(title, text, bring=((ax, ay), (bx, by)), mountain, layers, unfold) */
static void bring(Model *m, const char *title, const char *text, double ax, double ay, double bx, double by, bool mountain, int layers, bool unfold)
{
    Step *s = step(m, FOLD, title, text);
    s->bring = true; s->line[0] = ax; s->line[1] = ay; s->line[2] = bx; s->line[3] = by;
    s->mountain = mountain; s->layers = layers; s->unfold = unfold;
}
static void turn(Model *m) { step(m, TURN, "Turn it over", "Turn the paper over, left to right."); }
static void rotate(Model *m, double angle, const char *text) { step(m, ROTATE, "Turn it round", text)->angle = angle; }
static void face(Model *m, const char *title, const char *text, const Mark *marks, int n) { Step *s = step(m, FACE, title, text); s->marks = marks; s->nmarks = n; }
#define FACE(m, title, text, ...) do { static const Mark mk_[] = { __VA_ARGS__ }; face(m, title, text, mk_, (int)(sizeof mk_ / sizeof mk_[0])); } while (0)
#define D(x, y, r, c) { DOT, { x, y, r }, c }
#define T(x, y, r, c) { TRI, { x, y, r }, c }
#define L(x0, y0, x1, y1, w, c) { LINE, { x0, y0, x1, y1, w }, c }
#define V false                                  /* (valley) */
#define M true                                   /* (mountain) */

static void classics(void)
{
    const uint32_t BACKC = RGB(246, 240, 228);
    Model *m = model("dog", "Dog", "Classics", RGB(196, 132, 78), BACKC, SQUARE, 45, false,
                     "A puppy with floppy ears, in four folds. Start with a square, white side up, turned like a diamond.");
    fold(m, "Make a triangle", "Fold the top corner down to the bottom corner. Press the fold flat.", -2, 0, 2, 0, 0, 1, V, ALL, false);
    bring(m, "The left ear", "Fold the left corner down, so it hangs over the edge like a floppy ear.", -S2, 0, -0.85, -0.95, V, ALL, false);
    bring(m, "The right ear", "Now the right corner, the same way, to match.", S2, 0, 0.85, -0.95, V, ALL, false);
    fold(m, "The nose", "Fold the bottom point up a little, behind, to make the nose flat.", -2, -1.02, 2, -1.02, 0, -1.3, M, ALL, false);
    FACE(m, "Draw the face", "Draw two eyes and a nose. Woof!",
         D(-0.27, -0.42, 0.095, BLACK), D(0.27, -0.42, 0.095, BLACK), D(0, -0.84, 0.13, BLACK),
         D(-0.24, -0.39, 0.032, WHITE), D(0.30, -0.39, 0.032, WHITE), L(0, -0.92, 0, -0.98, 0.025, BLACK));

    m = model("cat", "Cat", "Classics", RGB(240, 150, 60), BACKC, SQUARE, 45, false,
              "A cat's face with pointy ears. Start with a square, white side up, turned like a diamond.");
    fold(m, "Make a triangle", "Fold the bottom corner up to the top corner. Press the fold flat.", -2, 0, 2, 0, 0, -1, V, ALL, false);
    bring(m, "The left ear", "Fold the left corner up, so its point sticks out above the side of the head.", -S2, 0, -0.62, 1.05, V, ALL, false);
    bring(m, "The right ear", "Now the right corner, the same way.", S2, 0, 0.62, 1.05, V, ALL, false);
    fold(m, "The top of the head", "Fold the top point down behind, between the ears (not the ears).", -2, 0.86, 2, 0.86, 0, 1.3, M, BACK_PAIR, false);
    FACE(m, "Draw the face", "Eyes, a nose and whiskers. Meow!",
         D(-0.3, 0.38, 0.08, BLACK), D(0.3, 0.38, 0.08, BLACK), D(-0.28, 0.40, 0.025, WHITE), D(0.32, 0.40, 0.025, WHITE),
         T(0, 0.16, 0.08, PINK),
         L(-0.12, 0.12, -0.55, 0.2, 0.018, BLACK), L(-0.12, 0.08, -0.55, 0.04, 0.018, BLACK),
         L(0.12, 0.12, 0.55, 0.2, 0.018, BLACK), L(0.12, 0.08, 0.55, 0.04, 0.018, BLACK));

    m = model("cup", "Cup", "Classics", RGB(70, 150, 220), BACKC, SQUARE, 45, false,
              "A cup you can really drink from (for a little while)! Start with a square, white side up, turned like a diamond.");
    fold(m, "Make a triangle", "Fold the bottom corner up to the top corner.", -2, 0, 2, 0, 0, -1, V, ALL, false);
    bring(m, "Right corner across", "Fold the right corner over to touch the left edge. Its top edge should be level.", S2, 0, S2 - 2.0, 0.8284271247, V, ALL, false);
    bring(m, "Left corner across", "Fold the left corner over to touch the right edge, on top.", -S2, 0, 2.0 - S2, 0.8284271247, V, ALL, false);
    fold(m, "Front flap down", "Fold the front flap of the top point down, into the pocket in front.", -2, 0.8284271247, 2, 0.8284271247, 0, 1.2, V, FRONT, false);
    turn(m);
    fold(m, "Back flap down", "Fold the other flap down the same way.", -2, 0.8284271247, 2, 0.8284271247, 0, 1.2, V, ALL, false);
    face(m, "Open it up", "Squeeze the sides to open the top. It holds water!", NULL, 0);

    m = model("plane", "Paper plane", "Classics", RGB(120, 190, 110), BACKC, A4, 0, true, "A dart that flies far. Start with a long sheet, coloured side up.");
    fold(m, "A crease down the middle", "Fold it in half, long ways, and open it again. The crease is your guide.", 0, -2, 0, 2, 0.5, 0, V, ALL, true);
    fold(m, "Left corner in", "Fold the top left corner in, so its edge lies along the middle crease.", 0, 1, -0.7, 0.3, -0.69, 0.99, V, ALL, false);
    fold(m, "Right corner in", "Now the top right corner, the same way.", 0, 1, 0.7, 0.3, 0.69, 0.99, V, ALL, false);
    fold(m, "Left edge in", "Fold the new slanted edge on the left in to the middle again.", 0, 1, -0.7, -0.689, -0.65, 0.0, V, ALL, false);
    fold(m, "Right edge in", "And the right one, to match. It's a pointy nose now.", 0, 1, 0.7, -0.689, 0.65, 0.0, V, ALL, false);
    fold(m, "In half", "Fold it in half along the middle crease: the left half goes behind.", 0, -2, 0, 2, -0.3, 0, M, ALL, false);
    rotate(m, 90, "Turn it so the nose points to the left.");
    fold(m, "The first wing", "Fold the front flap down from the nose to a point a little above the bottom edge of the tail.", -1, 0, 1, 0.2, 0, 0.6, V, FRONT, false);
    turn(m);
    fold(m, "The second wing", "Fold this flap down the same way, to make the other wing.", -1, 0.2, 1, 0, 0, 0.6, V, ALL, false);
    face(m, "Ready to fly", "Open the wings out flat, hold it under the middle and throw it gently!", NULL, 0);

    m = model("tulip", "Tulip", "Classics", RGB(222, 84, 125), RGB(255, 197, 201), SQUARE, 45, false,
              "A tulip with three petals. Start with a square, pale side up, with a corner pointing down.");
    bring(m, "Make a triangle", "Bring the bottom corner up to the top. Keep the long edge at the bottom.", 0, -S2, 0, S2, V, ALL, false);
    bring(m, "Left petal", "Swing the left corner up. Let its tip stick out above the left sloping edge.", -S2, 0, -0.66, 1.25, V, ALL, false);
    bring(m, "Right petal", "Swing the right corner up to match. Leave the middle petal showing.", S2, 0, 0.66, 1.25, V, ALL, false);

    m = model("envelope", "Envelope", "Classics", RGB(104, 168, 201), RGB(242, 239, 221), SQUARE, 45, false,
              "Fold a little envelope for a note. Start with a square, pale side up, turned like a diamond.");
    bring(m, "Find the middle", "Touch the left corner to the right one. Pinch the fold and open it again.", -S2, 0, S2, 0, V, ALL, true);
    bring(m, "Left side in", "Bring the left tip to the middle of the crease.", -S2, 0, 0, 0, V, ALL, false);
    bring(m, "Right side in", "Fold the right tip in until the two tips touch.", S2, 0, 0, 0, V, ALL, false);
    bring(m, "Bottom flap", "Bring the bottom point up just past the two tips.", 0, -S2, 0, 0.16, V, ALL, false);
    bring(m, "Close the envelope", "Fold the top point down over the bottom flap. Lift it again to slip a note inside.", 0, S2, 0, -0.16, V, ALL, false);

    m = model("house", "House", "Classics", RGB(239, 182, 103), RGB(248, 232, 201), SQUARE, 0, true,
              "Build a little house with a peaked roof. Start with a square, coloured side up and one edge at the top.");
    fold(m, "Mark the roof peak", "Fold the left edge to the right edge. Pinch the top of the fold and open the paper.", 0, -1, 0, 1, -1, 0, V, ALL, true);
    bring(m, "Left roof slope", "Fold the top left corner behind. Run the fold from the top middle to halfway down the left edge.", -1, 1, 0, 0, M, ALL, false);
    bring(m, "Right roof slope", "Fold the top right corner behind in the same way. The two slopes meet at the peak.", 1, 1, 0, 0, M, ALL, false);
    FACE(m, "Add a front door", "Draw a tall door and give it a round handle.",
         L(-0.24, -0.98, -0.24, -0.33, 0.025, BLACK), L(-0.24, -0.33, 0.24, -0.33, 0.025, BLACK),
         L(0.24, -0.33, 0.24, -0.98, 0.025, BLACK), D(0.14, -0.67, 0.036, BLACK));
}

/* ---- catalog.py: designs made from patterns. The pattern grid runs from 0 to 8, top to bottom. Edge folds narrow the
   working rectangle. Corner folds use distances along its two edges. Lowercase folds show the reverse colour, uppercase
   folds tuck behind. Finishing strokes use the same grid on the narrowed rectangle. */
static const struct { const char *name; uint32_t rgb; } COLOURS[] = {
    { "red", RGB(225, 90, 91) }, { "orange", RGB(238, 158, 79) }, { "gold", RGB(242, 200, 88) },
    { "green", RGB(123, 187, 112) }, { "teal", RGB(105, 191, 180) }, { "blue", RGB(116, 169, 220) },
    { "pink", RGB(235, 155, 184) }, { "plum", RGB(182, 147, 205) }, { "brown", RGB(192, 148, 110) },
    { "grey", RGB(166, 178, 191) }, { "cream", RGB(244, 222, 177) },
};
/* Group, name, paper, folds, finishing instruction, drawn paths. A single grid point makes a dot. A path joins
   successive points without lifting the pencil. */
static const char *const PATTERNS[][6] = {
    { "Garden", "Oak acorn", "brown", "tl22 tr22 BL41 BR41 t2", "Draw a little stalk on the cap.", "40-41" },
    { "Garden", "Spring leaf", "green", "TL43 TR43 BL34 BR34", "Draw a midrib and veins pointing towards the tip.", "41-47 43-32 44-53 45-34 46-55" },
    { "Garden", "Cactus pot", "orange", "BL24 BR24 t2", "Draw three little diamonds on the pot.", "24-35-26-15-24 44-55-46-35-44 64-75-66-55-64" },
    { "Garden", "Seed packet", "cream", "L1 R1 tl32 tr32 b1", "Draw a seed with a shoot curling out of it.", "35-44-55-46-35 44-43-32-22" },
    { "Garden", "Mushroom cap", "red", "TL43 TR43 BL21 BR21 b1", "Give the cap a scattering of white spots.", "33 54 25" },
    { "Garden", "Water lily pad", "green", "TL22 TR22 BL22 BR22 tr43", "Draw veins spreading from the folded notch.", "44-16 44-26 44-46 44-65" },
    { "Garden", "Fir tree", "green", "TL46 TR46 bl21 br21", "Add three rows of short branch tips.", "33-43-42 34-45-54 26-46-65" },
    { "Garden", "Pear", "green", "TL34 TR34 BL22 BR22", "Draw a bent stalk and two seeds.", "42-41-51 45 55" },
    { "Garden", "Strawberry", "red", "bl42 br42 tl22 tr22", "Dot the berry with seeds in staggered rows.", "23 43 63 34 54 45" },
    { "Garden", "Flower bulb", "plum", "TL43 TR43 BL22 BR22 b1", "Draw three curved ribs around the bulb.", "42-34-36 42-44-46 42-54-56" },
    { "Kitchen", "Pizza slice", "orange", "BL46 BR46 t1", "Add round toppings below the crust.", "23 53 44 45" },
    { "Kitchen", "Rice ball", "cream", "TL45 TR45 BL11 BR11 b2", "Draw three grains above the wrapper.", "33-34 43-44 53-54" },
    { "Kitchen", "French fries", "red", "BL23 BR23 t2", "Draw three golden chips peeking out of the carton.", "11-12 31-32 51-52" },
    { "Kitchen", "Jam jar", "plum", "L1 R1 BL11 BR11 t1", "Draw a berry on the jam label.", "34-54-55-46-35-34 44-43-53" },
    { "Kitchen", "Tea bag", "cream", "L1 R1 TL22 TR22 b1", "Draw the string curling down from the staple.", "32-52 42-43-54-55" },
    { "Kitchen", "Ice cream cone", "orange", "BL46 BR46 tl21 tr21", "Draw crossed wafer lines on the cone.", "24-45-54 35-46-55" },
    { "Kitchen", "Bread slice", "brown", "TL22 TR22 BL11 BR11", "Draw a smaller crust line and three air holes.", "16-12-21-61-72-76-16 33 54 45" },
    { "Kitchen", "Milk carton", "blue", "L1 R1 TL32 TR32 t1", "Draw a droplet on the carton.", "43-55-46-35-43" },
    { "Kitchen", "Popcorn tub", "red", "BL24 BR24 t1", "Stripe the tub from its rim to its base.", "23-36 43-46 63-56" },
    { "Kitchen", "Sushi roll", "green", "TL22 TR22 BL22 BR22", "Draw a rice ring and a square of filling.", "23-32-52-63-65-56-36-25-23 34-44-45-35-34" },
    { "Wardrobe", "Bow tie", "plum", "T2 B2 tl43 bl43 tr43 br43", "Outline the knot in the middle.", "33-53-55-35-33" },
    { "Wardrobe", "Winter mitten", "red", "TL23 TR32 BR12 b2", "Draw a curved thumb seam and rib the cuff.", "23-24-35 26-27 46-47 66-67" },
    { "Wardrobe", "Beanie", "blue", "TL33 TR33 b2", "Add ribs running down to the turned-up brim.", "32-25 42-45 52-65" },
    { "Wardrobe", "Necktie", "teal", "L2 R2 TL21 TR21 BL43 BR43 t1", "Give the tie two diagonal stripes.", "24-52 35-63" },
    { "Wardrobe", "Party hat", "plum", "TL47 TR47 b1", "Draw spots in widening rows.", "43 34 54 25 45 65" },
    { "Wardrobe", "Apron", "pink", "TL33 TR33 BL11 BR11", "Draw a pocket with a curved bottom.", "24-64-65-56-36-25-24" },
    { "Wardrobe", "Slipper", "teal", "B2 TL44 TR21 BL11 BR11 r2", "Draw the seam around the heel.", "54-65-75" },
    { "Wardrobe", "Handbag", "pink", "TL23 TR23 BL11 BR11 t2", "Draw the handle and the clasp.", "23-22-31-51-62-63 44" },
    { "Wardrobe", "Baseball jersey", "cream", "bl22 br22 tl32 tr32", "Draw a row of buttons down the jersey.", "43 44 45 46" },
    { "Wardrobe", "Knit scarf", "gold", "L2 R3 t1 b1", "Draw stripes and short fringe at each end.", "13-73 15-75 21-22 41-42 61-62 26-27 46-47 66-67" },
    { "Travel", "Space capsule", "grey", "TL44 TR44 bl21 br21 b1", "Draw a round porthole and its rim.", "33-42-53-54-45-34-33 44" },
    { "Travel", "Rocket nose", "red", "L1 R1 TL45 TR45 b2", "Draw a little window under the point.", "43-54-45-34-43" },
    { "Travel", "Hot air balloon", "orange", "TL22 TR22 BL43 BR43", "Draw curved stripes down to the neck.", "41-23-25-46 41-63-65-46" },
    { "Travel", "Rowboat", "brown", "T3 BL33 BR33 t1", "Draw two seats across the boat.", "32-35 52-55" },
    { "Travel", "Rail carriage", "green", "T2 B1 TL11 TR11 b1", "Draw two windows and a door.", "12-32-34-14-12 42-62-64-44-42 65-67" },
    { "Travel", "Camper van", "teal", "B2 TL33 TR11 bl11 br11", "Draw a windscreen and a camper window.", "33-24-44-43-33 53-73-75-55-53" },
    { "Travel", "Suitcase", "brown", "T1 B1 TL11 TR11 BL11 BR11 l1 r1", "Draw a luggage label hanging from a strap.", "52-53-64-55-44-53" },
    { "Travel", "Luggage tag", "gold", "L1 R2 TL33 TR33 b1", "Punch a pretend hole with a dot and add address lines.", "42 24-64 25-55" },
    { "Travel", "Mountain tent", "orange", "TL46 TR46 b1", "Draw the triangular tent opening.", "26-43-66-26 43-46" },
    { "Wildlife", "Barn owl", "brown", "tl32 tr32 BL32 BR32 b1", "Draw two round eyes and a pointed beak.", "23-32-43-34-23 43-52-63-54-43 44-45" },
    { "Wildlife", "Ladybird", "red", "TL22 TR22 BL22 BR22 t2", "Draw a line down the wings and add six spots.", "43-47 24 64 35 55 26 66" },
    { "Wildlife", "Honeybee", "gold", "TL23 TR23 BL42 BR42 t1", "Draw two eyes and stripes across the body.", "33 53 24-64 25-65 36-56" },
    { "Wildlife", "Hedgehog", "brown", "TL44 TR22 BL41 BR11", "Dot an eye near the snout and zigzag the spines.", "24 35-44-45-54-55-64" },
    { "Wildlife", "Turtle shell", "green", "L1 R1 TL23 TR23 BL23 BR23", "Draw the hexagonal plates on the shell.", "32-52-64-56-36-24-32 32-21 52-61 24-14 64-74 36-27 56-67" },
    { "Wildlife", "Seal pup", "grey", "TL33 TR33 bl22 br22", "Add eyes, a nose and whiskers.", "33 53 44 35-15 35-26 55-75 55-66" },
    { "Wildlife", "Tiger cub", "orange", "tl23 tr23 BL32 BR32", "Draw eyes, a nose and stripes on both cheeks.", "33 53 45 14-34 15-25 74-54 75-65" },
    { "Wildlife", "Tree frog", "green", "tl22 tr22 BL32 BR32 b1", "Draw wide eyes and a smile.", "23 63 24-35-55-64" },
    { "At home", "Cottage", "pink", "TL43 TR43 b1", "Draw two windows and a door under the eaves.", "24-34-35-25-24 54-64-65-55-54 36-46-47" },
    { "At home", "Lighthouse", "cream", "L2 R2 TL42 TR42 b1", "Draw a lantern room and two diagonal stripes.", "23-63-64-24-23 25-64 26-65" },
    { "At home", "Mantel clock", "brown", "TL33 TR33 b1", "Draw a clock face with the hands at three.", "33-42-53-54-45-34-33 43-44-54" },
    { "At home", "Table lamp", "gold", "TL24 TR24 b1", "Draw pleats fanning out across the lampshade.", "32-26 42-46 52-66" },
    { "At home", "Cushion", "plum", "tl11 tr11 bl11 br11", "Draw a tuft in the middle and four little stitches.", "44 33-34 53-54 35-36 55-56" },
    { "At home", "Picture frame", "brown", "t1 b1 l1 r1", "Draw a mountain scene inside the frame.", "25-34-45-53-65 32" },
    { "At home", "Bath tub", "teal", "T2 BL33 BR33 t1", "Draw three bubbles along the rim.", "22 42 62" },
    { "At home", "Armchair", "blue", "TL22 TR22 l1 r1 b2", "Draw the seat seam and two tufted buttons.", "25-65 33 53" },
    { "At home", "Front gate", "green", "TL32 TR32 b1", "Draw three pickets and a cross brace.", "23-26 42-46 63-66 26-63" },
    { "At home", "Bed quilt", "pink", "L1 R1 t2 bl11 br11", "Draw a diamond patch below the turned-down top.", "43-65-47-25-43" },
    { "Underwater", "Clownfish", "orange", "TL33 BL33 tr43 br43", "Draw an eye and two wavy bands.", "24 32-43-34-45-36 52-63-54-65-56" },
    { "Underwater", "Angelfish", "gold", "TL44 BL44 TR23 br33", "Draw an eye near the nose and three slanted fin rays.", "24 43-52 44-62 45-63" },
    { "Underwater", "Pufferfish", "gold", "TL22 TR22 BL22 BR22 r1", "Draw a big eye and little V-shaped spines.", "33 44-54-53 35-45-44 55-65-64" },
    { "Underwater", "Jellyfish", "pink", "TL33 TR33 bl11 br11", "Draw a scalloped bell and three wavy tentacles.", "14-25-34-45-54-65-74 25-36-27 45-46-37 65-56-67" },
    { "Underwater", "Manta ray", "grey", "TL42 TR42 BL45 BR45", "Draw two eyes and lines spreading over the wings.", "33 53 34-24 54-64" },
    { "Underwater", "Scallop shell", "pink", "TL21 TR21 BL33 BR33 b1", "Fan five ribs out from the hinge.", "46-23 46-32 46-42 46-52 46-63" },
    { "Underwater", "Squid", "plum", "L1 R1 TL45 TR45 bl21 br21", "Draw two eyes and four curling arms.", "34 54 25-26-37 35-46 55-46 65-66-57" },
    { "Underwater", "Submarine", "gold", "T2 B1 TL22 TR22 BL22 BR22", "Draw three round portholes along the hull.", "24 44 64" },
    { "Underwater", "Treasure chest", "brown", "B1 TL22 TR22 t2 l1 r1", "Draw a square lock and a keyhole.", "34-54-56-36-34 45" },
    { "Underwater", "Message bottle", "teal", "L2 R2 TL33 TR33 BL11 BR11 t1", "Draw a rolled note at an angle inside.", "35-54-65-46-35" },
    { "Playroom", "Spinning top", "red", "TL42 TR42 BL44 BR44", "Draw bands around the widest part.", "24-64 35-55" },
    { "Playroom", "Game die", "cream", "TL11 TR11 BL11 BR11", "Draw five pips in an X.", "22 62 44 26 66" },
    { "Playroom", "Domino", "cream", "L2 R2 TL11 TR11 BL11 BR11", "Divide the domino and draw a two and a three.", "14-74 32 53 35 46 57" },
    { "Playroom", "Handheld game", "teal", "L1 R1 BL12 BR22 t1", "Draw a screen, a direction pad and a button.", "22-62-64-24-22 25-27 16-36 65" },
    { "Playroom", "Toy drum", "red", "T1 B1 t1 b1", "Draw the zigzag cords between the rims.", "13-25-33-45-53-65-73" },
    { "Playroom", "Toy camera", "grey", "T1 B2 TL11 TR11 r1", "Draw a lens and a tiny viewfinder.", "33-42-53-54-45-34-33 22" },
    { "Playroom", "Robot head", "blue", "TL11 TR11 bl22 br22 t1", "Draw square eyes and a zigzag mouth.", "23-33-34-24-23 53-63-64-54-53 25-36-45-56-65" },
    { "Playroom", "Castle shield", "blue", "tl21 tr21 BL44 BR44", "Draw a cross on your shield.", "42-46 24-64" },
    { "Playroom", "Toy crown", "gold", "tl43 tr43 b2", "Draw three jewels above the band.", "24 43 64" },
    { "Paper desk", "Pocket notebook", "teal", "R2 l1 tr11 br11", "Draw a title label and three binding stitches.", "33-63-64-34-33 12-22 14-24 16-26" },
    { "Paper desk", "Pencil tip", "gold", "L2 R2 TL45 TR45 b1", "Shade the graphite point and draw two grooves.", "32-52 34-37 54-57" },
    { "Paper desk", "Paint tube", "plum", "L1 R1 tl22 tr22 b1", "Draw a colour swatch and crimp lines at the base.", "34-54-55-35-34 26-27 46-47 66-67" },
    { "Paper desk", "Paintbrush", "brown", "L2 R2 TL33 TR33 b2", "Draw individual bristles and the metal ferrule.", "32-34 42-44 52-54 15-75" },
    { "Paper desk", "Postcard", "cream", "T1 B2 tr11 bl11", "Draw a stamp, a divider and address lines.", "61-71-72-62-61 42-46 54-74 55-75" },
    { "Paper desk", "Desk calendar", "red", "T1 t2 bl11 br11", "Draw a grid of dates below the header.", "24-64 25-65 34-36 54-56" },
    { "Paper desk", "Paper clip case", "blue", "L1 R1 TL11 TR11 b2", "Draw a paper clip on the case.", "34-33-42-53-55-46-35-34-43-44" },
    { "Paper desk", "Artist palette", "brown", "TL33 TR22 BL22 BR32", "Dot in a thumb hole and a row of paint wells.", "25 32 52 63 64" },
    { "Paper desk", "Gift card sleeve", "plum", "l2 r2 b2 tl11 tr11", "Draw a little bow where the flaps meet.", "44-33-23-34-44-53-63-54-44" },
    { "Night sky", "Crescent moon", "gold", "TL33 BL33 TR21 BR21 r2", "Draw the moon's curved inner edge and a sleepy eye.", "61-43-34-45-67 24-34" },
    { "Night sky", "Ringed planet", "orange", "TL22 TR22 bl32 br22 tr32", "Draw the tilted rings across the planet.", "15-64-73 16-65-74" },
    { "Night sky", "Observatory", "blue", "TL33 TR33 b2", "Draw the telescope slit down the dome.", "41-34-35 51-44-45" },
};

static const char *const FRACTIONS[8] = { "0", "1/8", "1/4", "3/8", "1/2", "5/8", "3/4", "7/8" };

static char *dupf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static char *dupf(const char *fmt, ...)
{
    char buf[400]; va_list a; va_start(a, fmt); vsnprintf(buf, sizeof buf, fmt, a); va_end(a);
    return strdup(buf);
}

static void pattern_steps(Model *m, const char *pattern, const char *finish, const char *paths, uint32_t ink)
{
    double left = -1, right = 1, top = 1, bottom = -1;
    char buf[200]; snprintf(buf, sizeof buf, "%s", pattern);
    for (char *save = NULL, *token = strtok_r(buf, " ", &save); token; token = strtok_r(NULL, " ", &save)) {
        double width = right - left, height = top - bottom;
        char code[4] = ""; int nc = 0;
        while (token[nc] && !isdigit((unsigned char)token[nc]) && nc < 3) { code[nc] = (char)toupper((unsigned char)token[nc]); nc++; }
        code[nc] = 0;
        double amounts[4] = { 0 }; int na = 0;
        for (const char *p = token + nc; *p && na < 4; p++) amounts[na++] = (*p - '0') / 8.0;
        bool behind = isupper((unsigned char)token[0]);
        const char *direction = behind ? "behind" : "onto the front";
        double line[4], moves[2]; const char *title; char *text;
        if (nc == 1) {
            double depth = amounts[0];
            const char *name = code[0] == 'T' ? "top" : code[0] == 'B' ? "bottom" : code[0] == 'L' ? "left" : "right";
            if (code[0] == 'T') { moves[0] = 0; moves[1] = top; top -= height * depth; line[0] = left; line[1] = top; line[2] = right; line[3] = top; }
            else if (code[0] == 'B') { moves[0] = 0; moves[1] = bottom; bottom += height * depth; line[0] = left; line[1] = bottom; line[2] = right; line[3] = bottom; }
            else if (code[0] == 'L') { moves[0] = left; moves[1] = 0; left += width * depth; line[0] = left; line[1] = top; line[2] = left; line[3] = bottom; }
            else { moves[0] = right; moves[1] = 0; right -= width * depth; line[0] = right; line[1] = top; line[2] = right; line[3] = bottom; }
            title = code[0] == 'T' ? "Top edge" : code[0] == 'B' ? "Bottom edge" : code[0] == 'L' ? "Left edge" : "Right edge";
            text = dupf("Fold the %s edge %s. Make the flap %s of the way across the paper.", name, direction, FRACTIONS[(int)(depth * 8)]);
        } else {
            bool L_ = strchr(code, 'L'), T_ = strchr(code, 'T');
            double x = L_ ? left : right, y = T_ ? top : bottom, dx = L_ ? width : -width, dy = T_ ? -height : height;
            moves[0] = x; moves[1] = y;
            line[0] = x + amounts[0] * dx; line[1] = y; line[2] = x; line[3] = y + amounts[1] * dy;
            const char *name = T_ ? (L_ ? "top left" : "top right") : (L_ ? "bottom left" : "bottom right");
            title = T_ ? (L_ ? "Top left corner" : "Top right corner") : (L_ ? "Bottom left corner" : "Bottom right corner");
            text = dupf("Fold the %s corner %s. Place the crease %s across and %s %s the side from that corner.", name, direction,
                        FRACTIONS[(int)(amounts[0] * 8)], FRACTIONS[(int)(amounts[1] * 8)], strchr(code, 'B') ? "up" : "down");
        }
        fold(m, title, text, line[0], line[1], line[2], line[3], moves[0], moves[1], behind, ALL, false);
    }
    #define POINT(s, px, py) do { px = left + ((s)[0] - '0') * (right - left) / 8; py = top + ((s)[1] - '0') * (bottom - top) / 8; } while (0)
    Mark *marks = calloc(64, sizeof *marks); int n = 0;
    snprintf(buf, sizeof buf, "%s", paths);
    for (char *save = NULL, *path = strtok_r(buf, " ", &save); path; path = strtok_r(NULL, " ", &save)) {
        int np = ((int)strlen(path) + 1) / 3;
        double px, py, qx, qy;
        if (np == 1) { POINT(path, px, py); marks[n++] = (Mark){ DOT, { px, py, 0.052 }, ink }; continue; }
        for (int i = 0; i + 1 < np && n < 64; i++) {
            POINT(path + 3 * i, px, py); POINT(path + 3 * i + 3, qx, qy);
            marks[n++] = (Mark){ LINE, { px, py, qx, qy, 0.032 }, ink };
        }
    }
    #undef POINT
    marks = realloc(marks, sizeof *marks * (n ? n : 1));
    face(m, "Finishing touches", finish, marks, n);
}

static void extra_models(void)
{
    for (size_t i = 0; i < sizeof PATTERNS / sizeof PATTERNS[0]; i++) {
        const char *const *p = PATTERNS[i];
        uint32_t colour = 0;
        for (size_t c = 0; c < sizeof COLOURS / sizeof COLOURS[0]; c++) if (!strcmp(COLOURS[c].name, p[2])) colour = COLOURS[c].rgb;
        uint32_t mark_colour = !strcmp(p[1], "Mushroom cap") ? RGB(255, 248, 231) : !strcmp(p[1], "French fries") ? RGB(244, 198, 80) : BLACK;
        char *id = strdup(p[1]);
        for (char *c = id; *c; c++) *c = *c == ' ' ? '-' : (char)tolower((unsigned char)*c);
        Model *m = model(id, p[1], p[0], colour, RGB(249, 239, 215), SQUARE, 0, true,
                         "Start with a square, coloured side up. Keep one edge level at the top.");
        pattern_steps(m, p[3], p[4], p[5], mark_colour);
    }
}

static Model *diamond_model(const char *id, const char *name, const char *group, uint32_t colour)
{
    return model(id, name, group, colour, WHITE, SQUARE, 45, false, "Start with a square, white side up. Turn it so one corner points towards you.");
}
static void kite_base(Model *m)
{
    bring(m, "Mark the spine", "Fold left to right, press the crease and open the diamond again.", -S2, 0, S2, 0, V, ALL, true);
    fold(m, "First long edge", "Bring the lower left edge onto the middle crease. Keep the bottom tip still.", 0, -S2, -1, 1, -S2, 0, V, ALL, false);
    fold(m, "Second long edge", "Bring the lower right edge onto the same crease. Flatten the two flaps.", 0, -S2, 1, 1, S2, 0, V, ALL, false);
}

static void diamonds(void)
{
    Model *m = diamond_model("kite", "Kite", "Playroom", RGB(178, 135, 204));
    kite_base(m);
    bring(m, "Fold the cap", "Bring the top corner down over the two flaps until it touches the middle.", 0, S2, 0, 0, V, ALL, false);
    FACE(m, "Add the spars", "Draw the long spine and the short crossbar of the kite.",
         L(0, -1.36, 0, 0.69, 0.026, BLACK), L(-0.66, 0.63, 0.66, 0.63, 0.026, BLACK));

    m = diamond_model("blue-whale", "Blue whale", "Wildlife", RGB(112, 166, 218));
    kite_base(m);
    bring(m, "Round the head", "Bring the short top point down to the middle.", 0, S2, 0, 0, V, ALL, false);
    fold(m, "Close the body", "Fold the left half behind the right half along the spine.", 0, -2, 0, 2, -0.5, 0, M, ALL, false);
    rotate(m, 90, "Turn the whale so its long tail points to the right.");
    bring(m, "Lift the tail", "Fold the narrow tip up at a slant to make the tail.", S2, 0, 0.95, 0.57, V, ALL, false);
    FACE(m, "Give it an eye", "Draw an eye near the blunt end of the whale.", D(-0.45, 0.26, 0.06, BLACK));

    m = diamond_model("corner-bookmark", "Corner bookmark", "Paper desk", RGB(223, 140, 169));
    bring(m, "Make a triangle", "Bring the bottom point up to the top.", 0, -S2, 0, S2, V, ALL, false);
    bring(m, "Mark the left flap", "Bring the left tip up to the peak. Crease and open it again.", -S2, 0, 0, S2, V, ALL, true);
    bring(m, "Mark the right flap", "Crease the right tip up to the peak and open it again.", S2, 0, 0, S2, V, ALL, true);
    bring(m, "Make the pocket", "Fold only the front tip down to the middle of the long bottom edge.", 0, S2, 0, 0, V, FRONT, false);
    bring(m, "Lift the left wing", "Bring the left point up along its crease.", -S2, 0, 0, S2, V, ALL, false);
    bring(m, "Lift the right wing", "Bring the right point up beside it.", S2, 0, 0, S2, V, ALL, false);
    face(m, "Tuck the tips", "Slip both loose tips inside the front pocket. Slide the pocket over the corner of a page.", NULL, 0);

    m = diamond_model("sailboat", "Sailboat", "Travel", RGB(100, 167, 212));
    bring(m, "Fold the sail", "Bring the left point over to the right point. Keep the mast upright.", -S2, 0, S2, 0, V, ALL, false);
    bring(m, "Raise the hull", "Fold the bottom tip up at a slant. Let it stick out past the mast to the left.", 0, -S2, -0.65, 0.26, V, ALL, false);
    FACE(m, "Mark the hull", "Draw a short stripe along the side of the boat.", L(0.12, -0.35, 0.58, -0.15, 0.035, BLACK));

    m = diamond_model("penguin-chick", "Penguin chick", "Wildlife", RGB(110, 123, 141));
    bring(m, "Guide crease", "Bring the side points together and open the paper again.", -S2, 0, S2, 0, V, ALL, true);
    bring(m, "Left flipper", "Fold the left point over, stopping just short of the middle crease.", -S2, 0, -0.16, 0, V, ALL, false);
    bring(m, "Right flipper", "Fold the right point in to match. Leave a white stripe between the flippers.", S2, 0, 0.16, 0, V, ALL, false);
    bring(m, "Make the feet", "Fold the bottom point behind so the chick has a flat base.", 0, -S2, 0, -0.42, M, ALL, false);
    bring(m, "Make the hood", "Bring the top tip down the middle to just above the flipper tips.", 0, S2, 0, 0.08, V, ALL, false);
    FACE(m, "Eyes and beak", "Add two eyes and a small orange beak.",
         D(-0.18, 0.52, 0.055, BLACK), D(0.18, 0.52, 0.055, BLACK), T(0, 0.30, 0.10, RGB(239, 161, 68)));
}

void models_init(void)
{
    if (NMODELS) return;
    MODELS = calloc(MAXMODELS, sizeof *MODELS);
    if (!MODELS) { fprintf(stderr, "origami: no memory\n"); exit(1); }
    classics();
    extra_models();
    diamonds();
}
