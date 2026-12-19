#!/bin/sh
# run.sh NINQU: every tests/NAME.sh, each in a directory of its own, a line "ok NAME" for each that passes.
# a test writes its rules and files, then says what ninqu must make of them with the helpers of lib.sh
here=$(cd "$(dirname "$0")" && pwd)
ninqu=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$ninqu" ] || { echo "run.sh: $1 is not a program" >&2; exit 2; }
work=$(mktemp -d) || exit 2
failed=0
for t in "$here"/*.sh; do
	name=${t##*/}
	name=${name%.sh}
	[ "$name" != run ] && [ "$name" != lib ] || continue
	dir=$work/$name
	mkdir -p "$dir"
	if (cd "$dir" && NINQU=$ninqu LIB=$here/lib.sh sh -e "$t") > "$dir.out" 2>&1; then
		echo "ok $name"
	else
		echo "FAIL $name"
		tail -n 20 "$dir.out"
		failed=1
	fi
done
rm -rf "${work:?}"
exit $failed
