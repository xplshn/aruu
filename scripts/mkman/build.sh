#!/bin/sh
# build.sh OUT: mkman for the machine which builds, as it is what makes the man pages
set -eu
here=$(dirname "$0")
exec ${BOOTSTRAP_CC:-${CC:-cc}} -std=c99 -D_DEFAULT_SOURCE -O2 -Wall -Wextra -o "$1" "$here"/*.c
