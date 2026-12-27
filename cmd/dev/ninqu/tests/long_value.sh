# values and file text longer than the buffers the parser once held: set-file lines, list and capture values,
# and a mark that a file has across the end of its first read are all kept whole
. "$LIB"
long=$(awk 'BEGIN { for (i = 0; i < 10000; i++) printf "x" }')
needle=$(awk 'BEGIN { for (i = 0; i < 300; i++) printf "N" }')
printf 'K=%s\n' "$long" > values.txt
awk -v n="$needle" 'BEGIN { for (i = 0; i < 8150; i++) printf "a"; printf "%s", n; for (i = 0; i < 100; i++) printf "a"; printf "\n" }' > a.c
awk 'BEGIN { for (i = 0; i < 9000; i++) printf "b"; printf "\n" }' > b.c
cat > ninqu.rules <<R
(set-file values.txt)
(list L $long)
(set C (capture (exec printf %s $long)))
(rule SETF (out setf) (exec echo \$(K)))
(rule LIST (out list) (exec echo \$(L)))
(rule CAP (out cap) (exec echo \$(C)))
(rule M (glob "*.c") (mark $needle) (out "\$(STEM).o") (exec cc \$(MATCH)))
R
for t in SETF LIST CAP; do
	show $t | grep -q -F -- "$long" || { echo "$t: the value was cut short" >&2; exit 1; }
done
show M | grep -q "^a.o:" || { echo "mark: a.c has the needle across the buffer's end and was not taken" >&2; exit 1; }
show M | grep -q "^b.o:" && { echo "mark: b.c has no needle and was taken" >&2; exit 1; }
exit 0
