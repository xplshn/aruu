#!/bin/sh
# visibility.sh CC: which external symbols the assembly hides or protects. the pragma hides what it says, -fvisibility=hidden
# hides every external symbol that does not say default, and an explicit default is kept by both
set -u
[ $# -gt 0 ] || { echo "visibility: a compiler is wanted" >&2; exit 2; }
# the script changes directory to its work dir, so a compiler given by a relative path is made absolute first
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "visibility: $*"; exit 1; }

cat > v.c <<'EOF'
int plain(void) { return 1; }
__attribute__((visibility("default"))) int dflt(void) { return 2; }
#pragma GCC visibility push(hidden)
int prag(void) { return 3; }
__attribute__((visibility("default"))) int pragdflt(void) { return 4; }
#pragma GCC visibility pop
__attribute__((visibility("protected"))) int prot(void) { return 5; }
__attribute__((visibility("protected"))) int protdata = 6;
int use(void) { return plain() + dflt() + prag() + pragdflt() + prot() + protdata; }
EOF

# hidden NAME: the assembly of the object says NAME is hidden
hidden() {
	grep -q "^[[:space:]]*\.hidden[[:space:]]*$1\$" "$2"
}

"$cc" "$@" -S -o plain.s v.c || fail "compile"
"$cc" "$@" -fvisibility=hidden -S -o hidden.s v.c || fail "compile with -fvisibility=hidden"
"$cc" "$@" -fvisibility=default -S -o default.s v.c || fail "compile with -fvisibility=default"

hidden prag plain.s || fail "the pragma hides prag"
hidden plain plain.s && fail "without a flag plain is hidden"
hidden dflt plain.s && fail "without a flag dflt is hidden"
hidden pragdflt plain.s && fail "pragdflt says default, and the pragma hid it"

hidden plain hidden.s || fail "-fvisibility=hidden does not hide plain"
hidden use hidden.s || fail "-fvisibility=hidden does not hide use"
hidden dflt hidden.s && fail "-fvisibility=hidden hid dflt, which says default"
hidden pragdflt hidden.s && fail "-fvisibility=hidden hid pragdflt, which says default"
hidden prag hidden.s || fail "-fvisibility=hidden lost the pragma's hidden prag"

hidden plain default.s && fail "-fvisibility=default hid plain"
hidden prag default.s || fail "-fvisibility=default lost the pragma's hidden prag"

for f in plain.s hidden.s; do
	grep -q '^[[:space:]]*\.protected[[:space:]]*prot$' $f || fail "$f does not protect prot"
	grep -q '^[[:space:]]*\.protected[[:space:]]*protdata$' $f || fail "$f does not protect protdata"
	hidden prot $f && fail "$f hides what says protected"
done

echo "visibility: ok"
