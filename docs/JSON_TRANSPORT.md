# Void Forge JSON transport schema v1

The JSON codec is an optional CMake target (`VoidForge::json`). It is separate from the core data-contract target and has no third-party dependencies.

Each document is a JSON object with the following envelope:

```json
{
  "schema": "voidforge-json",
  "schemaVersion": 1,
  "payloadType": "EvaluationRequest",
  "payload": {}
}
```

Supported payload types are `OptimizationProblem`, `EvaluationRequest`, `FEMEvaluation` and `OptimizationResult`. The payload field names correspond to the public C++ data contract. Enums are encoded as their declared integral values. Element density pairs are encoded as two-item arrays `[elementId, density]`.

The codec rejects unknown schema identifiers/versions, mismatched payload types, malformed documents, duplicate object keys, invalid UTF-8 escape sequences and non-finite numeric values. 64-bit IDs and revisions are encoded as integer JSON tokens, not floating-point values.

Decoding checks representation and field types. It does not replace semantic validation: call the relevant `simp::data::validate(...)` overload after decoding. Applications exchanging files should write to a temporary file and atomically rename it after a complete successful write; file lifecycle and solver process orchestration remain adapter responsibilities.
