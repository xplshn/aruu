#!/bin/sh
# msg.sh -l "LOCALE..." -o OUT header|source FILE.msg
# msg.sh -l "LOCALE..." -o OUT catalog LOCALE FILE.msg...
# msg.sh say FILE.msg NAME [VALUE...]
#
# what msg.awk makes of .msg files. -l names the locales besides en-us. OUT is replaced by rename, never written
# over (a catalog may be mapped), and left alone when nothing in it changed. say prints one message in the locale in
# use, for a script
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
# the locale in use, chosen as msg_env chooses it (shared/libmsg/msg.c)
locale_in_use() {
	value=
	if [ -n "${LOCALE_FILE:-}" ]; then
		{ read -r value < "$LOCALE_FILE"; } 2> /dev/null || [ -n "$value" ] ||
			echo "msg.sh: $LOCALE_FILE: cannot read the locale of the session" >&2
	fi
	[ -n "$value" ] || value=${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}
	value=$(printf '%s' "${value%%[.@]*}" | tr 'ABCDEFGHIJKLMNOPQRSTUVWXYZ_' 'abcdefghijklmnopqrstuvwxyz-')
	case $value in
	'' | c | posix | en) echo en-us ;;
	es-ar) echo es-ar-sgo ;;
	*) printf '%s\n' "$value" ;;
	esac
}
if [ "${1:-}" = say ]; then
	[ $# -ge 3 ] || { echo "usage: msg.sh say file.msg name [value...]" >&2; exit 2; }
	shift
	want=$(locale_in_use)
	file=$1
	shift
	LC_ALL=C exec awk -v mode=say -v want="$want" -f "$here/msg.awk" "$file" "$@"
fi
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
