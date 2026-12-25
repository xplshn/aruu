#!/bin/sh
# depmod.sh DEPMOD: modules.dep names the modules of modules.order first, in that order, and the rest after them by
# path, whatever order the file system gives them in
set -u
dep=${1:?usage: depmod.sh depmod}
case $dep in
/*) ;;
*) dep=$(pwd)/$dep ;;
esac
t=$(mktemp -d) || exit 2
trap 'rm -rf "${t:?}"' EXIT
d=$t/lib/modules/9.9
mkdir -p "$d/kernel/fs" "$d/kernel/drv" || exit 2
for m in kernel/drv/z kernel/fs/a kernel/fs/m kernel/drv/b; do
	printf 'modinfo\0' > "$d/$m.ko" || exit 2
done
printf 'kernel/fs/m.ko\nkernel/drv/z.ko\n' > "$d/modules.order" || exit 2
"$dep" -b "$t" 9.9 || { echo "depmod: failed"; exit 1; }
got=$(cut -d: -f1 "$d/modules.dep" | tr '\n' ' ')
want="kernel/fs/m.ko kernel/drv/z.ko kernel/drv/b.ko kernel/fs/a.ko "
if [ "$got" != "$want" ]; then
	echo "depmod: order is '$got', want '$want'"
	exit 1
fi
echo "depmod: ok"
