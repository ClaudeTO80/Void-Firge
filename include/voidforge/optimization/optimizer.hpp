#pragma once
#include "simp/data/evaluator.hpp"
#include <string>
#include <unordered_map>

namespace voidforge::optimization {

struct OptimizerCheckpoint {
    std::uint16_t formatMajor{1};
    std::uint16_t formatMinor{0};
    std::string problemUid;
    simp::data::Revision problemRevision{0};
    std::string meshUid;
    simp::data::Revision meshRevision{0};
    simp::data::Revision designRevision{0};
    simp::data::OptimizationResult result;
    std::vector<std::pair<simp::data::ElementId, double>> densities;
};

struct StepReport {
    bool successful{false};
    bool converged{false};
    double maximumDensityChange{0.0};
    double achievedVolumeFraction{0.0};
    std::string diagnostic;
    simp::data::OptimizationResult result;
};

// Density-based SIMP optimizer using compliance sensitivities and Optimality Criteria.
// FEM remains external: submit request(), evaluate it, then pass the response to update().
class SimpOptimizer {
public:
    simp::data::ValidationReport initialize(const simp::data::OptimizationProblem& problem);
    simp::data::EvaluationRequest request() const;
    StepReport update(const simp::data::FEMEvaluation& evaluation);
    simp::data::OptimizationResult result() const;
    OptimizerCheckpoint checkpoint() const;
    simp::data::ValidationReport restore(const simp::data::OptimizationProblem& problem,
                                        const OptimizerCheckpoint& checkpoint);

    double effectiveYoungModulus(simp::data::ElementId elementId) const;
    double density(simp::data::ElementId elementId) const;
    bool initialized() const noexcept { return initialized_; }

private:
    const simp::data::Element* findElement(simp::data::ElementId id) const;
    double volumeFraction(const std::unordered_map<simp::data::ElementId, double>& values) const;
    std::unordered_map<simp::data::ElementId, double> physicalDensities() const;
    std::unordered_map<simp::data::ElementId, double> physicalDensities(
        const std::unordered_map<simp::data::ElementId, double>& designDensities) const;
    simp::data::OptimizationProblem problem_;
    std::unordered_map<simp::data::ElementId, double> densities_;
    std::unordered_map<simp::data::ElementId, simp::data::Vec3> centroids_;
    simp::data::OptimizationResult result_;
    simp::data::Revision designRevision_{0};
    bool initialized_{false};
};

} // namespace voidforge::optimization
