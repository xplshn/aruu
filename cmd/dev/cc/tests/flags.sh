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
	grep -q 'callq __x86_indirect_thunk_' k.s && grep -q 'jmp __x86_return_thunk' k.s ||
		fail "no thunks"
	grep -q 'gotpcrel' k.s && fail "-fno-pie still goes through the got"
	grep -q 'callq memset' k.s || fail "-ftrivial-auto-var-init=zero left an array"
else
	grep -q 'no -m on the target' err || fail "kernel flags: $(cat err)"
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
echo "flags: ok"
