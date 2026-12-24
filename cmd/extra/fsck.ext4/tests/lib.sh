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

# poke IMAGE OFFSET VALUE BYTES: VALUE as BYTES little endian bytes at OFFSET (its variables have the prefix pk_: a
# caller's loop counter named n or s was once set to 0 by it, and the loop never ended)
poke() {
	pk_v=$3 pk_n=$4 pk_s=
	while [ "$pk_n" -gt 0 ]; do
		pk_s="$pk_s$(printf '\\%03o' $((pk_v & 255)))"
		pk_v=$((pk_v >> 8))
		pk_n=$((pk_n - 1))
	done
	printf "$pk_s" | dd of="$1" bs=1 seek="$2" conv=notrunc 2> /dev/null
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

# repaired IMAGE TEXT [safe|either]: fsck.ext4 -n sees a fault, says 4 and changes nothing; -p stays out of it and
# changes nothing, or when the fault is safe to repair (the word safe) repairs it and says 1; -y repairs what is
# left and says 1; then both judges and a second -y find nothing and say 0. The word either: -p may repair it or not.
# TEXT is in what the repair said
repaired() {
	cp "$1" "$1.was"
	"$FSCK" -n "$1" > n.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 4 ] || { cat n.out >&2; fail "$1: fsck.ext4 -n says $rc, not 4"; }
	cmp "$1" "$1.was" || fail "$1: fsck.ext4 -n changed the image"
	if [ "${3-}" = either ]; then
		# some of what is wrong -p repairs and some it leaves for -y
		"$FSCK" -p "$1" > p.out 2>&1 && rc=0 || rc=$?
		# -p refuses (8) what it cannot repair safely, and the -y after it does the rest
		[ "$rc" = 1 ] || [ "$rc" = 8 ] || { cat p.out >&2; fail "$1: fsck.ext4 -p says $rc, not 1 or 8"; }
		"$FSCK" -y "$1" > y.out 2>&1 && rc=0 || rc=$?
		[ "$rc" = 0 ] || [ "$rc" = 1 ] || { cat y.out >&2; fail "$1: fsck.ext4 -y says $rc, not 0 or 1"; }
		cat p.out y.out > y.all
		mv y.all y.out
	elif [ "${3-}" = safe ]; then
		"$FSCK" -p "$1" > y.out 2>&1 && rc=0 || rc=$?
		[ "$rc" = 1 ] || { cat y.out >&2; fail "$1: fsck.ext4 -p says $rc, not 1"; }
	else
		if "$FSCK" -p "$1" > p.out 2>&1; then
			cat p.out >&2
			fail "$1: fsck.ext4 -p goes on with what it cannot repair safely"
		fi
		cmp "$1" "$1.was" || fail "$1: fsck.ext4 -p changed an image it refused"
		"$FSCK" -y "$1" > y.out 2>&1 && rc=0 || rc=$?
		[ "$rc" = 1 ] || { cat y.out >&2; fail "$1: fsck.ext4 -y says $rc, not 1"; }
	fi
	grep -q -- "$2" y.out || { cat y.out >&2; fail "$1: wanted \"$2\" of fsck.ext4"; }
	"$FSCK" -y "$1" > again.out 2>&1 || { cat again.out >&2; fail "$1: a second fsck.ext4 -y says it is not clean"; }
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

# pokebe IMAGE OFFSET VALUE BYTES: as poke, big endian, as the journal is
pokebe() {
	pk_v=$3 pk_n=$4 pk_s=
	while [ "$pk_n" -gt 0 ]; do
		pk_s="$pk_s$(printf '\\%03o' $(((pk_v >> (8 * (pk_n - 1))) & 255)))"
		pk_n=$((pk_n - 1))
	done
	printf "$pk_s" | dd of="$1" bs=1 seek="$2" conv=notrunc 2> /dev/null
}

# the journal by hand, for logs a writer does not make: JB is the block of the disk of block 0 of the journal, whose
# blocks lie one after the other; jblock N is where block N of it is
jbegin() {
	JB=$(debugfs -R "bmap <8> 0" "$1" 2> /dev/null)
	[ "$(debugfs -R "bmap <8> 1023" "$1" 2> /dev/null)" = $((JB + 1023)) ] || fail "$1: the journal is not in one piece"
}
jblock() {
	echo $((JB + $1))
}
# jsuper IMAGE START SEQUENCE: where the log begins, and the number of its first transaction
jsuper() {
	pokebe "$1" $((JB * BS + 24)) "$3" 4
	pokebe "$1" $((JB * BS + 28)) "$2" 4
}
# jhead IMAGE BLOCK TYPE SEQUENCE
jhead() {
	pokebe "$1" $((($(jblock "$2")) * BS)) 3225106840 4
	pokebe "$1" $((($(jblock "$2")) * BS + 4)) "$3" 4
	pokebe "$1" $((($(jblock "$2")) * BS + 8)) "$4" 4
}
# jdesc IMAGE BLOCK SEQUENCE BLK[:FLAGS]...: a descriptor, the flags of a tag 0 or 1 (escaped); the last is the last tag
jdesc() {
	img=$1 at=$2 seq=$3
	shift 3
	dd if=/dev/zero of="$img" bs=$BS seek="$(jblock "$at")" count=1 conv=notrunc 2> /dev/null
	jhead "$img" "$at" 1 "$seq"
	off=12
	while [ $# -gt 0 ]; do
		blk=${1%%:*} fl=0
		[ "$blk" = "$1" ] || fl=${1#*:}
		fl=$((fl | 2))
		[ $# -gt 1 ] || fl=$((fl | 8))
		pokebe "$img" $(($(jblock "$at") * BS + off)) "$blk" 4
		pokebe "$img" $(($(jblock "$at") * BS + off + 6)) "$fl" 2
		off=$((off + ${TAGBYTES:-8}))
		shift
	done
}
# jdata IMAGE BLOCK FILE [ESCAPED]: a block of data of a transaction
jdata() {
	dd if="$3" of="$1" bs=$BS seek="$(jblock "$2")" count=1 conv=notrunc 2> /dev/null
	[ -z "${4-}" ] || pokebe "$1" $(($(jblock "$2") * BS)) 0 4
}
jcommit() {
	dd if=/dev/zero of="$1" bs=$BS seek="$(jblock "$2")" count=1 conv=notrunc 2> /dev/null
	jhead "$1" "$2" 2 "$3"
}
# jrevoke IMAGE BLOCK SEQUENCE BLK...
jrevoke() {
	img=$1 at=$2 seq=$3
	shift 3
	dd if=/dev/zero of="$img" bs=$BS seek="$(jblock "$at")" count=1 conv=notrunc 2> /dev/null
	jhead "$img" "$at" 5 "$seq"
	off=16
	while [ $# -gt 0 ]; do
		pokebe "$img" $(($(jblock "$at") * BS + off + ${RECBYTES:-4} - 4)) "$1" 4
		off=$((off + ${RECBYTES:-4}))
		shift
	done
	pokebe "$img" $(($(jblock "$at") * BS + 12)) "$off" 4
}

# blockof IMAGE N: block N of it, as a file
blockof() {
	dd if="$1" of="$3" bs=$BS skip="$2" count=1 2> /dev/null
}

# sameblocks IMAGE JUDGED N...: block by block as the judge has it
sameblocks() {
	a=$1 b=$2
	shift 2
	for n in "$@"; do
		blockof "$a" "$n" same.a
		blockof "$b" "$n" same.b
		cmp same.a same.b || fail "$a: block $n is not as the judge has it"
	done
}

# replayed IMAGE BLOCKS: -p replays the journal of IMAGE as debugfs does on a copy, to the same blocks and the same
# superblock of the journal, the file system is then whole and a second run finds the journal empty
replayed() {
	img=$1
	shift
	cp "$img" "$img.j"
	debugfs -w -R "journal_run" "$img.j" > /dev/null 2>&1 || fail "debugfs cannot replay $img"
	"$FSCK" -p "$img" > replay.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 1 ] || { cat replay.out >&2; fail "$img: fsck.ext4 -p says $rc after a replay"; }
	sameblocks "$img" "$img.j" "$@"
	for key in "Journal sequence" "Journal start"; do
		a=$(dumpe2fs -h "$img" 2> /dev/null | grep "^$key")
		b=$(dumpe2fs -h "$img.j" 2> /dev/null | grep "^$key")
		[ "$a" = "$b" ] || fail "$img: $key is \"$a\", the judge has \"$b\""
	done
	dumpe2fs -h "$img" 2> /dev/null | grep -q needs_recovery && fail "$img: it still needs recovery"
	e2fsck -fn "$img" > e2.out 2>&1 || { cat e2.out >&2; fail "$img: e2fsck finds fault after the replay"; }
	"$FSCK" -p "$img" > again.out 2>&1 || { cat again.out >&2; fail "$img: a second run says it is not clean"; }
	rm -f "$img.j"
}
