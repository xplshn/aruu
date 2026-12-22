#!/bin/sh
# flags.sh CC [flags]: what the command line says to the preprocessor
set -u
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "flags: $*"; exit 1; }
printf '#include <first.h>\nint main(void) { return FORCED - SECOND - VALUE(1); }\n' > main.c
printf '#define FORCED 5\n' > forced.h
"$@" -I "$dir/inc" -include forced.h '-DVALUE(x)=((x)+2)' -MMD -MF main.d -MP -c main.c -o main.o || fail "compile"
[ -s main.o ] || fail "no object"
grep -q '^main.o: main.c' main.d || fail "dependency target: $(cat main.d)"
for f in forced.h inc/first.h inc/second.h; do
	grep -q "$f" main.d || fail "dependency on $f is missing"
done
grep -q 'second.h:$' main.d || fail "no phony target"
grep -q stddef main.d && fail "a system header with -MMD"
"$@" -I "$dir/inc" -include forced.h '-DVALUE(x)=x' -M main.c > all.d || fail "-M"
grep -q '^main.o: main.c' all.d || fail "-M output: $(cat all.d)"
"$@" -I "$dir/inc" -DVALUE=1 -UVALUE -include forced.h -E main.c > main.i || fail "-E"
grep -q 'return 5 - 2 - VALUE(1)' main.i || fail "-E output: $(tail -2 main.i)"
"$@" -I "$dir/inc" -include forced.h '-DVALUE(x)=((x)+2)' -MD -c main.c || fail "-MD"
[ -s main.d ] && [ -s main.o ] || fail "-MD without -o"
echo "flags: ok"
