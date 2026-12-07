# Changelog

All notable changes to this project are documented in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project uses [Semantic Versioning](https://semver.org/).

## [0.1.0] - 2026-12-07

First versioned release of Void Forge. It consolidates the development
iterations that were previously developed as internal versions 0.7.0 to 0.11.0; the
version number has been reset to start the public history at 0.1.0.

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

- The density filter costs O(n³) per update in the current implementation.
  See [TODO.md](TODO.md).
- On platforms where `rename` cannot replace an existing file, the file exchange
  falls back to remove-then-rename. The fallback currently applies to any
  `rename` failure, not only on Windows.
