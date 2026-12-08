#!/bin/sh
# Regenerate the LVGL bitmap fonts in src/fonts/ from the repo's OFL fonts (assets/fonts, fetched by
# tools/setup.sh at the repo root). Needs node: npx downloads lv_font_conv from npm on first use.
# Not run yet: until src/fonts/font_card_150.c exists the firmware uses LVGL's built-in Montserrat 48.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
fonts="$here/../assets/fonts"
out="$here/src/fonts"
mkdir -p "$out"
conv() { # ttf size bpp symbols name
    npx --yes lv_font_conv@1.5.3 --font "$fonts/$1" --size "$2" --bpp "$3" --symbols "$4" \
        --format lvgl --no-compress --lv-include lvgl.h -o "$out/$5.c"
    echo "$5: ${2}px"
}
conv Arvo-Bold.ttf 150 4 "0123456789" font_card_150
conv Arvo-Bold.ttf 34 4 " 0123456789:ADEHIMNORSTUY-.adehimnorstuy!" font_label_34
