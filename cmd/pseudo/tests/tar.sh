#!/bin/sh
# tar.sh TAR: a size that fills its field, and -o
tar=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$tar" ] || { echo "tar.sh: $1 is not a program" >&2; exit 2; }
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
mkdir "$T/in" "$T/out" && echo hi >"$T/in/f" || exit 1
"$tar" -C "$T/in" -cf "$T/a.tar" f || exit 1

# the size with no room for an end, and the checksum that then holds
printf 000000000003 | dd of="$T/a.tar" bs=1 seek=124 conv=notrunc 2>/dev/null || exit 1
printf '        ' | dd of="$T/a.tar" bs=1 seek=148 conv=notrunc 2>/dev/null || exit 1
sum=$(dd if="$T/a.tar" bs=512 count=1 2>/dev/null | od -An -v -tu1 | awk '{for (i = 1; i <= NF; i++) n += $i} END {print n}')
printf '%06o\0 ' "$sum" | dd of="$T/a.tar" bs=1 seek=148 conv=notrunc 2>/dev/null || exit 1

"$tar" -C "$T/out" -xof "$T/a.tar" || { echo "tar test: -xof failed" >&2; exit 1; }
[ "$(cat "$T/out/f")" = hi ] || { echo "tar test: the file is not what was archived" >&2; exit 1; }

# a compressed archive in a file is read without the option that names its filter
mkdir "$T/z" && "$tar" -C "$T/in" -czf "$T/a.tgz" f || exit 1
"$tar" -C "$T/z" -xf "$T/a.tgz" && [ "$(cat "$T/z/f")" = hi ] || { echo "tar test: a gzip archive was not extracted" >&2; exit 1; }
[ "$("$tar" -tf - < "$T/a.tgz")" = f ] || { echo "tar test: a gzip archive on stdin was not listed" >&2; exit 1; }
