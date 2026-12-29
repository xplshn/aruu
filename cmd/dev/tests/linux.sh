#!/bin/sh
# linux.sh SOURCE BUILD [make arguments]: a linux kernel built with the tools
# of cmd/dev from tinyconfig and linux.config, then booted in qemu to where it
# runs a program. the compiler, the assembler, the linker, ar, nm, objcopy,
# readelf and objtool are ours, for the kernel and for the programs its
# build runs
#
# QBE names the qbe to compile with, JOBS how much make runs at once, INITRD a
# root to boot with and EXPECT a line it prints. HOSTCC names another compiler
# for the programs of the build. the host still gives make, bc, perl where
# the configuration needs it, qemu, a static libc and its headers
set -eu
[ $# -ge 2 ] || { echo "usage: linux.sh SOURCE BUILD [make arguments]" >&2; exit 2; }
dev=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "$1" && pwd)
mkdir -p "$2/bin"
out=$(cd "$2" && pwd)
shift 2
qbe=$(command -v "${QBE:-qbe}") || { echo "linux.sh: no qbe, name one in QBE" >&2; exit 2; }
expect=${EXPECT:-No working init found}

# the machine built for, and how qemu gives it a console. as takes x86 alone
karch=x86_64
qemu=qemu-system-x86_64
console=ttyS0
# what the configuration of a kernel asks of its tools, until it knows ours:
# the extensions that cc claims, and the lines as and ld are known by
gnuc=8.1.0
asversion="GNU assembler (aruu) 2.42"
ldversion="LLD 23.1.5 (compatible with GNU linkers)"
ccflags="--qbe-path=$qbe --as-path=$dev/as/as --ld-path=$dev/ld/ld"

cat > "$out/bin/cc" <<END
#!/bin/sh
# cc as a kernel calls it: what is asked of the assembler is answered here
case " \$* " in *" -Wa,--version "*) echo "$asversion"; exit 0 ;; esac
exec "$dev/cc/cc" $ccflags -fgnuc-version=$gnuc "\$@"
END
cat > "$out/bin/ld" <<END
#!/bin/sh
# the configuration knows a linker by the version it gives
case "\${1:-}" in --version | -v) echo "$ldversion"; exit 0 ;; esac
exec "$dev/ld/ld" "\$@"
END
chmod +x "$out/bin/cc" "$out/bin/ld"
# a program of the host claims no extensions, whose headers would then expect
# types that cc does not have, and is linked against nothing shared
hostcc=${HOSTCC:-"$dev/cc/cc $ccflags -static"}

kmake() {
	# LLVM=1 only tells the configuration what kind of tools these are. the
	# rule keeps the objtool of the tree from being built
	make -C "$src" O="$out" ARCH=$karch LLVM=1 CC="$out/bin/cc" LD="$out/bin/ld" \
		AR="$dev/ar/ar" NM="$dev/nm/nm" OBJCOPY="$dev/objcopy/objcopy" \
		READELF="$dev/readelf/readelf" STRIP=false OBJDUMP=false \
		HOSTCC="$hostcc" HOSTLD="$dev/ld/ld" HOSTAR="$dev/ar/ar" \
		objtool="$dev/objtool/objtool" --eval='tools/objtool: ;' --eval='.DEFAULT_GOAL :=' "$@"
}

if [ ! -f "$out/.config" ]; then
	kmake tinyconfig
	cat "$dev/tests/linux.config" >> "$out/.config"
	kmake olddefconfig
fi
# the compressed image starts in the 16 and 32 bit code of the boot, which vmlinux has none of
kmake -j"${JOBS:-$(getconf _NPROCESSORS_ONLN)}" "$@" bzImage

# a panic reboots, and -no-reboot ends qemu there
status=0
timeout 60 $qemu -m 256 -kernel "$out/arch/x86/boot/bzImage" ${INITRD:+-initrd "$INITRD"} \
	-append "console=$console earlyprintk=serial panic=-1" \
	-display none -serial stdio -monitor none -no-reboot </dev/null >"$out/boot.log" || status=$?
if grep -q "$expect" "$out/boot.log"; then
	echo "linux.sh: booted"
else
	tail -n 20 "$out/boot.log" >&2
	echo "linux.sh: no '$expect' on the console, qemu ended $status, see $out/boot.log" >&2
	exit 1
fi
