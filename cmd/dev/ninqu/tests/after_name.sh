# (after NAME) waits for a file that exists, or one a rule makes. a name that is neither is a mistake, not a file
. "$LIB"
echo present > present.h
cat > ninqu.rules <<'R'
(rule PRODUCE (out gen.h) (shell "echo gen > gen.h"))
(rule OK (out ok) (after present.h gen.h) (shell "echo ok > ok"))
R
"$NINQU" -f ninqu.rules OK > /dev/null 2>&1 || { echo "a file that exists or a rule makes was refused" >&2; exit 1; }
cat > ninqu.rules <<'R'
(rule PRODUCE (out gen.h) (shell "echo gen > gen.h"))
(rule TYPO (out typo) (after LINT_RULE) (shell "echo typo > typo"))
R
fails "names no rule, group or file" TYPO
