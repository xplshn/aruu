# a step whose program changed runs again, though its command and what it reads did not, and stays
# built while the program stays. by ninqu itself and by the ninja it hands the work to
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
for how in internal ninja; do
	[ $how = internal ] || command -v ninja > /dev/null || { echo "ninja is not installed"; continue; }
	rm -rf .ninqu a
	tool one
	"$NINQU" -DBACKEND=$how -f ninqu.rules > first
	[ "$(cat a)" = one ]
	"$NINQU" -DBACKEND=$how -f ninqu.rules > second
	! grep -q ' A ' second
	tool three
	"$NINQU" -DBACKEND=$how -f ninqu.rules > third
	grep -q ' A ' third
	[ "$(cat a)" = three ]
done
