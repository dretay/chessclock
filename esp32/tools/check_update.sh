#!/bin/sh
# Updates, on this Mac with a key of its own: the firmware is published to a folder (tools/publish.py --out), then found, checked
# and installed from there by the board's own code (main/release.c); then everything that must be refused.
# Needs both builds (tools/build.sh v3 and v1).
set -e
cd "$(dirname "$0")/.."
PY=$(cd .. && pwd)/.venv/bin/python; B=$PWD/build-host; T=$B/update-test; U=$B/update; BAD=0
OPENSSL=${OPENSSL:-$(ls /opt/homebrew/opt/openssl@3/bin/openssl 2>/dev/null || echo openssl)}; export OPENSSL
ninja -C $B update | grep -E 'error|FAILED' || true
rm -rf $T; mkdir -p $T/flash
"$OPENSSL" genpkey -algorithm ed25519 -out $T/key.pem 2>/dev/null
$PY -W ignore tools/publish.py --out $T/pub --key $T/key.pem | tail -1
$PY -W ignore -c "import sys; sys.path.insert(0, '../tools/apps'); import pack; open('$T/keys','w').write('# test\n' + pack.public_key('$T/key.pem').hex() + ' test\n')"
export KEYS=$T/keys NET=1 ASAN_OPTIONS=detect_leaks=0
C=file://$T/pub/catalog.json
ok() { echo "  $1: ok"; }; no() { echo "  $1: FAILED ($2)"; BAD=1; }
want() { W=$1; shift; N=$1; shift; G=$("$@" 2>&1 | tail -1) || true; case "$G" in *"$W"*) ok "$N" ;; *) no "$N" "$G" ;; esac; }
old() { head -c 8847360 /dev/zero | tr '\0' '\377' > $T/flash/pics.bin; cp $T/old.bin $T/head; dd if=$T/head of=$T/flash/pics.bin conv=notrunc 2>/dev/null; }
# (what's there: the castle's pictures; the cruise's are installed, as when it's chosen)
cp build-v3/packs/castle.bin $T/old.bin
VERSION=$(cat VERSION); ID=$(sed -nE 's/.*\{ "cruise", "([0-9a-f]{64})".*/\1/p' build-v3/assets_id.h)
for R in v3 v1; do
    old; want "$VERSION" "finds it ($R)" $U find $C esp32p4-$R
    want installed "installs it ($R)" $U install $C esp32p4-$R $T/flash $ID
    cmp -s $T/flash/slot.bin build-$R/clock.bin && ok "  the firmware, byte for byte" || no "  the firmware" differs
    head -c "$(wc -c < build-v3/packs/cruise.bin)" $T/flash/pics.bin | cmp -s - build-v3/packs/cruise.bin && ok "  the pictures, byte for byte" || no "  the pictures" differ
done
# the power gone at any time: never half of one and half of the other, and then finished
for CUT in 0 1 2 200 500; do      # (the cruise's pictures: about 520 sectors)
    old; CUT=$CUT $U install $C esp32p4-v3 $T/flash $ID >/dev/null 2>&1 || true
    V=$($U valid $T/flash/pics.bin 2>/dev/null | tail -1)
    case "$CUT:$V" in 0:none|0:"$ID") no "cut after $CUT" "$V" ;; 0:*) ok "power cut after $CUT sectors: the old ones still" ;; *:none) ok "power cut after $CUT sectors: none valid" ;; *) no "cut after $CUT" "$V" ;; esac
done
want installed "and then finished" $U install $C esp32p4-v3 $T/flash $ID
want "$ID" "  valid" $U valid $T/flash/pics.bin
# refused
fresh() { rm -rf $T/x; cp -R $T/pub $T/x; sed -i '' "s|/update-test/pub/|/update-test/x/|g" $T/x/catalog.json; [ "${1:-}" = raw ] || resign; }
resign() { $PY -W ignore -c "import sys; sys.path.insert(0, '../tools/apps'); import pack; pack.sign('$T/x/catalog.json', {'id': '${ID_OF:-catalog}', 'name': 'x', 'version': '1', 'api': 0}, '${KEY:-$T/key.pem}')"; }
X=file://$T/x/catalog.json; F=$T/x/base-esp32p4-v3-$VERSION.bin
I="$U install $X esp32p4-v3 $T/flash $ID"
rm -f $T/flash/slot.bin
want "nothing's been published for this board" "another board" $U find $C pi0w
fresh raw; want "isn't the one that was signed" "a catalog changed after it was signed" $I
"$OPENSSL" genpkey -algorithm ed25519 -out $T/other.pem 2>/dev/null
KEY=$T/other.pem; fresh; want "not signed by a key trusted" "a catalog signed by another key" $I; KEY=
ID_OF=cruise; fresh; want "isn't the one that was signed" "another signed file as the catalog" $I; ID_OF=
fresh; printf 'x' | dd of=$F bs=1 seek=100000 conv=notrunc 2>/dev/null; want "isn't what was signed" "a firmware with a byte changed" $I
fresh; head -c 1000000 $F > $F.t; mv $F.t $F; want "isn't what was signed" "half a firmware" $I
fresh; printf 'more' >> $F; want "no: " "a firmware with more after it" $I
fresh; cp $T/x/base-esp32p4-v1-$VERSION.bin $F; cp $T/x/base-esp32p4-v1-$VERSION.bin.sig $F.sig; want "for another board" "the other chip's firmware" $I
fresh; sed -i '' "s/version $VERSION/version 9.9.9/" $F.sig; want "not signed by a key" "a statement that was changed" $I
fresh; sed -i '' "s/\"version\": \"$VERSION\"/\"version\": \"9.9.9\"/" $T/x/catalog.json; resign; want "not 9.9.9" "an old firmware called a new one" $I
[ ! -e $T/flash/slot.bin ] && ok "and none of those got into the slot" || no "the slot" "something was installed"
want "haven't been published" "pictures the catalog hasn't" $U install $C esp32p4-v3 $T/flash 0000000000000000000000000000000000000000000000000000000000000000
fresh; P=$(ls $T/x/pictures-esp32p4-cruise-*); printf 'x' | dd of=$P bs=1 seek=1000000 conv=notrunc 2>/dev/null; want "isn't right" "pictures with a byte changed" $I
want none "  and they aren't used" $U valid $T/flash/pics.bin
rm -rf $T/x $T/pub $T/flash $T/old.bin $T/head
[ $BAD = 0 ] && echo "updates: ok" || { echo "updates: FAILED"; exit 1; }
