# a (set-file) is read as its producer made it: a build brings a stale producer up to date before the read, so
# the run that rebuilds the file uses the new values; a query reads the file and makes nothing that exists
. "$LIB"
echo 'K=one' > src.txt
cat > ninqu.rules <<'R'
(rule GEN (out gen.set) (dep src.txt) (redirect) (exec cat src.txt))
(set-file gen.set)
(rule USE (out use.txt) (dep "gen.set") (redirect) (exec echo $(K)))
R
"$NINQU" -f ninqu.rules USE > /dev/null || { echo "first build failed" >&2; exit 1; }
[ "$(cat use.txt)" = one ] || { echo "first build read '$(cat use.txt)', not the value it made" >&2; exit 1; }
# the edit can fall in the clock tick of the build above, so what it made is dated back
touch -t 200001010000 gen.set use.txt
echo 'K=two' > src.txt
"$NINQU" -f ninqu.rules query commands USE > /dev/null || { echo "query failed" >&2; exit 1; }
grep -q '^K=one$' gen.set || { echo "a query rebuilt the stale gen.set" >&2; exit 1; }
"$NINQU" -f ninqu.rules USE > /dev/null || { echo "second build failed" >&2; exit 1; }
[ "$(cat use.txt)" = two ] || { echo "the run that rebuilt gen.set read the old value: '$(cat use.txt)'" >&2; exit 1; }
exit 0
