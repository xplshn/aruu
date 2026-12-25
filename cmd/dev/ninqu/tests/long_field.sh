# a manifest value of any length is kept whole in the field it is set in: an output, a directory, a depfile, a
# description, a $(...) reference, a rule name and a template name longer than the buffers they once had
. "$LIB"
long=$(awk 'BEGIN { for (i = 0; i < 1100; i++) printf "x" }')
ref=$(awk 'BEGIN { for (i = 0; i < 4200; i++) printf "r" }')
name=$(awk 'BEGIN { for (i = 0; i < 300; i++) printf "n" }')

printf '(rule R (out %s) (exec true))\n' "$long" > ninqu.rules
show R | grep -q "^$long: true" || { echo "out: the output was cut short" >&2; exit 1; }

printf '(rule R (out x) (dir %s) (exec true))\n' "$long" > ninqu.rules
"$NINQU" -f ninqu.rules query commands R | grep -q -F "dir=$long" || { echo "dir: the directory was cut short" >&2; exit 1; }

printf '(rule R (out x) (depfile %s) (exec true))\n' "$long" > ninqu.rules
"$NINQU" -f ninqu.rules query commands R | grep -q -F "depfile=$long" || { echo "depfile: the depfile was cut short" >&2; exit 1; }

printf '(rule R (out x) (description %s) (exec true))\n' "$long" > ninqu.rules
"$NINQU" -S -f ninqu.rules R 2>&1 | grep -q -F "# $long" || { echo "description: the description was cut short" >&2; exit 1; }

printf '(set %s hi)\n(rule R (out x) (exec echo $(%s)))\n' "$ref" "$ref" > ninqu.rules
show R | grep -q "^x: echo hi$" || { echo "reference: the \$(...) name of 4200 bytes was not read whole" >&2; exit 1; }

printf '(rule %s (out x) (exec true))\n' "$name" > ninqu.rules
show "$name" | grep -q "^x: true" || { echo "rule name: the name of 300 bytes was cut short" >&2; exit 1; }

printf '(template %s (X) (rule R (out x) (exec echo $(X))))\n(use %s hi)\n' "$name" "$name" > ninqu.rules
show R | grep -q "^x: echo hi$" || { echo "template: the name of 300 bytes was cut short" >&2; exit 1; }
exit 0
