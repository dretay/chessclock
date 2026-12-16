"""Original build plans, in (x, y, height) coordinates."""

from functools import partial
from itertools import product


def cabin():
    blocks = {}
    for x in range(7):
        for y in range(5):
            blocks[x, y, 0] = "Stone bricks"
            for z in range(1, 4):
                edge = x in (0, 6) or y in (0, 4)
                door = (x, y) == (3, 4) and z < 3
                window = (x, y, z) in ((1, 4, 2), (5, 4, 2), (6, 2, 2))
                if edge and not (door or window):
                    blocks[x, y, z] = "Oak planks"
    for x in range(7):
        for y in range(5):
            roof = 4 + min(y, 4 - y)
            if x in (0, 6):
                for z in range(4, roof):
                    blocks[x, y, z] = "Oak planks"
            blocks[x, y, roof] = "Block of copper"
    return blocks


def bridge():
    blocks = {(x, y, 2): "Oak planks" for x in range(9) for y in range(2, 5)}
    for x in (0, 1, 7, 8):
        for y in range(2, 5):
            blocks[x, y, 0] = "Stone bricks"
            blocks[x, y, 1] = "Stone bricks"
    for x in (0, 2, 4, 6, 8):
        for y in (2, 4):
            blocks[x, y, 3] = "Oak planks"
            blocks[x, y, 4] = "Block of copper"
    return blocks


def lookout():
    blocks = {}
    for x in range(5):
        for y in range(5):
            blocks[x, y, 0] = "Stone bricks"
            blocks[x, y, 5] = "Oak planks"
            if x in (0, 4) and y in (0, 4):
                for z in range(1, 5):
                    blocks[x, y, z] = "Stone bricks"
                blocks[x, y, 6] = "Block of copper"
    for x in range(1, 4):
        for y in (0, 4):
            blocks[x, y, 6] = "Oak planks"
    return blocks


def platform(blocks, xs, ys, z, material):
    blocks.update({(x, y, z): material for x in xs for y in ys})


def kiln():
    blocks = {}
    platform(blocks, range(1, 8), range(5), 0, "Stone bricks")
    for z in range(1, 5):
        for x in range(2, 7):
            for y in range(1, 4):
                if z == 4 or x in (2, 6) or y == 1 or (y == 3 and (x != 4 or z == 3)):
                    blocks[x, y, z] = "Bricks"
    for z in range(5, 8):
        blocks[3, 1, z] = "Bricks"
    blocks[3, 1, 8] = "Block of copper"
    return blocks


def desert_arch():
    blocks = {}
    for x in (1, 2, 6, 7):
        for z in range(5):
            blocks[x, 2, z] = "Sandstone"
    platform(blocks, range(2, 7), range(2, 4), 5, "Red sandstone")
    platform(blocks, range(3, 6), range(2, 4), 6, "Sandstone")
    blocks[4, 3, 7] = "Block of gold"
    return blocks


def snow_shelter():
    blocks = {}
    for z, inset in enumerate((0, 0, 0, 1, 2)):
        for x in range(1 + inset, 8 - inset):
            for y in range(inset, 5 - inset):
                boundary = x in (1 + inset, 7 - inset) or y in (inset, 4 - inset)
                entry = y == 4 and x in (3, 4) and z in (1, 2)
                if (boundary or z in (0, 4)) and not entry:
                    blocks[x, y, z] = "Snow block"
    # Tie the stepped snow roof into the side walls.
    for x in (1, 3, 5, 7):
        blocks[x, 2, 3] = "Snow block"
    for x in (2, 5):
        blocks[x, 4, 2] = "Sea lantern"
    return blocks


def lighthouse():
    blocks = {}
    platform(blocks, range(1, 6), range(5), 0, "Prismarine")
    for z in range(1, 7):
        material = "Bricks" if z in (2, 4) else "Block of quartz"
        for x in range(2, 5):
            for y in range(1, 4):
                if (x, y) != (3, 2):
                    blocks[x, y, z] = material
    platform(blocks, range(2, 5), range(1, 4), 7, "Sea lantern")
    platform(blocks, range(1, 6), range(5), 8, "Bricks")
    return blocks


def mosaic():
    blocks = {}
    for x in range(1, 8):
        for y in range(5):
            dx, dy = abs(x - 4), abs(y - 2)
            if dx + dy == 0:
                material = "Block of gold"
            elif dx + dy <= 2:
                material = "Block of lapis lazuli"
            elif dx == 3 or dy == 2:
                material = "Polished andesite"
            else:
                material = "Block of quartz"
            blocks[x, y, 0] = material
    for x in (1, 7):
        for y in (0, 4):
            blocks[x, y, 1] = "Polished andesite"
            blocks[x, y, 2] = "Block of gold"
    return blocks


def dock():
    blocks = {}
    for x in (0, 3, 6):
        for y in (1, 3):
            for z in range(2):
                blocks[x, y, z] = "Prismarine"
            blocks[x, y, 3] = "Spruce planks"
            blocks[x, y, 4] = "Sea lantern"
    platform(blocks, range(7), range(1, 4), 2, "Spruce planks")
    platform(blocks, range(6, 9), range(5), 2, "Spruce planks")
    return blocks


def observatory():
    blocks = {}
    platform(blocks, range(1, 8), range(5), 0, "Polished andesite")
    for x in range(2, 7):
        for y in range(5):
            for z in (1, 2):
                if (x in (2, 6) or y in (0, 4)) and (x, y) != (4, 4):
                    blocks[x, y, z] = "Block of quartz"
    platform(blocks, range(2, 7), range(5), 3, "Block of lapis lazuli")
    platform(blocks, range(3, 6), range(1, 4), 4, "Block of lapis lazuli")
    for x in range(4, 8):
        if x > 4:
            blocks[x, 2, x] = "Block of iron"
        blocks[x, 2, x + 1] = "Block of iron"
    blocks[8, 2, 8] = "Block of gold"
    return blocks


def windmill():
    blocks = {}
    platform(blocks, range(2, 7), range(5), 0, "Stone bricks")
    for z in range(1, 6):
        platform(blocks, range(3, 6), range(1, 4), z, "Birch planks")
    platform(blocks, range(3, 6), range(1, 4), 6, "Spruce planks")
    for offset in range(-3, 4):
        blocks[4 + offset, 4, 5] = "Block of iron"
        blocks[4, 4, 5 + offset] = "Block of iron"
    blocks[4, 5, 5] = "Spruce planks"
    return blocks


def pavilion():
    blocks = {}
    platform(blocks, range(1, 8), range(5), 0, "Birch planks")
    platform(blocks, range(2, 7), range(1, 4), 4, "Birch planks")
    platform(blocks, range(3, 6), range(1, 4), 5, "Block of copper")
    for x in (2, 6):
        for y in (1, 3):
            for z in (1, 2, 3):
                blocks[x, y, z] = "Spruce planks"
    for x in (2, 4, 6):
        blocks[x, 4, 2] = "Sea lantern"
        blocks[x, 4, 3] = "Spruce planks"
        blocks[x, 4, 4] = "Birch planks"
    return blocks


def rail_depot():
    blocks = {}
    for x in range(9):
        for y in (1, 3):
            blocks[x, y, 0] = "Block of iron"
        if x % 2 == 0:
            blocks[x, 2, 0] = "Spruce planks"
    platform(blocks, range(1, 8), range(4, 6), 0, "Bricks")
    platform(blocks, range(1, 8), range(4, 6), 4, "Spruce planks")
    for x in (1, 4, 7):
        for z in (1, 2, 3):
            blocks[x, 5, z] = "Bricks"
        blocks[x, 4, 3] = "Sea lantern"
    return blocks


def fountain():
    blocks = {}
    platform(blocks, range(1, 8), range(5), 0, "Prismarine")
    for x in range(1, 8):
        for y in range(5):
            if x in (1, 7) or y in (0, 4):
                blocks[x, y, 1] = "Block of quartz"
    for z in (1, 2, 3):
        blocks[4, 2, z] = "Prismarine"
    for x, y in ((3, 2), (4, 1), (4, 2), (4, 3), (5, 2)):
        blocks[x, y, 4] = "Block of quartz"
    blocks[4, 2, 5] = "Sea lantern"
    return blocks


def beacon():
    blocks = {}
    for z in range(3):
        platform(blocks, range(1 + z, 8 - z), range(z, 5 - z), z, "Red sandstone")
    for z in range(3, 7):
        blocks[4, 2, z] = "Sandstone"
    for x, y in ((3, 2), (4, 1), (4, 3), (5, 2)):
        blocks[x, y, 6] = "Block of gold"
    blocks[4, 2, 7] = "Sea lantern"
    return blocks


HANDCRAFTED = (
    ("Copper-roof cabin", cabin, "grass"),
    ("Lantern dock", dock, "water"),
    ("Desert arch", desert_arch, "desert"),
    ("Brick kiln", kiln, "grass"),
    ("Snow shelter", snow_shelter, "snow"),
    ("Polar lighthouse", lighthouse, "snow"),
    ("Mosaic courtyard", mosaic, "grass"),
    ("Creek crossing", bridge, "creek"),
    ("Hilltop observatory", observatory, "grass"),
    ("Birch windmill", windmill, "grass"),
    ("Garden pavilion", pavilion, "grass"),
    ("Rail depot", rail_depot, "grass"),
    ("Quartz fountain", fountain, "grass"),
    ("Hilltop lookout", lookout, "grass"),
    ("Desert beacon", beacon, "desert"),
)


def signal_tower(blocks, w, d, h, base, wall, trim):
    tower_x = range(w // 2 - 1, w // 2 + 2)
    for z in range(1, h + 3):
        platform(blocks, tower_x, range(1, d - 1), z, wall)
    platform(blocks, range(1, w - 1), range(d), h + 3, base)
    blocks[w // 2, d // 2, h + 4] = trim


def canal_lock(blocks, w, d, h, base, wall, trim):
    for y in (0, d - 1):
        for z in range(1, h + 1):
            platform(blocks, range(w), (y,), z, wall)
    for y in range(1, d - 1):
        blocks[w // 2, y, 1] = trim
        blocks[w // 2, y, 2] = trim
    platform(blocks, (w // 2,), range(d), h + 1, base)


def terrace(blocks, w, d, h, base, wall, trim):
    for z in range(1, h + 1):
        inset = min(z, (w - 1) // 2)
        platform(blocks, range(inset, w - inset), range(d - 1), z, wall)
    for x in range(1, w - 1, 2):
        blocks[x, d - 1, 1] = trim
    blocks[w // 2, 0, h + 1] = trim


def gatehouse(blocks, w, d, h, base, wall, trim):
    for z in range(1, h + 3):
        platform(blocks, (0, 1, w - 2, w - 1), range(d), z, wall)
    platform(blocks, range(2, w - 2), range(d), h + 1, base)
    for x in (0, w - 1):
        for y in (0, d - 1):
            blocks[x, y, h + 3] = trim


def amphitheater(blocks, w, d, h, base, wall, trim):
    for y in range(1, d):
        rows = (y * h + d - 2) // (d - 1)
        for z in range(1, rows + 1):
            platform(blocks, range(w), (d - y,), z, wall)
    platform(blocks, range(1, w - 1), (0,), 1, trim)
    for x in (0, w - 1):
        blocks[x, 1, h + 1] = trim


def market(blocks, w, d, h, base, wall, trim):
    ends = (0, w - 1)
    for z in range(1, h + 2):
        platform(blocks, ends, (0, d - 1), z, wall)
    for x in range(w):
        material = base if x % 2 else trim
        platform(blocks, (x,), range(d), h + 2, material)
    for x in range(1, w - 1, 2):
        platform(blocks, (x,), (0,), 1, wall)


def aqueduct(blocks, w, d, h, base, wall, trim):
    pillars = (0, w // 2, w - 1)
    for z in range(1, h + 1):
        platform(blocks, pillars, range(1, d - 1), z, wall)
    platform(blocks, range(w), range(1, d - 1), h + 1, base)
    platform(blocks, range(w), (1, d - 2), h + 2, trim)


def library(blocks, w, d, h, base, wall, trim):
    for x in range(w):
        for z in range(1, h + 2):
            for y in range(d):
                wall_edge = y == 0 or x in (0, w - 1)
                front = y == d - 1 and (x % 2 == 0 or z == h + 1)
                if wall_edge or front:
                    blocks[x, y, z] = wall
    platform(blocks, range(w), range(d), h + 2, trim)
    platform(blocks, range(1, w - 1), (d // 2,), h + 3, base)


def hangar(blocks, w, d, h, base, wall, trim):
    for z in range(1, h + 1):
        platform(blocks, (0, w - 1), range(d), z, wall)
        platform(blocks, range(1, w - 1), (0,), z, wall)
    for x in range(w):
        roof = h + 1 + min(x, w - 1 - x, 2)
        platform(blocks, (x,), range(d), roof, trim)
        blocks[x, 0, roof - 1] = wall


def sundial(blocks, w, d, h, base, wall, trim):
    for x in range(w):
        blocks[x, d // 2, 0] = trim
    for y in range(d):
        blocks[w // 2, y, 0] = trim
    for z in range(1, h + 2):
        for x in range(w // 2, max(w // 2 + 1, w - z + 1)):
            blocks[x, d // 2, z] = wall
    blocks[w // 2, d // 2, h + 2] = trim


DESIGNS = (
    ("Signal tower", signal_tower),
    ("Canal lock", canal_lock),
    ("Stepped garden", terrace),
    ("Gatehouse", gatehouse),
    ("Amphitheater", amphitheater),
    ("Covered market", market),
    ("Aqueduct", aqueduct),
    ("Library", library),
    ("Hangar", hangar),
    ("Sundial", sundial),
)

# Foundation, structure, trim, terrain.
REGIONS = (
    ("Meadow", "Stone bricks", "Oak planks", "Block of copper", "grass"),
    ("Dune", "Sandstone", "Red sandstone", "Block of gold", "desert"),
    ("Alpine", "Polished andesite", "Spruce planks", "Snow block", "snow"),
    ("Harbor", "Prismarine", "Birch planks", "Sea lantern", "water"),
    ("Slate", "Block of quartz", "Block of lapis lazuli", "Block of iron", "grass"),
    ("Claybank", "Bricks", "Birch planks", "Red sandstone", "grass"),
)


def plan_variant(design, width, depth, height, materials):
    blocks = {}
    platform(blocks, range(width), range(depth), 0, materials[0])
    design(blocks, width, depth, height, *materials)
    return blocks


def rotation(handcrafted):
    """Interleave the handmade projects with each of the 300 distinct design/layout pairs."""
    layouts = tuple(product(range(5, 10), range(3, 6), (2, 3)))
    originals = iter(handcrafted)
    for batch, (width, depth, height) in enumerate(layouts):
        original = next(originals, None) if batch % 2 == 0 else None
        if original is not None:
            yield original
        for offset in range(len(DESIGNS)):
            index = (offset + batch * 3) % len(DESIGNS)
            name, design = DESIGNS[index]
            region, base, wall, trim, terrain = REGIONS[(index + batch) % len(REGIONS)]
            title = f"{region} {name.lower()} · {width}×{depth} · {'tall' if height == 3 else 'low'}"
            yield title, partial(plan_variant, design, width, depth, height, (base, wall, trim)), terrain
    yield from originals


PROJECTS = tuple(rotation(HANDCRAFTED))
