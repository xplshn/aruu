#!/bin/sh
# touch.sh TOUCH: the two ways a time is written come to the same file time
touch=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$touch" ] || { echo "touch.sh: $1 is not a program" >&2; exit 2; }
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
failed=0

fail() {
	echo "touch test: $*" >&2
	failed=1
}

# same A B: neither file is newer than the other
same() { [ ! "$1" -nt "$2" ] && [ ! "$2" -nt "$1" ]; }

# a zone east of utc, so that a Z read as local time shows
TZ=UTC-3 "$touch" -d 2030-01-01T00:00:00Z zulu || fail "-d with Z"
TZ=UTC0 "$touch" -t 203001010000 digits || fail "-t"
same zulu digits || fail "-d with Z is not the time in utc"
TZ=UTC0 "$touch" -d "2030-01-01 00:00:00" space || fail "-d with a space"
same space digits || fail "-d with a space is another time"
TZ=UTC0 "$touch" -d 2030-01-01T00:00:00.100Z early || fail "-d with a fraction"
TZ=UTC0 "$touch" -d 2030-01-01T00:00:00,200Z late || fail "-d with a comma"
[ late -nt early ] || fail "the fraction is lost"
for bad in 2030-01-01 2030-01-01T00:00 2030-01-01T00:00:00+03 2030-01-01T00:00:00.Z; do
	"$touch" -d "$bad" bad 2>/dev/null && fail "-d $bad is taken"
done
exit "$failed"
