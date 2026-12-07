# Changelog

All notable changes to this project are documented in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added (release workflow and packages)

- Release workflow: runs when the version changes on `main`, builds and tests
  the packages, and publishes `v<version>` with the CHANGELOG section and checksums.
- Binary packages from CPack: Linux GCC Debug and Release, Linux Clang Release,
  MinGW-w64 static and MinGW-w64 shared.
- `voidforge/export.hpp`: symbol export for Windows shared builds, applied to the
  public API of all three libraries.
- Install rules for the license, README and CHANGELOG.

### Fixed

- `writeCheckpoint` rejected every result from a problem with passive elements,
  because the result listed passive IDs. Results now list design elements only,
  as the contract requires. Checkpoints written by 0.1.0 with passive elements
  were never valid and need to be regenerated.
- File exchange no longer deletes the destination when `rename` fails. On POSIX
  `rename` replaces the file atomically. On Windows `MoveFileExW` is used with
  `MOVEFILE_REPLACE_EXISTING`. Writing to a path that is a directory now fails
  without deleting it.
- The density filter cost was O(n³) per update, from a linear element lookup
  inside a quadratic loop. Filter neighbourhoods are now computed once in
  `initialize()`. Measured update times, before and after:
  - 400 elements with density filter: 544 ms → 2.4 ms;
  - 900 elements with density filter: 3.25 s → 5.4 ms;
  - 14,400 elements, sensitivity filter: 219 ms → 19 ms.
- Numerical results match the previous implementation within 1.6·10⁻¹⁵ on the
  tested meshes.

### Changed

- `update()` refuses further steps once the status is `Converged`, `MaxIterations`,
  `Failed` or `Cancelled`. Before, it silently continued.
- `OptimizationResult::densities` contains design elements only, in mesh order.
  Before, it listed all elements in unordered-map order after `initialize()`.
- `restore()` builds the candidate state in a separate object, so a failed
  restore cannot change the optimizer.
- `effectiveYoungModulus()` computes the physical density of one element rather
  than the whole mesh.

### Added

- `checkpointFromResult(problem, result)` rebuilds an `OptimizerCheckpoint` from a
  persisted result, which makes checkpoints resumable from files.
- Regression tests against reference densities from the previous implementation,
  a brute-force check of the density-filter forward operator, the terminal-status
  guard, and the non-indexable-coordinate fallback.
- Checkpoint round-trip test through JSON files, including passive elements.
- Deterministic JSON mutation test (20,000 documents), intended to run under sanitizers.
- Install-and-build test that builds an external consumer with `find_package`.
- `CMakePresets.json` with `debug`, `release` and `sanitize` presets.
- GitHub Actions workflow for Linux (GCC, Clang), macOS, Windows (MSVC) and sanitizers.
- Doxygen comments on all public headers and an optional `voidforge-docs` target.
- `.gitignore` for the build directory.

## [0.1.0] - 2026-12-07

First versioned release of Void Forge. It consolidates the development
iterations that were previously developed as internal versions 0.7.0 to 0.11.0;
the version number has been reset to start the public history at 0.1.0.

### Added

- Solver-independent data contract (`simp::data`) with persistent IDs,
  revisions and schema version 1.0.
- Validation for problems, evaluation requests, FEM evaluations and results,
  including identity and revision checks on both sides of the FEM boundary.
- `EvaluatorSession` and `evaluateChecked` for the evaluator lifecycle.
- JSON transport (`VoidForge::json`) with envelope, 64-bit integer IDs, rejection
  of duplicate keys, excessive nesting and non-finite numbers.
- Typed file exchange for problem, request, evaluation, result and checkpoint
  documents, with a configurable read size limit and temporary-file-plus-rename writes.
- SIMP optimizer (`VoidForge::optimization`) with Optimality Criteria, move
  limits, density bounds and a global volume-fraction constraint.
- Centroid-distance sensitivity filter using a uniform spatial hash; falls back
  to the all-pairs calculation when coordinates are not indexable.
- Optional density filter, switchable independently from the sensitivity filter.
- In-memory optimizer checkpoint with `checkpoint()` and `restore()`.
- OC bracketing safeguards that reject overflow or unreachable volume targets
  without modifying the optimizer state.
- Deterministic end-to-end example with a synthetic FEM evaluator.
- CMake package configuration: `find_package(VoidForge CONFIG)`.
- Test executables for contract, JSON, exchange and optimization, registered with CTest.

### Known issues

- See the Unreleased section above for the fixes that followed this release.
