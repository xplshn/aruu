#!/bin/sh
# man.sh MAN TROFF DPOST TBL MDOC PIC EQN: pages are found by section, path and language, shown and searched
[ $# = 7 ] || { echo "usage: man.sh MAN TROFF DPOST TBL MDOC PIC EQN" >&2; exit 2; }
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
root=$(cd "$(dirname "$0")/../../.." && pwd)
mkdir -p "$T/bin" "$T/m/man1" "$T/m/man3" "$T/m/es/man1"
for p in "$@"; do
	ln -s "$(cd "$(dirname "$p")" && pwd)/$(basename "$p")" "$T/bin/$(basename "$p")"
done
export PATH="$T/bin:$PATH" MANPATH="$T/m" ROFF_FONTS="$root/share/roff/font" ROFF_MACROS="$root/share/roff/tmac"
unset MANWIDTH LC_ALL LC_MESSAGES LANG
failed=0

# check WANTED ARGS...: what man with ARGS writes holds WANTED
check() {
	want=$1
	shift
	got=$(man "$@" 2>&1)
	case $got in
	*"$want"*) ;;
	*) echo "man test: $*: wanted [$want], got [$got]" >&2; failed=1 ;;
	esac
}

# page FILE TITLE NAMELINE TEXT
page() {
	printf '.TH %s %s\n.SH NAME\n%s\n.SH DESCRIPTION\n%s\n' "$2" "${1##*.}" "$3" "$4" >"$T/m/$1"
}

page man1/frob.1 FROB 'frob, unfrob \- turn \fIthings\fP over' 'Frob turns them.'
page man3/frob.3 FROB 'frob \- the library of it' 'Call it.'
page es/man1/frob.1 FROB 'frob \- da vuelta las cosas' 'Las da vuelta.'
printf '.so man1/frob.1\n' >"$T/m/man1/unfrob.1"
page man1/packed.1 PACKED 'packed \- a page kept packed' 'Unpacked to be read.'
printf '.Dd today\n.Dt OTHER 1\n.Sh NAME\n.Nm other ,\n.Nm else\n.Nd written in other macros\n' >"$T/m/man1/other.1"

page man1/drawn.1 DRAWN 'drawn \- a page with a picture' 'Below.'
printf '.PS\nbox "boxed"\n.PE\n' >>"$T/m/man1/drawn.1"

page man1/table.1 TABLE 'table \- a page with one' 'Below.'
printf '.TS\nallbox tab(;);\nl l.\nleft;right\n.TE\n' >>"$T/m/man1/table.1"

page man1/summed.1 SUMMED 'summed \- a page with an equation' 'Below.'
printf '.EQ\nx = { a + b } over 2\n.EN\n' >>"$T/m/man1/summed.1"

check 'Frob turns them.' frob
check '─────' summed
check '│ left │ right │' table
check '│ boxed │' drawn
check 'Call it.' 3 frob
check 'Call it.' -s 3 frob
check 'Frob turns them.' unfrob
check 'Call it.' "$T/m/man3/frob.3"
check "$T/m/man1/frob.1" -w frob
check 'frob, unfrob(1) - turn things over' -f frob
check 'frob(3) - the library of it' -k LIBRARY
check 'other, else(1) - written in other macros' -k 'other macros'
check 'other, else - written in other macros' other
check 'no page of nothing' nothing
check 'nothing appropriate' -k xyzzy
said=$(man -k frob 2>&1 >/dev/null)
[ -z "$said" ] || { echo "man test: -k frob said [$said]" >&2; failed=1; }
export LANG=es_AR.UTF-8
check 'Las da vuelta.' frob
unset LANG
if command -v gzip >/dev/null; then
	gzip "$T/m/man1/packed.1"
	check 'Unpacked to be read.' packed
fi
man nothing 2>/dev/null && { echo 'man test: a missing page is a success' >&2; failed=1; }
MANPATH="$T/none:$T/m" check 'Call it.' 3 frob
exit $failed
