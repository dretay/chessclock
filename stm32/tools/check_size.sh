#!/bin/sh
# check_size.sh FILE MAX: fail (and remove FILE) if it's bigger than MAX bytes. The cruise firmware must stay
# under 128 KB: the flash above it holds the cards (src/cruise/cruise_mem.h).
n=$(wc -c < "$1")
[ "$n" -le "$2" ] && exit 0
echo "$1 is $n bytes, over $2: it would overwrite the flash pack" >&2
rm -f "$1"
exit 1
