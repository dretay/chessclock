#!/bin/sh
# A countdown app's background job (the runtime's, for any app whose screens fetch something: an app's
# own service is `exec ../countdown/screens.sh`): the fetchers its screens need (ride waits, the
# weather, the ships' schedules), each run once when it's due, one at a time (each a Python for a few
# seconds: the countdown and WiFi leave little memory), as often as its type says (screens.py) or as
# the fetcher itself asks (fetchlib.next_run: the ride waits hourly while the park's closed, the ships
# when the next one's due); after a failure, a minute, doubling, up to 15. With no WiFi in the kernel
# it just sleeps.
#
# On the 32 MB board a fetch beside the countdown means swapping, so this keeps out of its way:
# - nothing until the countdown has drawn its first picture: it writes the list of fetchers its
#   (switched-on) screens need, $NOTES/plan, then (and again when its settings change); after 3 minutes
#   without one (an older runtime, the countdown not starting), it's worked out here (screens.py --plan)
# - no Python while there's no network: a default route, a DNS server and a clock past 2023 (checked
#   with shell built-ins; the clock: TLS needs it)
# - the fetchers run as modules, so they're loaded from their saved bytecode (__pycache__), not compiled
# Its own notes in /tmp (in memory, not on the card).
[ -d /sys/class/ieee80211 ] || [ -n "$APP_NETWORK" ] || exec sleep 2147483647   # (no WiFi: nothing to fetch with; APP_NETWORK: the previewer)
HERE=$(cd "$(dirname "$0")" && pwd)
NOTES=${TMPDIR:-/tmp}/screens-$(basename "$(pwd)")
mkdir -p "$NOTES"
rm -f "$NOTES/plan"                         # (the countdown writes it afresh once it has drawn)

i=0
while [ ! -f "$NOTES/plan" ] && [ $i -lt 90 ]; do sleep 2; i=$((i + 1)); done
[ -f "$NOTES/plan" ] || python3 -S "$HERE/screens.py" --plan > "$NOTES/plan"

# online: a default route, a nameserver and a believable clock (the previewer: always)
online() {
	[ -n "$APP_NETWORK" ] && return 0
	[ "$(date +%s)" -ge 1700000000 ] || return 1
	grep -q '^nameserver' /etc/resolv.conf 2>/dev/null || return 1
	while read -r _ dest _; do [ "$dest" = 00000000 ] && return 0; done < /proc/net/route
	return 1
}

# not online yet: until the message bus says there's a network, then the time (docs/system.md, "Events"), but a
# look at least every half minute; on a base system without it, every 5 seconds
wait_online() {
	command -v event >/dev/null || { sleep 5; return; }
	event wait net.up 30 && event wait time.synced 30 && sleep 2     # (both already, and still not: not a busy loop)
}

while true; do
	if ! online; then wait_online; continue; fi
	now=$(date +%s)
	while read -r name every path; do
		[ -n "$path" ] || continue
		due=$(cat "$NOTES/$name.due" 2>/dev/null || echo 0)
		[ "$now" -ge "$due" ] || continue
		online || break
		mod=${path%.py}; mod=${mod//\//.}            # (parks/waits.py: parks.waits)
		rm -f "$NOTES/$name.next"
		FETCH_NEXT=$NOTES/$name.next python3 -S -OO -u -c '
import sys, runpy
sys.path.insert(0, sys.argv[1]); mod = sys.argv[2]; sys.argv = sys.argv[2:]
runpy.run_module(mod, run_name="__main__", alter_sys=True)' "$HERE" "$mod" --once </dev/null
		rc=$?; now=$(date +%s)
		retry=$(cat "$NOTES/$name.retry" 2>/dev/null || echo 60)
		case $rc in
			0) next=$(cat "$NOTES/$name.next" 2>/dev/null || echo "$every")
			   echo $((now + next)) > "$NOTES/$name.due"; echo 60 > "$NOTES/$name.retry" ;;
			2) echo $((now + 30)) > "$NOTES/$name.due" ;;
			*) echo $((now + retry)) > "$NOTES/$name.due"; retry=$((retry * 2)); [ $retry -gt 900 ] && retry=900; echo $retry > "$NOTES/$name.retry" ;;
		esac
	done < "$NOTES/plan"
	sleep 30
done
