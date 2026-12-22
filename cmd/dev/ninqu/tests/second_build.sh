# configure runs on every build (DEVCONF is phony), so a second run that finds the same answers must leave the files it
# writes as they were, or everything built from them is built again
. "$LIB"
configure=$(cd "$(dirname "$LIB")/../.." && pwd)/configure
mkdir -p dev/cc
cp "$configure" dev/configure
sh dev/configure > first.out 2>&1 || { cat first.out >&2; exit 1; }
for f in config.h cc/config.h version.h; do
	[ -f dev/$f ] || { echo "configure wrote no $f" >&2; exit 1; }
	touch -t 200001010000 dev/$f
done
sh dev/configure > second.out 2>&1 || { cat second.out >&2; exit 1; }
for f in config.h cc/config.h version.h; do
	[ -z "$(find dev/$f -newer dev/configure)" ] || { echo "the second run wrote $f again" >&2; exit 1; }
done
[ -z "$(find dev -name '*.new')" ]
