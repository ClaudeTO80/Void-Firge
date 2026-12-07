#pragma once

#include <voidforge/data/contract.hpp>
#include <string>
#include <utility>

namespace voidforge::json {

template<class T>
struct DecodeResult {
    bool successful{false};
    T value{};
    std::string error;
    explicit operator bool() const noexcept { return successful; }
};

// The JSON envelope contains schema name/version, payload type and payload.
// Unknown major schema versions and mismatched payload types are rejected.
std::string encode(const data::OptimizationProblem& value);
std::string encode(const data::EvaluationRequest& value);
std::string encode(const data::FEMEvaluation& value);
std::string encode(const data::OptimizationResult& value);

DecodeResult<data::OptimizationProblem> decodeOptimizationProblem(const std::string& json);
DecodeResult<data::EvaluationRequest> decodeEvaluationRequest(const std::string& json);
DecodeResult<data::FEMEvaluation> decodeFEMEvaluation(const std::string& json);
DecodeResult<data::OptimizationResult> decodeOptimizationResult(const std::string& json);

} // namespace voidforge::json
