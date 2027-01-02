#!/bin/sh
# run.sh MKMAN: the pages made of tool.c are those kept beside it, and what is wrong
# in a source is said. with UPDATE=1 the kept pages are written anew
mkman=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$mkman" ] || { echo "run.sh: $1 is not a program" >&2; exit 2; }
root=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$root" || exit 2
here=scripts/mkman/tests
dir=$(mktemp -d) || exit 2
trap 'rm -rf "${dir:?}"' EXIT
failed=0

fail() {
	echo "mkman test: $1" >&2
	failed=1
}

# page NAME ARGS...: what mkman makes of tool.c with ARGS is the kept file NAME
page() {
	name=$1
	shift
	"$mkman" -c $here/config.kv -d "January 1, 2027" "$@" $here/tool.c > "$dir/$name" 2> "$dir/$name.err"
	if [ "${UPDATE:-}" = 1 ]; then
		cp "$dir/$name" "$here/$name"
		cp "$dir/$name.err" "$here/$name.err"
	fi
	diff -u "$here/$name" "$dir/$name" >&2 || fail "$name differs"
	diff -u "$here/$name.err" "$dir/$name.err" >&2 || fail "the warnings of $name differ"
}

page tool.8 -s 1
page tool.es.8 -l es-ar-sgo -m scripts/mkman/man.msg
page tool.dj -f djot

# wrong WHAT SOURCE: mkman fails on the source and says WHAT
wrong() {
	printf '%b' "$2" > "$dir/wrong.c"
	"$mkman" "$dir/wrong.c" > /dev/null 2> "$dir/wrong.err" && fail "no error for $1"
	grep -q "$1" "$dir/wrong.err" || fail "wanted [$1], got [$(cat "$dir/wrong.err")]"
}

wrong 'is not a section' '// ?man a: b\n// ?man ## Nonsense\n'
wrong 'is described twice' '// ?man a: b\n// ?man -a: One.\n// ?man -a: Two.\n'
wrong 'no ?man comment' 'int x;\n'
wrong 'has one option' '// ?man a: b\n// ?man -a{x}: One.\n'
wrong 'defines no nothing' '// ?man a: b\n// ?man code: #nothing\n'

# a group with one option built is no group, when the others are gated out
printf '// ?man a: b\n// ?man -a{x}: One.\n#if FEATURE_OFF\n// ?man -b{x}: Two.\n#endif\n' > "$dir/g.c"
"$mkman" -c $here/config.kv "$dir/g.c" > "$dir/g.8" 2> /dev/null || fail "a group gated down to one option is refused"
grep -qF '\-b' "$dir/g.8" && fail "an option which is not built is in the page"

# the arguments are the operands: an option of the page named among them would be printed twice
printf '// ?man a: b\n// ?man It is.\n// ?man -a: One.\n// ?man arguments: [-a] file\n' > "$dir/r.c"
"$mkman" -n "$dir/r.c" 2>&1 | grep -q 'arguments name -a' || fail "a repeated option is not said"

# a quoted word of a synopsis is typed as it stands
printf '// ?man a: b\n// ?man It is.\n// ?man synopsis: `read` disk\n' > "$dir/s.c"
"$mkman" -c $here/config.kv "$dir/s.c" > "$dir/s.8" 2> /dev/null || fail "a quoted subcommand is refused"
grep -qF 'fBread' "$dir/s.8" || fail "a quoted subcommand is not one"

# a tracked piece of code is stamped, and a change of it is said
printf '// ?man a: b\n// ?man It is.\n// ?man tracks: #f\nint f(void) { return 1; }\n' > "$dir/t.c"
"$mkman" -u "$dir/t.c" || fail "cannot stamp"
"$mkman" -n -W "$dir/t.c" || fail "a stamped source is warned about"
sed 's/return 1/return 2/' "$dir/t.c" > "$dir/t2.c"
"$mkman" -n "$dir/t2.c" 2>&1 | grep -q 'changed since' || fail "a change of tracked code is not said"

# one grammar for message files: the one of msg.sh
sh scripts/msg.sh -l es-ar-sgo -o "$dir/catalog" catalog es-ar-sgo $here/tool_man.msg scripts/mkman/man.msg \
	$(find cmd -name '*_man.msg') || fail "msg.sh refuses a manual message file"
exit $failed
