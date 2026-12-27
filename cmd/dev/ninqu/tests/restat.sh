# a (restat) step that leaves its output as it was is not run again while nothing it reads has changed, and
# a step built from that output does not run again either, since the output did not change
. "$LIB"
echo one > src.txt
cat > ninqu.rules <<'R'
(rule GEN (out gen.h) (restat) (dep src.txt) (shell "echo run >> runs; echo fixed > gen.h.tmp; cmp -s gen.h.tmp gen.h || mv gen.h.tmp gen.h"))
(rule USE (out use.o) (dep GEN) (shell "echo run >> uses; cp gen.h use.o"))
R
"$NINQU" -f ninqu.rules USE > /dev/null || { echo "first build failed" >&2; exit 1; }
[ "$(lines runs)" = 1 ] || { echo "first build did not run the step once" >&2; exit 1; }
[ "$(lines uses)" = 1 ] || { echo "first build did not run the user once" >&2; exit 1; }
echo two > src.txt
"$NINQU" -f ninqu.rules USE > /dev/null || { echo "second build failed" >&2; exit 1; }
[ "$(lines runs)" = 2 ] || { echo "src.txt changed, the step should have run again" >&2; exit 1; }
[ "$(lines uses)" = 1 ] || { echo "gen.h did not change, the user should not have run again" >&2; exit 1; }
"$NINQU" -f ninqu.rules USE > /dev/null || { echo "third build failed" >&2; exit 1; }
[ "$(lines runs)" = 2 ] || { echo "nothing changed since the last run, the step ran again" >&2; exit 1; }
[ "$(lines uses)" = 1 ] || { echo "nothing changed, the user ran again" >&2; exit 1; }
exit 0
