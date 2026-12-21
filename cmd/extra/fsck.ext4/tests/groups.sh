# a repair that writes the superblock writes every descriptor of every group back, primary ones in all their
# blocks; the backups are not touched. Judged by where the groups keep their tables, and by e2fsck, which
# falls back to the backups when the primary descriptors look bad and says so
. "$LIB"

# one case: the image is made by "$1" with the size in MiB and block size, the damage by one debugfs command
case_run() {
	name=$1 mib=$2 bs=$3 backup=$4 damage=$5
	shift 5
	image "$name.img"
	dd if=/dev/null of="$name.img" bs=1M seek="$mib" 2> /dev/null
	case $bs in
	1024) mke2fs -q -t ext2 -b 1024 -I 128 -O ^resize_inode,^dir_index "$name.img" > /dev/null 2>&1 || fail "mke2fs" ;;
	*) "$MKFS" "$name.img" ;;
	esac
	layout "$name.img" > "$name.before"
	layout "$name.img" "$backup" "$bs" > "$name.backup"
	cmp "$name.before" "$name.backup" || fail "$name: the backups are not as the primary"
	[ "$(grep -c '^Group' "$name.before")" -gt 1 ] || fail "$name: one group"
	cp "$name.img" "$name.was"
	debugfs -w -R "$damage" "$name.img" > /dev/null 2>&1
	for mode in "$@"; do
		"$FSCK" "$mode" "$name.img" > "$name.out" 2>&1 && rc=0 || rc=$?
		[ "$rc" -le 1 ] || { cat "$name.out" >&2; fail "$name: fsck.ext4 $mode says $rc"; }
		layout "$name.img" > "$name.after"
		cmp "$name.before" "$name.after" || fail "$name: $mode changed the descriptors"
		layout "$name.img" "$backup" "$bs" | cmp - "$name.backup" || fail "$name: $mode changed the backups"
		e2fsck -fn "$name.img" > "$name.e2" 2>&1 || { cat "$name.e2" >&2; fail "$name: e2fsck finds fault after $mode"; }
		grep -q "look bad\|Corrupt\|backup" "$name.e2" && { cat "$name.e2" >&2; fail "$name: e2fsck needed the backups after $mode"; }
		debugfs -w -R "$damage" "$name.img" > /dev/null 2>&1
	done
	rm -f "$name.img" "$name.was"
}

# 1 KiB blocks, two groups; 4 KiB as mkfs.ext4 makes them, three groups, and 136 groups whose descriptors take two blocks
# (-p on a clean file system writes nothing, so what is written is by a not clean state, wrong counts, or -y)
for damage in "ssv state 0" "set_bg 0 free_blocks_count 3" "set_bg 1 free_inodes_count 1"; do
	case_run small 16 1024 8193 "$damage" -p -y
	case_run mid 300 4096 32768 "$damage" -p -y
	case_run many 17408 4096 32768 "$damage" -p -y
done
