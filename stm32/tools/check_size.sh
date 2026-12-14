#!/bin/sh
# check_size.sh FILE MAX: fail (and remove FILE) if it's bigger than MAX bytes. A countdown app's firmware must stay
# under 256 KB: the flash above it holds its flash pack; a kids' app under 512 KB, its files above (src/kids/kids_mem.h).
n=$(wc -c < "$1")
[ "$n" -le "$2" ] && exit 0
echo "$1 is $n bytes, over $2: it would overwrite what the flash keeps above it" >&2
rm -f "$1"
exit 1
