#!/usr/bin/env -S uv run -q python
"""The kit's fonts: DejaVu Sans and Sans Bold (the fonts the apps draw with on the board), cut down to the
characters the apps' words use, as C arrays (kit/fonts/dejavu.c) that both builds compile in: the Mac's
native build and the microcontroller's firmware, so their words look the same.

    kit/tools/make_fonts.py [FONTS_DIR]     (default: build/preview/fonts, or APP_FONTS)

About 30 KB a font, from 700 KB: what fits in an STM32's flash beside the firmware.
"""
import io, os, sys
from fontTools import subset
from fontTools.ttLib import TTFont

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
REPO = os.path.dirname(KIT)
# ASCII, and the punctuation the apps' words use (· between things, › on a button that opens a page, … cut short);
# and the chess pieces (U+2654..265F: the chess clock draws its pieces from them)
CHARS = [c for c in range(0x20, 0x7F)] + [0xB0, 0xB7, 0xBC, 0xBD, 0xD7, 0xE9, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2005, 0x2026, 0x203A, 0x263A] \
    + list(range(0x2654, 0x2660))


def cut(path):
    font = TTFont(path)
    opts = subset.Options()
    # kerning from the old 'kern' table, as Pillow's basic layout (FreeType) applies it on the board; without GPOS,
    # stb_truetype reads that table too
    opts.layout_features = []
    opts.drop_tables += ["GPOS", "GSUB", "GDEF", "MATH", "FFTM"]
    opts.legacy_kern = True
    opts.hinting = False                       # (stb_truetype doesn't hint: smaller without)
    opts.name_IDs = []
    opts.notdef_outline = True
    s = subset.Subsetter(opts); s.populate(unicodes=CHARS); s.subset(font)
    assert "kern" in font, "the kerning table didn't survive the cut"
    out = io.BytesIO(); font.save(out)
    return out.getvalue()


def c_array(name, data):
    rows = [", ".join("0x%02x" % b for b in data[i:i + 20]) for i in range(0, len(data), 20)]
    return "const unsigned char %s[%d] = {\n    %s\n};\nconst unsigned %s_len = %d;\n" % (name, len(data), ",\n    ".join(rows), name, len(data))


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("APP_FONTS") or os.path.join(REPO, "build", "preview", "fonts")
    regular, bold = cut(os.path.join(src, "DejaVuSans.ttf")), cut(os.path.join(src, "DejaVuSans-Bold.ttf"))
    out = os.path.join(KIT, "fonts", "dejavu.c")
    with open(out, "w") as f:
        f.write("/* DejaVu Sans and Sans Bold (Bitstream Vera license: see https://dejavu-fonts.github.io/License.html), cut down\n"
                " * to the characters the apps use. Made by kit/tools/make_fonts.py: don't edit. */\n")
        f.write(c_array("kit_font_regular", regular)); f.write(c_array("kit_font_bold", bold))
    print("%s: regular %d bytes, bold %d bytes" % (os.path.relpath(out, REPO), len(regular), len(bold)))


if __name__ == "__main__":
    main()
