/// @file codec.hpp
/// @brief JSON encoding and decoding of the data contract. No third-party dependency.

#pragma once

#include <voidforge/data/contract.hpp>
#include "voidforge/export.hpp"
#include <string>
#include <utility>

namespace voidforge::json {

/// @brief Outcome of a decode: either a value or an error message.
/// @tparam T Decoded type.
template<class T>
struct DecodeResult {
    bool successful{false};  ///< True when decoding and schema checks succeeded.
    T value{};               ///< Decoded value; meaningful only when successful is true.
    std::string error;       ///< Parse or schema error; empty on success.
    /// @return True when decoding succeeded.
    explicit operator bool() const noexcept { return successful; }
};

/// @name Encoding
/// Every document is an envelope with schema, schemaVersion, payloadType and payload.
/// 64-bit identifiers are written as integer tokens.
/// @{

/// @brief Encodes an optimization problem.
/// @throws std::runtime_error if a number is not finite.
VOIDFORGE_JSON_API std::string encode(const data::OptimizationProblem& value);
/// @brief Encodes an evaluation request.
/// @throws std::runtime_error if a number is not finite.
VOIDFORGE_JSON_API std::string encode(const data::EvaluationRequest& value);
/// @brief Encodes a FEM evaluation.
/// @throws std::runtime_error if a number is not finite.
VOIDFORGE_JSON_API std::string encode(const data::FEMEvaluation& value);
/// @brief Encodes an optimization result.
/// @throws std::runtime_error if a number is not finite.
VOIDFORGE_JSON_API std::string encode(const data::OptimizationResult& value);
/// @}

/// @name Decoding
/// Rejects malformed JSON, duplicate keys, nesting deeper than 128 levels,
/// unknown schema versions, payload-type mismatches and non-finite numbers.
/// Errors are reported in DecodeResult::error; these functions do not throw.
/// Decoding does not run semantic validation: call data::validate() afterwards.
/// @{
/// @brief Decodes an optimization problem document.
VOIDFORGE_JSON_API DecodeResult<data::OptimizationProblem> decodeOptimizationProblem(const std::string& json);
/// @brief Decodes an evaluation request document.
VOIDFORGE_JSON_API DecodeResult<data::EvaluationRequest> decodeEvaluationRequest(const std::string& json);
/// @brief Decodes a FEM evaluation document.
VOIDFORGE_JSON_API DecodeResult<data::FEMEvaluation> decodeFEMEvaluation(const std::string& json);
/// @brief Decodes an optimization result document.
VOIDFORGE_JSON_API DecodeResult<data::OptimizationResult> decodeOptimizationResult(const std::string& json);
/// @}

} // namespace voidforge::json
