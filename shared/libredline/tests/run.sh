#!/bin/sh
# run.sh SH CC [CFLAGS...]: line editing and history as a person meets them: sh on a pseudo terminal (pty.c), keys
# typed and the screen read. run from the top of the tree
set -u
sh=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
cc=$1
shift
tests=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
"$cc" "$@" -o "$tmp/pty" "$tests/pty.c" || exit 2
failed=0

# run NAME: a shell in a directory of its own, driven by the script on stdin. after a command the script waits for the
# next prompt: what is typed before the editor has the terminal goes through the terminals own line editing
run() {
	home=$tmp/$1
	mkdir -p "$home/d" "$home/src/lib"
	: >"$home/alpha.txt"
	: >"$home/alphabet"
	: >"$home/d/beta"
	: >"$home/my file"
	: >"$home/src/lib/x.c"
	(cd "$home" && env -i PATH=/usr/bin:/bin HOME="$home" PS1='$ ' TERM=xterm LANG=C.UTF-8 "$tmp/pty" "$sh" -i) ||
		{ echo "redline test: $1 failed" >&2; failed=1; }
}

run utf8 <<'EOT'
row 0 $
> echo 漢字 é\r
row 1 漢字 é
row 2 $
# backspace takes a whole character, and the arrows step over whole ones
> echo 漢字abc\e[D\e[D\e[D\e[D\x7f\r
row 3 字abc
row 4 $
> echo aé\x7fb\r
row 5 ab
row 6 $
> exit 3\r
exit 3
EOT

{
	echo 'row 0 $'
	printf '> x=%s\\r\n' "$(printf '%05000d' 0)"
	echo 'row 23 $'
	echo '> echo ${#x}\r'
	echo 'row 22 5000'
	echo 'row 23 $'
	echo '> exit 0\r'
	echo 'exit 0'
} | run long

run keys <<'EOT'
row 0 $
> abc\e[1~X\e[4~Y
row 0 $ XabcY
> \x15abc\eOHX\eOFY
row 0 $ XabcY
> \x05\x15one two three\x17
row 0 $ one two
> \x19
row 0 $ one two three
> \x01\eb\ef\x0b
row 0 $ one
> \x05\x15ab\x14
row 0 $ ba
> \x05\x15one two\e[1;5DX
row 0 $ one Xtwo
> \x05\x15one two\x01\ed
row 0 $  two
> \x03
row 1 $
> x\x1c\x15echo alive\r
row 2 alive
EOT

run wrap <<'EOT'
row 0 $
size 20 10
> echo abcdefghijklmnopq
row 1 nopq
cur 1 4
> \x01X\x05Y
row 1 mnopqY
# a wide character that does not fit goes to the next row, and so does the cursor
> \x15echo 1234567890ab漢z
row 1 漢z
cur 1 3
EOT

# a line taller than the terminal shows the rows around the cursor
{
	d=
	for i in 1 2 3 4 5 6 7 8 9 10 11 12; do d=${d}abcdefghij; done
	echo 'row 0 $'
	echo 'size 20 5'
	echo "> echo $d"
	echo 'row 4 defghij'
	echo 'row 0 defghijabcdefghijabc'
	echo 'cur 4 7'
	echo '> \x01'
	echo 'row 0 $ echo abcdefghijabc'
	echo 'row 4 defghijabcdefghijabc'
	echo 'cur 0 2'
	echo '> \x20'
	echo 'row 0 $  echo abcdefghijab'
	echo '> \x05'
	echo 'row 4 cdefghij'
	echo 'cur 4 8'
	echo '> \r'
	echo 'row 3 abcdefghijabcdefghij'
	echo 'row 4 $'
} | run tall

run interrupt <<'EOT'
row 0 $
> trap 'echo got' INT\r
row 1 $
> abc\x03
row 2 got
row 3 $
> echo still\r
row 4 still
row 5 $
> \x04
exit 0
EOT

run continuation <<'EOT'
row 0 $
> for i in 1 2; do\r
row 1 >
> echo $i; done\r
row 2 1
row 3 2
EOT

# the terminal is as it was while a command runs: ^Z stops the job and ^C ends it
run jobs <<'EOT'
row 0 $
> sh -c 'echo up; exec sleep 30'\r
row 1 up
> \x1a
row 3 $
> fg\r
row 4 sh -c echo up; exec sleep 30
> \x03
row 6 $
> echo $?\r
row 7 130
row 8 $
EOT

run completion <<'EOT'
row 0 $
# in the middle of a line, to what the candidates share, then a list on the second tab
> cat alp XX\e[D\e[D\e[D\t
row 0 $ cat alpha XX
cur 0 11
> \t
row 1 alpha.txt  alphabet
row 2 $ cat alpha XX
> \x05\x15ls my\t
row 2 $ ls my\ file
> \x15ls s/l/x\t
row 2 $ ls src/lib/x.c
> \x15ls ~/d/\t
row 2 $ ls ~/d/beta
> \x15echo $HOM\t
row 2 $ echo $HOME
> \x15echo ${HOM\t
row 2 $ echo ${HOME}
> \x15ec\t
row 2 $ echo
> \x15cat zz\t
bell 1
EOT

run history <<'EOT'
row 0 $
> echo one\r
row 1 one
row 2 $
> echo two\r
row 3 two
row 4 $
> \e[A\e[A
row 4 $ echo one
> \e[B
row 4 $ echo two
> \e[B
row 4 $
> \x12o
row 4 (reverse-i-search)`o': echo two
> ne
row 4 (reverse-i-search)`one': echo one
> \r
row 5 one
row 6 $
> \x12zz
row 6 (failed reverse-i-search)`zz':
> \x07echo back\r
row 7 back
row 8 $
> fc -l -2\r
row 10     4 echo back
EOT

# the history is kept in a file and read again, as much of it as HISTSIZE says
run saved <<'EOT'
row 0 $
> HISTSIZE=2\r
row 1 $
> echo first\r
row 2 first
row 3 $
> echo second\r
row 4 second
row 5 $
> echo third\r
row 6 third
row 7 $
> \e[A\e[A\e[A\e[A
row 7 $ echo second
> \x15grep -c echo .sh_history\r
row 8 4
EOT
run saved <<'EOT'
row 0 $
> \e[A\e[A
row 0 $ echo third
EOT

exit "$failed"
