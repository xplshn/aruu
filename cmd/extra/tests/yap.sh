#!/bin/sh
# yap.sh YAP CC [CFLAGS...]: the pager of minix as a person meets it, on a pseudo terminal (the
# pty.c of libredline), keys typed and the screen read. run from the top of the tree
set -u
yap=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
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
printf 'one\ntwo\n' >short
printf '0123456789012345678901234567890123456789ABC\nnext\n' >wide
cp short grow

# run NAME ARGS...: yap on a terminal of ten rows, driven by the script on stdin
run() {
	name=$1
	shift
	{
		echo 'size 40 10'
		cat
	} | env -i PATH=/bin:/usr/bin TERM=xterm LANG=C.UTF-8 EDITOR=true "$tmp/pty" "$yap" "$@" ||
		{ echo "yap test: $name failed" >&2; failed=1; }
}

run pages long <<'EOT'
row 0 line 1
row 8 line 9
row 9 long, 1-9 (Top)
>  
row 0 line 9
row 9 long, 9-17 (40%)
> -
row 0 line 1
> j
row 0 line 2
> k
row 0 line 1
> l
row 0 line 33
row 8 ~
row 9 long, 33-40 (Bottom)
> \\^
row 0 line 1
> 12j
row 0 line 12
> s
row 0 line 21
> f
row 0 line 37
row 4 ~
> q
exit 0
EOT

run sizes long <<'EOT'
row 0 line 1
> 12j
row 0 line 12
> 5z
row 0 line 16
row 4 line 20
row 5 long, 16-20 (48%)
> .
row 0 line 20
> m
> l
row 0 line 37
> x
row 0 line 20
> x
row 0 line 37
> \x27
row 0 line 20
> 50%
row 0 line 21
> \e[B
row 0 line 22
> \e[5~
row 0 line 18
> q
exit 0
EOT

run searching long <<'EOT'
row 0 line 1
> /line 2\r
row 0 line 18
row 2 line 20
> n
row 2 line 27
> r
row 2 line 24
> /nothing\r
row 9 long, 22-30 pattern not found
> ?ne 1$\r
row 0 line 1
> /LINE 2\r
row 9 long, 1-9 pattern not found
> /\e[A\e[A\e[A\e[A\r
row 2 line 20
> G
row 0 line 33
> g
row 0 line 1
> q
exit 0
EOT

run filtering long <<'EOT'
row 0 line 1
> &line 1\r
row 1 line 10
row 9 long, 1-17 (Top) &line 1
> &!line\r
row 9 long, 1-17 no line matches
> &\r
row 1 line 2
> q
exit 0
EOT

run files long short <<'EOT'
row 0 line 1
> l
row 9 long, 33-40 (Next: short)
>  
row 0 one
row 9 short, 1-2 (Previous: long, Bottom)
> -
row 9 long, 33-40 (Next: short)
> N
row 0 one
> P
row 0 line 1
> N
row 0 one
>  
exit 0
EOT

run helping long <<'EOT'
row 0 line 1
> h
row 0 Commands of yap, each after a count wher
> q
row 0 line 1
> u
row 9 long, 1-9 type h for help
> q
exit 0
EOT

run sideways wide <<'EOT'
row 1 ABC
> >
row 0 01234567890123456789ABC
row 9 wide, 1-2 (Top, Bottom) column 21
> <
row 0 012345678901234567890123456789012345678>
> W
row 1 ABC
> #
row 0      1 012345678901234567890123456789012
> q
exit 0
EOT

# what is added to the file is seen when it is followed, and any key ends that
run following grow <<'EOT'
row 1 two
> !echo more >>%\r
row 9 (press a key)
>  
row 1 two
> t
row 2 more
row 9 waiting for more, a key stops
> x
row 9 grow, 1-3 (Top, Bottom)
> q
exit 0
EOT

run fits -F short <<'EOT'
row 0 one
row 1 two
exit 0
EOT

run command '+/line 33' long <<'EOT'
row 0 line 31
row 2 line 33
> q
exit 0
EOT

run lines -5 long <<'EOT'
row 4 line 5
row 5 long, 1-5 (Top)
> q
exit 0
EOT

# a pipe is looked at while the keys come from the terminal
"$tmp/pty" /bin/sh -c "printf '1\n2\n3\n' | TERM=xterm '$yap'" <<'EOT' || { echo 'yap test: pipe failed' >&2; failed=1; }
row 2 3
row 23 standard-input, 1-3 (Top, Bottom)
> q
exit 0
EOT

YAPKEYS='qui=x:chm=X' YAP=5 "$tmp/pty" "$yap" long <<'EOT' || { echo 'yap test: keys failed' >&2; failed=1; }
row 5 long, 1-5 (Top)
> q
row 5 long, 1-5 unknown command
> X
> q
exit 0
EOT

# no terminal: the files as they are
"$yap" short short | { got=$(cat); [ "$got" = "$(cat short short)" ]; } ||
	{ echo 'yap test: copied failed' >&2; failed=1; }

exit $failed
