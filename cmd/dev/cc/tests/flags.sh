#!/bin/sh
# flags.sh CC [flags]: what the command line says to the preprocessor
set -u
# the script changes directory to its work dir, so a compiler given by a relative path is made absolute first
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
set -- "$cc" "$@"
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "flags: $*"; exit 1; }
case $("$@" -dumpmachine) in
x86_64-*) [ "$("$@" -m32 -dumpmachine | cut -d- -f1)" = i386 ] || fail "-m32 -dumpmachine names another machine" ;;
esac
printf '#include <first.h>\nint main(void) { return FORCED - SECOND - VALUE(1); }\n' > main.c
printf '#define FORCED 5\n' > forced.h
"$@" -I "$dir/inc" -include forced.h '-DVALUE(x)=((x)+2)' -MMD -MF main.d -MP -c main.c -o main.o || fail "compile"
[ -s main.o ] || fail "no object"
grep -q '^main.o: main.c' main.d || fail "dependency target: $(cat main.d)"
for f in forced.h inc/first.h inc/second.h; do
	grep -q "$f" main.d || fail "dependency on $f is missing"
done
grep -q 'second.h:$' main.d || fail "no phony target"
grep -q stddef main.d && fail "a system header with -MMD"
"$@" -I "$dir/inc" -include forced.h '-DVALUE(x)=x' -M main.c > all.d || fail "-M"
grep -q '^main.o: main.c' all.d || fail "-M output: $(cat all.d)"
"$@" -I "$dir/inc" -include forced.h "-DVALUE(x)=((x)+2)" -fdebug-prefix-map=/a=/b -c main.c -o mapped.o || fail "-fdebug-prefix-map"
"$@" -I "$dir/inc" -include forced.h "-DVALUE(x)=((x)+2)" -c main.c -o plain.o || fail "compile without the map"
cmp -s mapped.o plain.o || fail "-fdebug-prefix-map changes the object, which has no debug info to map"
"$@" -I "$dir/inc" -DVALUE=1 -UVALUE -include forced.h -E main.c > main.i || fail "-E"
grep -q 'return 5 - 2 - VALUE(1)' main.i || fail "-E output: $(tail -2 main.i)"
printf '#define Y 7\nint y = Y;\n' | "$@" -E - > stdin.i || fail "-E of standard input"
grep -q 'int y = 7' stdin.i || fail "-E of standard input: $(tail -2 stdin.i)"
"$@" -I "$dir/inc" -include forced.h '-DVALUE(x)=((x)+2)' -MD -c main.c || fail "-MD"
[ -s main.d ] && [ -s main.o ] || fail "-MD without -o"
printf 'struct in { int a, b; };\nstruct out { int tag; struct in; } o;\nint main(void) { o.b = 3; return o.b - 3 + (sizeof o != 12); }\n' > ms.c
"$@" -fms-extensions -o ms ms.c && ./ms || fail "-fms-extensions"
# what a compiler does not claim to have it must refuse
printf '#if !__has_attribute(vector_size)\ntypedef int v4 __attribute__((vector_size(16)));\n#error reached\n#endif\n' > vec.c
if ! "$@" -c vec.c 2>err; then
	grep -q "attribute 'vector_size' is not supported\|reached" err || fail "vector_size: $(cat err)"
fi
printf 'int x __attribute__((no_such_thing(1, "a")));\n' > unknown.c
"$@" -c unknown.c 2>err || fail "an unknown attribute: $(cat err)"
grep -q 'warning:.*no_such_thing' err || fail "warning: $(cat err)"
printf 'void f(void) { int x __attribute__((section("s"))); }\n' > local.c
"$@" -c local.c 2>err && fail "a section on a local passed"
# what a kernel asks of the code, where the target can
printf 'extern int e;\nvoid s(void *);\nint f(int (*g)(void)) { char b[256]; s(b); return e + g(); }\n' > k.c
if "$@" -fno-pie -mno-sse -mindirect-branch=thunk-extern -mfunction-return=thunk-extern \
	-ftrivial-auto-var-init=zero -S -o k.s k.c 2>err; then
	grep -q 'call[q]* __x86_indirect_thunk_' k.s && grep -q 'jmp __x86_return_thunk' k.s ||
		fail "no thunks"
	grep -q 'gotpcrel' k.s && fail "-fno-pie still goes through the got"
	grep -q 'call[q]* memset' k.s || fail "-ftrivial-auto-var-init=zero left an array"
else
	grep -q 'no -m on the target' err || fail "kernel flags: $(cat err)"
fi
# without sse no float register is touched, also when values move between stack slots
cat > rotate.c <<'END'
void call(void);
unsigned
rotate(const unsigned *p, int n)
{
	unsigned v0 = p[0]; unsigned v1 = p[1]; unsigned v2 = p[2]; unsigned v3 = p[3]; unsigned v4 = p[4]; unsigned v5 = p[5]; unsigned v6 = p[6]; unsigned v7 = p[7]; unsigned v8 = p[8]; unsigned v9 = p[9]; unsigned v10 = p[10]; unsigned v11 = p[11]; unsigned v12 = p[12]; unsigned v13 = p[13]; unsigned v14 = p[14]; unsigned v15 = p[15]; unsigned v16 = p[16]; unsigned v17 = p[17]; unsigned v18 = p[18]; unsigned v19 = p[19]; 

	while (n--) {
		unsigned first = v0;

		v0 = v1; v1 = v2; v2 = v3; v3 = v4; v4 = v5; v5 = v6; v6 = v7; v7 = v8; v8 = v9; v9 = v10; v10 = v11; v11 = v12; v12 = v13; v13 = v14; v14 = v15; v15 = v16; v16 = v17; v17 = v18; v18 = v19; v19 = first;
		call();
	}
	return v0 * 1u ^ v1 * 2u ^ v2 * 3u ^ v3 * 4u ^ v4 * 5u ^ v5 * 6u ^ v6 * 7u ^ v7 * 8u ^ v8 * 9u ^ v9 * 10u ^ v10 * 11u ^ v11 * 12u ^ v12 * 13u ^ v13 * 14u ^ v14 * 15u ^ v15 * 16u ^ v16 * 17u ^ v17 * 18u ^ v18 * 19u ^ v19 * 20u;
}
END
printf '%s\n' 'unsigned rotate(const unsigned *, int);' 'void call(void) {}' \
	'int main(void) { unsigned p[20], i, want = 0; for (i = 0; i < 20; ++i) p[i] = i * 7 + 1;' \
	'for (i = 0; i < 20; ++i) want ^= p[(i + 7) % 20] * (i + 1); return rotate(p, 7) != want; }' > rotated.c
"$@" -mno-sse -S -o rotate.s rotate.c || fail "-mno-sse"
grep -q xmm rotate.s && fail "-mno-sse left a float register"
"$@" -o rotated rotate.s rotated.c && ./rotated || fail "values moved between slots without sse"
# code with floats among code without takes them back
printf '%s\n' 'double scale(double x) { return x * 1.5; }' > scale.c
"$@" -mno-sse -msse -msse2 -S -o scale.s scale.c && grep -q xmm scale.s || fail "-msse does not take -mno-sse back"
# thunks written in place, where the code can name no other: a call through a pointer still arrives
printf '%s\n' 'static int twice(int v) { return 2 * v; }' 'int (*volatile pick)(int) = twice;' \
	'int main(void) { return pick(21) != 42 || pick(1) != 2; }' > thunk.c
if "$@" -mindirect-branch=thunk-inline -mindirect-branch-register -S -o thunk.s thunk.c 2>err; then
	grep -q 'call[q]*[ 	]*\*' thunk.s && fail "an indirect call with thunks asked for"
	grep -q 'lfence' thunk.s || fail "no thunk in place"
	grep -q '__x86_indirect_thunk' thunk.s && fail "a thunk of another file"
	"$@" -o thunk thunk.s && ./thunk || fail "a call through a thunk in place"
else
	grep -q 'no -m on the target' err || fail "thunk-inline: $(cat err)"
fi
# a canary where there are stack objects, unless the function says not
printf 'void s(void *);\nvoid f(void) { char b[16]; s(b); }\n__attribute__((no_stack_protector)) void g(void) { char b[16]; s(b); }\n' > ssp.c
"$@" -fstack-protector-strong -S -o ssp.s ssp.c || fail "-fstack-protector-strong"
[ "$(grep -c 'call[q]*[ 	]*__stack_chk_fail' ssp.s)" = 1 ] || fail "one canary: $(grep -c chk ssp.s)"
"$@" -fstack-protector-strong -fno-stack-protector -S -o ssp.s ssp.c || fail "-fno-stack-protector"
grep -q __stack_chk_fail ssp.s && fail "a canary with -fno-stack-protector"
# what is passed to the linker stays between the files it was written between
printf '#!/bin/sh\necho "$@"\n' > ld && chmod +x ld
"$@" --ld-path="$work/ld" -pthread -Wl,--whole-archive a.a -Wl,--no-whole-archive > order || fail "link order"
grep -q -- '--whole-archive a.a --no-whole-archive .*-l pthread\|--whole-archive a.a --no-whole-archive -l pthread' order ||
	fail "link order: $(cat order)"
"$@" --ld-path="$work/ld" -L/asked/for -lx > order || fail "-L order"
# before any directory of this system
case $(sed "s|/asked/for.*||" order) in *"-L /"*) fail "-L order: $(cat order)" ;; esac
"$@" --ld-path="$work/ld" -nostartfiles a.a > order && ! grep -q -- :crt order && grep -q -- '-l c' order ||
	fail "-nostartfiles: $(cat order)"
"$@" --ld-path="$work/ld" -nodefaultlibs a.a > order && grep -q -- :crt order && ! grep -q -- '-l c\( \|$\)\|libccrt' order ||
	fail "-nodefaultlibs: $(cat order)"
# the runtime of the compiler goes where the libraries of the system do
"$@" --ld-path="$work/ld" a.a > order && grep -q -- '-l c .*libccrt\.a' order || fail "runtime: $(cat order)"
printf '#include <stddef.h>\n#include <stdio.h>\n' > inc.c
! "$@" -nostdlibinc -E inc.c > /dev/null 2> order && grep -q stdio.h order && ! grep -q stddef.h order ||
	fail "-nostdlibinc: $(cat order)"
printf 'int x;\n' > m.c
"$@" -no-pie -c m.c -o m.o 2> order || fail "-no-pie: $(cat order)"
"$@" --version | grep -q aruu || fail "--version"
printf 'void f(void){__builtin_ia32_pause();}\n' > p.c
"$@" -S p.c -o p.s && grep -qw pause p.s || fail "__builtin_ia32_pause"
# a -I directory that is a system one keeps its place among those
mkdir first second || fail "mkdir"
echo 'int of_first;' > first/which.h
echo 'int of_second;' > second/which.h
printf '#include <which.h>\n' > which.c
"$@" -I first -I second -isystem first -E which.c > order && grep -q of_second order ||
	fail "-I of a system directory: $(cat order)"
# a failure is said by the stage that had it, not by the ones stopped for it
echo 'int main(void) { return nothing; }' > bad.c
"$@" -c bad.c -o bad.o 2> order && fail "an undeclared name"
grep -q signaled order && fail "a stopped stage is reported: $(cat order)"
# what is read from standard input is no dependency
echo '#include <stddef.h>' | "$@" -Wp,-MD,stdin.d -E -x c - -o stdin.i || fail "-MD of standard input"
grep -q stddef stdin.d && ! grep -q '<stdin>' stdin.d || fail "standard input as a dependency: $(cat stdin.d)"
# a table of what is const is not writable. one of addresses is written by the loader of what moves,
# and by none of what is linked in place
printf 'static int x;\nint *const table[] = {&x};\nconst int list[] = {1, 2};\nconst int *const rows[][1] = {{list}};\n' > table.c
"$@" -fno-pie -S -o fixed.s table.c && "$@" -fpie -S -o moved.s table.c || fail "-fno-pie"
grep -q '^\.data\|data\.rel\.ro' fixed.s && fail "-fno-pie leaves a const table to be written"
grep -q '^\.data' moved.s && fail "a const array is writable"
grep -q 'data\.rel\.ro' moved.s || fail "-fpie puts a table the loader writes with what is read only"
# __PIC__ and __PIE__ say which flag of position independent code is in force
printf '__PIC__ __PIE__\n' > pic.c
[ "$("$@" -fPIC -E -P pic.c)" = '2 __PIE__' ] || fail "the macros of -fPIC"
[ "$("$@" -fpie -E -P pic.c)" = '1 1' ] || fail "the macros of -fpie"
[ "$("$@" -fpie -fno-pic -E -P pic.c)" = '__PIC__ __PIE__' ] || fail "-fno-pic takes back -fpie"
# 32 bit x86 reaches its own data from the table of addresses
printf 'static int x;\nint f(void) { return x; }\n' > got.c
"$@" -m32 -fpic -S -o got.s got.c && grep -q '@GOTOFF' got.s || fail "-m32 -fpic"
# a comment of assembly may begin like a directive, and goes with the group it is skipped in
printf '#if 0\n\t# "one" two\n\t# three\n#endif\nend\n\t# kept\n' > skip.S
"$@" -E -P -x assembler-with-cpp skip.S > order || fail "preprocessing assembly"
[ "$(tr -d ' \t' < order | grep . | tr '\n' ,)" = 'end,#kept,' ] || fail "comments of a skipped group: $(cat order)"
# a 32 bit program links with the runtime of its width, where there is a libc of it
if said=$("$@" -m32 -o div64 "$dir"/div64.c 2>&1); then
	./div64 || fail "64 bit division at 32 bits, line $?"
else
	case $said in
	*'no i386 libc'*) ;;
	*) fail "linking for i386: $said" ;;
	esac
fi
# -ffile-prefix-map renames what __FILE__ gives
printf '__FILE__\n' > file.c
[ "$("$@" -E -P -ffile-prefix-map=fi=FI file.c)" = '"FIle.c"' ] || fail "-ffile-prefix-map"
"$@" -fsyntax-only m.c && [ ! -e m.o.new ] && [ ! -e a.out ] || fail "-fsyntax-only"
echo 'int x = y;' > wrong.c
"$@" -fsyntax-only wrong.c 2>err && fail "-fsyntax-only passed an error"
# a quotient that rounds is computed by the program, as it may have changed how
printf 'double f(void) { return 1.0 / 3.0; }\n' > round.c
"$@" -frounding-math -S -o round.s round.c 2>err && grep -q div round.s || fail "-frounding-math: $(cat err)"
echo "flags: ok"
