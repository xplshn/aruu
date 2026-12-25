# a directory, a glob prefix and a $(name) reference longer than the buffers the expansion once held: the
# piece a rule sees is whole
. "$LIB"
# the path is as deep as the system allows below PATH_MAX (1024 on FreeBSD, 4096 on Linux), six segments at most
seg=$(awk 'BEGIN { for (i = 0; i < 200; i++) printf "d" }')
n=$(( ($(getconf PATH_MAX /) - 64) / 201 ))
[ "$n" -le 6 ] || n=6
deep=$(awk -v s="$seg" -v n="$n" 'BEGIN { for (i = 1; i <= n; i++) printf "%s%s", (i > 1 ? "/" : ""), s }')
mkdir -p "$deep"
echo 'int x;' > "$deep/x.c"
param=$(awk 'BEGIN { for (i = 0; i < 300; i++) printf "P" }')
cat > ninqu.rules <<R
(rule DIRS (glob "$deep/*.c") (out "\$(BASESTEM).d") (exec echo \$(DIR) \$(STEM)))
(rule PREF (glob "$deep/**/*.c") (out "\$(BASESTEM).p") (exec echo \$(MATCH)))
(template T ($param) (rule NAME (out name.out) (exec echo \$($param))))
(use T found)
R
show DIRS | grep -q -F -- "echo $deep $deep/x" || { echo "DIRS: DIR or STEM was cut short" >&2; exit 1; }
show PREF | grep -q -F -- "echo $deep/x.c" || { echo "PREF: the glob prefix was cut short and nothing matched" >&2; exit 1; }
show NAME | grep -q -F -- "echo found" || { echo "NAME: the \$(name) reference of 300 bytes was not substituted" >&2; exit 1; }
exit 0
