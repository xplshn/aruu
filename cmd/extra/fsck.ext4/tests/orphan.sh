# the list of orphans: inodes with no links are freed with all they hold, those with links are cut to their size;
# a list that loops or leads to what is not an inode in use is refused by -p and dropped by -y, and what it leaves
# the passes find
. "$LIB"

head -c $((BS * 3 + 100)) /dev/urandom > small
head -c $((BS * 20)) /dev/urandom > big
head -c 300 /dev/zero | tr '\0' x > v300
image base.img
"$MKFS" base.img
cat > cmds <<'Y'
write small a
write big b
write big c
write small d
ea_set -f v300 a user.big
Y
debugfs -w -f cmds base.img > /dev/null 2>&1 || fail "debugfs"
ino() {
	debugfs -R "stat $2" "$1" 2> /dev/null | sed -n 's/^Inode: \([0-9]*\).*/\1/p'
}
A=$(ino base.img a)
B=$(ino base.img b)
C=$(ino base.img c)
D=$(ino base.img d)
ACL=$(aclof base.img a)
[ "$ACL" != 0 ] || fail "a has no attribute block"
free() {
	debugfs -R "testb $2" "$1" 2> /dev/null | grep -q "not in use"
}
blocksof() {
	debugfs -R "stat $2" "$1" 2> /dev/null | sed -n 's/.*Blockcount: \([0-9]*\).*/\1/p'
}
# list IMAGE INODE...: the head in the superblock and each inode pointing to the next
list() {
	img=$1
	shift
	dbg "$img" "set_super_value last_orphan $1"
	while [ $# -gt 0 ]; do
		dbg "$img" "set_inode_field <$1> dtime ${2:-0}"
		shift
	done
}
# the first, a, has no name and no links, with a block of attributes; b is cut to 15 blocks, in the middle of its
# indirect block, c to 5, in its direct ones, and d, to a size it has
cp base.img orphans.img
dbg orphans.img "unlink a"
dbg orphans.img "set_inode_field <$A> links_count 0"
dbg orphans.img "set_inode_field b size $((BS * 15 - 7))"
dbg orphans.img "set_inode_field c size $((BS * 5))"
list orphans.img $A $B $C $D
cp orphans.img orphans.was
"$FSCK" -n orphans.img > n.out 2>&1 && rc=0 || rc=$?
[ "$rc" = 8 ] || fail "-n says $rc of a list of orphans"
cmp orphans.img orphans.was || fail "-n changed an image with orphans"
for mode in -p -y; do
	cp orphans.was orphans.img
	"$FSCK" $mode orphans.img > o.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 1 ] || { cat o.out >&2; fail "$mode says $rc of a list of orphans"; }
	"$FSCK" -y orphans.img > again.out 2>&1 || { cat again.out >&2; fail "$mode: a second run finds fault"; }
	e2fsck -fn orphans.img > e2.out 2>&1 || { cat e2.out >&2; fail "$mode: e2fsck finds fault after the orphans"; }
	debugfs -R "testi <$A>" orphans.img 2> /dev/null | grep -q "not in use" || fail "$mode: a is not freed"
	free orphans.img "$ACL" || fail "$mode: the attribute block of a is not freed"
	[ "$(blocksof orphans.img b)" = $((16 * 8)) ] || fail "$mode: b is not cut to 15 blocks and its indirect one: $(blocksof orphans.img b)"
	[ "$(blocksof orphans.img c)" = $((5 * 8)) ] || fail "$mode: c is not cut to 5 blocks"
	[ "$(blocksof orphans.img d)" = $((4 * 8)) ] || fail "$mode: d lost blocks"
	debugfs -R "cat d" orphans.img 2> /dev/null | cmp - small || fail "$mode: d is not what it was"
	dumpe2fs -h orphans.img 2> /dev/null | grep -q "Last orphan" && fail "$mode: the list is still there"
done

# a list that loops, one that leaves the inodes, one that leads to an inode that is not in use: -p refuses it and
# touches nothing, -y drops it; what was after the bad place is for the passes
cp base.img loop.img
dbg loop.img "unlink a"
dbg loop.img "set_inode_field <$A> links_count 0"
list loop.img $A $B
dbg loop.img "set_inode_field <$B> dtime $A"
cp loop.img far.img
list far.img $A
dbg far.img "set_inode_field <$A> dtime 99999"
cp loop.img free.img
list free.img $A 17
for img in loop far free; do
	cp $img.img $img.was
	"$FSCK" -p $img.img > o.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 8 ] || { cat o.out >&2; fail "-p says $rc of the list $img"; }
	cmp $img.img $img.was || fail "-p changed the image with the list $img"
	"$FSCK" -y $img.img > o.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 1 ] || { cat o.out >&2; fail "-y says $rc of the list $img"; }
	grep -q "ORPHAN LIST CORRUPT" o.out || fail "-y does not say the list $img is corrupt"
	"$FSCK" -y $img.img > again.out 2>&1 || { cat again.out >&2; fail "$img: a second run finds fault"; }
	e2fsck -fn $img.img > e2.out 2>&1 || { cat e2.out >&2; fail "$img: e2fsck finds fault"; }
	free $img.img "$ACL" || fail "$img: a, with no links, is not freed by the passes"
done

# a run that stops after any write of the repair, then run again, ends as one that did not stop: the list is read
# whole and the inodes are changed from the last to the first, each written before the next (a changed inode has
# lost the link to the one after it). Needs a C compiler for the preload that stops the run
# (a build with the address sanitizer wants it first in the list of libraries: it is told not to look)
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0"
export ASAN_OPTIONS
if cc -shared -fPIC -o cut.so "$(dirname "$LIB")/kernel/cut.c" -ldl 2> /dev/null; then
	cp orphans.was orphans.img
	CUT_COUNT=$PWD/count LD_PRELOAD=$PWD/cut.so "$FSCK" -p orphans.img > /dev/null 2>&1 && rc=0 || rc=$?
	writes=$(cat count)
	[ "$writes" -gt 4 ] || fail "the repair of the orphans makes $writes writes"
	k=0
	while [ "$k" -le "$writes" ]; do
		cp orphans.was orphans.img
		CUT_AFTER=$k LD_PRELOAD=$PWD/cut.so "$FSCK" -p orphans.img > /dev/null 2>&1 && rc=0 || rc=$?
		[ "$rc" = 99 ] || [ "$rc" = 1 ] || fail "a stop after $k writes: -p says $rc"
		"$FSCK" -p orphans.img > o.out 2>&1 && rc=0 || rc=$?
		[ "$rc" = 0 ] || [ "$rc" = 1 ] || { cat o.out >&2; fail "-p after a stop at write $k says $rc"; }
		e2fsck -fn orphans.img > e2.out 2>&1 || { cat e2.out >&2; fail "stop at write $k: e2fsck finds fault"; }
		debugfs -R "testi <$A>" orphans.img 2> /dev/null | grep -q "not in use" || fail "stop at write $k: a is not freed"
		[ "$(blocksof orphans.img b)" = $((16 * 8)) ] || fail "stop at write $k: b is not cut"
		[ "$(blocksof orphans.img c)" = $((5 * 8)) ] || fail "stop at write $k: c is not cut"
		k=$((k + 1))
	done
else
	echo "no stops of the repair: cc cannot make the preload" >&2
fi
