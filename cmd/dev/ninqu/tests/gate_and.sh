# two (gate) clauses on a rule are both required
. "$LIB"
cat > ninqu.rules <<'X'
(set A 1)
(set B 0)
(rule R (gate A) (gate B) (out r) (exec touch r))
(group all R)
X
expect all </dev/null
ARGS=-DB=1 expect all <<'X'
r: touch r
X
