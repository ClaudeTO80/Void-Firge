#pragma once
#include "simp/data/types.hpp"
#include <string>
#include <vector>

namespace simp::data {
struct ValidationIssue { std::string code; std::string message; };
struct ValidationReport {
    std::vector<ValidationIssue> issues;
    bool ok() const noexcept { return issues.empty(); }
    explicit operator bool() const noexcept { return ok(); }
};
ValidationReport validate(const OptimizationProblem& problem);
ValidationReport validate(const EvaluationRequest& request, const OptimizationProblem& problem);
ValidationReport validate(const FEMEvaluation& evaluation, const EvaluationRequest& request,
                          const OptimizationProblem& problem);
ValidationReport validate(const OptimizationResult& result, const OptimizationProblem& problem);
} // namespace simp::data
