# the journal: what a writer of the journal makes (debugfs) and logs it does not make, replayed by -p and -y and
# never by -n, with debugfs journal_run as the judge. The blocks written are free ones, so what is replayed is
# checked by comparing them, and the file system by e2fsck
. "$LIB"

pat() {
	head -c $BS /dev/zero | tr '\0' "$1" > "pat.$1"
}
head -c $BS /dev/zero > zero
pat a
pat b
pat c
pat d
cat pat.a pat.b > two
cat pat.c pat.d > two2

image base.img
"$MKFS" base.img
jbegin base.img

# one transaction of two blocks
cp base.img one.img
printf 'jo\njw -b 3000,3001 two\njc\n' > cmds
debugfs -w -f cmds one.img > /dev/null 2>&1 || fail "debugfs cannot write the journal"
dumpe2fs -h one.img 2> /dev/null | grep -q needs_recovery || fail "one.img does not need recovery"
# -n never replays, and says why
cp one.img one.was
"$FSCK" -n one.img > n.out 2>&1 && rc=0 || rc=$?
[ "$rc" = 8 ] || fail "-n says $rc of a journal to replay"
grep -q "journal replay required" n.out || fail "-n does not say that the journal is to be replayed"
cmp one.img one.was || fail "-n changed an image with a journal to replay"
replayed one.img 3000 3001
blockof one.img 3001 got
cmp got pat.b || fail "block 3001 is not what was committed"
# -y replays too
cp one.was one.img
"$FSCK" -y one.img > y.out 2>&1 && rc=0 || rc=$?
[ "$rc" = 1 ] || fail "-y says $rc after a replay"
blockof one.img 3000 got
cmp got pat.a || fail "-y: block 3000 is not what was committed"

# a transaction after another on the same block: the later is what stays; two blocks in one and one in the next
cp base.img many.img
printf 'jo\njw -b 3000,3001 two\njc\njo\njw -b 3001,3002 two2\njc\n' > cmds
debugfs -w -f cmds many.img > /dev/null 2>&1 || fail "debugfs"
replayed many.img 3000 3001 3002
blockof many.img 3001 got
cmp got pat.c || fail "the later transaction did not win"

# a revoke of a block written before it, and one written after
cp base.img revoke.img
printf 'jo\njw -b 3000,3001 two\njc\njo\njw -r 3000 two\njc\n' > cmds
debugfs -w -f cmds revoke.img > /dev/null 2>&1 || fail "debugfs"
replayed revoke.img 3000 3001
blockof revoke.img 3000 got
cmp -s got zero ||  fail "3000 was revoked and was written"
cp base.img revoke.img
printf 'jo\njw -r 3000 two\njc\njo\njw -b 3000,3001 two\njc\n' > cmds
debugfs -w -f cmds revoke.img > /dev/null 2>&1 || fail "debugfs"
replayed revoke.img 3000 3001
blockof revoke.img 3000 got
cmp got pat.a || fail "3000 was revoked before it was written, and was not"

# a transaction that is not committed is not replayed
cp base.img open.img
printf 'jo\njw -b 3000,3001 two\njc\njo\njw -c -b 3002 two2\njc\n' > cmds
debugfs -w -f cmds open.img > /dev/null 2>&1 || fail "debugfs"
replayed open.img 3000 3001 3002
blockof open.img 3002 got
cmp -s got zero ||  fail "a transaction with no commit was replayed"

# by hand: a log that wraps (the descriptor in the last block, data in the first), a log with its numbers going
# round (the sequence passes 2^32), a block that begins with the magic, a log that ends where the numbers stop
handmade() {
	cp base.img "$1.img"
	debugfs -w -R "feature needs_recovery" "$1.img" > /dev/null 2>&1
	dumpe2fs -h "$1.img" 2> /dev/null | grep -q needs_recovery || fail "needs_recovery cannot be set"
}
printf '\300\073\071\230' > magic
cat magic pat.d > pat.m
head -c $((BS - 4)) pat.d | cat magic - > pat.m

# a log that wraps: the descriptor is the last but one block, its first block of data the last and its second the first
handmade wrap
jdesc wrap.img 1022 7 3000 3001
jdata wrap.img 1023 pat.a
jdata wrap.img 1 pat.b
jcommit wrap.img 2 7
jsuper wrap.img 1022 7
replayed wrap.img 3000 3001
blockof wrap.img 3001 got
cmp got pat.b || fail "a block of data that wrapped was not replayed"

# numbers that go round: three transactions, the sequence of the first 4294967294, then 4294967295, then 0
handmade seq
jdesc seq.img 1 4294967294 3000
jdata seq.img 2 pat.a
jcommit seq.img 3 4294967294
jdesc seq.img 4 4294967295 3000 3001
jdata seq.img 5 pat.b
jdata seq.img 6 pat.c
jcommit seq.img 7 4294967295
jdesc seq.img 8 0 3000
jdata seq.img 9 pat.d
jcommit seq.img 10 0
jsuper seq.img 1 4294967294
replayed seq.img 3000 3001
blockof seq.img 3000 got
cmp got pat.d || fail "the transaction after the numbers went round was not the last"
dumpe2fs -h seq.img 2> /dev/null | grep -q "Journal sequence:.*0x00000002" || fail "the sequence after the replay is not 2"

# a block that begins with the magic is escaped in the log
handmade esc
jdesc esc.img 1 1 3000:1
jdata esc.img 2 pat.m escaped
jcommit esc.img 3 1
jsuper esc.img 1 1
replayed esc.img 3000
blockof esc.img 3000 got
cmp got pat.m || fail "an escaped block is not what it was"

# a revoke by hand: of the first of two transactions, in the second, and a block of data of the first
handmade rev
jdesc rev.img 1 1 3000 3001
jdata rev.img 2 pat.a
jdata rev.img 3 pat.b
jcommit rev.img 4 1
jrevoke rev.img 5 2 3000
jcommit rev.img 6 2
jsuper rev.img 1 1
replayed rev.img 3000 3001

# the log stops where the sequence is not the next: a stale transaction after the last is not replayed
handmade stale
jdesc stale.img 1 1 3000
jdata stale.img 2 pat.a
jcommit stale.img 3 1
jdesc stale.img 4 5 3001
jdata stale.img 5 pat.b
jcommit stale.img 6 5
jsuper stale.img 1 1
replayed stale.img 3000 3001
blockof stale.img 3001 got
cmp -s got zero ||  fail "a transaction out of order was replayed"

# a journal of 64 bit block numbers: tags and revokes are wider
handmade wide
TAGBYTES=12 RECBYTES=8
jdesc wide.img 1 1 3000 3001
jdata wide.img 2 pat.a
jdata wide.img 3 pat.b
jcommit wide.img 4 1
jrevoke wide.img 5 2 3000
jcommit wide.img 6 2
jdesc wide.img 7 3 3002
jdata wide.img 8 pat.c
jcommit wide.img 9 3
unset TAGBYTES RECBYTES
pokebe wide.img $((JB * BS + 40)) 3 4
jsuper wide.img 1 1
replayed wide.img 3000 3001 3002
blockof wide.img 3002 got
cmp got pat.c || fail "a journal of 64 bit numbers was not replayed"

# a log that goes round for ever has no end to find: all of the blocks descriptors of the first transaction
handmade round
rnd=1
while [ $rnd -lt 1023 ]; do
	jdesc round.img $rnd 1 3000
	rnd=$((rnd + 2))
done
jsuper round.img 1 1
cp round.img round.was
timeout 60 "$FSCK" -y round.img > round.out 2>&1 && rc=0 || rc=$?
[ "$rc" = 1 ] || { cat round.out >&2; fail "-y says $rc of a log that goes round"; }
blockof round.img 3000 got
cmp -s got zero || fail "a log with no commit was replayed"

# a journal with nothing in it and the bit set: the bit is cleared
handmade empty
replayed empty.img 3000

# a journal that a stop left half done replays again to the same result: the blocks are written, the journal not yet
# said empty and the bit still set (the original superblock of the journal and of the file system put back)
cp one.was crash.img
dd if=one.was of=crash.sb bs=1024 skip=1 count=1 2> /dev/null
dd if=one.was of=crash.jsb bs=$BS skip="$JB" count=1 2> /dev/null
"$FSCK" -y crash.img > /dev/null 2>&1 && rc=0 || rc=$?
[ "$rc" = 0 ] || [ "$rc" = 1 ] || fail "fsck.ext4 -y on the stopped image says $rc, not 0 or 1"
dd if=crash.sb of=crash.img bs=1024 seek=1 count=1 conv=notrunc 2> /dev/null
dd if=crash.jsb of=crash.img bs=$BS seek="$JB" count=1 conv=notrunc 2> /dev/null
dumpe2fs -h crash.img 2> /dev/null | grep -q needs_recovery || fail "the stop was not made"
cp crash.img crash.first
replayed crash.img 3000 3001
blockof crash.img 3000 got
cmp got pat.a || fail "a replay after a stop is not as the first"
# the journal said empty and the bit still set
cp crash.img crash2.img
debugfs -w -R "feature needs_recovery" crash2.img > /dev/null 2>&1
replayed crash2.img 3000 3001

# what the replay cannot read is refused and the image not touched: features that mean checksums, fast commits, an
# unknown one, and a log with a block out of the file system
for feature in 8 16 32 256; do
	cp one.was refuse.img
	pokebe refuse.img $((JB * BS + 40)) $((1 | feature)) 4
	cp refuse.img refuse.was
	for mode in -p -y; do
		"$FSCK" "$mode" refuse.img > refuse.out 2>&1 && rc=0 || rc=$?
		[ "$rc" = 8 ] || { cat refuse.out >&2; fail "$mode says $rc of a journal with the feature $feature"; }
		cmp refuse.img refuse.was || fail "$mode changed an image with a journal it refuses"
	done
done
cp one.was refuse.img
pokebe refuse.img $((JB * BS + 36)) 1 4
for mode in -p -y; do
	"$FSCK" "$mode" refuse.img > refuse.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 8 ] || fail "$mode says $rc of a journal with a checksum"
done
handmade far
jdesc far.img 1 1 99999999
jdata far.img 2 pat.a
jcommit far.img 3 1
jsuper far.img 1 1
cp far.img far.was
"$FSCK" -y far.img > far.out 2>&1 && rc=0 || rc=$?
[ "$rc" = 8 ] || { cat far.out >&2; fail "-y says $rc of a log with a block out of the file system"; }
cmp far.img far.was || fail "a log with a block out of the file system changed the image"

# the kernel logs block 0, which holds the superblock (and with 4 KiB blocks no other): it is a block of the file
# system like any other, and its copy in the log is the one that stays
head -c $BS base.img > sb0
poke sb0 1144 1094795585 4
cp base.img zero.img
printf 'jo\njw -b 0 sb0\njc\n' > cmds
debugfs -w -f cmds zero.img > /dev/null 2>&1 || fail "debugfs cannot write the journal of block 0"
"$FSCK" -p zero.img > zero.out 2>&1 && rc=0 || rc=$?
[ "$rc" = 1 ] || { cat zero.out >&2; fail "-p says $rc of a log with block 0"; }
e2fsck -fn zero.img > e2.out 2>&1 || { cat e2.out >&2; fail "e2fsck finds fault after the log with block 0"; }
dumpe2fs -h zero.img 2> /dev/null | grep -q "^Filesystem volume name: *AAAA" || fail "the superblock of the log is not the one that stayed"
