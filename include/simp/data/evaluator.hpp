/// @file evaluator.hpp
/// @brief Adapter boundary between the optimizer and an external FEM evaluator.

#pragma once
#include "simp/data/validation.hpp"
#include "voidforge/export.hpp"
#include <string>
#include <utility>

namespace simp::data {

/// @brief Interface implemented by each solver or CAE adapter.
///
/// Implementations may call an in-process FEM library, launch an external solver,
/// or exchange files with a remote service. They must not modify the
/// OptimizationProblem and must not interpret ElementId as an array index.
class IFEMEvaluator {
public:
    virtual ~IFEMEvaluator() = default;

    /// @brief Called once when an optimization session is attached to this evaluator.
    /// The evaluator keeps only the data it needs and does not take ownership of @p problem.
    /// @param problem The validated problem.
    /// @return The evaluator's validation report.
    virtual ValidationReport initialize(const OptimizationProblem& problem) = 0;

    /// @brief Evaluates exactly the design revision described by @p request.
    /// A successful result must echo problemUid, problemRevision, evaluatedDesignRevision
    /// and iteration unchanged.
    /// @param request The request to evaluate.
    /// @return The FEM evaluation.
    virtual FEMEvaluation evaluate(const EvaluationRequest& request) = 0;

    /// @brief Cooperative cancellation. The default implementation does nothing.
    virtual void requestCancel() noexcept {}
};

/// @brief Outcome of a checked evaluation.
struct EvaluationExchange {
    bool successful{false};          ///< True when the request and the evaluation both passed validation.
    FEMEvaluation evaluation{};      ///< The evaluation returned by the evaluator.
    ValidationReport validation{};   ///< Findings from request and evaluation validation.
};

/// @brief Validates the request, evaluates it and validates the response.
///
/// Does not run an optimizer: OC, MMA and similar methods consume only the
/// validated FEMEvaluation.
/// @param evaluator The evaluator to call.
/// @param request The request to send.
/// @param problem The problem the request belongs to.
/// @return The exchange outcome.
VOIDFORGE_DATA_API EvaluationExchange evaluateChecked(IFEMEvaluator& evaluator,
                                   const EvaluationRequest& request,
                                   const OptimizationProblem& problem);

/// @brief Lifecycle of one problem/evaluator pairing.
///
/// Does not own either object: both must outlive the session. The session must be
/// initialized before evaluation, and it is invalidated when a different problem
/// identity or revision is supplied.
class VOIDFORGE_DATA_API EvaluatorSession {
public:
    /// @param evaluator The evaluator to drive. Must outlive the session.
    explicit EvaluatorSession(IFEMEvaluator& evaluator) noexcept : evaluator_(&evaluator) {}

    /// @brief Validates the problem and initializes the evaluator once.
    /// @param problem The problem. Must outlive each evaluate() call.
    /// @return The validation report.
    ValidationReport initialize(const OptimizationProblem& problem);

    /// @brief Evaluates a request for the initialized problem.
    /// @param request The request.
    /// @param problem The problem; must match the initialized identity and revision.
    /// @return The exchange outcome.
    EvaluationExchange evaluate(const EvaluationRequest& request,
                                const OptimizationProblem& problem);

    /// @brief Forwards a cancellation request to the evaluator.
    void requestCancel() noexcept { if (evaluator_) evaluator_->requestCancel(); }

    /// @brief Forgets the initialized problem. A later evaluate() is refused until initialize() succeeds again.
    void reset() noexcept;

    /// @return True when initialize() has succeeded and no reset has happened since.
    bool initialized() const noexcept { return initialized_; }

private:
    IFEMEvaluator* evaluator_{nullptr}; ///< Non-owning pointer to the evaluator.
    std::string problemUid_;            ///< Identity of the initialized problem.
    Revision problemRevision_{0};       ///< Revision of the initialized problem.
    bool initialized_{false};           ///< True between a successful initialize() and reset().
};

} // namespace simp::data
