#!/bin/sh
# Invoked by configure and configure.win from the package root.
set -eu
libs=$(cat tools/build/linker_flags.txt)
cflags=$(cat tools/build/s2_include_flags.txt)
if test -z "$libs" || test -z "$cflags"; then
  echo "CMake produced empty compiler or linker flags (see configure.log)" >&2
  exit 1
fi

printf '** Using PKG_CPPFLAGS=%s\n** Using PKG_LIBS=%s\n' "$cflags" "$libs" >&2
# The arguments are already shell-quoted. Protect Make's dollar expansion
# and comment character, including literal backslashes just before a hash.
printf 'PKG_CPPFLAGS = %s -DSTRICT_R_HEADERS -DRCPP_NO_MASK_RF_ERROR\nPKG_LIBS = %s\n' \
  "$cflags" "$libs" | sed 's/\$/$$/g; s/\(\\*\)#/\1\1\\#/g'
cat "$1"
