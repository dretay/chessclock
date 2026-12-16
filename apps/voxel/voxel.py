"""An automated crafting demonstration and isometric block-building show."""
from collections import Counter
from dataclasses import dataclass
import ctypes as ct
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
FPS = 20
RECIPE_SECONDS = 6
FINISHED_SECONDS = 10
HOLD = (26, 91, 186, 94)
INK = "#fff7e8"
SOFT_INK = "#c4cdca"
GOLD = "#ffc479"
PAPER = "#141a1c"
ACCENT = (183, 218, 158)

# Order of the material and terrain enums in fx/voxelfx.h.
MATERIALS = (
    "Oak log", "Oak planks", "Stone", "Stone bricks",
    "Copper ingot", "Block of copper", "Birch log", "Birch planks",
    "Spruce log", "Spruce planks", "Brick", "Bricks",
    "Sand", "Sandstone", "Red sand", "Red sandstone",
    "Snowball", "Snow block", "Prismarine shard", "Prismarine crystals",
    "Prismarine", "Sea lantern", "Nether quartz", "Block of quartz",
    "Iron ingot", "Block of iron", "Gold ingot", "Block of gold",
    "Lapis lazuli", "Block of lapis lazuli", "Andesite", "Polished andesite",
    "Grass",
)
TERRAIN = ("grass", "desert", "snow", "water", "creek")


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
        self.render = self.fx.f
        self.render.voxel_bench.argtypes = [ct.c_void_p, ct.c_char_p, ct.c_int]
        self.render.voxel_model.argtypes = [ct.c_void_p, ct.c_int, ct.c_void_p, ct.c_int, ct.c_int, ct.c_int]
        self.render.voxel_place.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_int, ct.c_void_p]
        for func in (self.render.voxel_model, self.render.voxel_place, self.render.voxel_icon):
            func.restype = None
        self.render.voxel_icon.argtypes = [ct.c_void_p] + [ct.c_int] * 4
        with open(os.path.join(HERE, "fx", "bench.bin"), "rb") as f:
            bench = f.read()
        self.background = ct.create_string_buffer(W * H * 4)
        if self.render.voxel_bench(self.background, bench, len(bench)):
            raise ValueError("Could not initialize workbench")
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
        self.previous = self.scene_key = None
        self.blocks = (ct.c_int * (4 * len(self.plan)))(
            *(n for pos, name in self.plan for n in (*pos, MATERIALS.index(name))))

    def scene(self, recipe, count, lift):
        key = (len(self.plan) if recipe else count, lift >= 0)
        if key != self.scene_key:
            self.base = ct.create_string_buffer(self.background.raw, W * H * 4)
            self.render.voxel_model(self.base, TERRAIN.index(self.terrain), self.blocks, len(self.plan), *key)
            self.scene_key = key
        pixels = ct.create_string_buffer(self.base.raw, W * H * 4)
        if lift >= 0:
            self.render.voxel_place(pixels, None, lift, None)
        return Image.frombytes("RGB", (W, H), pixels.raw, "raw", "BGRX")

    def icon(self, x, y, size, material):
        pixels = ct.create_string_buffer(W * 4 * 48)
        self.render.voxel_icon(pixels, size, 0, size, MATERIALS.index(material))
        img = Image.frombytes("RGB", (size * 2, size * 2), pixels.raw, "raw", "BGRX", W * 4)
        mask = img.convert("L").point(lambda value: 255 if value else 0)
        self.image.paste(img, (x - size, y), mask)

    def draw_recipe(self, d, recipe, filled):
        d.text((598, 34), "Crafting recipe", font=font(18, True), fill=INK)
        visible = dict(recipe.slots[:filled])
        for slot in range(9):
            x, y = 598 + slot % 3 * 40, 100 + slot // 3 * 40
            d.rounded_rectangle((x, y, x + 35, y + 35), radius=5, fill=PAPER, outline="#475354")
            if slot in visible:
                ingredient = visible[slot]
                thin = ingredient.endswith(" ingot") or ingredient == "Brick"
                self.icon(x + 18, y + (9 if thin else 5), 13, ingredient)
        d.line((721, 158, 733, 158), fill=GOLD, width=2)
        d.polygon(((733, 153), (741, 158), (733, 163)), fill=GOLD)
        if filled == len(recipe.slots):
            self.icon(763, 140, 18, recipe.material)
        output = f"{recipe.output} × {recipe.material}"
        output_font = font(15, True)
        if output_font.getlength(output) > 175:
            output_font = font(13, True)
        d.text((598, 238), output, font=output_font, fill=INK)
        batches = (self.bill[recipe.material] + recipe.output - 1) // recipe.output
        d.text((598, 265), f"Batches needed: {batches}", font=font(13), fill=SOFT_INK)
        d.text((598, 305), "FOR THIS BUILD", font=font(11, True), fill=GOLD)
        for i, (ingredient, amount) in enumerate(Counter(name for _, name in recipe.slots).items()):
            y = 327 + i * 22
            self.icon(606, y, 8, ingredient)
            d.text((622, y), f"{amount * batches} × {ingredient}", font=font(13), fill=SOFT_INK)
        d.text((598, 400), f"Recipe {self.recipes.index(recipe) + 1} of {len(self.recipes)}",
               font=font(15, True), fill=INK)
        d.text((598, 430), "Model preview", font=font(13), fill=SOFT_INK)

    def draw(self, recipe, filled, count, finished, lift, minute):
        self.image = self.scene(recipe, count, lift)
        d = ImageDraw.Draw(self.image)
        d.text((22, -6), time.strftime("%I:%M %p", minute).lstrip("0"), font=font(54, True), fill=INK)
        d.text((25, 61), self.title, font=font(16, True), fill=INK)
        d.text((598, 15), f"BUILD   {self.builds:03d}", font=font(11, True), fill=GOLD)
        if recipe is not None:
            self.draw_recipe(d, recipe, filled)
        else:
            d.text((598, 34), "Build complete" if finished else "Building", font=font(18, True), fill=INK)
            placed = Counter(material for _, material in self.plan[:count])
            for i, (material, total) in enumerate(self.bill.items()):
                y = 101 + i * 54
                self.icon(614, y + 3, 15, material)
                size = 12 if font(13, True).getlength(material) > 149 else 13
                d.text((640, y), material, font=font(size, True), fill=INK)
                d.text((640, y + 20), f"{placed[material]} / {total}", font=font(13), fill=SOFT_INK)
            d.text((598, 400), f"{count} / {len(self.plan)} blocks", font=font(15, True), fill=INK)
            d.rounded_rectangle((598, 434, 778, 442), radius=4, fill="#3a4241")
            if count:
                end = 598 + max(4, round(180 * count / len(self.plan)))
                d.rounded_rectangle((598, 434, end, 442), radius=4, fill=GOLD)
        self.fx.page(self.image)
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
            count = len(self.plan) if finished else 1 + int((elapsed - crafting) * 5)
        minute = time.localtime(self.clock.wall())
        phase = (elapsed - crafting) * 5 - (count - 1)
        lift = -1 if recipe or finished else max(0, round(13 - 23 * phase * phase))
        key = (recipe, filled, count, finished, minute.tm_hour, minute.tm_min, lift)
        if key != self.previous:
            self.draw(recipe, filled, count, finished, lift, minute)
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
                             PICKER, DEVICE, ACCENT, (35, 57, 51))
        self.previous = self.scene_key = None

    def run(self):
        self.step(0)
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS,
                              self.step, self.settings, self.draw_hold)


if __name__ == "__main__":
    try:
        App().run()
    except KeyboardInterrupt:
        pass
