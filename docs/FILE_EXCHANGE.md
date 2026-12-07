# File exchange and checkpoint API

Header: `<voidforge/json/exchange.hpp>`  
Target: `VoidForge::json` (optional; C++17 `std::filesystem`).

## Typed file operations

- `writeProblemFile` / `readProblemFile`
- `writeRequestFile` / `readRequestFile`
- `writeEvaluationFile` / `readEvaluationFile`
- `writeResultFile` / `readResultFile`

Writes serialize through the existing versioned JSON envelope. The writer stages bytes in `destination.tmp` and renames the temporary file into place. There must be a single writer per destination. On Windows, replacing an existing destination may require remove-then-rename and is not atomic across that replacement window. Reads reject files larger than the caller-supplied limit (default 256 MiB) before allocating/parsing their contents.

## Checkpoints

`writeCheckpoint(path, result, problem)` runs `validate(result, problem)` before writing. `readCheckpoint(path, problem)` verifies exact `problemUid` and `problemRevision` identity and validates the decoded result against the supplied problem. A mesh remesh or any change to optimization inputs must therefore increment the relevant revision and invalidate an old checkpoint.

The current checkpoint is an `OptimizationResult`: it preserves iteration count, design revision, status, achieved volume fraction, element densities, final responses/constraints and diagnostic. It does not claim to preserve undocumented internal state of a future optimizer (e.g. moving-average convergence history); such state needs an explicit versioned extension when an optimizer module is added.

## Orchestration boundary

The library does not spawn the solver or implement inter-process locking. A process supervisor/CAE adapter must pair request and response files, prevent concurrent writers, and verify that the response corresponds to the request. Always validate decoded requests and FEM evaluations against the active problem/request before accepting them.
