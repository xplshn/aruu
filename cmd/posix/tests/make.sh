#!/bin/sh
# make.sh MAKE: ?= leaves a macro alone when it has a value, a built-in default included, as the other makes do,
# and the environment, the command line and a plain assignment win over it
make=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$make" ] || { echo "make.sh: $1 is not a program" >&2; exit 2; }
t=$(mktemp -d) || exit 1
trap 'rm -rf "${t:?}"' EXIT
failed=0

# check WANTED ENVSET ARGS...: the makefile in $t is run with ENVSET in the environment only, and prints CC
check() {
	want=$1 envset=$2
	shift 2
	got=$(cd "$t" && env -i PATH="$PATH" $envset "$make" "$@" 2>&1)
	[ "$got" = "$want" ] || { echo "make test: wanted [$want], got [$got]" >&2; failed=1; }
}

printf 'CC ?= cc -static\nall:\n\t@echo $(CC)\n' > "$t/Makefile"
check "c99" ""
check "fromenv" "CC=fromenv"
check "cmdline" "" CC=cmdline
printf 'CC = plain\nCC ?= never\nall:\n\t@echo $(CC)\n' > "$t/Makefile"
check "plain" ""
printf 'X ?= one\nX ?= two\nall:\n\t@echo $(X)\n' > "$t/Makefile"
check "one" ""
# -C changes directory before the makefile is read, each from the one before, and -f is found there
mkdir -p "$t/one/two"
printf 'all:\n\t@echo there\n' > "$t/one/two/Makefile"
check "there" "" -C one -Ctwo
check "there" "" -Cone/two -f Makefile
exit $failed
