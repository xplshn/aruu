# a step whose producer failed does not run, at any depth, whatever the edge (dep, after) and whatever the
# number of jobs; a step that does not depend on the failed one still builds
. "$LIB"
n=0
for j in 1 2; do
	for form in '(dep vmlinux.o)' '(after vmlinux.o)'; do
		n=$((n + 1))
		mkdir "case$n"
		cd "case$n" || exit 1
		echo one > src
		cat > ninqu.rules <<R
(rule GEN (out vmlinux.o) (dep src) (shell "echo partial > vmlinux.o; exit 1"))
(rule OBJ (out obj.stamp) (dep vmlinux.o) (shell "echo ran >> ran; touch obj.stamp"))
(rule BZ (out bzImage) (dep obj.stamp) $form (shell "echo ran >> ran; echo built > bzImage"))
(rule OTHER (out other.o) (dep src) (shell "echo other > other.o"))
(group all BZ OTHER)
R
		"$NINQU" -j$j -DBACKEND=internal -f ninqu.rules all > /dev/null 2>&1 && { echo "j=$j $form: a failed producer did not fail the build" >&2; exit 1; }
		[ ! -e ran ] || { echo "j=$j $form: a step ran after its producer failed: $(cat ran)" >&2; exit 1; }
		[ ! -e bzImage ] || { echo "j=$j $form: bzImage was made from a missing producer" >&2; exit 1; }
		[ "$(cat other.o)" = other ] || { echo "j=$j $form: a step that does not need the failed one did not build" >&2; exit 1; }
		cd ..
	done
done
exit 0
