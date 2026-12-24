#!/bin/sh
# selfhost.sh QBE-SOURCE: qbe built with cc, as and ld of cmd/dev against the
# headers and the libc of the host must write the same assembly, for every
# target, as qbe built by the host compiler
set -eu
[ $# -eq 1 ] || { echo "usage: selfhost.sh QBE-SOURCE" >&2; exit 2; }
dev=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "$1" && pwd)
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
make -C "$src" qbe >/dev/null
cd "$src"

ours() {
	"$dev/cc/cc" --qbe-path="$src/qbe" --as-path="$dev/as/as" --ld-path="$dev/ld/ld" "$@"
}
for f in $(make -s src); do
	o=$work/$(echo "$f" | tr / _)
	ours -std=c11 -D_GNU_SOURCE -I. -I"$(dirname "$f")" -c -o "${o%.c}.o" "$f"
done
ours -static -o "$work/qbe" "$work"/*.o

bad=0 n=0
for f in test/*.ssa bench/*.ssa; do
	for target in amd64_sysv arm64 rv64; do
		n=$((n+1)) a=0 b=0
		./qbe -t $target -o "$work/a.s" "$f" >/dev/null 2>&1 || a=$?
		"$work/qbe" -t $target -o "$work/b.s" "$f" >/dev/null 2>&1 || b=$?
		if [ $a != $b ]; then
			echo "$f $target: the host build ends $a, ours $b"
			bad=$((bad+1))
		elif [ $a = 0 ] && ! cmp -s "$work/a.s" "$work/b.s"; then
			echo "$f $target: the assembly differs"
			bad=$((bad+1))
		fi
	done
done
echo "$bad of $n differ"
[ $bad = 0 ]
