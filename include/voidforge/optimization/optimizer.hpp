#pragma once
/// @file optimizer.hpp
/// @brief Density-based SIMP optimizer driven by Optimality Criteria (OC).

#include "simp/data/evaluator.hpp"
#include "voidforge/export.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace voidforge::optimization {

/// @brief Self-contained snapshot of an optimizer state.
///
/// Produced by SimpOptimizer::checkpoint() and consumed by SimpOptimizer::restore().
/// Holds one density per mesh element, in mesh order.
struct OptimizerCheckpoint {
    std::uint16_t formatMajor{1};                          ///< Checkpoint format major version.
    std::uint16_t formatMinor{0};                          ///< Checkpoint format minor version.
    std::string problemUid;                                ///< Problem identity the state belongs to.
    simp::data::Revision problemRevision{0};               ///< Problem revision the state belongs to.
    std::string meshUid;                                   ///< Mesh identity the state belongs to.
    simp::data::Revision meshRevision{0};                  ///< Mesh revision the state belongs to.
    simp::data::Revision designRevision{0};                ///< Design revision of the state.
    simp::data::OptimizationResult result;                 ///< Public result matching the state.
    std::vector<std::pair<simp::data::ElementId, double>> densities; ///< One density per mesh element.
};

/// @brief Outcome of one SimpOptimizer::update() call.
struct StepReport {
    bool successful{false};                    ///< True when the design was advanced.
    bool converged{false};                     ///< True when the largest density change is within tolerance.
    double maximumDensityChange{0.0};          ///< Largest absolute design-density change of this step.
    double achievedVolumeFraction{0.0};        ///< Physical volume fraction after this step.
    std::string diagnostic;                    ///< Human-readable reason when successful is false.
    simp::data::OptimizationResult result;     ///< Public result after this step.
};

/// @brief Builds a checkpoint from a persisted result, for example one read with
/// voidforge::json::readCheckpoint().
///
/// Design densities are taken from @p result. Passive-solid elements receive the
/// maximum density and passive-void elements the minimum, as initialize() does.
/// The returned checkpoint is not validated; pass it to SimpOptimizer::restore().
/// @param problem The problem the result belongs to.
/// @param result The persisted optimization result.
/// @return A checkpoint with one density per mesh element.
VOIDFORGE_OPTIMIZATION_API OptimizerCheckpoint checkpointFromResult(const simp::data::OptimizationProblem& problem,
                                         const simp::data::OptimizationResult& result);

/// @brief Density-based SIMP optimizer using compliance sensitivities and Optimality Criteria.
///
/// The FEM solver stays outside the optimizer. The caller alternates between
/// request(), an external evaluation, and update(). Every element is addressed by
/// its persistent ElementId; mesh positions are used internally but never exposed.
///
/// @code
/// SimpOptimizer optimizer;
/// if (!optimizer.initialize(problem)) { /* inspect issues */ }
/// while (optimizer.result().status == OptimizationStatus::Running) {
///     auto request = optimizer.request();
///     auto evaluation = myFem(request);        // external adapter
///     auto step = optimizer.update(evaluation);
///     if (!step.successful || step.converged) break;
/// }
/// @endcode
class VOIDFORGE_OPTIMIZATION_API SimpOptimizer {
public:
    /// @brief Validates the problem and prepares the optimizer state.
    ///
    /// Also precomputes the filter neighbourhood when filterRadius is positive.
    /// On failure the optimizer is left uninitialized.
    /// @param problem The optimization problem. It is copied.
    /// @return The validation report; converts to true when the problem is accepted.
    simp::data::ValidationReport initialize(const simp::data::OptimizationProblem& problem);

    /// @brief Builds the evaluation request for the current design.
    ///
    /// Densities are physical densities: the density filter is applied when enabled.
    /// Returns an empty request when the optimizer is not initialized.
    /// @return Request for the current design revision and iteration.
    simp::data::EvaluationRequest request() const;

    /// @brief Advances the design using an external FEM evaluation.
    ///
    /// The evaluation must echo the revisions and iteration of the last request().
    /// Calls are refused once the status is Converged, MaxIterations, Failed or
    /// Cancelled. A refused or failed call leaves the optimizer state unchanged.
    /// @param evaluation The validated FEM response for the current request.
    /// @return The step report; successful is false when the step was not applied.
    StepReport update(const simp::data::FEMEvaluation& evaluation);

    /// @brief Public result of the current state.
    /// @return A copy of the optimization result. Densities are design variables, not filtered values.
    simp::data::OptimizationResult result() const;

    /// @brief Captures the complete optimizer state.
    /// @return A checkpoint, or an empty one when the optimizer is not initialized.
    OptimizerCheckpoint checkpoint() const;

    /// @brief Replaces the state with a checkpoint, after validating it against @p problem.
    ///
    /// On failure the optimizer state is unchanged.
    /// @param problem The problem the checkpoint must belong to.
    /// @param checkpoint The state to restore.
    /// @return The validation report; converts to true when the state was restored.
    simp::data::ValidationReport restore(const simp::data::OptimizationProblem& problem,
                                         const OptimizerCheckpoint& checkpoint);

    /// @brief Effective Young's modulus of an element, using its physical density.
    /// @param elementId Persistent element identifier.
    /// @return The modulus, or quiet NaN when the element or its material is unknown.
    double effectiveYoungModulus(simp::data::ElementId elementId) const;

    /// @brief Design density of an element (unfiltered design variable).
    /// @param elementId Persistent element identifier.
    /// @return The density, or quiet NaN when the element is unknown.
    double density(simp::data::ElementId elementId) const;

    /// @brief Whether initialize() has succeeded.
    /// @return True when the optimizer holds a valid problem.
    bool initialized() const noexcept { return initialized_; }

private:
    /// Weighted link between two design elements. Indices refer to the design-element list.
    struct Neighbour {
        std::size_t index{0};   ///< Index into the design-element list.
        double weight{0.0};     ///< max(0, filterRadius - centroid distance); always positive.
    };

    bool densityFilterActive() const noexcept;
    void buildNeighbours(const std::vector<simp::data::Vec3>& centroids);
    std::vector<double> physicalDensities(const std::vector<double>& meshDensities) const;
    double physicalDensityOfDesign(std::size_t designIndex) const;
    double volumeFraction(const std::vector<double>& meshDensities) const;
    std::vector<simp::data::DensityValue> designDensityList() const;

    simp::data::OptimizationProblem problem_;              ///< Copy of the accepted problem.
    std::unordered_map<simp::data::ElementId, std::size_t> elementIndex_; ///< ElementId to mesh index.
    std::vector<std::size_t> designIndices_;               ///< Mesh index of each design element, in mesh order.
    std::vector<double> designVolumes_;                    ///< Physical volume of each design element.
    std::vector<std::vector<Neighbour>> neighbours_;       ///< Filter neighbourhood per design element, self included.
    std::vector<double> rowSums_;                          ///< Sum of neighbour weights per design element.
    std::vector<double> densities_;                        ///< Design variable per mesh element, in mesh order.
    simp::data::OptimizationResult result_;                ///< Current public result.
    simp::data::Revision designRevision_{0};               ///< Incremented by each accepted update.
    bool initialized_{false};                              ///< True after a successful initialize().
};

} // namespace voidforge::optimization
