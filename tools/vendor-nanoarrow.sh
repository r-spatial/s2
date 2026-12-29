#!/bin/sh

# Maintainer-only. Generate the core bundle as in geoarrow-r/vendor-nanoarrow.sh.
set -eu

NANOARROW_REPOSITORY=https://github.com/apache/arrow-nanoarrow.git
# apache-arrow-nanoarrow-0.10.0
NANOARROW_REVISION=cccc888f60cb834a820e37b8d2371c089c889f5b
NANOARROW_SYMBOL_NAMESPACE=RS2

PACKAGE_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
VENDOR_DIR="${PACKAGE_DIR}/tools/vendor/nanoarrow"
TEMP_DIR=$(mktemp -d)
trap 'rm -rf "$TEMP_DIR"' EXIT HUP INT TERM

if test "$#" -gt 1; then
  echo "Usage: $0 [local-nanoarrow-checkout]" >&2
  exit 1
elif test "$#" -eq 1; then
  SOURCE_DIR=$1
else
  SOURCE_DIR="${TEMP_DIR}/upstream"
  git init -q "$SOURCE_DIR"
  git -C "$SOURCE_DIR" fetch --quiet --depth=1 \
    "$NANOARROW_REPOSITORY" "$NANOARROW_REVISION"
fi

# Bundle committed files, ignoring local edits in an optional source checkout.
mkdir "${TEMP_DIR}/source"
git -C "$SOURCE_DIR" archive --format=tar "$NANOARROW_REVISION" \
  >"${TEMP_DIR}/source.tar"
tar -xf "${TEMP_DIR}/source.tar" -C "${TEMP_DIR}/source"

python3 "${TEMP_DIR}/source/ci/scripts/bundle.py" \
  --include-output-dir="${TEMP_DIR}/bundle" \
  --source-output-dir="${TEMP_DIR}/bundle/nanoarrow" \
  --symbol-namespace="$NANOARROW_SYMBOL_NAMESPACE"
# nanoarrow otherwise explicitly requests default visibility on GNU compilers,
# overriding the package build's hidden visibility. Keep this policy in the
# generated header so C and C++ callers use the same declarations.
cat >"${TEMP_DIR}/visibility.h" <<'EOF'
// Symbol visibility is controlled by the R package build.
#ifndef NANOARROW_DLL
#define NANOARROW_DLL
#endif

EOF
cat "${TEMP_DIR}/visibility.h" "${TEMP_DIR}/bundle/nanoarrow/nanoarrow.h" \
  >"${TEMP_DIR}/nanoarrow.h"
mv "${TEMP_DIR}/nanoarrow.h" "${TEMP_DIR}/bundle/nanoarrow/nanoarrow.h"
cp "${TEMP_DIR}/source/LICENSE.txt" "${TEMP_DIR}/source/NOTICE.txt" \
  "${TEMP_DIR}/bundle/nanoarrow/"

mkdir -p "$(dirname "$VENDOR_DIR")"
rm -rf "$VENDOR_DIR"
mv "${TEMP_DIR}/bundle/nanoarrow" "$VENDOR_DIR"
echo "Vendored nanoarrow ${NANOARROW_REVISION} (${NANOARROW_SYMBOL_NAMESPACE})"
