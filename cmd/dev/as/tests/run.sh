#!/bin/sh
# usage: sh run.sh AS [-w]
# assembles the .s files here and compares code and relocations with the .want
# file of each, those named *32.s for i386. -w writes the .want files, with a reference assembler as AS
as=${1:?usage: sh run.sh AS [-w]}
cd "$(dirname "$0")" || exit 1
command -v objcopy >/dev/null && command -v objdump >/dev/null || {
	echo "as tests: skipped, no objcopy and objdump"
	exit 0
}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "${tmp:?}"' EXIT

listing() {
	objcopy -O binary --only-section=.text "$1" "$tmp/text" || return 1
	od -An -v -tx1 "$tmp/text"
	objdump -r "$1" | awk '$2 ~ /^R_/ { sub(/REX_GOTPCRELX|GOTPCRELX/, "GOTPCREL", $2); print $1, $2, $3 }' | sort
}

status=0
for s in *.s; do
	name=${s%.s}
	case $name in *32) flags=--32 ;; *) flags= ;; esac
	if ! "$as" $flags -o "$tmp/$name.o" "$s" || ! listing "$tmp/$name.o" >"$tmp/$name.got"; then
		echo "$name: does not assemble"
		status=1
	elif [ "$2" = -w ]; then
		cp "$tmp/$name.got" "$name.want"
	elif ! cmp -s "$tmp/$name.got" "$name.want"; then
		echo "$name: differs"
		diff "$name.want" "$tmp/$name.got" | head -10
		status=1
	else
		echo "$name: ok"
	fi
done
exit $status
