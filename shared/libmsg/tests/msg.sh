#!/bin/sh
# msg.sh CC [CFLAGS...]: libmsg against the messages of t.msg (msg_test.c), msg_env against the environment, and
# msg.awk against files it has to refuse. run from the top of the tree
set -eu
cc=$1
shift
tests=$(cd "$(dirname "$0")" && pwd)
lib=$(dirname "$tests")
top=$(cd "$lib/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "${tmp:?}"' EXIT
failed=0
fail() {
	echo "msg test: $*" >&2
	failed=1
}

gen() {
	sh "$top/scripts/msg.sh" -l es-ar-sgo "$@"
}

gen -o "$tmp/t_msg.h" header "$tests/t.msg"
gen -o "$tmp/t_msg.c" source "$tests/t.msg"
gen -o "$tmp/libmsg_msg.h" header "$lib/libmsg.msg"
gen -o "$tmp/libmsg_msg.c" source "$lib/libmsg.msg"
gen -o "$tmp/errno_msg.h" header "$lib/errno.msg"
gen -o "$tmp/errno_msg.c" source "$lib/errno.msg"
mkdir "$tmp/locale"
gen -o "$tmp/locale/es-ar-sgo" catalog es-ar-sgo "$tests/t.msg" "$lib/libmsg.msg" "$lib/errno.msg"
# the second es-ar-sgo, and catalogs that are not whole
sed 's/^\(    es-ar-sgo      \)hola$/\1buenas/' "$tests/t.msg" > "$tmp/t.msg"
gen -o "$tmp/locale/next" catalog es-ar-sgo "$tmp/t.msg" "$lib/libmsg.msg"
printf 't_hello\000ho' > "$tmp/locale/short"
printf 't_quoted\000b\000t_hello\000a\000' > "$tmp/locale/unsorted"
printf 't_denied\000{0} {1} {2}\000t_quoted\000\302\277uno?\000' > "$tmp/locale/partial"

# the library with the catalog dir of the test
"$cc" "$@" -D_POSIX_C_SOURCE=200809L -DARUU_PATH_LOCALE="\"$tmp/locale\"" -I"$top/shared" -I"$lib" -I"$tmp" \
	-o "$tmp/msg_test" "$tests/msg_test.c" "$lib/msg.c" "$lib/fmt.c" "$lib/reason.c" \
	"$tmp/t_msg.c" "$tmp/libmsg_msg.c" "$tmp/errno_msg.c"

LOCALE_DIR="$tmp/locale" "$tmp/msg_test" 2> "$tmp/said" || { cat "$tmp/said" >&2; fail "msg_test"; }
# each thing refused or missing is said, the missing one once
for want in "fr-fr: " "not the name of a locale" "cut short or damaged" "no t_hello, so" "names a value"; do
	grep -q -- "$want" "$tmp/said" || fail "msg_test said no \"$want\""
done
[ "$(grep -c 'no t_hello, so' "$tmp/said")" = 1 ] || fail "a missing message is said more than once"

# msg_test moved the second catalog over the first
gen -o "$tmp/locale/es-ar-sgo" catalog es-ar-sgo "$tests/t.msg" "$lib/libmsg.msg" "$lib/errno.msg"
# env WANTED VAR=value...: what msg_env takes from that environment
env_takes() {
	want=$1
	shift
	got=$(env -i LOCALE_DIR="$tmp/locale" "$@" "$tmp/msg_test" env 2> "$tmp/said") || fail "env $*"
	[ "$got" = "$want" ] || fail "env $*: got $got, wanted $want"
}
env_takes hello
env_takes hello LANG=C
env_takes hello LANG=en_US.UTF-8
env_takes hola LANG=es_AR.UTF-8
env_takes hello LANG=es_AR.UTF-8 LC_MESSAGES=POSIX
env_takes hola LANG=C LC_ALL=es-ar-sgo
echo es-ar-sgo > "$tmp/session"
env_takes hola LANG=C LOCALE_FILE="$tmp/session"
env_takes hello LANG=fr_FR.UTF-8
grep -q "fr-fr" "$tmp/said" || fail "an unknown locale is not said"
env_takes hola LANG=es_AR LOCALE_FILE="$tmp/none"
grep -q "cannot read" "$tmp/said" || fail "an unreadable LOCALE_FILE is not said"

# a program built apart has a catalog of its own, found in a folder ahead of the systems
mkdir "$tmp/own"
sed 's/^\(    es-ar-sgo      \)hola$/\1buenas/' "$tests/t.msg" > "$tmp/t.msg"
gen -o "$tmp/own/es-ar-sgo.t" catalog es-ar-sgo "$tmp/t.msg"
env_takes buenas LANG=es_AR LOCALE_DIR="$tmp/own:$tmp/locale"

# says WANTED NAME VALUE...: what a script is given for a message, in the locale of LANG here
says() {
	want=$1
	shift
	got=$(env -i PATH="$PATH" LANG="$lang" sh "$top/scripts/msg.sh" say "$tests/t.msg" "$@" 2> "$tmp/said") || fail "say $*"
	[ "$got" = "$want" ] || fail "say $* ($lang): got $got, wanted $want"
}
lang=es_AR.UTF-8
says hola t_hello
says '¿un "nombre" \ con signos?' t_quoted
says 'se ha copiado 1 archivo' t_copied 1
says 'se han movido 3 a a&b{0}' t_moved 3 'a&b{0}'
lang=fr_FR.UTF-8
says '2 files copied' t_copied 2
says 'no socket at /x: gone' t_no_socket /x gone
lang=C
says 'moved to there' t_moved 1 there
for given in t_none 't_hello x' t_copied; do
	sh "$top/scripts/msg.sh" say "$tests/t.msg" $given > /dev/null 2>&1 && fail "say took $given"
done

# bad WANTED TEXT: a file msg.awk refuses, saying WANTED
bad() {
	want=$1
	printf '%b' "$2" > "$tmp/bad.msg"
	if gen -o "$tmp/bad.h" header "$tmp/bad.msg" 2> "$tmp/said"; then
		fail "taken: $want"
	else
		grep -q -- "$want" "$tmp/said" || fail "wanted \"$want\", said: $(cat "$tmp/said")"
	fi
}
two='    en-us a\n    es-ar-sgo b\n'
bad 'no es-ar-sgo' 'bad_a\n    en-us a\n'
bad 'no en-us' 'bad_a\n    es-ar-sgo a\n'
bad 'twice' "bad_a\n$two""bad_a\n$two"
bad 'twice' "bad_a\n    en-us a\n$two"
bad 'starts with bad_' "a\n$two"
bad 'lowercase letters' "bad_A\n$two"
bad 'no locale fr' "bad_a\n$two    fr c\n"
bad 'has no text' 'bad_a\n    en-us\n    es-ar-sgo b\n'
bad 'leaves out {x}' 'bad_a(x)\n    en-us {x}\n    es-ar-sgo b\n'
bad 'which the key does not name' 'bad_a\n    en-us {x}\n    es-ar-sgo b\n'
bad 'brace that names nothing' 'bad_a\n    en-us {\n    es-ar-sgo b\n'
bad 'takes no count' 'bad_a\n    en-us {n}\n    es-ar-sgo b\n'
bad 'and has a .one' 'bad_a(n)\n    en-us {n}\n    es-ar-sgo {n}\n'
bad 'and has a .one' "bad_a\n    en-us.one a\n$two    es-ar-sgo.one b\n"
bad 'no es-ar-sgo.one' 'bad_a(n)\n    en-us.one a\n    en-us {n}\n    es-ar-sgo {n}\n'
bad 'comes first' "bad_a(x, n)\n$two"
bad 'question mark without its pair' 'bad_a\n    en-us a?\n    es-ar-sgo b?\n'
bad 'question mark without its pair' 'bad_a\n    en-us a\n    es-ar-sgo \0302\0277b\n'
bad 'exclamation mark without its pair' 'bad_a\n    en-us a!\n    es-ar-sgo b!\n'
bad 'em dash' 'bad_a\n    en-us a \0342\0200\0224 b\n    es-ar-sgo b\n'
bad 'has a tab' 'bad_a\n    en-us a\tb\n    es-ar-sgo b\n'
bad 'no key' "$two"
exit $failed
