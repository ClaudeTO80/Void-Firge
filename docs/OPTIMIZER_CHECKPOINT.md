# Optimizer checkpoint

`OptimizerCheckpoint` is a versioned snapshot of a `SimpOptimizer` state. It holds
the problem UID and revision, the mesh UID and revision, the design revision, the
public `OptimizationResult`, and one density per mesh element keyed by `ElementId`.

## In memory

`checkpoint()` captures the state. `restore(problem, checkpoint)` resumes it.
Restore rejects:

- a different problem or mesh identity or revision;
- duplicate or missing element IDs, and densities outside the configured bounds;
- passive-region densities that differ from their prescribed values;
- a result whose design densities do not match the state, or that lists a non-design element;
- a volume fraction inconsistent with the densities.

A rejected restore leaves the optimizer unchanged.

## On disk

`voidforge::json::writeCheckpoint` and `readCheckpoint` persist the result, not
the full checkpoint. To resume from a file:

```cpp
auto loaded = voidforge::json::readCheckpoint(path, problem);
if (!loaded) { /* loaded.error */ }
auto checkpoint = voidforge::optimization::checkpointFromResult(problem, loaded.value);
SimpOptimizer optimizer;
auto report = optimizer.restore(problem, checkpoint);
```

`checkpointFromResult` rebuilds the full state. Design densities come from the
result, passive-solid elements get the maximum density and passive-void elements
the minimum. The function does not validate its input; `restore` does.

## Not included

The checkpoint does not contain solver matrices, factorizations, load-case
caches or proprietary solver state. The FEM solver remains external. The optimizer
is memoryless (OC uses only the current design), so no moving-average or
convergence history needs to be stored. A future optimizer with internal memory
must add its own versioned state.
