# a step that ninqu was killed in, with its output half written, is not taken as built: the next run makes it again,
# whatever the signal that ended ninqu. the step kills ninqu from inside, so the kill comes at a known point
. "$LIB"
# a background job starts with SIGINT ignored, and ninqu keeps what it starts with: INT is tested only where it can be caught
case $(sh -c 'trap "echo caught" INT; kill -INT $$; echo still' 2>/dev/null) in
*caught*) sigs="KILL TERM INT" ;;
*) sigs="KILL TERM"; echo "SIGINT is ignored here, so it is not tested" >&2 ;;
esac
for j in 1 2; do
	for sig in $sigs; do
		rm -rf .ninqu a.o kill
		cat > ninqu.rules <<R
(rule A (out a.o) (dep src) (shell "if [ -f kill ]; then echo partial > a.o; kill -$sig \$PPID; exit 0; fi; cp src a.o"))
(group all A)
R
		echo one > src
		"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null || { echo "j=$j $sig: first build failed" >&2; exit 1; }
		# the times are set, not the order of the writes, since the clock of the file system can tie two writes: the
		# first output is old, the input is newer than it, and the partial output of the killed step is newer than both
		touch -t 202001010000 a.o
		echo two > src
		touch -t 202501010000 src
		touch kill
		"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null 2>&1 && { echo "j=$j $sig: ninqu was killed by $sig and still succeeded" >&2; exit 1; }
		[ "$(cat a.o)" = partial ] || { echo "j=$j $sig: the step was not killed after it wrote its output: a.o is $(cat a.o)" >&2; exit 1; }
		rm kill
		"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null || { echo "j=$j $sig: the build after the kill failed" >&2; exit 1; }
		[ "$(cat a.o)" = two ] || { echo "j=$j $sig: an interrupted step was taken as built: a.o is $(cat a.o)" >&2; exit 1; }
	done
done
exit 0
