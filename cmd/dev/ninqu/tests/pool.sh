# a pool lets at most its depth of steps run at once: here three steps that fail when two are in at the same time
. "$LIB"
cat > ninqu.rules <<'R'
(template STEP (N POOL...)
  (rule S$(N)
    (out out$(N))
    $(POOL)
    (exec sh -c "mkdir lock && sleep 0.2 && rmdir lock && echo done > out$(N)")))
(use STEP 1 (pool link 1))
(use STEP 2 (pool link 1))
(use STEP 3 (pool link 1))
(group all S1 S2 S3)
R
"$NINQU" -j3 -DBACKEND=internal -f ninqu.rules all > /dev/null
[ -f out1 ] && [ -f out2 ] && [ -f out3 ]
# without the pool the same three collide, so the test does see the overlap
sed 's/(pool link 1)//' ninqu.rules > free.rules
rm -f out1 out2 out3
"$NINQU" -j3 -DBACKEND=internal -f free.rules all > /dev/null 2>&1 && { echo "no pool: the steps were to overlap" >&2; exit 1; }
# a pool has one depth
cat > bad.rules <<'R'
(rule A (out a) (pool p 1) (exec true))
(rule B (out b) (pool p 2) (exec true))
R
"$NINQU" -f bad.rules -G ninja > got 2>&1 && exit 1
grep -q "pool p is 1 and 2" got
# ninja is told the same
rm -rf out1 out2 out3 lock
"$NINQU" -f ninqu.rules -G ninja all > /dev/null
grep -q '^pool link$' build.ninja
grep -q '^  depth = 1$' build.ninja
[ "$(grep -c '^  pool = link$' build.ninja)" = 3 ]
if command -v ninja > /dev/null 2>&1; then
	ninja -j3 -f build.ninja all > /dev/null
	[ -f out1 ] && [ -f out2 ] && [ -f out3 ]
fi
