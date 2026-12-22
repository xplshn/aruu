# of the steps ready, the one with the longest chain after it starts first, and one that took long last time counts for more
. "$LIB"
cat > ninqu.rules <<'R'
(rule SHORT (out short) (exec sh -c "echo short > short"))
(rule C1 (out c1) (exec sh -c "echo c1 > c1"))
(rule C2 (out c2) (dep C1) (exec sh -c "echo c2 > c2"))
(rule C3 (out c3) (dep C2) (exec sh -c "echo c3 > c3"))
(group all SHORT C3)
R
# the order the steps start in is the order they are announced in
"$NINQU" -j1 -DBACKEND=internal -f ninqu.rules all | awk '{ print $2 }' > order
# SHORT is declared first: only the chain makes C1 start before it
[ "$(sed -n 1p order)" = c1 ] || { echo "the chain did not start first:"; cat order; exit 1; } >&2
[ "$(lines order)" = 4 ]
# a step the last run measured long outweighs a chain of unmeasured ones
rm -f short c1 c2 c3
mkdir -p .ninqu
printf '100000\tshort\n' > .ninqu/times
"$NINQU" -j1 -DBACKEND=internal -f ninqu.rules all | awk '{ print $2 }' > order
[ "$(sed -n 1p order)" = short ] || { echo "the measured step did not start first:"; cat order; exit 1; } >&2
# and what a run took is kept for the next
grep -q "	c3$" .ninqu/times
