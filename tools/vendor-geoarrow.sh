#!/bin/sh

# Maintainer-only. Generate the bundle as in geoarrow-r/vendor-geoarrow.sh.
set -eu

GEOARROW_REPOSITORY=https://github.com/geoarrow/geoarrow-c.git
# Upstream main at the time of this update.
GEOARROW_REVISION=f66d9ae8cd9eb5a0475c1ea842876d50557f4864
GEOARROW_SYMBOL_NAMESPACE=RS2

PACKAGE_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
VENDOR_DIR="${PACKAGE_DIR}/tools/vendor/geoarrow"
TEMP_DIR=$(mktemp -d)
trap 'rm -rf "$TEMP_DIR"' EXIT HUP INT TERM

if test "$#" -gt 1; then
  echo "Usage: $0 [local-geoarrow-c-checkout]" >&2
  exit 1
elif test "$#" -eq 1; then
  SOURCE_DIR=$1
else
  SOURCE_DIR="${TEMP_DIR}/upstream"
  git init -q "$SOURCE_DIR"
  git -C "$SOURCE_DIR" fetch --quiet --depth=1 \
    "$GEOARROW_REPOSITORY" "$GEOARROW_REVISION"
fi

mkdir "${TEMP_DIR}/source"
git -C "$SOURCE_DIR" archive --format=tar "$GEOARROW_REVISION" \
  >"${TEMP_DIR}/source.tar"
tar -xf "${TEMP_DIR}/source.tar" -C "${TEMP_DIR}/source"

"${CMAKE:-cmake}" -S "${TEMP_DIR}/source" -B "${TEMP_DIR}/build" \
  -DGEOARROW_BUNDLE=ON -DGEOARROW_BUILD_TESTS=OFF \
  -DGEOARROW_USE_RYU=OFF -DGEOARROW_USE_FAST_FLOAT=OFF \
  "-DGEOARROW_NAMESPACE=${GEOARROW_SYMBOL_NAMESPACE}"
"${CMAKE:-cmake}" --build "${TEMP_DIR}/build"
"${CMAKE:-cmake}" --install "${TEMP_DIR}/build" --prefix "${TEMP_DIR}/bundle"

mkdir "${TEMP_DIR}/geoarrow"
cp "${TEMP_DIR}/bundle/geoarrow.c" "${TEMP_DIR}/bundle/geoarrow.h" \
  "${TEMP_DIR}/bundle/geoarrow.hpp" "${TEMP_DIR}/source/LICENSE" \
  "${TEMP_DIR}/geoarrow/"

mkdir -p "$(dirname "$VENDOR_DIR")"
rm -rf "$VENDOR_DIR"
mv "${TEMP_DIR}/geoarrow" "$VENDOR_DIR"
echo "Vendored geoarrow-c ${GEOARROW_REVISION} (${GEOARROW_SYMBOL_NAMESPACE})"
