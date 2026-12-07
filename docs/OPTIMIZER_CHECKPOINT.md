# Optimizer checkpoint

`OptimizerCheckpoint` is a versioned in-memory snapshot for `SimpOptimizer`.
It stores problem UID/revision, mesh UID/revision, design revision, the public
`OptimizationResult`, and densities keyed by persistent `ElementId`.

Use `checkpoint()` to capture the state and `restore(problem, checkpoint)` to
resume it. Restore rejects a different problem or mesh identity/revision,
duplicate/missing element IDs, out-of-range densities, passive-region
violations, and inconsistent result density data.

This API does not yet write the optimizer snapshot to JSON or disk. The FEM
solver remains external; the checkpoint does not contain solver matrices,
factorizations, load-case caches, or proprietary solver state.
