#!/bin/sh
# i386.sh CONFIG ARCHIVE AR CC [FLAG]...: the runtime of the 32 bit x86, made where CONFIG says configure found a libc
# of it, and empty elsewhere, for cc links nothing for i386 there
set -eu
[ $# -ge 4 ] || { echo "usage: i386.sh CONFIG ARCHIVE AR CC [FLAG]..." >&2; exit 2; }
config=$1 archive=$2 ar=$3
shift 3
dir=$(dirname "$archive")
src=$(dirname "$0")
mkdir -p "$dir"
rm -f "${archive:?}"
if ! grep -q '^#define HAVE_LIBC32 1$' "$config"; then
	exec "$ar" rcs "$archive"
fi
# __int128 is of no 32 bit machine, so what is made of it stays out
for name in complex div64 dso; do
	"$@" -m32 -c -o "$dir/$name.o" "$src/$name.c"
done
"$ar" rcs "$archive" "$dir/complex.o" "$dir/div64.o" "$dir/dso.o"
