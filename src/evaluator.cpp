#include "simp/data/evaluator.hpp"
#include <utility>

namespace simp::data {
EvaluationExchange evaluateChecked(IFEMEvaluator& evaluator,
                                   const EvaluationRequest& request,
                                   const OptimizationProblem& problem) {
    EvaluationExchange exchange;
    exchange.validation = validate(request, problem);
    if (!exchange.validation) return exchange;

    exchange.evaluation = evaluator.evaluate(request);
    exchange.validation = validate(exchange.evaluation, request, problem);
    exchange.successful = exchange.validation.ok() && exchange.evaluation.successful;
    return exchange;
}
ValidationReport EvaluatorSession::initialize(const OptimizationProblem& problem) {
    reset();
    auto report = validate(problem);
    if (!report) return report;

    report = evaluator_->initialize(problem);
    if (report) {
        problemUid_ = problem.problemUid;
        problemRevision_ = problem.problemRevision;
        initialized_ = true;
    }
    return report;
}

EvaluationExchange EvaluatorSession::evaluate(const EvaluationRequest& request,
                                               const OptimizationProblem& problem) {
    EvaluationExchange exchange;
    if (!initialized_) {
        exchange.validation.issues.push_back({"evaluator.session.not_initialized",
                                               "EvaluatorSession must be initialized before evaluation."});
        return exchange;
    }
    if (problem.problemUid != problemUid_ || problem.problemRevision != problemRevision_) {
        reset();
        exchange.validation.issues.push_back({"evaluator.session.problem_changed",
                                               "Problem identity or revision changed; initialize the evaluator session again."});
        return exchange;
    }
    return evaluateChecked(*evaluator_, request, problem);
}

void EvaluatorSession::reset() noexcept {
    initialized_ = false;
    problemUid_.clear();
    problemRevision_ = 0;
}

} // namespace simp::data
