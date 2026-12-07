# SIMP optimizer

`VoidForge::optimization` provides a density-based SIMP optimizer with Optimality
Criteria (OC). It is independent of FEM solvers. It consumes the data contract in
`<simp/data/contract.hpp>` and exposes its API in
`<voidforge/optimization/optimizer.hpp>`.

## External solver cycle

1. Construct and validate an `OptimizationProblem`.
2. Call `SimpOptimizer::initialize(problem)`.
3. Obtain `optimizer.request()` and pass it to an `IFEMEvaluator` or `EvaluatorSession`.
4. Return the FEM compliance and one `dCompliance_dDensity` for each design element,
   keyed by persistent `ElementId`. Sensitivities are derivatives with respect to the
   physical densities in the request.
5. Pass the validated `FEMEvaluation` to `optimizer.update(evaluation)`.
6. Repeat while `update()` reports success and `step.converged` is false.

`update()` does not stop the loop by itself. Once the status is `Converged` or
`MaxIterations`, further calls are refused with a diagnostic and leave the state
unchanged. The caller decides when to stop.

The optimizer does not write solver input files. The solver adapter translates
`EvaluationRequest::elementDensities` to the solver's material or field
representation.

## Implemented mathematics

SIMP interpolation:

`E(rho) = Emin + rho^p (E0 - Emin)`

The OC update uses the filtered compliance sensitivities and the gradient of the
volume constraint. It applies per-iteration move limits and density bounds, and
it finds the OC multiplier by bisection on the physical volume fraction.

Sensitivity filter (Sigmund): `dc_i = sum_j(H_ij rho_j dc_j) / (rho_i sum_j H_ij)`, with
`H_ij = max(0, r - d_ij)` and `d_ij` the centroid distance. With a zero radius
filtering is the identity.

Passive-solid elements are fixed at the upper density bound and passive-void
elements at the lower bound. Non-design elements are fixed at the upper bound and
excluded from the design-volume constraint.

## Density filter

When `densityFilterEnabled` is true, the density sent to FEM is the row-normalized
weighted average

`rhoPhysical_i = sum_j(H_ij rhoDesign_j) / sum_j(H_ij)`

The optimizer keeps the unfiltered design variables internally. `result().densities`
returns them. `EvaluationRequest::elementDensities` carries the physical densities.
FEM sensitivities are derivatives with respect to the physical densities. The
optimizer applies the exact chain rule (the transpose of the filter) before the
sensitivity filter and the OC update. The volume constraint is evaluated on the
physical densities, and its gradient goes through the same chain rule.

`sensitivityFilterEnabled` controls the sensitivity filter independently. It
defaults to true whenever the radius is positive, to preserve earlier behaviour.

## Neighbourhood structure and cost

`initialize()` computes the neighbour list of every design element once. It uses a
uniform spatial hash with cells of width `filterRadius`, so each element is compared
only with the 27 surrounding cells. Both filters reuse the same lists. Each filter
application is then linear in the number of neighbour pairs. Very large radii or
concentrated meshes can still approach quadratic work. When cell coordinates cannot
be represented safely, the all-pairs search is used.

## Scope and limitations

- A single compliance objective and one global volume-fraction constraint.
- OC, not MMA. No stress or displacement constraints and no local volume constraints.
- The caller must ensure that FEM sensitivities correspond to the exact requested
  design. The contract checks identities, revisions and IDs but cannot verify solver mathematics.
- The filter neighbourhood is stored per element. Memory grows with the number of
  neighbour pairs, roughly O(n k).
- OC bracketing rejects overflow or an unreachable target volume without changing the state.
