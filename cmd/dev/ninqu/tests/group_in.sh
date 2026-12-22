# (in GROUP...) in a rule adds the rule to a group, made when it is not there yet
. "$LIB"
cat > ninqu.rules <<'X'
(rule A (in all x) (out a) (exec touch a))
(rule B (in all) (out b) (exec touch b))
(rule C (in x) (out c) (exec touch c))
X
expect all <<'X'
a: touch a
b: touch b
X
expect x <<'X'
a: touch a
c: touch c
X
