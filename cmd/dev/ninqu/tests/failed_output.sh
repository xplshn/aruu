# a step that fails after it wrote its output leaves no output behind: the next run makes it again, and does not
# take the half written file for built
. "$LIB"
cat > ninqu.rules <<'R'
(rule A (out a.o) (dep src) (shell "if [ -f fail ]; then echo partial > a.o; exit 1; fi; cp src a.o"))
(group all A)
R
for j in 1 2; do
	rm -f a.o fail
	echo one > src
	"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null || { echo "j=$j: first build failed" >&2; exit 1; }
	# the clock of the file system can tie two writes, so the input is made newer by its time, not by the order
	echo two > src
	touch -t 203001010000 src
	touch fail
	"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null 2>&1 && { echo "j=$j: a failing step did not fail the build" >&2; exit 1; }
	[ ! -e a.o ] || { echo "j=$j: the output of the failed step was left: $(cat a.o)" >&2; exit 1; }
	rm fail
	"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null || { echo "j=$j: third build failed" >&2; exit 1; }
	[ "$(cat a.o)" = two ] || { echo "j=$j: a.o is not from the new src: $(cat a.o)" >&2; exit 1; }
done
exit 0
