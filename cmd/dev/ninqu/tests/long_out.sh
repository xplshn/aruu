# an output path longer than any buffer the tools once held is made, and the command log keeps it: a second
# run finds it current, and a changed command makes it again
. "$LIB"
# the path is as deep as the system allows below PATH_MAX (1024 on FreeBSD, 4096 on Linux), six segments at most
seg=$(awk 'BEGIN { for (i = 0; i < 200; i++) printf "d" }')
n=$(( ($(getconf PATH_MAX /) - 64) / 201 ))
[ "$n" -le 6 ] || n=6
deep=$(awk -v s="$seg" -v n="$n" 'BEGIN { for (i = 1; i <= n; i++) printf "%s%s", (i > 1 ? "/" : ""), s }')
printf '(rule R (out "%s/out.txt") (redirect) (exec echo hi))\n' "$deep" > ninqu.rules
"$NINQU" -f ninqu.rules R > /dev/null || { echo "first build failed" >&2; exit 1; }
[ "$(cat "$deep/out.txt")" = hi ] || { echo "the output of the long path was not written" >&2; exit 1; }
"$NINQU" -S -f ninqu.rules R | grep -q "^OK" || { echo "a second run built again: the command log lost the long output" >&2; exit 1; }
printf '(rule R (out "%s/out.txt") (redirect) (exec echo bye))\n' "$deep" > ninqu.rules
"$NINQU" -S -f ninqu.rules R | grep -q "^BUILD" || { echo "a changed command was not built" >&2; exit 1; }
exit 0
