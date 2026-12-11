"""An automated crafting demonstration and isometric block-building show."""
from collections import Counter
from dataclasses import dataclass
import os
import random
import time

from PIL import Image, ImageDraw

import appkit
from appkit import H, W, font
from projects import PROJECTS

HERE = os.path.dirname(os.path.abspath(__file__))
_, DATA, PICKER, DEVICE = appkit.paths(HERE)
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")
FPS = 8
RECIPE_SECONDS = 6
FINISHED_SECONDS = 10
HOLD = (26, 80, 186, 83)
BLOCK = 20
INK = (35, 57, 51)
SOFT_INK = (68, 90, 81)
PAPER = (249, 243, 220)
ACCENT = (183, 218, 158)

COLORS = {
    "Oak log": (142, 99, 58),
    "Oak planks": (220, 165, 91),
    "Stone": (153, 163, 168),
    "Stone bricks": (121, 148, 151),
    "Copper ingot": (218, 135, 93),
    "Block of copper": (198, 110, 76),
    "Birch log": (176, 168, 132),
    "Birch planks": (236, 207, 136),
    "Spruce log": (100, 74, 53),
    "Spruce planks": (158, 111, 74),
    "Brick": (178, 102, 80),
    "Bricks": (168, 80, 62),
    "Sand": (225, 201, 147),
    "Sandstone": (220, 187, 112),
    "Red sand": (219, 140, 82),
    "Red sandstone": (190, 106, 58),
    "Snowball": (233, 247, 251),
    "Snow block": (222, 239, 245),
    "Prismarine shard": (77, 163, 142),
    "Prismarine crystals": (166, 229, 211),
    "Prismarine": (73, 145, 131),
    "Sea lantern": (188, 243, 220),
    "Nether quartz": (241, 230, 218),
    "Block of quartz": (235, 224, 204),
    "Iron ingot": (189, 199, 203),
    "Block of iron": (173, 189, 196),
    "Gold ingot": (251, 207, 80),
    "Block of gold": (235, 181, 51),
    "Lapis lazuli": (68, 109, 191),
    "Block of lapis lazuli": (63, 91, 172),
    "Andesite": (150, 150, 146),
    "Polished andesite": (160, 156, 144),
    "Grass": (138, 174, 107),
}

TERRAIN = {
    "grass": COLORS["Grass"],
    "desert": COLORS["Sand"],
    "snow": (201, 226, 239),
    "water": (97, 162, 175),
    "creek": COLORS["Grass"],
}

@dataclass(frozen=True)
class Recipe:
    material: str
    slots: tuple[tuple[int, str], ...]
    output: int


def recipe(ingredient, material, slots, output=1):
    return Recipe(material, tuple((slot, ingredient) for slot in slots), output)


SQUARE = (0, 1, 3, 4)
FULL_GRID = range(9)
RECIPES = (
    recipe("Oak log", "Oak planks", (4,), 4),
    recipe("Stone", "Stone bricks", SQUARE, 4),
    recipe("Copper ingot", "Block of copper", FULL_GRID),
    recipe("Birch log", "Birch planks", (4,), 4),
    recipe("Spruce log", "Spruce planks", (4,), 4),
    recipe("Brick", "Bricks", SQUARE),
    recipe("Sand", "Sandstone", SQUARE),
    recipe("Red sand", "Red sandstone", SQUARE),
    recipe("Snowball", "Snow block", SQUARE),
    recipe("Prismarine shard", "Prismarine", SQUARE),
    Recipe("Sea lantern", tuple(
        (slot, "Prismarine shard" if slot in (0, 2, 6, 8) else "Prismarine crystals")
        for slot in FULL_GRID
    ), 1),
    recipe("Nether quartz", "Block of quartz", SQUARE),
    recipe("Iron ingot", "Block of iron", FULL_GRID),
    recipe("Gold ingot", "Block of gold", FULL_GRID),
    recipe("Lapis lazuli", "Block of lapis lazuli", FULL_GRID),
    recipe("Andesite", "Polished andesite", SQUARE, 4),
)


def tint(rgb, factor):
    return tuple(min(255, int(channel * factor)) for channel in rgb)


def cube(draw, xy, size, color, highlight=False, thickness=None):
    x, y = xy
    rise = size // 2
    height = size if thickness is None else thickness
    edge = tint(color, 0.64)
    left, right = (x - size, y + rise), (x + size, y + rise)
    front = (x, y + size)
    bottom = (x, y + size + height)
    draw.polygon((left, front, bottom, (left[0], left[1] + height)), tint(color, 0.83), edge)
    draw.polygon((front, right, (right[0], right[1] + height), bottom), tint(color, 0.68), edge)
    draw.polygon(((x, y), right, front, left), tint(color, 1.16),
                 (255, 242, 174) if highlight else edge)


class App:
    def __init__(self):
        self.clock = appkit.Clock()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "voxelfx", "VOXEL")
        self.touch = appkit.open_touch(DEVICE_CONF, "voxel")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.project_no = -1; self.builds = 0
        self.order = appkit.Shuffle(len(PROJECTS), random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else None)
        self.hold = 0
        self.new_project()

    def new_project(self):
        self.project_no = self.order.next(); self.builds += 1               # (the builds in a random order)
        self.title, model, self.terrain = PROJECTS[self.project_no]
        blocks = model()
        self.plan = sorted(blocks.items(), key=lambda item: (item[0][2], sum(item[0][:2]), item[0]))
        self.bill = Counter(blocks.values())
        self.recipes = [recipe for recipe in RECIPES if recipe.material in self.bill]
        self.started = self.clock.now()
        self.previous = None
        self.background = self.draw_background()

    def anchor(self, x, y, z):
        return 251 + (x - y) * BLOCK, 252 + (x + y) * (BLOCK // 2) - z * BLOCK

    def draw_background(self):
        image = Image.new("RGB", (W, H), PAPER)
        d = ImageDraw.Draw(image)
        d.rounded_rectangle((18, 86, 566, 459), radius=18, fill=(218, 232, 196))
        d.rounded_rectangle((582, 86, 781, 459), radius=18, fill=(232, 224, 194))
        for x, y in sorted(((x, y) for x in range(-1, 10) for y in range(-1, 6)), key=sum):
            terrain = "water" if self.terrain == "creek" and 2 <= x <= 6 else self.terrain
            color = tint(TERRAIN[terrain], 0.92 + ((x * 11 + y * 7) % 5) * 0.035)
            cube(d, self.anchor(x, y, -1), BLOCK, color)
        d.text((27, 58), self.title, font=font(16, True), fill=SOFT_INK)
        d.text((777, 60), f"Build no. {self.builds}",
               font=font(13), fill=SOFT_INK, anchor="ra")
        return image

    def draw_recipe(self, d, recipe, filled):
        d.text((598, 105), "Crafting recipe", font=font(18, True), fill=INK)
        visible = dict(recipe.slots[:filled])
        for slot in range(9):
            x = 600 + slot % 3 * 33
            y = 166 + slot // 3 * 33
            d.rounded_rectangle((x, y, x + 29, y + 29), radius=4, fill=PAPER, outline=(203, 194, 162))
            if slot in visible:
                ingredient = visible[slot]
                thin = ingredient.endswith(" ingot") or ingredient == "Brick"
                cube(d, (x + 15, y + (8 if thin else 5)), 10, COLORS[ingredient],
                     thickness=4 if thin else None)
        d.line((706, 212, 725, 212), fill=SOFT_INK, width=2)
        d.polygon(((725, 207), (733, 212), (725, 217)), fill=SOFT_INK)
        if filled == len(recipe.slots):
            cube(d, (752, 194), 13, COLORS[recipe.material])
        output = f"{recipe.output} × {recipe.material}"
        output_font = font(15, True)
        if output_font.getlength(output) > 175:
            output_font = font(13, True)
        d.text((598, 281), output, font=output_font, fill=INK)
        batches = (self.bill[recipe.material] + recipe.output - 1) // recipe.output
        d.text((598, 307), f"Batches needed: {batches}", font=font(13), fill=SOFT_INK)
        d.text((598, 336), "Ingredients for this build", font=font(13, True), fill=INK)
        for i, (ingredient, amount) in enumerate(Counter(name for _, name in recipe.slots).items()):
            y = 360 + i * 22
            d.rounded_rectangle((599, y + 3, 608, y + 12), radius=2, fill=COLORS[ingredient])
            d.text((614, y), f"{amount * batches} × {ingredient}", font=font(12), fill=SOFT_INK)

    def draw(self, recipe, filled, count, finished, minute):
        image = self.background.copy()
        d = ImageDraw.Draw(image)
        d.text((22, -6), time.strftime("%I:%M %p", minute).lstrip("0"), font=font(54, True), fill=INK)
        if recipe is not None:
            self.draw_recipe(d, recipe, filled)
        else:
            d.text((598, 105), "Build complete" if finished else "Building", font=font(18, True), fill=INK)
            placed = Counter(material for _, material in self.plan[:count])
            for i, (material, total) in enumerate(self.bill.items()):
                y = 148 + i * 40
                cube(d, (612, y), 11, COLORS[material])
                d.text((633, y), material, font=font(13, True), fill=INK)
                d.text((633, y + 20), f"{placed[material]} / {total}", font=font(13), fill=SOFT_INK)
            d.text((598, 344), f"{count} / {len(self.plan)} blocks", font=font(15, True), fill=INK)
            d.rounded_rectangle((598, 373, 765, 383), radius=5, fill=PAPER)
            if count:
                end = 598 + max(4, round(167 * count / len(self.plan)))
                d.rounded_rectangle((598, 373, end, 383), radius=5, fill=(100, 145, 108))
        latest = self.plan[count - 1][0] if count and not finished else None
        for pos, material in sorted(self.plan[:count], key=lambda item: sum(item[0])):
            cube(d, self.anchor(*pos), BLOCK, COLORS[material], pos == latest)
        self.image = image
        self.fx.page(image)
        if self.hold:
            self.paint_hold()

    def step(self, dt):
        elapsed = self.clock.now() - self.started
        crafting = len(self.recipes) * RECIPE_SECONDS
        building = len(self.plan) / 5
        if elapsed >= crafting + building + FINISHED_SECONDS:
            self.new_project()
            elapsed = 0
        recipe = None
        filled = count = 0
        finished = False
        if elapsed < crafting:
            recipe = self.recipes[int(elapsed / RECIPE_SECONDS)]
            filled = min(len(recipe.slots), int((elapsed % RECIPE_SECONDS) * 3))
        else:
            finished = elapsed >= crafting + building
            count = len(self.plan) if finished else int((elapsed - crafting) * 5)
        minute = time.localtime(self.clock.wall())
        key = (recipe, filled, count, finished, minute.tm_hour, minute.tm_min)
        if key != self.previous:
            self.draw(recipe, filled, count, finished, minute)
            self.previous = key

    def paint_hold(self):
        self.fx.blit(appkit.hold_bar(self.image, HOLD, self.hold), HOLD[0], HOLD[1], to_screen=True)

    def draw_hold(self, fraction):
        if fraction != self.hold:
            self.hold = fraction
            self.paint_hold()

    def settings(self):
        def next_build():
            self.new_project()

        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("next", lambda: "Skip to next build", next_build)],
                             PICKER, DEVICE, ACCENT, INK)
        self.previous = None

    def run(self):
        self.step(0)
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS,
                              self.step, self.settings, self.draw_hold)


if __name__ == "__main__":
    try:
        App().run()
    except KeyboardInterrupt:
        pass
