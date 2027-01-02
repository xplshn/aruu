#!/bin/sh
# diff3.sh DIFF3: the listing, the merge and the ed script of one change on each side, one both made and one they
# disagree on
diff3=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$diff3" ] || { echo "diff3.sh: $1 is not a program" >&2; exit 2; }
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
failed=0
# check STATUS OPTIONS: the output for the three files against what is read
check() {
	want=$1
	shift
	cat > want
	"$diff3" "$@" mine old yours > got
	rc=$?
	cmp -s want got && [ $rc = "$want" ] || {
		echo "diff3 test: $* exits $rc and writes:" >&2
		cat got >&2
		failed=1
	}
}
printf '1\n2\n3\n4\n5\n6\n7\n8\n' > old
printf '1\nm2\n3\n4\n5\n6\n7\nb8\n' > mine
printf '1\ny2\n3\n4\n.\n6\n7\nb8\n' > yours

check 0 <<'END'
====
1:2c
  m2
2:2c
  2
3:2c
  y2
====3
1:5c
2:5c
  5
3:5c
  .
====2
1:8c
3:8c
  b8
2:8c
  8
END
check 1 -m <<'END'
1
<<<<<<< mine
m2
||||||| old
2
=======
y2
>>>>>>> yours
3
4
.
6
7
<<<<<<< old
8
=======
b8
>>>>>>> yours
END
check 1 -m -X -L a -L b -L c <<'END'
1
<<<<<<< a
m2
=======
y2
>>>>>>> c
3
4
5
6
7
b8
END
check 0 -e <<'END'
5c
..
.
5s/.//
2c
y2
.
END
# a last line without its newline differs from the same one with it, and is kept that way
printf 'a\nb\n' > old
cp old mine
printf 'a\nb' > yours
check 0 <<'END'
====3
1:2c
2:2c
  b
3:2c
  b
\ No newline at end of file
END
printf 'a\nb' > want
"$diff3" -m mine old yours > got && cmp -s want got || { echo "diff3 test: -m adds a newline" >&2; failed=1; }
printf 'a\nM' > mine
printf 'a\nO' > old
printf 'a\nY' > yours
check 1 -m <<'END'
a
<<<<<<< mine
M
||||||| old
O
=======
Y
>>>>>>> yours
END
# two files with nothing in common, long enough that a table of every pair of lines would not fit
seq 1 200000 > old
seq 300000 500000 > mine
cp old yours
"$diff3" -m mine old yours > got && cmp -s mine got || { echo "diff3 test: wrong on two long files" >&2; failed=1; }
exit $failed
