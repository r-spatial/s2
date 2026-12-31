#!/bin/sh
# CMake invokes this in tools/build with its resolved linker arguments.
# R links from src, so rebase the local archives and retain argument boundaries.
set -eu
output=$1
shift
{
  for arg do
    case "$arg" in
      libs2geography.a|vendor/*|vcpkg_installed/*) arg="../tools/build/$arg" ;;
    esac
    case "$arg" in
      *"'"*) printf "'%s' " "$(printf '%s' "$arg" | sed "s/'/'\"'\"'/g")" ;;
      *[!A-Za-z0-9_./:+,=-]*|'') printf "'%s' " "$arg" ;;
      *) printf '%s ' "$arg" ;;
    esac
  done
  printf '\n'
} > "$output"
