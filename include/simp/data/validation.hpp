/// @file validation.hpp
/// @brief Validation of problems, requests, evaluations and results.

#pragma once
#include "simp/data/types.hpp"
#include "voidforge/export.hpp"
#include <string>
#include <vector>

namespace simp::data {

/// @brief One validation finding.
struct ValidationIssue {
    std::string code;     ///< Stable machine-readable code, for example "mesh.element.volume".
    std::string message;  ///< Human-readable description.
};

/// @brief Collection of validation findings. Converts to true when empty.
struct ValidationReport {
    std::vector<ValidationIssue> issues; ///< All findings, in discovery order.
    /// @return True when there are no issues.
    bool ok() const noexcept { return issues.empty(); }
    /// @return True when there are no issues.
    explicit operator bool() const noexcept { return ok(); }
};

/// @brief Validates an optimization problem: identities, mesh references, bounds and SIMP law.
/// @param problem The problem to check.
/// @return The report; empty issues mean the problem is valid.
VOIDFORGE_DATA_API ValidationReport validate(const OptimizationProblem& problem);

/// @brief Validates a request against a problem: identity, bounds and exact design coverage.
/// @param request The request to check.
/// @param problem The problem the request must belong to.
/// @return The report.
VOIDFORGE_DATA_API ValidationReport validate(const EvaluationRequest& request, const OptimizationProblem& problem);

/// @brief Validates an evaluation against the request it answers and the problem.
/// @param evaluation The FEM evaluation to check.
/// @param request The request that produced it. Revisions and iteration must match.
/// @param problem The problem.
/// @return The report.
VOIDFORGE_DATA_API ValidationReport validate(const FEMEvaluation& evaluation, const EvaluationRequest& request,
                                              const OptimizationProblem& problem);

/// @brief Validates a result against its problem.
/// @param result The result to check. Densities must cover the design elements exactly.
/// @param problem The problem.
/// @return The report.
VOIDFORGE_DATA_API ValidationReport validate(const OptimizationResult& result, const OptimizationProblem& problem);

} // namespace simp::data
