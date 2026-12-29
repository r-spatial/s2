#!/bin/sh

# Maintainer-only: package builds use the committed sources and need no Git.
set -eu

S2GEOGRAPHY_REPOSITORY=https://github.com/paleolimbot/s2geography.git
S2GEOGRAPHY_REVISION=cd2a819da083c388d35888fdbecbe5ff92f98188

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

# R uses wk for text IO. Keep GeoArrow's built-in number conversions instead of
# vendoring its optional ryu and fast_float backends. These two definitions are
# generated build configuration in the amalgamated header.
rm -rf "${TEMP_DIR}/source/src/vendored/ryu" \
  "${TEMP_DIR}/source/src/vendored/fast_float"
rm -f "${TEMP_DIR}/source/src/vendored/geoarrow/double_parse_fast_float.cc"
sed \
  -e 's/^#define GEOARROW_USE_FAST_FLOAT 1$/#define GEOARROW_USE_FAST_FLOAT 0/' \
  -e 's/^#define GEOARROW_USE_RYU 1$/#define GEOARROW_USE_RYU 0/' \
  "${TEMP_DIR}/source/src/vendored/geoarrow/geoarrow.h" >"${TEMP_DIR}/geoarrow.h"
mv "${TEMP_DIR}/geoarrow.h" "${TEMP_DIR}/source/src/vendored/geoarrow/geoarrow.h"

# Stage the snapshot before replacing the previous copy. These files
# match upstream apart from the generated GeoArrow configuration above.
mkdir -p "$(dirname "$VENDOR_DIR")"
rm -rf "$VENDOR_DIR"
mv "${TEMP_DIR}/source" "$VENDOR_DIR"
echo "Vendored s2geography ${S2GEOGRAPHY_REVISION}"
