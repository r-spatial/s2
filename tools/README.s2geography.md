# Vendored s2geography

`tools/vendor/s2geography` is a pinned snapshot of
[paleolimbot/s2geography](https://github.com/paleolimbot/s2geography).
`tools/vendor-s2geography.sh` records the full commit and copies the upstream
`CMakeLists.txt`, license, README, `cmake/`, and `src/`, excluding upstream test
sources, test-only helper headers, and the optional fast_float and ryu vendors.
It includes upstream's GeoArrow and nanoarrow dependencies. The script sets
`GEOARROW_USE_FAST_FLOAT` and `GEOARROW_USE_RYU` to zero in GeoArrow's generated
header; all other retained files are unmodified. The package CMake build supplies
a GeoArrow object library using its built-in number conversions. R's WKT and WKB
IO continues to use wk.
CMake builds the upstream static library; its C API is excluded from
the R package build. Run upstream tests in an upstream checkout. The snapshot is
committed and included in R source tarballs, so installation does not need Git
or a source download.

## Updating

Change `S2GEOGRAPHY_REVISION` in `tools/vendor-s2geography.sh` to a full upstream
commit, then run from any working directory:

```sh
/path/to/s2/tools/vendor-s2geography.sh
```

To regenerate without network access, pass an upstream checkout containing the
pinned commit:

```sh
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

The pinned commit includes the Boolean-operation polyline-output fix proposed
in [s2geography PR #135](https://github.com/paleolimbot/s2geography/pull/135).
That fix is in the upstream commit itself. The only downstream changes to
retained vendor files are the generated GeoArrow configuration values above.
After it merges, the pin can move to the corresponding upstream main commit.
