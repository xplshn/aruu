# a step that is not on the critical path starts nicer than the process, the ones on it do not
. "$LIB"
cat > ninqu.rules <<'R'
(rule SIDE (out side) (shell "ps -o nice= -p $$ | tr -d ' ' > side"))
(rule C1 (out c1) (shell "ps -o nice= -p $$ | tr -d ' ' > c1"))
(rule C2 (out c2) (dep C1) (shell "ps -o nice= -p $$ | tr -d ' ' > c2"))
(group all SIDE C2)
R
base=$(ps -o nice= -p $$ | tr -d ' ')
"$NINQU" -j2 -DBACKEND=internal -f ninqu.rules all > /dev/null
want=$((base + 5))
[ "$want" -le 19 ] || want=19
[ "$(cat c1)" = "$base" ] || { echo "c1 is on the chain: nice $(cat c1), wanted $base" >&2; exit 1; }
[ "$(cat c2)" = "$base" ]
[ "$(cat side)" = "$want" ] || { echo "side is off the chain: nice $(cat side), wanted $want" >&2; exit 1; }
# one job at a time has nothing to yield to
rm -f side c1 c2
"$NINQU" -j1 -DBACKEND=internal -f ninqu.rules all > /dev/null
[ "$(cat side)" = "$base" ]
# the niceness being at the ceiling, the check above sees no change: say so
[ "$base" -lt 15 ] || echo "nice: the process is at $base, the offset of 5 is clamped and not seen" >&2
