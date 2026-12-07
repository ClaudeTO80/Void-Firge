#pragma once
#include "simp/data/validation.hpp"
#include <string>
#include <utility>

namespace simp::data {

// Adapter boundary. Implementations may call an in-process FEM library, launch an
// external solver, or exchange files with a remote service. They must not mutate
// the OptimizationProblem or reinterpret ElementId as an array index.
class IFEMEvaluator {
public:
    virtual ~IFEMEvaluator() = default;

    // Called once when an optimization session is attached to an evaluator.
    // The evaluator should retain only the data it needs and must not take
    // ownership of the problem.
    virtual ValidationReport initialize(const OptimizationProblem& problem) = 0;

    // Evaluate exactly the design revision described by request.
    // A successful result must echo problemUid, problemRevision,
    // evaluatedDesignRevision and iteration unchanged.
    virtual FEMEvaluation evaluate(const EvaluationRequest& request) = 0;

    // Optional cooperative cancellation. Default implementation is a no-op.
    virtual void requestCancel() noexcept {}
};

struct EvaluationExchange {
    bool successful{false};
    FEMEvaluation evaluation{};
    ValidationReport validation{};
};

// Performs the protocol checks on both sides of the adapter boundary.
// This helper deliberately does not implement an optimizer: OC/MMA/etc. remain
// separate and consume only validated FEMEvaluation objects.
EvaluationExchange evaluateChecked(IFEMEvaluator& evaluator,
                                   const EvaluationRequest& request,
                                   const OptimizationProblem& problem);

// Owns the lifecycle of one problem/evaluator pairing. It does not own either
// object: both must outlive the session. A session must be initialized before
// evaluation and is invalidated when a different problem revision is supplied.
class EvaluatorSession {
public:
    explicit EvaluatorSession(IFEMEvaluator& evaluator) noexcept : evaluator_(&evaluator) {}

    ValidationReport initialize(const OptimizationProblem& problem);
    EvaluationExchange evaluate(const EvaluationRequest& request,
                                const OptimizationProblem& problem);
    void requestCancel() noexcept { if (evaluator_) evaluator_->requestCancel(); }
    void reset() noexcept;
    bool initialized() const noexcept { return initialized_; }

private:
    IFEMEvaluator* evaluator_{nullptr};
    std::string problemUid_;
    Revision problemRevision_{0};
    bool initialized_{false};
};

} // namespace simp::data
