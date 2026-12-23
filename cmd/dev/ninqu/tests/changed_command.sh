# a step whose command changed runs again, though nothing it reads did, and one whose command did not stays
. "$LIB"
printf 'x\n' > in
rules() {
	cat > ninqu.rules <<X
(rule A (in in) (out a) (shell "echo $1 > a"))
(rule B (in in) (out b) (shell "cp in b"))
(group default A B)
X
}
rules one
"$NINQU" -DBACKEND=internal -f ninqu.rules > first
rules two
"$NINQU" -DBACKEND=internal -f ninqu.rules > second
grep -q ' A ' second
! grep -q ' B ' second
[ "$(cat a)" = two ]
"$NINQU" -DBACKEND=internal -f ninqu.rules > third
! grep -q ' A ' third
