#!/bin/sh
# cp.sh CP: that -T writes the file it names, and never into a directory of that name
cp=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$cp" ] || { echo "cp.sh: $1 is not a program" >&2; exit 2; }
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
failed=0
fail() { echo "cp test: $*" >&2; failed=1; }

echo new > from
echo old > over
"$cp" -T -- from over && [ "$(cat over)" = new ] || fail "-T over a file"
mkdir dir
"$cp" -T from dir 2> err && fail "-T onto a directory"
[ ! -e dir/from ] || fail "-T copied into the directory"
"$cp" -T from over dir 2> err && fail "-T with two sources"
exit $failed
