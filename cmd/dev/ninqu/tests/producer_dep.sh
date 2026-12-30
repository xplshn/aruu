# a file that a rule makes, named as a dep or after, makes that rule run when the file is out of date
. "$LIB"
n=0
for form in '(dep gen.h)' '(after gen.h)'; do
	n=$((n + 1))
	mkdir "case$n"
	cd "case$n" || exit 1
	echo one > src.txt
	cat > ninqu.rules <<R
(rule GEN (out gen.h) (dep src.txt) (shell "echo run >> runs; cp src.txt gen.h"))
(rule USE (out use.o) $form (shell "echo run >> uses; cp gen.h use.o"))
R
	"$NINQU" -f ninqu.rules USE > /dev/null || { echo "$form: first build failed" >&2; exit 1; }
	# as if use.o were written in the same clock tick as the next gen.h: the times say it is not out of date
	touch -t 210001010000 use.o
	echo two > src.txt
	"$NINQU" -f ninqu.rules USE > /dev/null || { echo "$form: second build failed" >&2; exit 1; }
	[ "$(lines runs)" = 2 ] || { echo "$form: src.txt changed, the producer did not run again" >&2; exit 1; }
	[ "$(cat gen.h)" = two ] || { echo "$form: gen.h is not from the new src.txt" >&2; exit 1; }
	[ "$(lines uses)" = 2 ] || { echo "$form: gen.h changed, the user did not run again" >&2; exit 1; }
	"$NINQU" -f ninqu.rules USE > /dev/null || { echo "$form: third build failed" >&2; exit 1; }
	[ "$(lines runs)" = 2 ] && [ "$(lines uses)" = 2 ] || { echo "$form: nothing changed, something ran again" >&2; exit 1; }
	cd .. || exit 1
done
exit 0
# two rules that make each other's inputs are a cycle, found as one is found for rule names
mkdir cycle
cd cycle || exit 1
cat > ninqu.rules <<'R'
(rule A (out a.out) (dep b.out) (exec true))
(rule B (out b.out) (dep a.out) (exec true))
R
"$NINQU" -f ninqu.rules A > /dev/null 2> err && { echo "a cycle of files built" >&2; exit 1; }
grep -q 'dependency cycle' err || { echo "a cycle of files was not said to be a cycle: $(cat err)" >&2; exit 1; }
cd .. || exit 1
exit 0
