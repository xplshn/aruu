#!/bin/sh
# bc.sh BC DC: bc -d traces its parser on stderr, and a run without -d traces nothing. bc runs dc, found on PATH
set -u
bc=${1:?usage: bc.sh bc dc}
dc=${2:?usage: bc.sh bc dc}
case $bc in
/*) ;;
*) bc=$(pwd)/$bc ;;
esac
case $dc in
/*) ;;
*) dc=$(pwd)/$dc ;;
esac
PATH=$(dirname "$dc"):$PATH
export PATH
t=$(mktemp -d) || exit 2
trap 'rm -rf "${t:?}"' EXIT
printf '1+1\n' > "$t/in" || exit 2
"$bc" < "$t/in" > "$t/out" 2> "$t/err" || { echo "bc: failed"; exit 1; }
if [ "$(cat "$t/out")" != 2 ]; then
	echo "bc: 1+1 is $(cat "$t/out"), want 2"
	exit 1
fi
if [ -s "$t/err" ]; then
	echo "bc: a run without -d says something on stderr"
	exit 1
fi
"$bc" -d < "$t/in" > "$t/dout" 2> "$t/derr" || { echo "bc -d: failed"; exit 1; }
if [ ! -s "$t/derr" ]; then
	echo "bc -d: no trace of the parser"
	exit 1
fi
echo "bc: ok"
