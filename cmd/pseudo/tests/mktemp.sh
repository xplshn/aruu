#!/bin/sh
# mktemp.sh MKTEMP: what the template and the options name, as the kernel scripts write them
mktemp=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$mktemp" ] || { echo "mktemp.sh: $1 is not a program" >&2; exit 2; }
work=$("$mktemp" -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
failed=0
fail() { echo "mktemp test: $*" >&2; failed=1; }
mkdir env dir

f=$("$mktemp" ./.tmp.XXX) && [ -f "$f" ] || fail "three X"
case $f in ./.tmp.???) ;; *) fail "three X named $f" ;; esac
[ "$f" != ./.tmp.XXX ] || fail "the X were kept"
f=$("$mktemp" t-XXXXXX.c) && [ -f "$f" ] || fail "a suffix"
case $f in t-??????.c) ;; *) fail "a suffix named $f" ;; esac
"$mktemp" aXX 2> err && fail "two X"
"$mktemp" XXX/a 2> err && fail "X in a directory of the template"
f=$(TMPDIR=$work/env "$mktemp") && [ -f "$f" ] && [ "${f%/*}" = "$work/env" ] || fail "no template takes TMPDIR, got $f"
f=$(TMPDIR=$work/env "$mktemp" -p dir aXXX) && [ "${f%/*}" = dir ] || fail "-p over TMPDIR, got $f"
f=$(TMPDIR=$work/env "$mktemp" -t -p dir aXXX) && [ "${f%/*}" = "$work/env" ] || fail "-t takes TMPDIR over -p, got $f"
f=$(TMPDIR=$work/env "$mktemp" --tmpdir aXXXX) && [ -f "$f" ] && [ "${f%/*}" = "$work/env" ] || fail "--tmpdir, got $f"
f=$(TMPDIR=$work/env "$mktemp" --tmpdir=dir aXXXX) && [ -f "$f" ] && [ "${f%/*}" = dir ] || fail "--tmpdir=dir, got $f"
"$mktemp" -t dir/aXXX 2> err && fail "-t with a directory"
"$mktemp" -p dir /aXXX 2> err && fail "-p with an absolute template"
d=$("$mktemp" -d dXXX) && [ -d "$d" ] || fail "-d"
f=$("$mktemp" -u uXXX) && [ ! -e "$f" ] || fail "-u a file"
d=$("$mktemp" -d -u uXXX) && [ ! -e "$d" ] || fail "-d -u"
"$mktemp" -q none/aXXX 2> err && fail "a missing directory"
[ ! -s err ] || fail "-q spoke: $(cat err)"
exit $failed
