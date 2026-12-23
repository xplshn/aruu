#!/bin/sh
# linux.sh SOURCE BUILD [make arguments]: a linux kernel built with cc, as, ar
# and ld of cmd/dev from tinyconfig and linux.config, then booted in qemu to
# where it runs a program
#
# QBE names the qbe to compile with, JOBS how much make runs at once, INITRD a
# root to boot with and EXPECT a line it prints. the host still gives make, bc,
# qemu and llvm, for objcopy, nm and the programmes built to run on the host
set -eu
[ $# -ge 2 ] || { echo "usage: linux.sh SOURCE BUILD [make arguments]" >&2; exit 2; }
dev=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "$1" && pwd)
mkdir -p "$2/bin"
out=$(cd "$2" && pwd)
shift 2
qbe=$(command -v "${QBE:-qbe}") || { echo "linux.sh: no qbe, name one in QBE" >&2; exit 2; }
expect=${EXPECT:-No working init found}

cat > "$out/bin/cc" <<END
#!/bin/sh
# cc as a kernel calls it: what is asked of the assembler is answered here
case " \$* " in *" -Wa,--version "*) echo "GNU assembler (aruu) 2.42"; exit 0 ;; esac
exec "$dev/cc/cc" --qbe-path="$qbe" --as-path="$dev/as/as" --ld-path="$dev/ld/ld" \\
	-fgnuc-version=8.1.0 "\$@"
END
cat > "$out/bin/ld" <<END
#!/bin/sh
# the configuration knows a linker by the version it gives
case "\${1:-}" in --version | -v) echo "LLD 23.1.5 (compatible with GNU linkers)"; exit 0 ;; esac
exec "$dev/ld/ld" "\$@"
END
chmod +x "$out/bin/cc" "$out/bin/ld"

kmake() {
	make -C "$src" O="$out" ARCH=x86_64 LLVM=1 CC="$out/bin/cc" LD="$out/bin/ld" \
		AR="$dev/ar/ar" "$@"
}

if [ ! -f "$out/.config" ]; then
	kmake tinyconfig
	cat "$dev/tests/linux.config" >> "$out/.config"
	kmake olddefconfig
fi
kmake -j"${JOBS:-$(getconf _NPROCESSORS_ONLN)}" "$@" vmlinux

# a panic reboots, and -no-reboot ends qemu there
status=0
timeout 60 qemu-system-x86_64 -m 256 -kernel "$out/vmlinux" ${INITRD:+-initrd "$INITRD"} \
	-append "console=ttyS0 earlyprintk=serial panic=-1" \
	-display none -serial stdio -monitor none -no-reboot </dev/null >"$out/boot.log" || status=$?
if grep -q "$expect" "$out/boot.log"; then
	echo "linux.sh: booted"
else
	tail -n 20 "$out/boot.log" >&2
	echo "linux.sh: no '$expect' on the console, qemu ended $status, see $out/boot.log" >&2
	exit 1
fi
