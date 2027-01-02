#!/bin/sh
# printf.sh PRINTF SH: what POSIX asks of escapes, %b and %c, of the program and of the builtin of sh
[ $# = 2 ] || { echo "usage: printf.sh PRINTF SH" >&2; exit 2; }
failed=0
printf_bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
sh_bin=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")

# check WANTED ARGS...: both write WANTED. the dot keeps the newlines at the end
check() {
	want=$1.
	shift
	for who in program builtin; do
		if [ "$who" = program ]; then
			got=$("$printf_bin" "$@" 2>&1; echo .)
		else
			got=$("$sh_bin" -c 'printf "$@"' sh "$@" 2>&1; echo .)
		fi
		if [ "$got" != "$want" ]; then
			echo "printf test: $who $*: wanted [$want], got [$got]" >&2
			failed=1
		fi
	done
}

# the escapes of the format
check '"\\
' '\"\\\\\n'
check 'A7' '\1017'
check 'a\c' 'a\\c'
# %b takes \0 and three octal digits, a width and a precision, and \c ends the output
check 'A7' '%b' '\01017'
check 'a\c' '%b' 'a\\c'
check '  ab|' '%4b|' 'ab'
check 'ab  |' '%-4b|' 'ab'
check 'ab  |' '%*b|' '-4' 'ab'
check 'a|' '%.1b|' 'ab'
check 'ab' '%b|' 'ab\c' 'cd'
# neither %c nor a quoted character reads escapes, and -- ends the options
check '\' '%c' '\n'
check '92' '%d' "'\\n"
check 'x' -- x
exit $failed
