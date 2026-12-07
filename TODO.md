# TODO

Status of the work planned in the first analysis. Items marked `[x]` are done;
the note states how each was verified.

## High priority

- [x] **Density filter performance.** Filter neighbourhoods are computed once in
      `initialize()` with a spatial hash and reused by both filters.
      Verified: numerical equivalence with the previous implementation within
      1.6·10⁻¹⁵ (golden test); timings in the CHANGELOG.
      (`src/optimization/optimizer.cpp`)
- [x] **File exchange deletes the destination on any `rename` failure.**
      Fallback removed. POSIX uses `rename`; Windows uses `MoveFileExW` with
      `MOVEFILE_REPLACE_EXISTING`. Verified on Linux with a test that writes to a
      directory and checks that it survives. **The Windows path is not compiled or run here.**
      (`src/json_exchange.cpp`)
- [x] **Tests for the filters.** Added a golden regression test, a brute-force
      check of the density-filter forward operator, and the all-pairs fallback test.
      **Not covered:** a numerical check of the chain-rule gradients through the
      public API. The golden test covers their effect on the result but does not
      test each term. (`tests/test_optimizer_regression.cpp`)

## Medium priority

- [x] **`update()` after a terminal status.** Refused with a diagnostic; state unchanged.
      (`src/optimization/optimizer.cpp`)
- [x] **Deterministic `result.densities` order.** Mesh order in `initialize()` and `update()`.
- [x] **Checkpoint naming and durability.** Kept the names. Added
      `checkpointFromResult()` to rebuild the full checkpoint from a persisted
      result, and documented the file format and the resume procedure.
      Covered by the round-trip test. (`docs/OPTIMIZER_CHECKPOINT.md`)
- [x] **Doxygen comments.** All public headers in `include/` are documented in English.
      **Not verified:** Doxygen is not installed in this environment, so the
      output was not generated. Run `-DVOIDFORGE_BUILD_DOCS=ON` to check.
- [x] **Language standard.** Decided to keep C++17. The library promises
      compatibility with C++17 toolchains, and moving to C++23 would break
      consumers. Revisit when the minimum toolchain for consumers is C++23.
      Does not use `std::expected`, which the current design replaces with `DecodeResult`.
- [x] **Fuzzing of the JSON parser.** Added a deterministic mutation test (20,000
      documents). It is not libFuzzer. It ran clean under ASan and UBSan.
      (`tests/test_json_fuzz.cpp`)

## Low priority

- [x] Validation of empty connectivity was already present in `validate()`.
      Centroid division is therefore safe.
- [x] CI workflow for GCC, Clang, macOS and MSVC, plus a sanitizer job.
      **Not run:** the workflow is validated as YAML only. Its first run on GitHub will be the real test.
- [x] Installed-consumer test that runs `find_package` from a separate project.
      (`tests/consumer`, `cmake/InstallConsumerTest.cmake`)
- [x] `CMakePresets.json` with `debug`, `release` and `sanitize`.
- [x] `docs/SIMP_OPTIMIZER.md` states that `update()` does not stop the loop by itself.

## Found during the work

- [x] **`writeCheckpoint` rejected any problem with passive elements.** The result
      listed passive IDs, which the validator refuses. Fixed: results list design
      elements only. Reproduced before the fix, verified after.

## Open

- [ ] Run the Doxygen target and fix any warnings.
- [ ] Run the CI workflow on GitHub and check the Windows and macOS jobs.
- [ ] Add a numerical check of the chain-rule gradients through the public API.

## Out of scope for now

- MMA or other optimizers.
- Stress, displacement or buckling constraints.
- Local volume constraints.
- Solver adapters. The first target is an adapter for OpenModel.
