# a rule is found by its (out), literal or with $(...), and the last (out) of a rule is the one that counts
. "$LIB"
cat > ninqu.rules <<'R'
(set STEM one)
(rule LIT (out "lit.o") (exec echo lit))
(rule TMPL (out "$(STEM).o") (exec echo tmpl))
(rule MADE (out made) (produces made.name) (exec echo made))
(rule USE (out used) (dep "lit.o" "one.o" "made.name") (exec echo use))
(rule OVR (out "first.o") (out "second.o") (exec echo ovr))
(rule BY_FIRST (out a) (dep "first.o") (exec echo byfirst))
(rule BY_SECOND (out b) (dep "second.o") (exec echo bysecond))
R
steps=$(show USE)
for c in "echo lit" "echo tmpl" "echo made" "echo use"; do
	printf '%s\n' "$steps" | grep -q -F -- "$c" || { echo "no step: $c" >&2; printf '%s\n' "$steps" >&2; exit 1; }
done
show BY_SECOND | grep -q -F -- "echo ovr" || { echo "the last (out) of OVR does not make second.o" >&2; exit 1; }
show BY_FIRST | grep -q -F -- "echo ovr" && { echo "the first (out) of OVR still makes first.o" >&2; exit 1; }
exit 0
