# extended attributes: in the inode, in a block, in a block of two inodes; what is wrong with them
. "$LIB"

head -c 300 /dev/zero | tr '\0' x > v300
echo data > data

# the base: every kind of inode that can carry attributes. f has a small one in its inode, the others a block of
# their own; s is a fast symlink, which stays one with a block
image base.img
"$MKFS" base.img
cat > cmds <<'Y'
write data f
write data g
write data h
mkdir d
symlink s /short/target
mknod p p
mknod c c 1 3
mknod k b 7 0
ea_set f user.small 1
ea_set -f v300 g user.big
ea_set -f v300 d user.dir
ea_set -f v300 s user.sym
ea_set -f v300 p user.fifo
ea_set -f v300 c user.chr
ea_set -f v300 k user.blk
Y
debugfs -w -f cmds base.img > /dev/null 2>&1 || fail "debugfs cannot make the base"
G=$(aclof base.img g)
[ -n "$G" ] && [ "$G" != 0 ] || fail "g has no attribute block"
[ "$(aclof base.img f)" = 0 ] || fail "f has a block: its attribute was to be in the inode"
debugfs -R "stat s" base.img 2> /dev/null | grep -q "Fast link dest" || fail "s is not a fast symlink"
# a data file that is a valid attribute block too, one before the inodes to look at and one after
dd if=base.img of=ablock bs=$BS skip="$G" count=1 2> /dev/null
printf 'write ablock x\nwrite data y\n' > cmds
debugfs -w -f cmds base.img > /dev/null 2>&1 || fail "debugfs cannot add x and y"
X=$(datablock base.img x)
GI=$(debugfs -R "stat g" base.img 2> /dev/null | sed -n 's/^Inode: \([0-9]*\).*/\1/p')
HI=$(debugfs -R "stat h" base.img 2> /dev/null | sed -n 's/^Inode: \([0-9]*\).*/\1/p')
clean base.img

# the block of g, h and y shared: the header says two, then three
cp base.img shared.img
dbg shared.img "set_inode_field h file_acl $G"
dbg shared.img "set_inode_field h i_blocks 16"
poke shared.img $((G * BS + 4)) 2 4
clean shared.img

# the feature is not set where there are blocks: the kernel does not care, so it is set
cp base.img feature.img
debugfs -w -R "feature ^ext_attr" feature.img > /dev/null 2>&1
dumpe2fs -h feature.img 2>/dev/null | grep -q "ext_attr" && fail "feature stays set"
repaired feature.img "SETTING EXTENDED ATTRIBUTE FEATURE" safe

# the reference count of the header
cp base.img refs.img
poke refs.img $((G * BS + 4)) 5 4
repaired refs.img "INCORRECT REFERENCE COUNT OF EXTENDED ATTRIBUTE BLOCK $G (5 should be 1)" safe
cp shared.img refs.img
poke refs.img $((G * BS + 4)) 1 4
repaired refs.img "(1 should be 2)" safe

# the counts of free blocks, and the block of g free in the map
cp base.img free.img
dbg free.img "freeb $G"
repaired free.img "BLK(S) MISSING IN BIT MAPS" safe
cp base.img free.img
dbg free.img "set_bg 0 free_blocks_count 3"
dbg free.img "ssv free_blocks_count 5"
repaired free.img "SUMMARY" safe

# a block out of range, and a reference above 32 bits
for bad in 99999999 4096; do
	cp base.img range.img
	dbg range.img "set_inode_field h file_acl $bad"
	dbg range.img "set_inode_field h i_blocks 16"
	repaired range.img "EXTENDED ATTRIBUTE BLOCK $bad BAD I="
done
cp base.img range.img
dbg range.img "set_inode_field h file_acl_hi 1"
repaired range.img "BAD I="

# a block the file system keeps for something else: of the inode table, and of another file's data, in either order
cp base.img used.img
dbg used.img "set_inode_field h file_acl 5"
dbg used.img "set_inode_field h i_blocks 16"
repaired used.img "EXTENDED ATTRIBUTE BLOCK 5 BAD I="
for holder in h y; do
	cp base.img used.img
	dbg used.img "set_inode_field $holder file_acl $X"
	dbg used.img "set_inode_field $holder i_blocks 16"
	repaired used.img "EXTENDED ATTRIBUTE BLOCK $X DUP I="
	debugfs -R "cat x" used.img 2> /dev/null | cmp - ablock || fail "x lost its data"
done

# a header or an entry that is wrong, with a file of every kind
ENT=$((G * BS + 32))
for what in "0 0 4" "8 2 4" "$((ENT - G * BS - 32 + 12)) 1 4" "$((ENT - G * BS + 2)) 0 2" "$((ENT - G * BS + 8)) 65535 4" \
	"$((ENT - G * BS + 4)) 7 4" "$((ENT - G * BS + 12)) 3735928559 4" "$((ENT - G * BS)) 255 1" "$((ENT - G * BS + 16)) 0 1"; do
	set -- $what
	for file in g d s p c k; do
		cp base.img corrupt.img
		poke corrupt.img $(($(aclof base.img $file) * BS + $1)) "$2" "$3"
		repaired corrupt.img "EXTENDED ATTRIBUTE BLOCK $(aclof base.img $file) BAD I="
		if [ "$file" = s ]; then
			debugfs -R "stat s" corrupt.img 2> /dev/null | grep -q "Fast link dest" || fail "s is not a fast symlink after"
		fi
	done
done

# the area of the inode: an offset past the end, a name past the end, a value that is not in the inode, a hash,
# and the size of the fields before it
IN=$(inodeat base.img f)
for what in "166 65535 2" "164 200 1" "168 7 4" "176 4660 4" "128 33 2" "128 252 2" "160 3735928559 4"; do
	set -- $what
	cp base.img area.img
	poke area.img $((IN + $1)) "$2" "$3"
	if [ "$1" = 160 ]; then
		# the magic gone is no area at all
		clean area.img
		continue
	fi
	repaired area.img "BAD EXTRA INODE SIZE\|BAD EXTENDED ATTRIBUTES I="
done

# inodes that go (no name, no links): the block of one is freed, of one of two stays with the count of one
cp base.img gone.img
dbg gone.img "unlink g"
dbg gone.img "set_inode_field <$GI> links_count 0"
repaired gone.img "UNREF FILE" safe
cp shared.img gone.img
dbg gone.img "unlink h"
dbg gone.img "set_inode_field <$HI> links_count 0"
repaired gone.img "UNREF FILE" safe
debugfs -R "stat g" gone.img 2> /dev/null | grep -q "File ACL: $G" || fail "g lost its block with h gone"
cp shared.img gone.img
dbg gone.img "unlink g"
dbg gone.img "set_inode_field <$GI> links_count 0"
dbg gone.img "unlink h"
dbg gone.img "set_inode_field <$HI> links_count 0"
repaired gone.img "UNREF FILE" safe
# a directory entry of an inode that is no more, with its block still taken
cp base.img gone.img
dbg gone.img "clri g"
repaired gone.img "UNALLOCATED" unresolved

# no room in the inode: 128 bytes, 1 KiB blocks, every attribute in a block, first block of the file system 1
image small.img
mke2fs -q -t ext2 -b 1024 -I 128 -O ^resize_inode,^dir_index,ext_attr small.img > /dev/null 2>&1 || fail "mke2fs"
printf 'write data f\nea_set f user.small 1\nea_set -f v300 f user.big\n' > cmds
debugfs -w -f cmds small.img > /dev/null 2>&1 || fail "debugfs cannot make small.img"
[ "$(aclof small.img f)" != 0 ] || fail "f has no block in small.img"
clean small.img
poke small.img $(($(aclof small.img f) * 1024)) 0 4
repaired small.img "EXTENDED ATTRIBUTE BLOCK .* BAD I="

# the kernel hashes the bytes of a name as char, so a name with a byte above 127 has two hashes, and the file
# system may hold either; a hash that is neither is wrong
cp base.img hash.img
dbg hash.img "ea_set -f v300 h $(printf 'user.\303\251')"
H=$(aclof hash.img h)
U=$(eahash hash.img "$H" 0)
S=$(eahash hash.img "$H" 1)
[ "$U" != "$S" ] || fail "the two hashes of a name with a byte above 127 are the same"
D=$(od -A n -v -t u4 -j $((H * BS + 44)) -N 4 hash.img)
[ "$D" -eq "$U" ] || [ "$D" -eq "$S" ] || fail "libext2fs wrote $D: not $U or $S"
for ok in "$U" "$S"; do
	poke hash.img $((H * BS + 44)) "$ok" 4
	clean hash.img
done
poke hash.img $((H * BS + 44)) $((U ^ 1)) 4
repaired hash.img "EXTENDED ATTRIBUTE BLOCK $H BAD I="

# more than one group: what a repair writes back of the descriptors of all of them
dd if=/dev/null of=groups.img bs=1M seek=300 2> /dev/null
"$MKFS" groups.img
printf 'write data f\nea_set -f v300 f user.big\n' > cmds
debugfs -w -f cmds groups.img > /dev/null 2>&1 || fail "debugfs cannot make groups.img"
clean groups.img
poke groups.img $(($(aclof groups.img f) * BS + 4)) 3 4
repaired groups.img "(3 should be 1)" safe
