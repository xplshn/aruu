#!/bin/sh
# run.sh FSCK MKFS: every tests/NAME.sh against the fsck.ext4 and the mkfs.ext4 given, each in a directory of its
# own, a line "ok NAME" for each that passes. e2fsprogs is the judge of what the tools leave: without it the
# tests are skipped, and it says so
here=$(cd "$(dirname "$0")" && pwd)
fsck=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
mkfs=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
[ -x "$fsck" ] && [ -x "$mkfs" ] || { echo "run.sh: $1 and $2 must be programs" >&2; exit 2; }
for judge in e2fsck debugfs mke2fs; do
	command -v "$judge" > /dev/null 2>&1 || { echo "skip fsck.ext4 tests: $judge of e2fsprogs is not installed"; exit 0; }
done
work=$(mktemp -d) || exit 2
failed=0
for t in "$here"/*.sh; do
	name=${t##*/}
	name=${name%.sh}
	[ "$name" != run ] && [ "$name" != lib ] || continue
	dir=$work/$name
	mkdir -p "$dir"
	if (cd "$dir" && FSCK=$fsck MKFS=$mkfs LIB=$here/lib.sh sh -e "$t") > "$dir.out" 2>&1; then
		echo "ok $name"
	else
		echo "FAIL $name"
		tail -n 20 "$dir.out"
		failed=1
	fi
done
rm -rf "${work:?}"
exit $failed
