# a step whose program changed runs again, though its command and what it reads did not, and stays
# built while the program stays
. "$LIB"
mkdir bin
tool() {
	printf '#!/bin/sh\necho %s > "$1"\n' "$1" > bin/tool
	chmod +x bin/tool
}
cat > ninqu.rules <<'X'
(rule A (in in) (out a) (exec bin/tool $(OUT)))
(group default A)
X
printf 'x\n' > in
tool one
"$NINQU" -DBACKEND=internal -f ninqu.rules > first
[ "$(cat a)" = one ]
"$NINQU" -DBACKEND=internal -f ninqu.rules > second
! grep -q ' A ' second
tool three
"$NINQU" -DBACKEND=internal -f ninqu.rules > third
grep -q ' A ' third
[ "$(cat a)" = three ]
