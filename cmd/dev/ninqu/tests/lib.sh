# the helpers of a test: sourced by it
# show TARGET: the steps of TARGET as "OUT: COMMAND", sorted
show() {
	"$NINQU" ${ARGS:-} -f ninqu.rules query commands "$@" | awk -F'\t' '{ print $1 ": " $7 }' | sort
}

# expect TARGET: what show prints is on the standard input
expect() {
	show "$@" > got
	cat > want
	sort -o want want
	diff want got || { echo "expected the steps above (-) and got the ones below (+)" >&2; exit 1; }
}

# fails TEXT ARGS...: ninqu must stop with a message that has TEXT in it
fails() {
	want=$1
	shift
	if "$NINQU" -f ninqu.rules "$@" > got 2>&1; then
		echo "ninqu was to fail with: $want" >&2
		exit 1
	fi
	grep -q -F -- "$want" got || { echo "wanted: $want"; echo "got:"; cat got; exit 1; } >&2
}

# lines FILE: how many lines FILE has, as a bare number (wc pads it on some systems)
lines() {
	awk 'END { print NR }' "$1"
}
