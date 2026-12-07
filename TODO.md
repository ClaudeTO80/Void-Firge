# TODO

Items are grouped by priority. Each item names the file where the work belongs.

## High priority

- [ ] **Density filter performance.** `update()` calls `findElement()`, a linear
      scan, inside the O(n²) volume-gradient loop, which gives O(n³) per update.
      `physicalDensities()` is also O(n²) and is called on every bisection step.
      Measured: 400 elements 544 ms per update, 900 elements 3.25 s.
      Fix: precompute an ID→element map, compute row sums once, and reuse the
      spatial hash from the sensitivity filter. (`src/optimization/optimizer.cpp`)
- [ ] **File exchange deletes the destination on any `rename` failure.**
      `writeText` removes the existing file before the second `rename` on every
      platform, not only Windows. Verified: writing to a path that is an empty
      directory reports success and deletes the directory. If the second `rename`
      fails, the previous file is lost. Restrict the fallback to `_WIN32`, use
      `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING` on Windows, and add a test.
      (`src/json_exchange.cpp`)
- [ ] **Tests for the filters.** Current tests check only `isfinite` and that
      results change. Add:
      - spatial hash vs all-pairs comparison on a grid (already verified manually,
        max difference 1.7e-15 on 400 elements);
      - finite-difference check of the filtered sensitivity and of the volume gradient;
      - meshes with more than two elements.
      (`tests/test_optimization.cpp`)

## Medium priority

- [ ] **`update()` after a terminal status.** Accept no further steps once the
      status is `Converged` or `MaxIterations`, or return an explicit diagnostic.
      (`src/optimization/optimizer.cpp`)
- [ ] **Deterministic `result.densities` order.** `initialize()` iterates an
      `unordered_map`; `update()` uses mesh order. Use mesh order in both.
- [ ] **Checkpoint naming and durability.** `writeCheckpoint` stores an
      `OptimizationResult`, which is enough to rebuild an `OptimizerCheckpoint`
      (densities equal `result.densities`). Decide whether to provide that
      round-trip helper or rename the function.
      (`src/json_exchange.cpp`, `docs/FILE_EXCHANGE.md`)
- [ ] **Doxygen comments.** Public headers have only short `//` comments. Add
      Doxygen comments (`///` or `/** */`) to all public types and functions in
      `include/`, in English. Consider a Doxygen target in CMake.
- [ ] **Language standard.** The project targets C++17 with a custom
      `DecodeResult`. Decide whether to move to C++23 and `std::expected`.
      Changing it affects every public header.
- [ ] **Fuzzing of the JSON parser.** Only manual reading and unit tests so far.
      (`src/json_codec.cpp`)

## Low priority

- [ ] Add a CI workflow (GitHub Actions) for GCC, Clang and MSVC, Debug and Release.
- [ ] Add installed-consumer tests that run `find_package` from a separate project.
- [ ] Add `CMakePresets.json`.
- [ ] Clarify in `docs/SIMP_OPTIMIZER.md` that `update()` does not stop by itself
      and that the caller owns the loop termination.

## Out of scope for now

- MMA or other optimizers.
- Stress, displacement or buckling constraints.
- Local volume constraints.
- Solver adapters. The first target is an adapter for OpenModel.
