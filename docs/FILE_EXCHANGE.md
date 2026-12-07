# File exchange and checkpoint API

Header: `<voidforge/json/exchange.hpp>`
Target: `VoidForge::json` (optional; C++17 `std::filesystem`).

## Typed file operations

- `writeProblemFile` / `readProblemFile`
- `writeRequestFile` / `readRequestFile`
- `writeEvaluationFile` / `readEvaluationFile`
- `writeResultFile` / `readResultFile`

### Writes

A write serializes the document through the versioned JSON envelope, stages it
in `<destination>.tmp` and commits it by rename.

- **POSIX:** `rename()` replaces the destination atomically.
- **Windows:** `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`
  replaces the destination and flushes the rename before returning.

Nothing is deleted before the commit. A failed write leaves the previous
destination intact and removes its temporary file. A destination that is a
directory makes the write fail, and the directory is not touched.

Use one writer per destination path. The library does not lock files.

### Reads

Reads reject files larger than the caller-supplied limit (default 256 MiB)
before reading their contents.

## Checkpoints

`writeCheckpoint(path, result, problem)` runs `validate(result, problem)` before
writing. `readCheckpoint(path, problem)` checks that `problemUid` and
`problemRevision` match and validates the result. A remesh or any change to the
optimization inputs must increment the relevant revision, which invalidates older
checkpoints.

The file stores the `OptimizationResult`: iteration count, design revision,
status, achieved volume fraction, design densities, final responses and
constraints, and the diagnostic. To resume, use
`voidforge::optimization::checkpointFromResult` and `SimpOptimizer::restore`.
See [OPTIMIZER_CHECKPOINT.md](OPTIMIZER_CHECKPOINT.md).

## Orchestration boundary

The library does not spawn the solver or implement inter-process locking. A
process supervisor or CAE adapter must pair request and response files, prevent
concurrent writers, and verify that each response corresponds to its request.
Always validate decoded requests and FEM evaluations against the active problem
and request before accepting them.
