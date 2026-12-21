# the helpers of a test: sourced by it. FSCK and MKFS are the tools, the judges are e2fsck and debugfs
BS=4096

fail() {
	echo "$*" >&2
	exit 1
}

# image NAME: an empty image of 16 MiB
image() {
	rm -f "$1"
	dd if=/dev/null of="$1" bs=1M seek=16 2> /dev/null
}

# poke IMAGE OFFSET VALUE BYTES: VALUE as BYTES little endian bytes at OFFSET
poke() {
	v=$3 n=$4 s=
	while [ "$n" -gt 0 ]; do
		s="$s$(printf '\\%03o' $((v & 255)))"
		v=$((v >> 8))
		n=$((n - 1))
	done
	printf "$s" | dd of="$1" bs=1 seek="$2" conv=notrunc 2> /dev/null
}

# dbg IMAGE COMMAND: one debugfs command that writes; it says a failure on its output, not by its status
dbg() {
	out=$(debugfs -w -R "$2" "$1" 2>&1 < /dev/null)
	[ "$(echo "$out" | sed 1d)" = "" ] || fail "debugfs: $2: $out"
}

# aclof IMAGE FILE: its attribute block
aclof() {
	debugfs -R "stat $2" "$1" 2> /dev/null | sed -n 's/^File ACL: \([0-9]*\).*/\1/p'
}

# inodeat IMAGE FILE BLOCKSIZE: the byte of the image where its inode is
inodeat() {
	debugfs -R "imap $2" "$1" 2> /dev/null | sed -n 's/.*located at block \([0-9]*\), offset 0x\([0-9a-f]*\).*/\1 \2/p' |
		{ read -r blk off; echo $((blk * ${3:-$BS} + 0x$off)); }
}

# datablock IMAGE FILE: the block of its first data block
datablock() {
	debugfs -R "bmap $2 0" "$1" 2> /dev/null
}

# clean IMAGE: both judges find nothing, and fsck.ext4 -p, which is to leave what it finds right as it is,
# changes not a byte
clean() {
	cp "$1" "$1.was"
	"$FSCK" -n "$1" > clean.out 2>&1 || { cat clean.out >&2; fail "$1: fsck.ext4 -n finds fault"; }
	"$FSCK" -pf "$1" > clean.out 2>&1 || { cat clean.out >&2; fail "$1: fsck.ext4 -pf finds fault"; }
	cmp "$1" "$1.was" || fail "$1: fsck.ext4 -pf changed the image"
	e2fsck -fn "$1" > clean.out 2>&1 || { cat clean.out >&2; fail "$1: e2fsck finds fault"; }
	rm -f "$1.was"
}

# repaired IMAGE TEXT [safe]: fsck.ext4 -n sees a fault and changes nothing; -p stays out of it and changes nothing,
# or when the fault is safe to repair (the word safe) repairs it; -y repairs what is left; then both judges and a
# second -y find nothing (the word either: -p may repair it or not; the word unresolved: -y may say it left something unresolved, of what is not the attributes).
# TEXT is in what the repair said
repaired() {
	cp "$1" "$1.was"
	if "$FSCK" -n "$1" > n.out 2>&1; then
		cat n.out >&2
		fail "$1: fsck.ext4 -n finds no fault"
	fi
	cmp "$1" "$1.was" || fail "$1: fsck.ext4 -n changed the image"
	if [ "${3-}" = either ]; then
		# some of what is wrong -p repairs and some it leaves for -y
		"$FSCK" -p "$1" > p.out 2>&1 || true
		"$FSCK" -y "$1" > y.out 2>&1 || true
		cat p.out y.out > y.out.all
		mv y.out.all y.out
	elif [ "${3-}" = safe ]; then
		"$FSCK" -p "$1" > y.out 2>&1 || { cat y.out >&2; fail "$1: fsck.ext4 -p cannot repair it"; }
	else
		if "$FSCK" -p "$1" > p.out 2>&1; then
			cat p.out >&2
			fail "$1: fsck.ext4 -p goes on with what it cannot repair safely"
		fi
		cmp "$1" "$1.was" || fail "$1: fsck.ext4 -p changed an image it refused"
		# what other passes of the tool report as unresolved keeps the status of -y, as it did
		"$FSCK" -y "$1" > y.out 2>&1 || [ "${3-}" = unresolved ] || { cat y.out >&2; fail "$1: fsck.ext4 -y fails"; }
	fi
	grep -q -- "$2" y.out || { cat y.out >&2; fail "$1: wanted \"$2\" of fsck.ext4"; }
	"$FSCK" -y "$1" > again.out 2>&1 || { cat again.out >&2; fail "$1: a second fsck.ext4 -y fails"; }
	if grep -q "MODIFIED" again.out; then
		cat again.out >&2
		fail "$1: a second fsck.ext4 -y changes it again"
	fi
	e2fsck -fn "$1" > e2.out 2>&1 || { cat e2.out >&2; fail "$1: e2fsck finds fault after the repair"; }
	rm -f "$1.was"
}

# eahash IMAGE BLOCK SIGNED: the hash of the first entry of an attribute block as the kernel makes it, with name
# bytes taken as signed char (1) or as unsigned (0), from the bytes the entry has
eahash() {
	at=$(($2 * BS))
	set -- "$1" "$at" "$3" $(od -A n -v -t u1 -j $((at + 32)) -N 16 "$1")
	img=$1 at=$2 sign=$3 nlen=$4 offs=$((${6} + ${7} * 256)) size=$((${12} + ${13} * 256 + ${14} * 65536))
	h=0
	set -- $(od -A n -v -t u1 -j $((at + 48)) -N "$nlen" "$img")
	for c in "$@"; do
		[ "$sign" = 1 ] && [ "$c" -ge 128 ] && c=$((c + 4294967040))
		h=$(((((h << 5) | (h >> 27)) & 4294967295) ^ c))
	done
	set -- $(od -A n -v -t u1 -j $((at + offs)) -N $(((size + 3) / 4 * 4)) "$img")
	while [ $# -gt 0 ]; do
		h=$(((((h << 16) | (h >> 16)) & 4294967295) ^ ($1 + $2 * 256 + $3 * 65536 + $4 * 16777216)))
		shift 4
	done
	echo "$h"
}

# layout IMAGE [SUPERBLOCK BLOCKSIZE]: where every group keeps its bitmaps and inode table, as the primary
# descriptors say, or the backup ones at SUPERBLOCK
layout() {
	if [ $# -gt 1 ]; then
		dumpe2fs -o superblock="$2" -o blocksize="$3" "$1" 2> /dev/null
	else
		dumpe2fs "$1" 2> /dev/null
	fi | grep -E "^Group|bitmap at|Inode table at" | sed 's/ (+[0-9]*)//'
}
