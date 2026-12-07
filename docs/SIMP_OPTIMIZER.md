# SIMP optimizer

`VoidForge::optimization` provides the first density-based SIMP optimizer. It is
independent of FEM solvers and consumes the public data contract in
`<simp/data/contract.hpp>`.

## External solver cycle

1. Construct and validate an `OptimizationProblem`.
2. Call `SimpOptimizer::initialize(problem)`.
3. Obtain `optimizer.request()` and pass it to an `IFEMEvaluator` / `EvaluatorSession`.
4. Return the FEM compliance and one `dCompliance_dDensity` sensitivity for each
   design element, keyed by persistent `ElementId`.
5. Pass the validated `FEMEvaluation` to `optimizer.update(evaluation)`.
6. Repeat while `optimizer.result().status == OptimizationStatus::Running`.

The optimizer does not write solver input files. The solver adapter translates
`EvaluationRequest::elementDensities` to the solver's material/field representation.

## Implemented mathematics

SIMP interpolation:

`E(rho) = Emin + rho^p (E0 - Emin)`

The OC update uses compliance sensitivities and the volume constraint, with
per-iteration move limits and density bounds. A sensitivity filter is applied
using element-centroid distance and the configured `filterRadius`. With a zero
radius, filtering is disabled (identity filter).

Passive-solid and passive-void regions are fixed at the configured upper and
lower density bounds respectively. Non-design elements remain at the upper
bound and are excluded from the design-volume constraint.

## Scope and limitations

- Single compliance objective and one global volume-fraction constraint.
- OC, not MMA; no stress/displacement constraint aggregation or local volume
  constraints yet.
- Sensitivity filtering uses a uniform spatial hash and exact centroid-distance
  weights. Typical work scales with the number of nearby candidate pairs; very
  large radii or highly concentrated meshes can still approach quadratic work.
- If spatial cell coordinates exceed the safe integer range, the filter falls
  back to the reference all-pairs calculation.
- OC multiplier bracketing rejects overflow or an unreachable target-volume
  bracket without mutating the optimizer state.
- The caller is responsible for ensuring the FEM sensitivities correspond to
  the exact requested design. The contract checks identity/revisions/IDs, but
  cannot independently verify solver mathematics.
- The current `OptimizationResult` checkpoint stores public result data; it is
  not yet a full restart image of optimizer internals.


## Density filtering

When `densityFilterEnabled` is true (independently of `sensitivityFilterEnabled`), the density sent to the FEM evaluator is a row-normalized weighted average of design variables using `max(0, filterRadius - centroidDistance)`. The optimizer's internal variables and result densities remain the unfiltered design variables. FEM must return compliance derivatives with respect to the physical densities in the request; the optimizer applies the density-filter Jacobian transpose before its sensitivity filter and OC update. Density filtering requires `filterRadius > 0`.

The two filter switches are independent. `sensitivityFilterEnabled` defaults to true to preserve the established behaviour for positive `filterRadius`; set it to false to use density filtering without sensitivity filtering.
