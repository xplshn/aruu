# a step that names a depfile is stale when a file the depfile names is newer, with no knowledge of what the step is
. "$LIB"
echo one > hdr
cat > ninqu.rules <<'X'
(rule R
  (out out)
  (depfile "$(OUT).d")
  (shell "echo built >> log; echo x > $(OUT); echo '$(OUT): hdr' > $(DEPFILE)"))
(group all R)
X
expect all <<'X'
out: sh -c echo built >> log; echo x > out; echo 'out: hdr' > out.d
X
"$NINQU" -DBACKEND=internal -f ninqu.rules all
"$NINQU" -DBACKEND=internal -f ninqu.rules all
[ "$(lines log)" = 1 ]
touch -t 203001010000 hdr
"$NINQU" -DBACKEND=internal -f ninqu.rules all
[ "$(lines log)" = 2 ]
touch -t 203101010000 out
"$NINQU" -DBACKEND=internal -f ninqu.rules all
[ "$(lines log)" = 2 ]
# newer by less than a second is newer
touch -d 2032-01-01T00:00:00.100Z out
touch -d 2032-01-01T00:00:00.200Z hdr
"$NINQU" -DBACKEND=internal -f ninqu.rules all
[ "$(lines log)" = 3 ]
