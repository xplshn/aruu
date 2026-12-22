# a file made for one group is in the file written for another, so the log the backend trims to it keeps what the first
# built: otherwise each build of the second group makes the first again. a group that only runs (test) is not in it
. "$LIB"
cat > ninqu.rules <<'X'
(rule A (in x) (out a) (exec touch a))
(rule B (in y) (out b) (exec touch b))
(rule T (in test) (phony) (exec true))
(rule D (in all) (out d) (exec touch d))
(group default all)
X
"$NINQU" -f ninqu.rules -G ninja x > /dev/null
grep -q '^build a: ' build.ninja
grep -q '^build b: ' build.ninja
grep -q '^build d: ' build.ninja
! grep -q '^build T: ' build.ninja
grep -q '^default a$' build.ninja
