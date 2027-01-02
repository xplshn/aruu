#!/bin/sh
# emulated.sh CC: programs of aarch64 and riscv64 that run under the emulator of each. the atomic
# accesses (emulated/ops.c, checked by emulated/check.c, which clang compiles for the target),
# vector.c and the inline assembly of emulated/fpasm.c are compiled by cc and qbe for the target
# and assembled by as, and lld links them
# into static programs that the emulator runs. long double, which is binary128 on both, is run the
# same way: float128/float128.c and emulated/quad.c, with the runtime of cc (shared/libccrt) compiled
# by cc for the target. a target whose emulator is not installed is not
# run, and it says so. the calls of abi/ are run in both directions against clang, as abi.sh
# does on the host
set -u
[ $# -gt 0 ] || { echo "emulated: a compiler is wanted" >&2; exit 2; }
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
dir=$(dirname "$cc")
tests=$(cd "$(dirname "$0")" && pwd) || exit 2
src=$tests/emulated
runtime=$tests/../../../../shared/libccrt
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
fail() { echo "emulated: $*"; exit 1; }

# compile FILE into DIR/NAME.o for the target of the loop: cc1 and qbe make the assembly and as
# of the same tree assembles it
compile() {
	"$dir/cpp" -t "$2" -nostdinc -isystem "$dir/include" -isystem "$src/inc" -o "$3/$4.i" "$1" ||
		fail "$2: the preprocessor fails on $1"
	"$dir/cc1" -t "$2" -o "$3/$4.ssa" "$3/$4.i" || fail "$2: cc1 fails on $1"
	"$dir/qbe" -t "$qbet" -o "$3/$4.s" "$3/$4.ssa" || fail "$2: qbe fails on $1"
	"$dir/../as/as" -t "$2" -o "$3/$4.o" "$3/$4.s" || fail "$2: as fails on $4.s"
}

ran=0
for arch in aarch64 riscv64; do
	case $arch in
	aarch64)
		emu=qemu-aarch64
		qbet=arm64
		triple=aarch64-linux-musl
		ldflags="-m aarch64linux"
		isa=""
		machine=arm64
		flush=clearcache_arm64
		;;
	riscv64)
		emu=qemu-riscv64
		qbet=rv64
		triple=riscv64-linux-musl
		ldflags="-m elf64lriscv"
		isa="-march=rv64gc -mabi=lp64d"
		machine=riscv64
		flush=clearcache_linux_riscv64
		;;
	esac
	if ! command -v "$emu" > /dev/null 2>&1; then
		echo "emulated: $emu is not installed, $arch is not run"
		continue
	fi
	d=$work/$arch
	mkdir "$d" || exit 2
	clang --target="$triple" $isa -c -o "$d/start.o" "$src/start-$arch.S" ||
		fail "$arch: clang fails on the start stub"

	# the atomic accesses, against the checks, which report ok when every one holds
	compile "$src/ops.c" "$arch" "$d" ops
	clang --target="$triple" $isa -c -O1 -ffreestanding -fno-builtin -fno-stack-protector \
		-o "$d/check.o" "$src/check.c" || fail "$arch: clang fails on check.c"
	ld.lld $ldflags -static -e _start -o "$d/atomic" "$d/start.o" "$d/check.o" "$d/ops.o" ||
		fail "$arch: ld.lld fails on the atomic program"
	out=$("$emu" "$d/atomic")
	st=$?
	printf '%s\n' "$out"
	[ $st = 0 ] || fail "$arch: the atomic program exits with $st"
	case $out in
	*"atomic-run: ok"*) ;;
	*) fail "$arch: the atomic program did not report ok" ;;
	esac

	# the vector lanes, which exit with the line of their first failure
	compile "$tests/vector.c" "$arch" "$d" vector
	ld.lld $ldflags -static -e _start -o "$d/vector" "$d/start.o" "$d/vector.o" ||
		fail "$arch: ld.lld fails on the vector program"
	"$emu" "$d/vector" || fail "$arch: the vector program exits with $?"

	# the floating operands of inline assembly, which exit the same way
	compile "$src/fpasm.c" "$arch" "$d" fpasm
	ld.lld $ldflags -static -e _start -o "$d/fpasm" "$d/start.o" "$d/fpasm.o" ||
		fail "$arch: ld.lld fails on the inline assembly program"
	"$emu" "$d/fpasm" || fail "$arch: the inline assembly program exits with $?"

	# the memory operands of inline assembly, which exit the same way
	compile "$src/memasm.c" "$arch" "$d" memasm
	ld.lld $ldflags -static -e _start -o "$d/memasm" "$d/start.o" "$d/memasm.o" ||
		fail "$arch: ld.lld fails on the program of memory operands"
	"$emu" "$d/memasm" || fail "$arch: the memory operands fail at line $? (mod 256)"

	# code made at run time, which the runtime makes visible to the machine
	compile "$runtime/$flush.c" "$arch" "$d" flushrt
	compile "$src/flush.c" "$arch" "$d" flush
	ld.lld $ldflags -static -N -e _start -o "$d/flush" "$d/start.o" "$d/flush.o" "$d/flushrt.o" ||
		fail "$arch: ld.lld fails on the program that writes its own code"
	"$emu" "$d/flush" || fail "$arch: code written at run time did not run"

	rt=
	for name in quad tf_binary128 tfround_$machine complex wide_int128; do
		compile "$runtime/$name.c" "$arch" "$d" "$name"
		rt="$rt $d/$name.o"
	done
	for name in libc quadcheck; do
		clang --target="$triple" $isa -c -O1 -ffreestanding -fno-builtin -fno-stack-protector \
			-o "$d/$name.o" "$src/$name.c" || fail "$arch: clang fails on $name.c"
	done
	compile "$src/quad.c" "$arch" "$d" quadops
	compile "$tests/float128/float128.c" "$arch" "$d" float128
	ld.lld $ldflags -static -e _start -o "$d/quadcheck" "$d/start.o" "$d/quadops.o" "$d/quadcheck.o" \
		"$d/libc.o" $rt || fail "$arch: ld.lld fails on the long double calls"
	"$emu" "$d/quadcheck" || fail "$arch: the long double calls exit with $?"
	ld.lld $ldflags -static -e _start -o "$d/float128" "$d/start.o" "$d/float128.o" "$d/libc.o" $rt ||
		fail "$arch: ld.lld fails on float128.c"
	"$emu" "$d/float128" || fail "$arch: float128.c fails at line $? (mod 256)"

	# the calling convention, which is llvm's for what the abi of the machine leaves open
	for side in callee caller; do
		clang --target="$triple" $isa -c -O1 -ffreestanding -fno-builtin -fno-stack-protector \
			-Wno-psabi -o "$d/clang-$side.o" "$tests/abi/$side.c" || fail "$arch: clang fails on $side.c"
		compile "$tests/abi/$side.c" "$arch" "$d" "cc-$side"
	done
	for pair in "cc clang" "clang cc"; do
		set -- $pair
		ld.lld $ldflags -static -e _start -o "$d/abi" "$d/start.o" "$d/$1-caller.o" "$d/$2-callee.o" \
			"$d/libc.o" $rt || fail "$arch: ld.lld fails on a $1 caller and a $2 callee"
		"$emu" "$d/abi" || fail "$arch: a $1 caller and a $2 callee disagree (rc $?)"
	done
	ran=$((ran + 1))
done

[ $ran = 0 ] && echo "emulated: no emulator is installed, not run"
exit 0
