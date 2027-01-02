#!/bin/sh
# i386.sh CONFIG ARCHIVE AR CC [FLAG]...: the runtime of the 32 bit x86. what needs no header is
# made wherever CC compiles for it, since a libc of i386 is built with it. the rest is made where
# CONFIG says configure found that libc
set -eu
[ $# -ge 4 ] || { echo "usage: i386.sh CONFIG ARCHIVE AR CC [FLAG]..." >&2; exit 2; }
config=$1 archive=$2 ar=$3
shift 3
dir=$(dirname "$archive")
src=$(dirname "$0")
mkdir -p "$dir"
rm -f "${archive:?}"
names="atomic div64 dso quad"
! echo '__float128 probe;' | "$@" -m32 -ffreestanding -x c -c -o "$dir/probe.o" - 2> /dev/null ||
	names="$names tf_binary128 tfround_float128"
# __int128 is of no 32 bit machine, so what is made of it stays out
if grep -q '^#define HAVE_LIBC32 1$' "$config"; then
	names="complex $names"
elif ! echo 'int probe;' | "$@" -m32 -ffreestanding -x c -c -o "$dir/probe.o" - 2> /dev/null; then
	# as off x86: nothing is made for a machine the compiler has not
	exec "$ar" rcs "$archive"
fi
rm -f "${dir:?}/probe.o"
objs=
for name in $names; do
	"$@" -m32 -ffreestanding -c -o "$dir/$name.o" "$src/$name.c"
	objs="$objs $dir/$name.o"
done
"$ar" rcs "$archive" $objs
