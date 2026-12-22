# a directory whose size says more than its blocks hold, or is not a whole number of blocks: the repair holds,
# the next run finds nothing
. "$LIB"

image base.img
"$MKFS" base.img
printf 'mkdir d\nmkdir e\n' > cmds
debugfs -w -f cmds base.img > /dev/null 2>&1 || fail "debugfs"
for size in 100 4097 5000 8192 40000 $((4096 * 12)) $((4096 * 13)) $((4096 * 1100)); do
	cp base.img dir.img
	dbg dir.img "set_inode_field d size $size"
	repaired dir.img "ADJUST" either
	[ "$(debugfs -R "stat d" dir.img 2> /dev/null | grep "^User" | sed -n 's/.*Size: \([0-9]*\)$/\1/p')" = 4096 ] || fail "size $size: d is not one block after"
done
