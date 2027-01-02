#!/bin/sh
# more.sh MORE CC [CFLAGS...]: the pager as a person meets it, on a pseudo terminal (the pty.c of
# libredline), keys typed and the screen read, and what it writes when there is no terminal. run from
# the top of the tree
set -u
more=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
cc=$1
shift
top=$(pwd)
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
"$cc" "$@" -o "$tmp/pty" "$top/shared/libredline/tests/pty.c" || exit 2
cd "$tmp" || exit 2
failed=0

i=1
while [ $i -le 40 ]; do
	echo "line $i"
	i=$((i + 1))
done >long
printf 'b\bbo\bol\bld\bd _\bu_\bn a\tb \001 ^\n\n\n\nafter the gap\n' >marks
printf 'one\ntwo\n' >short
printf '0123456789012345678901234567890123456789ABC\nnext\n' >wide
printf 'line 7\tshort\t/^two$/;"\tv\n' >tags
printf 'second\tshort\t2\n' >>tags
printf 'far\tlong\t/^line 30$/;"\tv\n' >>tags

# run NAME ARGS...: more on a terminal of ten rows, driven by the script on stdin
run() {
	name=$1
	shift
	{
		echo 'size 40 10'
		cat
	} | env -i PATH=/bin:/usr/bin TERM=xterm LANG=C.UTF-8 EDITOR=true "$tmp/pty" "$more" "$@" ||
		{ echo "more test: $name failed" >&2; failed=1; }
}

# is NAME WANTED: the output of a command on stdin
is() {
	got=$(cat)
	[ "$got" = "$2" ] || { printf 'more test: %s failed: got %s\n' "$1" "$got" >&2; failed=1; }
}

run screens long <<'EOT'
row 0 line 1
row 8 line 9
row 9 long 20%
>  
row 0 line 10
row 8 line 18
> b
row 0 line 1
> j
row 0 line 2
row 8 line 10
> 3j
row 0 line 5
> 2k
row 0 line 3
> d
row 0 line 7
> u
row 0 line 3
> 12g
row 0 line 12
> G
row 0 line 32
row 8 line 40
row 9 long (END)
> g
row 0 line 1
> s
row 0 line 10
> q
exit 0
EOT

run searching long <<'EOT'
row 0 line 1
> /line 2\r
row 0 line 2
> n
row 0 line 20
> n
row 0 line 21
> N
row 0 line 20
> ?ne 1$\r
row 0 line 1
> /nothing\r
row 9 pattern not found
> /!ine [1-4]\r
row 0 line 5
> q
exit 0
EOT

run marking long <<'EOT'
row 0 line 1
> 15g
row 0 line 15
> ma
> G
row 0 line 32
> 'a
row 0 line 15
> ''
row 0 line 32
> =
row 9 long (file 1 of 1) line 40 byte 311/311
> ZZ
exit 0
EOT

run files long short <<'EOT'
row 9 long (1 of 2) 20%
> :n
row 0 one
row 2 short (2 of 2) (END)
> :p
row 0 line 1
> :e #\r
row 0 one
> :p
row 0 line 1
> G
row 9 long (1 of 2) (END) next: short
>  
row 0 one
>  
exit 0
EOT

run helping short <<'EOT'
row 0 one
> h
row 0 Commands, each after a count where one m
> q
row 0 one
row 2 short (END)
> q
exit 0
EOT

# bold and underline are written as such, which leaves the letters, and a run of empty lines is one
run overstrikes -s marks <<'EOT'
row 0 bold un a       b ^A ^
row 1
row 2 after the gap
> q
exit 0
EOT

run raw -u marks <<'EOT'
row 0 b^Hbo^Hol^Hld^Hd _^Hu_^Hn a     b ^A ^
row 4 after the gap
> q
exit 0
EOT

run folding wide <<'EOT'
row 0 0123456789012345678901234567890123456789
row 1 ABC
row 2 next
> q
exit 0
EOT

run commands -p G long <<'EOT'
row 0 line 32
row 8 line 40
> q
exit 0
EOT

run pattern -i -p '/LINE 3' long <<'EOT'
row 0 line 3
> q
exit 0
EOT

run last -e short <<'EOT'
row 1 two
exit 0
EOT

run lines -n 4 long <<'EOT'
row 2 line 3
row 3 long 6%
> q
exit 0
EOT

run tagged -t second <<'EOT'
row 0 one
row 1 two
> :t line 7\r
row 0 one
> :t far\r
row 0 line 30
> q
exit 0
EOT

run editing long <<'EOT'
row 0 line 1
> 20g
row 0 line 20
> v
row 0 line 20
> q
exit 0
EOT

# what goes beyond posix
run keys long <<'EOT'
row 0 line 1
> \e[B
row 0 line 2
> \e[A
row 0 line 1
> \e[6~
row 0 line 10
> \e[F
row 0 line 32
> \e[H
row 0 line 1
> 3j
row 0 line 4
> .
row 0 line 7
> 5z
row 0 line 16
row 4 line 20
row 5 long 48%
> \x03
> q
exit 0
EOT

run plus +12g long <<'EOT'
row 0 line 12
> q
exit 0
EOT

run number -4 long <<'EOT'
row 2 line 3
row 3 long 6%
> q
exit 0
EOT

run shell short <<'EOT'
row 0 one
> !echo of %\r
row 3 of short
row 4 (press a key)
>  
row 0 one
row 2 short (END)
> wcopy\r
row 2 short (END)
> |sort -r\r
row 3 two
row 4 one
>  
row 0 one
> q
exit 0
EOT
cmp -s short copy || { echo 'more test: saved failed' >&2; failed=1; }

# the window changes size under it
run resized long <<'EOT'
row 8 line 9
size 40 5
row 3 line 4
row 4 long 9%
> q
exit 0
EOT

MOREKEYS='x=q ^N=j' "$tmp/pty" "$more" long <<'EOT' || { echo 'more test: keymap failed' >&2; failed=1; }
row 0 line 1
> \x0e
row 0 line 2
> x
exit 0
EOT

MORE='-n 5' "$tmp/pty" "$more" long <<'EOT' || { echo 'more test: MORE failed' >&2; failed=1; }
row 3 line 4
row 4 long 9%
> q
exit 0
EOT

# no terminal: the files as they are, empty lines apart with -s
"$more" -s marks short | is copied "$(printf 'b\bbo\bol\bld\bd _\bu_\bn a\tb \001 ^\n\nafter the gap\none\ntwo')"
echo through | "$more" | is piped through
"$more" none 2>/dev/null
echo $? | is missing 1

exit $failed
