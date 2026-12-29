#!/bin/sh
# Each app's pictures served from this Mac, for a board to fetch when another app is chosen, before any are published:
#   tools/serve_pictures.sh [v3|v1]       then, in the board's log (tools/log.sh): pictures http://THIS_MAC:8765/
# (`pictures off`: from the catalog again). They're checked against the ids the firmware was built knowing, so it's the
# build that's on the board that has to be served.
set -e
cd "$(dirname "$0")/.."
B=build-${1:-v3}; D=$B/served
[ -f $B/assets_id.h ] || { echo "no $B: tools/build.sh ${1:-v3}" >&2; exit 1; }
rm -rf $D; mkdir -p $D
sed -nE 's/.*\{ "([a-z0-9-]+)", "([0-9a-f]{12})[0-9a-f]{52}".*/\1 \2/p' $B/assets_id.h | while read app id; do
    ln -s ../packs/$app.bin $D/pictures-esp32p4-$app-$id.bin
done
IP=$(ipconfig getifaddr en0 2>/dev/null || ipconfig getifaddr en1 2>/dev/null || echo THIS_MAC)
echo "in the board's log: pictures http://$IP:8765/      (Ctrl-C stops this)"
exec python3 -m http.server 8765 --directory $D
