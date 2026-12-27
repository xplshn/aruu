#!/bin/sh
# mount.sh MOUNT: the flags a mount has after a bind and a remount, on tmpfs, in a user namespace of its own. a line
# "ok NAME" for each test that passes. without Linux user namespaces the tests are skipped, and it says why
mount=$1
[ -x "$mount" ] || { echo "mount.sh: $1 must be a program" >&2; exit 2; }
mount=$(cd "$(dirname "$mount")" && pwd)/$(basename "$mount")

if [ -z "$MOUNT_TEST_NS" ]; then
	[ "$(uname -s)" = Linux ] || { echo "skip mount tests: they need Linux, and this is $(uname -s)"; exit 0; }
	command -v unshare > /dev/null 2>&1 || { echo "skip mount tests: unshare is not installed"; exit 0; }
	unshare -Urm true > /dev/null 2>&1 || { echo "skip mount tests: user namespaces are not available to this user"; exit 0; }
	MOUNT_TEST_NS=1 exec unshare -Urm sh "$0" "$mount"
fi

work=$(mktemp -d) || exit 2
# the mounts under work go first, the deepest first, so that the directories can be removed
cleanup() {
	awk -v w="$work" 'index($2, w) == 1 { print $2 }' /proc/self/mounts | sort -r |
		while read -r m; do umount "$m"; done
	rm -rf "${work:?}"
}
trap cleanup EXIT
failed=0

# the options of the mount at dir, as the mount table has them
opts() {
	awk -v d="$1" '$2 == d { o = $4 } END { print o }' /proc/self/mounts
}

# whether the comma separated options list has the option as a whole word, not as a part of another
has() {
	case ",$1," in
	*",$2,"*) return 0 ;;
	esac
	return 1
}

# every test is a function: it returns 0 when it passes, and says what it saw when it does not
test_bind_ro() {
	mkdir -p "$work/bro/src" "$work/bro/dst" || return 1
	"$mount" -o bind,ro "$work/bro/src" "$work/bro/dst" || { echo "bind,ro failed"; return 1; }
	if touch "$work/bro/dst/x" 2>/dev/null; then
		echo "bind,ro reported success, and the directory is still writable"
		return 1
	fi
	has "$(opts "$work/bro/dst")" ro || { echo "the table does not show ro: $(opts "$work/bro/dst")"; return 1; }
}

test_remount_ro_keeps_flags() {
	mkdir -p "$work/rko" || return 1
	"$mount" -t tmpfs -o nosuid,nodev tmpfs "$work/rko" || { echo "tmpfs failed"; return 1; }
	"$mount" -o remount,ro "$work/rko" || { echo "remount,ro failed"; return 1; }
	o=$(opts "$work/rko")
	has "$o" ro && has "$o" nosuid && has "$o" nodev || { echo "remount,ro dropped flags: $o"; return 1; }
}

test_remount_rw_clears_ro() {
	mkdir -p "$work/rrw" || return 1
	"$mount" -t tmpfs -o nosuid,nodev,ro tmpfs "$work/rrw" || { echo "tmpfs failed"; return 1; }
	"$mount" -o remount,rw "$work/rrw" || { echo "remount,rw failed"; return 1; }
	o=$(opts "$work/rrw")
	has "$o" rw && has "$o" nosuid && has "$o" nodev || { echo "remount,rw left: $o"; return 1; }
	touch "$work/rrw/x" || { echo "the directory is still read-only"; return 1; }
}

test_bind_inherits_flags() {
	mkdir -p "$work/bin/src" "$work/bin/dst" || return 1
	"$mount" -t tmpfs -o noexec tmpfs "$work/bin/src" || { echo "tmpfs failed"; return 1; }
	"$mount" -o bind "$work/bin/src" "$work/bin/dst" || { echo "bind failed"; return 1; }
	has "$(opts "$work/bin/dst")" noexec || { echo "bind lost noexec of its source: $(opts "$work/bin/dst")"; return 1; }
}

test_bind_ro_keeps_inherited() {
	mkdir -p "$work/bik/src" "$work/bik/dst" || return 1
	"$mount" -t tmpfs -o noexec tmpfs "$work/bik/src" || { echo "tmpfs failed"; return 1; }
	"$mount" -o bind,ro,nosuid "$work/bik/src" "$work/bik/dst" || { echo "bind,ro,nosuid failed"; return 1; }
	o=$(opts "$work/bik/dst")
	has "$o" ro && has "$o" nosuid && has "$o" noexec || { echo "bind,ro,nosuid left: $o"; return 1; }
}

# a flag the kernel does not apply may fail the mount, but a success must show the flag
test_success_shows_flag() {
	mkdir -p "$work/ssf/src" "$work/ssf/dst" || return 1
	"$mount" -t tmpfs tmpfs "$work/ssf/src" || { echo "tmpfs failed"; return 1; }
	if "$mount" -o bind,sync "$work/ssf/src" "$work/ssf/dst"; then
		has "$(opts "$work/ssf/dst")" sync || { echo "bind,sync reported success without sync: $(opts "$work/ssf/dst")"; return 1; }
	fi
}

# early in a boot there is no /proc yet, and a mount that says what, where and how has nothing to read from it
test_quiet_without_proc() {
	mkdir -p "$work/np/a" "$work/np/b" || return 1
	# a mount namespace of its own, so that the hidden /proc ends with it
	said=$(unshare -m sh -c '"$1" -t tmpfs tmpfs /proc && "$1" -t tmpfs tmpfs "$2/a" && "$1" -M "$2/a" "$2/b"' \
		sh "$mount" "$work/np" 2>&1)
	r=$?
	[ "$r" -eq 0 ] && [ -z "$said" ] || { echo "status $r, said: $said"; return 1; }
}

# a source that names no device is not one mount: another of the same name does not lend its options
test_named_mount_takes_no_others_options() {
	mkdir -p "$work/own/a" "$work/own/b" || return 1
	"$mount" -t tmpfs -o noexec twin "$work/own/a" || { echo "tmpfs failed"; return 1; }
	"$mount" -t tmpfs twin "$work/own/b" || { echo "second tmpfs failed"; return 1; }
	if has "$(opts "$work/own/b")" noexec; then
		echo "the second tmpfs took noexec: $(opts "$work/own/b")"
		return 1
	fi
}

for t in test_bind_ro test_remount_ro_keeps_flags test_remount_rw_clears_ro test_bind_inherits_flags \
	test_bind_ro_keeps_inherited test_success_shows_flag test_quiet_without_proc \
	test_named_mount_takes_no_others_options; do
	if out=$($t 2>&1); then
		echo "ok ${t#test_}"
	else
		echo "FAIL ${t#test_}: $out"
		failed=1
	fi
done
exit $failed
