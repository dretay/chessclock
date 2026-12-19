#!/bin/sh
# The C fetchers (apps/countdown/c/fetch.c) against the Python ones, on the same pages: the same files out of both?
#   tools/check_fetch.sh        the pages from the last time (build-host/pages; the first time, or after deleting it: fetched,
#                               a few seconds apart: about 3 minutes)
set -e
cd "$(dirname "$0")/.."
B=build-host; P=$B/pages; PY=$(cd .. && pwd)/.venv/bin/python
mkdir -p $P; [ -f $P/now ] || date +%s > $P/now
NOW=$(cat $P/now); export NOW NET_PAGES=$P ASAN_OPTIONS=detect_leaks=0 TZ=America/New_York
ninja -C $B fetch | grep -E 'error|FAILED' || true
rm -rf $B/fetched; BAD=0
one() {
    mkdir -p $B/fetched/py/$2 $B/fetched/c/$2
    NOW=$NOW $PY host/record.py $1 $2 $B/fetched/py/$2 $P >$B/fetched/$2-py.log 2>&1 || true
    $B/fetch $1 ../apps/$2 $B/fetched/c/$2 >$B/fetched/$2-c.log 2>&1 || { tail -5 $B/fetched/$2-c.log; BAD=1; }
    T=$2; shift 2; echo "$T:"; $PY host/compare.py $B/fetched/py/$T $B/fetched/c/$T "$@" || BAD=1
}
for a in castle epcot universal; do one waits $a waits.json; done
for a in new-york-city backpacking; do one weather $a weather.json; done
one ships cruise schedule.json ports.json routes.json
exit $BAD
