# a manifest value longer than the field it is kept in is an error, not a value cut short
. "$LIB"
long=$(awk 'BEGIN { for (i = 0; i < 1100; i++) printf "x" }')
for clause in "(out $long)" "(dir $long)" "(depfile $long)" "(description $long)"; do
	printf '(rule R %s (exec true))\n' "$clause" > ninqu.rules
	fails "is too long" R
done
ref=$(awk 'BEGIN { for (i = 0; i < 4200; i++) printf "x" }')
printf '(rule R (out x) (exec echo $(%s)))\n' "$ref" > ninqu.rules
fails "is too long" R
printf '(template %s (X) (rule R (out x) (exec true)))\n' "$long" > ninqu.rules
fails "is too long" R
exit 0
