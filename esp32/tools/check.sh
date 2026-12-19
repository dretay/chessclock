#!/bin/sh
# Every app as the firmware draws it, checked on this Mac (host/host.c), and a picture of the panel from each.
#   tools/check.sh [SECS]      -> build-host/shots/APP.png
set -e
cd "$(dirname "$0")/.."
KIDS=$(sed -nE 's/^set\(KIDS_APPS (.*)\)$/\1/p' apps.cmake)
TRIPS=$(sed -nE 's/^set\(COUNTDOWN_APPS (.*)\)$/\1/p' apps.cmake)
B=build-host; mkdir -p $B/shots
python3 ../apps/antfarm/c/make_facts.py >/dev/null
"$(cd .. && pwd)/.venv/bin/python" tools/make_assets.py $B/assets.bin 0x870000 $KIDS $TRIPS
cmake -S host -B $B -G Ninja >/dev/null
ninja -C $B | grep -E 'error|FAILED' || true
(for a in $KIDS; do echo "$a $a"; done; for a in $TRIPS; do echo "countdown $a"; done) |
    xargs -P 3 -n 2 sh -c "ASAN_OPTIONS=detect_leaks=0 $B/\$0 \$1 ${1:-20} $B/shots/\$1.ppm $B/assets.bin >$B/shots/\$1.log 2>&1 && tail -1 $B/shots/\$1.log || { echo \"\$1: FAILED\"; grep -vE '^ +#[1-9][0-9]' $B/shots/\$1.log | head -12; exit 1; }"
# Settings by touch, in a countdown and a kids' app: NAME, APP, the taps after a press held at 2 s, what the log must say
by_touch() {
    P=countdown; case " $KIDS " in *" $2 "*) P=$2 ;; esac
    HOLD=2 TAPS="$3" ASAN_OPTIONS=detect_leaks=0 $B/$P $2 ${SECS:-12} $B/shots/$1.ppm $B/assets.bin >$B/shots/$1.log 2>&1 &&
        grep -q "$4" $B/shots/$1.log && echo "$1: ok" || { echo "$1: FAILED"; tail -5 $B/shots/$1.log; exit 1; }
}
by_touch settings cruise "" "press at"
by_touch settings-apps cruise "6,306,41" "cruise: ok"
by_touch settings-apps-choose cruise "6,306,41 8,400,160" "starts castle"
by_touch settings-apps-back cruise "6,306,41 8,710,40" "cruise: ok"
by_touch settings-device cruise "6,560,430" "cruise: ok"
by_touch kids-settings aquarium "" "aquarium: ok"
# WiFi from Device settings, its password typed (quickly: 0.3 s a key), in a kids' app and in a countdown
TYPED="8.5,742,230 8.8,96,296 9.1,172,296 9.4,172,296 9.7,134,230 10,666,230 10.3,286,230 10.6,248,296"
SECS=10.9 by_touch wifi-keyboard aquarium "5,400,234 6,470,358 7.6,400,126 $TYPED" "aquarium: ok"
SECS=15 by_touch wifi-joined aquarium "5,400,234 6,470,358 7.6,400,126 $TYPED 11.2,705,436" "joins Home network with 'password'"
SECS=9 by_touch wifi-countdown cruise "5,560,430 7,470,358" "cruise: ok"
# the screens between countdowns (a tap brings the next): with the data tools/check_fetch.sh got, if it has been run, else the examples
for a in $TRIPS; do
    D=$B/fetched/c/$a; [ -d $D ] || D=
    env ${D:+DATA=$D} TAPS="3,400,300" ASAN_OPTIONS=detect_leaks=0 $B/countdown $a 12 $B/shots/screen-$a.ppm $B/assets.bin >$B/shots/screen-$a.log 2>&1 &&
        grep -qE '^(board|map|weather):|following|ok:' $B/shots/screen-$a.log && echo "screen-$a: ok" || { echo "screen-$a: FAILED"; grep -vE '^ +#[1-9][0-9]' $B/shots/screen-$a.log | head; exit 1; }
done
# updates: the page, an install, off at night; a new firmware waiting for its pictures
UPDATE=0.2.0 SECS=9 by_touch updates aquarium "5,400,234 6,470,358 7,688,40" "aquarium: ok"
UPDATE=0.2.0 SECS=12 by_touch updates-install aquarium "5,400,234 6,470,358 7,688,40 9,400,247" "installs 0.2.0"
SECS=10 by_touch updates-off cruise "5,560,430 7,470,358 8,688,40 9,660,354" "device: AUTO_UPDATE=off"
UNFINISHED=1 ASAN_OPTIONS=detect_leaks=0 $B/countdown cruise 4 $B/shots/updates-unfinished.ppm $B/assets.bin >$B/shots/updates-unfinished.log 2>&1 && echo "updates-unfinished: ok" || { echo "updates-unfinished: FAILED"; exit 1; }
# the web remote: Settings by a finger held from afar; the live controls: the fireworks twice (each time they're asked for), midnight
far() { REMOTE="$3" ASAN_OPTIONS=detect_leaks=0 $B/countdown $2 12 $B/shots/$1.ppm $B/assets.bin >$B/shots/$1.log 2>&1 || { echo "$1: FAILED"; exit 1; }; }
far remote-hold cruise "3 down 400 240;6 up 400 240;7 tap 1 1;7 down 900 10"
grep -q "press at" $B/shots/remote-hold.log && [ "$(grep -c refused $B/shots/remote-hold.log)" = 2 ] && echo "remote-hold: ok" || { echo "remote-hold: FAILED"; exit 1; }
M=1797627600000
far remote-live castle "2 live {\"hour\":23,\"stay\":true,\"fireworks\":0};4 live {\"hour\":23,\"stay\":true,\"fireworks\":${M}};11 live {\"hour\":23,\"stay\":true,\"fireworks\":$((M + 7000))}"
far remote-live-once castle "2 live {\"hour\":23,\"stay\":true,\"fireworks\":0};4 live {\"hour\":23,\"stay\":true,\"fireworks\":${M}}"
cmp -s $B/shots/remote-live.ppm $B/shots/remote-live-once.ppm && { echo "remote-live: FAILED: the second fireworks didn't go up"; exit 1; } || echo "remote-live: ok"
# MagicBand+: the advertisements, against the frame's (magicband.py)
for c in opening blue red finale rainbow green-comet crossfade; do for v in "" preview; do
    A=$($B/update band $c $v); P=$(python3 -B -c "import sys; sys.path.insert(0, '../apps/countdown'); import magicband as m; print(m.advertisement('$c', preview=bool('$v')).hex())")
    [ "$A" = "$P" ] || { echo "band $c $v: FAILED: $A, not $P"; exit 1; }
done; done; echo "bands: ok"
for f in $B/shots/*.ppm; do sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null 2>&1 || true; done
