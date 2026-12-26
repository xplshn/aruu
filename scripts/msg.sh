#!/bin/sh
# msg.sh -l "LOCALE..." -o OUT header|source FILE.msg
# msg.sh -l "LOCALE..." -o OUT catalog LOCALE FILE.msg...
#
# what msg.awk makes of .msg files. -l names the locales besides en-us. OUT is replaced by rename, never written
# over (a catalog may be mapped), and left alone when nothing in it changed
set -eu
here=$(dirname "$0")
locales=
out=
while getopts l:o: option; do
	case $option in
	l) locales=$OPTARG ;;
	o) out=$OPTARG ;;
	*) exit 2 ;;
	esac
done
shift $((OPTIND - 1))
[ -n "$out" ] && [ $# -ge 2 ] || { echo "usage: msg.sh -l locales -o out header|source|catalog ..." >&2; exit 2; }
mode=$1
shift

mkdir -p "$(dirname "$out")"
tmp=$out.$$.tmp
trap 'rm -f "${tmp:?}" "${tmp:?}.lines"' EXIT
# names are compared byte by byte, as strcmp does
export LC_ALL=C
case $mode in
header | source)
	awk -f "$here/msg.awk" -v mode="$mode" -v locales="$locales" "$@" > "$tmp"
	;;
catalog)
	want=$1
	shift
	awk -f "$here/msg.awk" -v mode=catalog -v want="$want" -v locales="$locales" "$@" > "$tmp.lines"
	tab=$(printf '\t')
	# a name and its text, each ended by a zero byte: written by printf, as not every tr maps to one
	sort "$tmp.lines" | while IFS=$tab read -r name text; do
		printf '%s\000%s\000' "$name" "$text"
	done > "$tmp"
	;;
*)
	echo "msg.sh: no mode $mode" >&2
	exit 2
	;;
esac
cmp -s "$tmp" "$out" 2> /dev/null || mv "$tmp" "$out"
