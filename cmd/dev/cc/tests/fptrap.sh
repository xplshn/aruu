#!/bin/sh
# fptrap.sh CC [flags]: a float operation raises its exception where it is
# written and nowhere else, so none is moved, merged or folded away
set -u
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
fail() { echo "fptrap: $*"; exit 1; }
# the exception functions are in libm with some libcs
"$@" -o "$work/fptrap" "$dir/fptrap/fptrap.c" -lm || fail "compile"
"$work/fptrap" || fail "failed at line $? (mod 256)"
echo "fptrap: ok"
