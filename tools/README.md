The maintainer scripts `vendor-*.sh` regenerate the committed source bundles.
They are excluded from source tarballs and never run during package installation.

To regenerate Abseil and s2geometry, run:

```sh
tools/vendor-s2geometry.sh /path/to/bootstrapped/vcpkg
```

The checkout must contain the `VCPKG_REVISION` commit named in the script.
Without an argument (or `VCPKG_ROOT`), the script fetches that commit and
bootstraps a temporary vcpkg checkout. `VCPKG_DOWNLOADS` can point to a download
cache. Git, CMake, patch, and a Unix shell are needed only for regeneration.

The script archives committed vcpkg recipes, ignoring local edits, then runs
`vcpkg install --only-downloads` in a fresh temporary tree. vcpkg verifies the
upstream archive checksums and applies every patch declared by its ports. Only
the production sources, upstream CMake build files, and licenses are retained.
The generated Abseil overlay in `tools/vcpkg-ports/` backports the upstream
MinGW `O_NONBLOCK` fix. Both snapshot generation and live vcpkg builds use this
overlay. The bundled S2 snapshot also applies `tools/s2geometry-cxx17.patch`
to use standard C++17 types in its headers. Each bundle’s `VENDORED` file
records its provenance.

To update versions, change `VCPKG_REVISION`, the manifest's `builtin-baseline`,
and the CI `VCPKG_REF` together, run
the script, and review the source diff. Re-running at the same revision should
produce no diff, even if the input checkout has edited recipes or source trees.

Verify the fallback with `VCPKG_ROOT` unset:

```sh
S2_FORCE_BUNDLED=true R CMD build .
S2_FORCE_BUNDLED=true R CMD check --no-manual s2_*.tar.gz
```

Package installation uses CMake to build and install Abseil and S2 into a
private build prefix. Their exported CMake targets provide the transitive
compiler and linker flags. S2 0.14 uses its own arbitrary-precision arithmetic
and does not require OpenSSL. The package explicitly disables OpenSSL discovery
in all CMake builds, including the vendored s2geography build.
`CMAKE_BUILD_PARALLEL_LEVEL` controls dependency build parallelism. The private
prefix is removed after linking the R package, along with the other CMake
build outputs.
