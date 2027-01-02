#!/bin/sh
# usage: sh run.sh LD
# links a program for each machine the host can compile and run, and checks a
# script against what lld makes of the same input
ld=${1:?usage: sh run.sh LD}
case $ld in /*) ;; *) ld=$PWD/$ld ;; esac
src=$(cd "$(dirname "$0")" && pwd) || exit 1
command -v clang >/dev/null && command -v llvm-ar >/dev/null || {
	echo "ld tests: skipped, no clang and llvm-ar"
	exit 0
}
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
. "$src/../../../../scripts/tags.sh"
cd "$tmp" || exit 1
status=0
failures=0

fail() {
	echo "$1: $2"
	status=1
	failures=$((failures + 1))
}

# run what was linked and compare with what it has to say
says() {
	$runner "./$1" >out 2>&1
	[ $? = 0 ] && cmp -s out "$src/want" || {
		fail "$target" "$1 says $(head -c 200 out | tr '\n' '|')"
		return 1
	}
}

machine() {
	target=$1 triple=$2 runner=$3 extra=$4
	if [ -n "$runner" ] && ! command -v "$runner" >/dev/null; then
		echo "$target: skipped, no $runner"
		return
	fi
	cp "$src/sys_$(tag_machine "$target").h" machine.h
	cc="clang --target=$triple $extra -O1 -ffreestanding -fno-stack-protector -fno-pie -fcommon -fno-asynchronous-unwind-tables -I."
	$cc -c "$src/main.c" "$src/lib1.c" "$src/lib2.c" 2>cc.log || {
		echo "$target: skipped, clang cannot compile for it"
		return
	}
	rm -f libx.a
	llvm-ar rcs libx.a lib1.o lib2.o
	before=$failures
	"$ld" -o plain main.o -L. -lx && says plain || fail "$target" "a plain link"
	"$ld" -o mapped main.o --whole-archive libx.a --no-whole-archive -Map map &&
		says mapped || fail "$target" "a whole archive"
	printf '%s\n' 'main.o "lib1.o"' ' lib2\.o' >words
	echo @words >more
	"$ld" -o response @more && says response || fail "$target" "arguments from a file"
	llvm-ar rcsT libthin.a lib1.o lib2.o
	"$ld" -o thin main.o libthin.a && says thin || fail "$target" "a thin archive"
	"$ld" -r -o part.o main.o lib1.o && "$ld" -o partial part.o lib2.o && says partial ||
		fail "$target" "a partial link"
	# a symbol with no name is one only if the strings begin with an empty one
	readelf -x .strtab part.o | awk '/0x00000000/ { print substr($2, 1, 2); exit }' | grep -qx 00 ||
		fail "$target" "the strings of the symbols do not begin with an empty one"
	$cc -ffunction-sections -fdata-sections -c "$src/main.c" "$src/lib1.c" "$src/lib2.c"
	"$ld" --gc-sections -o gc main.o lib1.o lib2.o && says gc || fail "$target" "gc"
	nm gc | grep -q lib_unused && fail "$target" "gc keeps what nothing uses"
	$cc -fPIC -c "$src/main.c" "$src/lib1.c" "$src/lib2.c"
	"$ld" -o pic main.o lib1.o lib2.o && says pic || fail "$target" "objects made with -fPIC"
	# where no libc is to be had, thread locals of -fPIC code want a thread pointer of their own
	case $target in
		aarch64 | riscv64)
			$cc -fPIC -c "$src/tlsfree.c" "$src/tlsfreedef.c" &&
				"$ld" -o tlsfree tlsfree.o tlsfreedef.o && [ "$($runner ./tlsfree)" = "tls 19" ] ||
				fail "$target" "thread locals of -fPIC code"
			;;
	esac
	$cc -fPIE -c "$src/pie.c" &&
		"$ld" -pie --no-dynamic-linker -o pie pie.o &&
		[ "$($runner ./pie)" = "pie 42" ] &&
		[ "$(od -An -tx1 -j16 -N1 pie | tr -d ' ')" = 03 ] || fail "$target" "a position independent program"
	# an address held in data is one a pie would have to adjust
	echo 'int x; int *p = &x; void _start(void) {}' >held.c
	$cc -fPIE -c held.c && ! "$ld" -pie -o held held.o 2>held.log && grep -q "held as an address" held.log ||
		fail "$target" "an address held in a pie is not refused"
	# the start files of another compiler load from the got with no register that holds its address
	if [ "$target" = i386 ]; then
		printf '%s\n' '.globl _start' '_start: movl held@GOT, %ecx' 'movl (%ecx), %ebx' 'movl $1, %eax' 'int $0x80' \
			'.data' 'held: .long 42' >got.s
		clang --target="$triple" -c got.s && "$ld" -o got got.o || fail "$target" "a got load does not link"
		./got
		[ $? = 42 ] || fail "$target" "a load from the got that names no base"
	fi
	[ $failures = "$before" ] && echo "$target: ok"
}

machine x86_64 x86_64-linux-gnu "" ""
machine i386 i386-linux-gnu "" ""
machine aarch64 aarch64-linux-gnu qemu-aarch64 ""
machine riscv64 riscv64-linux-gnu qemu-riscv64 ""
machine arm armv7-linux-gnueabi qemu-arm "-marm"

# which names of a shared object the loader is left to find
bound() {
	readelf -rW "$1" | awk 'NF > 4 && /R_/ && !/RELATIVE/ && $5 !~ /^__tls_get_addr/ { sub(/@.*/, "", $5); print $5 }' | sort -u | tr '\n' ' '
}
for triple in x86_64-linux-gnu aarch64-linux-gnu riscv64-linux-gnu; do
	target=${triple%%-*}
	cc="clang --target=$triple -O1 -fPIC -fsemantic-interposition -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables"
	$cc -ffunction-sections -fdata-sections -c "$src/preempt.c" "$src/member.c" 2>cc.log || continue
	before=$failures
	rm -f libmember.a
	llvm-ar rcs libmember.a member.o
	"$ld" -shared -o pre.so preempt.o libmember.a && [ "$(bound pre.so)" = "kept listed marked member offered pair second " ] ||
		fail "$target" "the names of a shared object are not left to the loader: $(bound pre.so)"
	"$ld" -shared -Bsymbolic -o pre.so preempt.o libmember.a && [ -z "$(bound pre.so)" ] ||
		fail "$target" "-Bsymbolic leaves $(bound pre.so)to the loader"
	"$ld" -shared --dynamic-list="$src/preempt.list" -o pre.so preempt.o libmember.a &&
		[ "$(bound pre.so)" = "listed offered " ] ||
		fail "$target" "a dynamic list leaves $(bound pre.so)to the loader"
	"$ld" -shared --gc-sections --exclude-libs=ALL -o pre.so preempt.o libmember.a || fail "$target" "gc of a shared object"
	nm -D pre.so | grep -q ' T reads$' || fail "$target" "gc drops what a shared object offers"
	nm -D pre.so | grep -q ' T member$' && fail "$target" "--exclude-libs offers a name of an archive"
	[ $failures = "$before" ] && echo "$target names: ok"
done

# the dynamic sequences of thread locals, in a static program of the host c library
for bits in 64 32; do
	target=tls$bits runner=
	echo 'int main(void) { return 0; }' >probe.c
	if ! clang -m$bits -static -o probe probe.c 2>cc.log; then
		echo "$target: skipped, no static c library"
		continue
	fi
	before=$failures
	for plt in -fplt -fno-plt; do
		clang -m$bits -O1 -fPIC $plt -c "$src/tls.c" &&
			clang -m$bits -O1 -fPIC $plt -c "$src/tlsdef.c" &&
			clang -m$bits -static --ld-path="$ld" -o tls tls.o tlsdef.o &&
			[ "$(./tls)" = "6 13" ] || fail "$target" "with $plt"
	done
	[ $failures = "$before" ] && echo "$target: ok"
done

# a shared object, loaded by the c library of the host
target=shared runner=
if [ "$(uname -m)" = x86_64 ] && clang -o loads "$src/loads.c" -ldl 2>cc.log; then
	clang -O1 -fPIC -fno-asynchronous-unwind-tables -c "$src/shared.c"
	before=$failures
	clang -O1 -fPIC -fno-asynchronous-unwind-tables -c "$src/user.c"
	for hash in sysv gnu both; do
		"$ld" -shared -Bsymbolic --hash-style=$hash --version-script "$src/shared.map" \
			-soname shared.so -o shared.so shared.o &&
			"$ld" -shared -Bsymbolic --hash-style=$hash -o user.so user.o -L. -l:shared.so &&
			[ "$(./loads ./shared.so ./user.so)" = "6 1 42 89" ] || fail shared "with $hash hashes"
	done
	# what a kernel asks of the link of a module and of its image
	printf '%s\n' '.text' '.Ltemp:' '.byte 0' '.section .text.sig,"axG",@progbits,sig,comdat' '.globl sig' 'sig: .byte 0' >group.s
	clang -c -Wa,-L group.s && "$ld" -r -o kept.o group.o && readelf -SW kept.o | grep -q GROUP ||
		fail shared "a partial link does not keep its groups"
	"$ld" -r --force-group-allocation -o forced.o group.o && ! readelf -SW forced.o | grep -q 'GROUP\| AXG ' ||
		fail shared "--force-group-allocation"
	"$ld" -e sig -o labels group.o && ! nm labels | grep -q Ltemp || fail shared "a temporary label is kept unasked"
	"$ld" -e sig --discard-none -o labels group.o && nm labels | grep -q Ltemp || fail shared "--discard-none"
	# what only a discarded section names is not looked for, and with nothing left to adjust no
	# table of it is named, which a kernel wants of its vdso
	printf '%s\n' '.section .discard.addressable,"aw"' '.quad only_discarded' >named.s
	printf '%s\n' 'SECTIONS { . = SIZEOF_HEADERS; .text : { *(.text*) } /DISCARD/ : { *(.discard.*) } }' >drop.lds
	echo 'int one(void) { return 1; }' >bare.c
	clang -c named.s && clang -O1 -fPIC -fno-asynchronous-unwind-tables -c bare.c &&
		"$ld" -shared -Bsymbolic -T drop.lds -o bare.so bare.o named.o ||
		fail shared "a discarded section names what is nowhere"
	readelf -d bare.so | grep -q 'RELA\|(REL' && fail shared "an empty table of relocations is named"
	[ $failures = "$before" ] && echo "shared: ok"

else
	echo "shared: skipped"
fi

# a position independent program that uses a shared object, which leaves it names
# to define, thread locals among them
runner=
for bits in 64 32; do
	target=dynamic$bits
	echo 'int main(void) { return 0; }' >probe.c
	if [ "$(uname -m)" != x86_64 ] || ! clang -m$bits -pie -fPIE -o probe probe.c 2>cc.log || ! ./probe; then
		echo "$target: skipped, no c library to run with"
		continue
	fi
	# a clang that links statically unasked has no shared c library to offer
	if ! readelf -l probe | grep -q INTERP; then
		echo "$target: skipped, clang links statically here"
		continue
	fi
	before=$failures
	clang -m$bits -O1 -fPIC -c "$src/dynlib.c" && "$ld" -shared -Bsymbolic -o libdyn.so dynlib.o &&
		clang -m$bits -O1 -fPIE -c "$src/dyn.c" &&
		clang -m$bits -pie -pthread --ld-path="$ld" -o dyn dyn.o -L. -ldyn -Wl,-rpath,'$ORIGIN' &&
		[ "$(./dyn | tr '\n' ' ')" = "112 114 1107 6 100 30 42 1 1 " ] || fail $target "the program"
	nm -D dyn | grep -q ' D program_value$' || fail $target "what the object asks for is not offered"
	nm -D dyn | grep -q kept_to_itself && fail $target "a name nothing asks for is offered"
	"$ld" -shared -Bsymbolic -z defs -o libdyn.so dynlib.o 2>/dev/null &&
		fail $target "-z defs takes a name defined nowhere"
	clang -m$bits -O1 -fPIC -fsemantic-interposition -c "$src/preempt.c" "$src/member.c" && "$ld" -shared -o libpre.so preempt.o member.o &&
		clang -m$bits -O1 -fPIE -c "$src/interpose.c" &&
		clang -m$bits -pie --ld-path="$ld" -o interpose interpose.o -L. -lpre -Wl,-rpath,'$ORIGIN' &&
		[ "$(./interpose)" = "1100 3006 21 590 1002 " ] || fail $target "a program does not take the place of names"
	[ $failures = "$before" ] && echo "$target: ok"
done

# the script, against lld when there is one. GNU ld also shares the tails of
# strings, which moves what follows them
target=script runner=
cp "$src/sys_$(tag_machine "$(uname -m)").h" machine.h
clang -O1 -ffreestanding -fno-stack-protector -fno-pie -fcommon -I. -c "$src/main.c" "$src/lib1.c" "$src/lib2.c"
if "$ld" -T "$src/script.lds" -o ours main.o lib1.o lib2.o && says ours; then
	if command -v ld.lld >/dev/null; then
		ld.lld -T "$src/script.lds" -o ref main.o lib1.o lib2.o
		names='_text|_etext|_end|__bss_start|__bss_stop|__set_start|__set_end|__tail|image_size|load_of_data|biggest|chosen|BASE'
		for f in ref ours; do
			nm $f | grep -E " ($names)\$" | sort >$f.nm
				readelf -lW $f | awk '$1 == "LOAD" { print $2, $3, $4, $5, $6 }' >$f.load
		done
		diff ref.nm ours.nm || fail script "symbols differ from lld"
		diff ref.load ours.load || fail script "segments differ from lld"
		nm ours | grep -qi ' a __st[a-z]*_none$' && fail script "a symbol of an empty section is absolute"
		objcopy -O binary ref ref.bin && objcopy -O binary ours ours.bin
		[ "$(wc -c <ref.bin)" = "$(wc -c <ours.bin)" ] || fail script "the flat images differ in size"
	fi
	[ $status = 0 ] && echo "script: ok"
else
	fail script "does not link or run"
fi
exit $status
