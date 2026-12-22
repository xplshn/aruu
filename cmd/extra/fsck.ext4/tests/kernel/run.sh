#!/bin/sh
# run.sh FSCK MKFS [STOPS [SEED]]: a Linux kernel leaves half written file systems and fsck.ext4 repairs them. A
# guest (init.c) loads an image made by MKFS and is stopped through the qemu monitor at a line count of its console;
# the image is then what the guest had flushed (cache=writeback: what the guest wrote is in the host, nothing is
# lost or reordered below the kernel). Not part of tests/run.sh. Needs qemu-system-x86_64, e2fsck, debugfs, cpio,
# a static cc, and KERNEL: a kernel with ext4 and virtio-blk built in. Skips, and says so, without them.
# Env: KERNEL, JOBS (4). Each stop is judged on: fsck -p says 0 or 1; a second run with -f is clean and changes
# nothing; e2fsck -fn is clean; e2fsck -fy on a copy gives the same tree; every file fsync told of and not changed
# since is there with its checksum; a rerun of -p after a cut at a random write ends alike; the kernel mounts the
# result, reads, writes and has no EXT4-fs error (every fourth stop)
here=$(cd "$(dirname "$0")" && pwd)

# tree IMG DIR: the files, sizes, modes, targets, attributes and checksums of contents e2fsck and we both have to
# agree on (the dump is gone as soon as it is summed: holes of files are written out)
tree() {
	rm -rf "$2"
	mkdir -p "$2/t"
	debugfs -R "rdump / $2/t" "$1" > /dev/null 2>&1
	(cd "$2/t" && find . -mindepth 1 -printf '%P %y %m %s %l\n' | sort && find . -type f -exec cksum {} +  | sort -k3) > "$2/list"
	rm -rf "$2/t"
	sed -n 's/^\([^ ]*\) [a-z] .*/ea_list "\1"/p' "$2/list" > "$2/cmds"
	debugfs -f "$2/cmds" "$1" 2>&1 | sed 's/^debugfs: //' > "$2/ea"
}

samefs() {
	tree "$1" "$3/x"
	tree "$2" "$3/y"
	diff -r "$3/x" "$3/y" > "$3/diff" 2>&1
}

# job N: one stop, in the directory N
job() {
	i=$1
	d=$work/$i
	mkdir -p "$d"
	cd "$d"
	seed=$((SEED + i))
	set -- $(awk -v s=$seed 'BEGIN {
		srand(s); split("64M 600M 17G", z); split("data=ordered data=journal data=writeback commit=1,data=ordered", o)
		print z[1 + int(rand() * 3)], o[1 + int(rand() * 4)], 1 + int(rand() * 1500) }')
	size=$1 opts=$2 n=$3
	if [ "$size" = 17G ] && [ $((i % 8)) != 0 ]; then size=600M; fi
	fail() { [ -n "${KEEP-}" ] || rm -f img a.img b.img c.img; echo "$kind seed=$seed size=$size opts=$opts n=$n" > "$work/res.$i"; exit 0; }
	truncate -s "$size" img
	kind=mkfs
	"$MKFS" img > mkfs.out 2>&1 || fail
	boot img "$n" > console 2> qemu.err
	kind=guest
	grep -q '^@ MOUNTED' console || fail
	cp --sparse=always img a.img
	cp --sparse=always img b.img
	kind=p-status
	LD_PRELOAD=$work/cut.so CUT_COUNT=$d/count "$FSCK" -p a.img > p.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 0 ] || [ "$rc" = 1 ] || { kind=p-status$rc; fail; }
	kind=second-run
	LD_PRELOAD=$work/cut.so CUT_COUNT=$d/writes "$FSCK" -pf a.img > again.out 2>&1 || fail
	kind=second-run-writes
	[ "$(cat writes)" = 0 ] || fail
	kind=e2fsck-after
	e2fsck -fn a.img > e2.out 2>&1 || fail
	kind=tree
	e2fsck -fy b.img > e2y.out 2>&1
	samefs a.img b.img . || fail
	kind=fsynced
	# the last line may be cut short by the stop
	sed '$d' console | awk '/^@ SYNC /{s[$3]=$4; c[$3]=$5; ok[$3]=1} /^@ CHG /{delete ok[$3]}
		/^@ CHGD /{for (p in ok) if (index(p, $3 "/") == 1) delete ok[p]}
		END {for (p in ok) print substr(p, 3), c[p], s[p]}' > promised
	while read -r p c s; do
		debugfs -R "dump $p got" a.img > /dev/null 2>&1 < /dev/null
		[ "$(cksum < got)" = "$c $s" ] || { echo "$p" >> lost; kind=fsynced; }
	done < promised
	[ ! -f lost ] || fail
	kind=rerun
	cut=$(awk -v s=$seed -v n="$(cat count)" 'BEGIN {srand(s + 1); print int(rand() * (n + 1))}')
	cp --sparse=always img c.img
	CUT_AFTER=$cut LD_PRELOAD=$work/cut.so "$FSCK" -p c.img > /dev/null 2>&1
	rc=$?
	[ "$rc" = 99 ] || [ "$rc" = 0 ] || [ "$rc" = 1 ] || { kind=cut-status$rc; fail; }
	"$FSCK" -p c.img > c.out 2>&1 && rc=0 || rc=$?
	[ "$rc" = 0 ] || [ "$rc" = 1 ] || { kind=rerun-status$rc; fail; }
	samefs a.img c.img . || { kind=rerun-tree; fail; }
	e2fsck -fn c.img > /dev/null 2>&1 || { kind=rerun-e2fsck; fail; }
	if [ $((i % 4)) = 0 ]; then
		kind=remount
		boot a.img 0 verify > verify 2> /dev/null
		grep -q '^@ VERIFIED 0' verify || fail
		e2fsck -fn a.img > /dev/null 2>&1 || { kind=remount-e2fsck; fail; }
	fi
	echo "ok seed=$seed size=$size opts=$opts n=$n rc=$rc" > "$work/res.$i"
	cd "$work" && rm -rf "${d:?}"
}

# boot IMG N [MODE]: the guest on IMG, its console on stdout, the monitor told to quit at its N-th line (N 0: never)
boot() {
	mon=$PWD/mon
	timeout 300 qemu-system-x86_64 -enable-kvm -cpu host -m 256 -display none -no-reboot -kernel "$KERNEL" \
		-initrd "$work/initrd.gz" -append "console=ttyS0 panic=-1 seed=$seed opts=$opts mode=${3-}" \
		-drive file="$1",format=raw,if=virtio,cache=writeback -serial stdio -monitor unix:$mon,server,nowait < /dev/null |
		tr -d '\r' | awk -v n="$2" -v mon="$mon" '{print; fflush()} n > 0 && /^@/ && ++c == n {
			system("echo quit | socat - UNIX-CONNECT:" mon " > /dev/null")}'
}

if [ "${1-}" = job ]; then
	shift
	job "$@"
	exit 0
fi
FSCK=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
MKFS=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
STOPS=${3-200}
SEED=${4-$(date +%s)}
for tool in qemu-system-x86_64 socat e2fsck debugfs cpio cc cksum timeout; do
	command -v "$tool" > /dev/null 2>&1 || { echo "skip kernel stops: $tool is not installed"; exit 0; }
done
[ -r "${KERNEL-}" ] && [ -w /dev/kvm ] || { echo "skip kernel stops: KERNEL (a kernel with ext4 and virtio-blk built in) and /dev/kvm are needed"; exit 0; }
work=$(mktemp -d) || exit 2
trap '[ -n "${KEEP-}" ] || rm -rf "${work:?}"' EXIT
cc -static -O1 -o "$work/init" "$here/init.c" && cc -shared -fPIC -O1 -o "$work/cut.so" "$here/cut.c" -ldl || exit 2
(cd "$work" && echo init | cpio -o -H newc -R 0:0 2> /dev/null | gzip -1 > initrd.gz)
# space: a job holds at most an image and its inode tables (300 MB for the 17G one), the sums of three trees and
# sparse copies, 600 MB with a margin; the jobs at once are what fits in BUDGET MB, and nothing starts with
# less than FREE MB free
BUDGET=2048 FREE=4096 NEED=600
free=$(df -Pm "$work" | awk 'NR == 2 {print $4}')
[ "$free" -ge "$FREE" ] || { echo "kernel stops: only $free MB free in $work, $FREE needed" >&2; exit 2; }
JOBS=${JOBS-2}
[ $((JOBS * NEED)) -le "$BUDGET" ] || JOBS=$((BUDGET / NEED))
export FSCK MKFS KERNEL SEED work
echo "seed $SEED, $STOPS stops"
[ -z "${KEEP-}" ] || echo "kept in $work"
seq 1 "$STOPS" | xargs -P "$JOBS" -I{} sh "$0" job {}
cat "$work"/res.* | sed 's/ .*//' | sort | uniq -c
grep -h -v '^ok' "$work"/res.*
