#!/bin/sh

# Maintainer-only: package builds use the committed sources and need no Git.
set -eu

S2GEOGRAPHY_REPOSITORY=https://github.com/paleolimbot/s2geography.git
S2GEOGRAPHY_REVISION=8370e72872c072856aaeae6bbac90d5a07187096

PACKAGE_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
VENDOR_DIR="${PACKAGE_DIR}/tools/vendor/s2geography"
TEMP_DIR=$(mktemp -d)
trap 'rm -rf "$TEMP_DIR"' EXIT HUP INT TERM

# An optional local checkout makes regeneration possible without network access.
# git archive always reads the pinned commit, ignoring uncommitted changes.
if test "$#" -gt 1; then
  echo "Usage: $0 [local-s2geography-checkout]" >&2
  exit 1
elif test "$#" -eq 1; then
  SOURCE_DIR=$1
else
  SOURCE_DIR="${TEMP_DIR}/upstream"
  git init -q "$SOURCE_DIR"
  git -C "$SOURCE_DIR" fetch --quiet --depth=1 \
    "$S2GEOGRAPHY_REPOSITORY" "$S2GEOGRAPHY_REVISION"
fi

mkdir "${TEMP_DIR}/source"
git -C "$SOURCE_DIR" archive --format=tar "$S2GEOGRAPHY_REVISION" \
  CMakeLists.txt LICENSE.md README.md cmake src >"${TEMP_DIR}/source.tar"
tar -xf "${TEMP_DIR}/source.tar" -C "${TEMP_DIR}/source"

# Upstream tests run in the upstream repository. Omit their sources and helpers
# from the R package's copy while leaving the production files unchanged.
find "${TEMP_DIR}/source/src" -type f \
  \( -name '*_test.*' -o -name '*_test*.h' -o -name '*_gtest*.h' \) \
  -exec rm -f {} +

# Stage the snapshot before replacing the previous copy. These files
# are byte-for-byte upstream sources, including upstream's vendored dependencies.
mkdir -p "$(dirname "$VENDOR_DIR")"
rm -rf "$VENDOR_DIR"
mv "${TEMP_DIR}/source" "$VENDOR_DIR"
echo "Vendored s2geography ${S2GEOGRAPHY_REVISION}"
