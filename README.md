# Void Forge

Void Forge is a solver-independent C++17 library for topology optimization.
SIMP with Optimality Criteria (OC) is the first supported method. The data
contract, validation and optimizer do not depend on any CAE framework or FEM
solver: a solver adapter translates the public structures to and from its own
format and maps results back to persistent IDs.

**Status:** version 0.1.0, experimental. The API may change before 1.0.

**Language:** C++17. It is kept deliberately so that consumers on C++17
toolchains can use the library without changes.

**Verified platforms:** the GitHub Actions workflow runs the test suite on Linux
(GCC and Clang, Debug and Release, AddressSanitizer/UBSan), Windows with
MinGW-w64 and with MSVC 2022 (Release). All jobs pass. macOS is not in the matrix.

## Features

- Versioned data contract (`simp::data`): mesh, materials, design domain,
  SIMP law, optimization settings, evaluation requests, FEM evaluations and
  optimization results. IDs are persistent and never array offsets.
- Validation of problems, requests, evaluations and results, with identity and
  revision checks on both sides of the FEM boundary.
- Optional JSON transport with no third-party dependency: 64-bit IDs are kept
  as integer tokens; duplicate keys, excessive nesting and non-finite numbers
  are rejected.
- Typed file exchange (problem, request, evaluation, result, checkpoint) with a
  size limit on reads and atomic replacement on writes. A failed write leaves
  the previous file intact.
- SIMP optimizer: penalized stiffness interpolation, density bounds, move
  limits, a global volume-fraction constraint, centroid-distance sensitivity
  filter (spatial hash) and an optional density filter.
- Optimizer checkpoint and restore, in memory and through JSON result files,
  with identity, revision and consistency checks.

## Requirements

- CMake 3.20 or newer
- A C++17 compiler (GCC, Clang or MSVC)

No Eigen, Boost, TBB, OpenMP, JSON library or solver SDK is required.

## Build

```sh
cmake -S . -B build -DVOIDFORGE_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Visual Studio 2022 (x64):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Options:

| Option | Default | Meaning |
|---|---|---|
| `VOIDFORGE_BUILD_TESTS` | `ON` | Build and register the test executables |
| `VOIDFORGE_BUILD_EXAMPLES` | `ON` | Build the examples |
| `VOIDFORGE_BUILD_DOCS` | `OFF` | Build the Doxygen reference (requires Doxygen) |

Presets are available: `cmake --preset debug`, `release` or `sanitize`, then
`cmake --build --preset <name>` and `ctest --preset <name>`.

## Install and use from CMake

```sh
cmake --install build --config Release --prefix /path/to/prefix
```

`--config` is needed with multi-config generators such as Visual Studio.

```cmake
find_package(VoidForge 0.1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE VoidForge::optimization VoidForge::json)
```

## Targets

| Target | Contents | Dependencies |
|---|---|---|
| `VoidForge::data-contract` | Data model, validation, evaluator session | none |
| `VoidForge::json` | JSON codec and file exchange | `data-contract` |
| `VoidForge::optimization` | SIMP/OC optimizer | `data-contract` |

Public headers:

- `<voidforge/data/contract.hpp>`
- `<voidforge/json/codec.hpp>`, `<voidforge/json/exchange.hpp>`
- `<voidforge/optimization/optimizer.hpp>`
- `<voidforge/version.hpp>`

The older `<simp/data/contract.hpp>` include remains available for source
compatibility.

## Quick example

```cpp
#include <voidforge/optimization/optimizer.hpp>

voidforge::optimization::SimpOptimizer optimizer;
auto validation = optimizer.initialize(problem);
if (!validation) { /* inspect validation.issues */ }

while (optimizer.result().status == simp::data::OptimizationStatus::Running) {
    simp::data::EvaluationRequest request = optimizer.request();
    simp::data::FEMEvaluation evaluation = runMyFemSolver(request); // your adapter
    auto step = optimizer.update(evaluation);
    if (!step.successful) { /* step.diagnostic */ break; }
    if (step.converged) break;
}
```

`runMyFemSolver` is yours to write. It must return one compliance response and
one `dCompliance_dDensity` per design element, keyed by `ElementId`, and echo
the request's problem UID, revision, design revision and iteration.

A deterministic synthetic example is in `examples/end_to_end.cpp`. It is not a
finite-element solver.

## Binary packages and releases

`cpack` builds archives with the libraries, headers, CMake package files and the
documentation. Use `-G TGZ` on Linux and `-G ZIP` on Windows, and set
`-DVOIDFORGE_PACKAGE_VARIANT=<name>` to label the archive.

The release workflow (`.github/workflows/release.yml`) runs when the version in
`CMakeLists.txt` or `include/voidforge/version.hpp` changes on `main`. It builds,
tests and packages:

- `linux-x86_64-gcc-debug`, `linux-x86_64-gcc-release` and `linux-x86_64-clang-release` (static)
- `windows-x86_64-mingw64-static` (static, with the static C++ runtime)
- `windows-x86_64-mingw64-shared` (DLLs)

It then creates the GitHub release `v<version>` with the matching CHANGELOG
section and `SHA256SUMS.txt`. A run started by hand builds the packages without
publishing unless the `publish` input is set.

Shared builds on Windows use the export macros in `include/voidforge/export.hpp`.
Consumers define `VOIDFORGE_SHARED` automatically through the installed targets.

## Tests and tooling

- `ctest` runs contract, JSON, exchange, optimizer, regression, checkpoint round-trip,
  JSON mutation tests and an install-and-build test against an external consumer.
- `CMakePresets.json` provides `debug`, `release` and `sanitize` (AddressSanitizer and UBSan).
- `.github/workflows/ci.yml` runs on every push and on pull requests to `main`.
  It builds and tests with GCC, Clang, MinGW-w64 (MSYS2), MSVC, and runs the
  sanitizer preset.
- `-DVOIDFORGE_BUILD_DOCS=ON` builds the Doxygen reference (`voidforge-docs` target).
  This target has not been run yet: Doxygen was not available in the development environment.

## Documentation

- [docs/DATA_CONTRACT.md](docs/DATA_CONTRACT.md): data model and responsibility boundary
- [docs/JSON_TRANSPORT.md](docs/JSON_TRANSPORT.md): JSON envelope and rules
- [docs/FILE_EXCHANGE.md](docs/FILE_EXCHANGE.md): file operations and atomicity
- [docs/SIMP_OPTIMIZER.md](docs/SIMP_OPTIMIZER.md): method, solver cycle, filters, limitations
- [docs/OPTIMIZER_CHECKPOINT.md](docs/OPTIMIZER_CHECKPOINT.md): checkpoint and restore, in memory and on disk

## Limitations

- Single compliance objective and one global volume-fraction constraint.
- OC only; no MMA, no stress or displacement constraints, no local volume constraints.
- The caller must ensure FEM sensitivities correspond to the requested design.
  The contract checks identity, revisions and IDs but cannot verify solver mathematics.
- Each filter application costs O(n + k), k being the number of neighbour pairs.
  Very large radii or concentrated meshes can still approach quadratic work.
- The optimizer is memoryless, so a checkpoint is a complete restart state.
  Future optimizers with internal memory need their own versioned state.

See [TODO.md](TODO.md) for the planned work and [CHANGELOG.md](CHANGELOG.md) for
the release history.

## Contributing

Open work is listed in [TODO.md](TODO.md). Before submitting a change, run
`ctest --preset debug` and `ctest --preset sanitize`. The CI workflow runs the
same tests on the full matrix.

## License

MIT. See [LICENSE](LICENSE).
