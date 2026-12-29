# Vendored geometry libraries

The R package controls each library's version independently. All CMake-built
dependencies live under `tools/vendor`, separate from R's native build sources
in `src/`:

| Library | Location | Update script | Pinned version |
| --- | --- | --- | --- |
| nanoarrow | `tools/vendor/nanoarrow` | `tools/vendor-nanoarrow.sh` | [0.10.0 release](https://github.com/apache/arrow-nanoarrow/releases/tag/apache-arrow-nanoarrow-0.10.0) |
| geoarrow-c | `tools/vendor/geoarrow` | `tools/vendor-geoarrow.sh` | [main at f66d9ae](https://github.com/geoarrow/geoarrow-c/commit/f66d9ae8cd9eb5a0475c1ea842876d50557f4864) |
| s2geography | `tools/vendor/s2geography` | `tools/vendor-s2geography.sh` | [main at cd2a819](https://github.com/paleolimbot/s2geography/commit/cd2a819da083c388d35888fdbecbe5ff92f98188) |

The nanoarrow and GeoArrow scripts use the upstream bundlers, following
geoarrow-r's vendoring approach. They generate the C source and C/C++ headers,
with an `RS2` C symbol prefix embedded in each generated header. Each script owns
its revision and symbol namespace. The nanoarrow header also defines
`NANOARROW_DLL` as empty so its default export annotation does not override the
package build's visibility policy. CMake compiles these C objects with hidden
visibility and includes them in `libs2geography.a`. Both s2geography and this
package's R/C++ sources use the same headers and implementations. Package sources
can include `nanoarrow/nanoarrow.h`, `nanoarrow/nanoarrow.hpp`,
`geoarrow/geoarrow.h`, or `geoarrow/geoarrow.hpp` through `tools/vendor`.
`src/s2-geoarrow-compat.h` is included before native sources to share GeoArrow's
ABI definitions with s2geography's standalone ABI header. This avoids duplicate
type declarations without patching either vendor.

GeoArrow is bundled without ryu or fast_float, using its built-in number
conversions. R's WKT and WKB IO continues to use wk. The s2geography script copies
upstream build files and production sources without modifications, dropping its
entire `src/vendored` directory as well as tests and test-only helper headers.
Updating s2geography therefore cannot overwrite the package-owned Arrow bundles.

All generated sources, licenses, and headers are committed and included in R
source tarballs. The maintainer vendor scripts are excluded by `.Rbuildignore`.
Package installation does not need Git, Python, or a source
download. CMake builds the s2geography static library; its C API target is
excluded from the R package build. Run upstream tests in upstream checkouts.

## Updating

Set the revision in the relevant script to a full upstream commit, using a
release commit for nanoarrow and a main commit for geoarrow-c. Run the script to
fetch that exact revision and regenerate its bundle. Maintaining the nanoarrow
bundle requires Python 3; the GeoArrow bundle requires CMake and a C compiler.
The scripts locate the package relative to themselves and can run from any
working directory.

```sh
/path/to/s2/tools/vendor-nanoarrow.sh
/path/to/s2/tools/vendor-geoarrow.sh
/path/to/s2/tools/vendor-s2geography.sh
```

To regenerate without network access, pass an upstream checkout containing the
pinned commit:

```sh
./tools/vendor-nanoarrow.sh /path/to/arrow-nanoarrow
./tools/vendor-geoarrow.sh /path/to/geoarrow-c
./tools/vendor-s2geography.sh /path/to/s2geography
```

The script reads committed files, ignoring local edits in the upstream checkout.
It stages the snapshot in a temporary directory before replacing the existing
copy. Review the resulting diff, build with `R CMD INSTALL --preclean .`, and run
the R tests. Also build and install an `R CMD build` tarball to check that all
required sources are included. Do not edit files in the snapshot directly.

## Changes previously carried in src/s2geography

The R-specific constructor and callback interface now live in
`src/s2-wk-constructor.h` and `src/s2-wk-handler.h`. The constructor retains:

- Configurable projections, tessellation, and XYZ import.
- Conditional tessellator construction when the projection is non-null, fixing
  the null-reference issue addressed by R s2 commit `d48fdc9`.
- Rejection of NaN coordinates before unprojecting lines and rings, and treating
  points with any NaN coordinate as empty (`c97ca6c`).
- The existing policy of allowing invalid polylines on construction (`8125627`),
  while respecting polygon orientation and validation options.

The remaining changes are provided by upstream or by the build integration:

- The empty-input fixes in `s2_build_point()`, `s2_build_polyline()`, and
  `s2_build_polygon()` (`dbb8cda`) are already upstream.
- Upstream handles the S2 error API changes. CMake propagates its S2 version and
  public compile definitions to the R sources, including the cell-relation API
  compatibility definitions. Include paths support upstream's qualified includes.
- The prepared-distance predicate uses `S2ShapeIndex::Iterator` to match
  upstream's general `S2ShapeIndex` return type.
- Style-only changes such as `.empty()` and redundant `.get()` removal do not
  require local patches.

The pinned upstream main commit includes the Boolean-operation polyline-output
fix merged in [s2geography PR #135](https://github.com/paleolimbot/s2geography/pull/135).
That fix is in the upstream commit itself; retained s2geography files are
unmodified upstream sources.
