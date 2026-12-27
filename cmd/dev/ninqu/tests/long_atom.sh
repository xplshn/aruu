# a string, a bare atom and a variable whose value is longer than any buffer the parser once held are kept whole
. "$LIB"
long=$(awk 'BEGIN { for (i = 0; i < 10000; i++) printf "x" }')
cat > ninqu.rules <<R
(set BIG $long)
(rule STR (out str) (shell "echo $long > str"))
(rule ATOM (out atom) (exec echo $long))
(rule VAR (out var) (exec echo \$(BIG)))
R
for t in STR ATOM VAR; do
	show $t | grep -q -F -- "$long" || { echo "$t: the command was cut short" >&2; show $t | awk '{ print length($0) }' >&2; exit 1; }
done
