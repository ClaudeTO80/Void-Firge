# Void Forge solver-independent data contract — schema 1.0

## Ownership boundary

The core owns optimization state and the schema in `simp::data`. A solver/CAE adapter owns all solver-specific concerns: input-deck generation, material cards, boundary-condition translation, execution, result-file parsing, unit conversion and mapping native element labels to stable `ElementId` values. No solver name, file syntax, proprietary API or solver process appears in this contract.

## Exchange sequence

1. The host builds one `OptimizationProblem` containing mesh identity/revision, nodes, elements, material references, regions and optimization settings.
2. SIMP validates the problem and emits an `EvaluationRequest` for a specific `designRevision` and `iteration`. Densities are keyed by `ElementId`.
3. The adapter applies those densities to its material/interpolation representation, runs FEM, then returns `FEMEvaluation` with the exact problem/design revisions, response values, constraints and sensitivities keyed by `ElementId`.
4. SIMP validates and consumes the evaluation, updates the design and eventually emits `OptimizationResult`.

## Identity and revision rules

- `NodeId`, `ElementId`, `MaterialId`, `RegionId` and `ConstraintId` are nonzero identifiers unique in their respective namespaces.
- Connectivity contains `NodeId`, never vector indices.
- Sensitivities and densities contain `ElementId`, never vector indices.
- `meshUid` identifies a particular mesh identity; `mesh.revision` changes when its topology/geometry changes. A remesh creates a new mesh identity unless the CAE host supplies an explicit entity mapping. `problemUid` identifies the optimization problem; `problemRevision` changes when its definition changes. `designRevision` changes for every density state sent to FEM.
- A result whose problem/design revision does not match the request must be rejected. This prevents stale asynchronous solver results from entering the optimization loop.

## Units and conventions

The mesh declares length and volume units. Material properties carry numeric values; the adapter must convert its native units to the declared contract units before transfer. Coordinates are global Cartesian in schema 1.0. Compliance uses the unit declared in `ResponseValue::unit`; the baseline algorithm requires one `ResponseKind::Compliance` response. Sensitivity `dCompliance_dDensity` is dimensioned consistently with that compliance response and the dimensionless density.

## Domain roles

`Design` elements receive density updates and require one compliance sensitivity each. `NonDesign` elements remain outside the design vector but may participate in FEM. `PassiveSolid` and `PassiveVoid` are fixed by the host/adapter and must not be included in the SIMP density vector. The host must provide a region record for every element region.

## Versioning

Schema version is carried by every exchange object. Major versions indicate breaking changes; minor versions are additive. A consumer must reject unsupported major versions and may reject unknown minor versions. The current validator accepts schema 1.0 only. The optional `VoidForge::json` target provides a versioned JSON mapping for the four exchange DTOs. It is separate from `VoidForge::data-contract` and introduces no third-party dependency. Other transports can encode the same DTOs without changing their meaning.

## Deliberate exclusions

The contract does not define solver material cards, element formulations beyond topology descriptors, load/boundary-condition syntax, file paths, process handles, proprietary IDs, or the algorithm used to compute stress/fatigue/safety factors. Such values can be added as typed responses/constraints in a later compatible schema revision. Safety factors are not fabricated by SIMP; an evaluator must calculate and return them if requested as a constraint or response.


## Evaluator session lifecycle

`EvaluatorSession` binds one `IFEMEvaluator` to one `problemUid` and `problemRevision`. It validates the problem before calling the adapter's `initialize`, and refuses evaluations before initialization or after the problem revision changes. The session does not own the evaluator or problem. Increment `problemRevision` for any change to mesh, materials, regions, SIMP law or optimization settings.
