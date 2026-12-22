#!/bin/sh
# run.sh FSCK MKFS: the status of fsck.fat is the one of fsck(8): 0 clean, 1 repaired, 4 a fault left, 8 the check
# could not be made, 16 usage, and the bits together for several file systems. A lost cluster chain is the fault: -y clears
# it (there is no LOST.DIR to reconnect it to), -n and -p leave it
fsck=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
mkfs=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
[ -x "$fsck" ] && [ -x "$mkfs" ] || { echo "run.sh: $1 and $2 must be programs" >&2; exit 2; }
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2

fail() {
	echo "$*" >&2
	exit 1
}

# status WANT COMMAND...: the command says WANT
status() {
	want=$1
	shift
	"$@" > out 2>&1 && rc=0 || rc=$?
	[ "$rc" = "$want" ] || { cat out >&2; fail "$*: says $rc, not $want"; }
}

# lostimage OUT: a 16 MiB image with one cluster allocated that no file owns, in both FATs
lostimage() {
	cp clean.img "$1"
	for at in 522 17418; do
		printf '\377\377' | dd of="$1" bs=1 seek=$at conv=notrunc 2> /dev/null
	done
}

dd if=/dev/null of=clean.img bs=1M seek=16 2> /dev/null
"$mkfs" clean.img > /dev/null 2>&1 || fail "mkfs.fat"
status 0 "$fsck" -n clean.img
status 0 "$fsck" -pf clean.img
status 0 "$fsck" -y clean.img

lostimage a.img
cp a.img a.was
status 4 "$fsck" -n a.img
cmp a.img a.was || fail "-n changed the image"
status 4 "$fsck" -pf a.img
cmp a.img a.was || fail "-p changed what it left"
status 1 "$fsck" -y a.img
status 0 "$fsck" -fn a.img
status 0 "$fsck" -fy a.img

# one file system that is clean and one that is not: what is left of the second
status 4 "$fsck" -n clean.img a.was
status 16 "$fsck"
status 8 "$fsck" -n nothing.img
echo ok
