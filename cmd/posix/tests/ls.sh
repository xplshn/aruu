#!/bin/sh
# ls.sh LS: the blocks of -s, in both units, and the total of a directory
ls=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$ls" ] || { echo "ls.sh: $1 is not a program" >&2; exit 2; }
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
failed=0
fail() { echo "ls test: $*" >&2; failed=1; }
mkdir d && dd if=/dev/urandom of=d/f bs=1024 count=64 2> /dev/null || exit 2

set -- $("$ls" -ks d)
[ $# = 4 ] && [ "$1" = total ] && [ "$2" = "$3" ] && [ "$3" -gt 0 ] && [ "$4" = f ] || fail "-ks writes $*"
k=${3:-0}
set -- $("$ls" -s d)
[ "$2" = "$3" ] && [ "$3" = $((k * 2)) ] || fail "-s writes $*, -ks $k"
set -- $("$ls" -l d)
[ "$1" = total ] && [ "$2" = $((k * 2)) ] || fail "-l writes no total, it writes $*"
set -- $("$ls" -ks d/f)
[ "$*" = "$k d/f" ] || fail "-s of a file writes $*"
exit $failed
