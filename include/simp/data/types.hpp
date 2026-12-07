/// @file types.hpp
/// @brief Public data model of the topology-optimization contract.

#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <limits>
#include <utility>

namespace simp::data {

/// @brief Version of the contract schema. Major changes are incompatible; minor changes are additive.
struct ContractVersion {
    std::uint16_t major{1}; ///< Incompatible schema generation.
    std::uint16_t minor{0}; ///< Additive revision within a major generation.
};

using NodeId = std::uint64_t;      ///< Persistent node identifier within a mesh revision. Never zero.
using ElementId = std::uint64_t;   ///< Persistent element identifier within a mesh revision. Never zero.
using MaterialId = std::uint64_t;  ///< Material identifier. Never zero.
using RegionId = std::uint64_t;    ///< Region identifier. Never zero.
using ConstraintId = std::uint64_t;///< Constraint identifier.
using LoadCaseId = std::uint64_t;  ///< Load-case identifier.
using Revision = std::uint64_t;    ///< Monotonic revision counter.

/// @brief Cartesian point or vector.
struct Vec3 {
    double x{0.0}; ///< X component.
    double y{0.0}; ///< Y component.
    double z{0.0}; ///< Z component.
};

/// @brief Element shape. Values are part of the wire format; do not renumber.
enum class ElementTopology : std::uint8_t {
    Unknown = 0, Tri3, Tri6, Quad4, Quad8, Tet4, Tet10,
    Hex8, Hex20, Wedge6, Wedge15, Pyramid5, Beam2, Beam3, Shell3, Shell4
};

/// @brief Role of an element in the optimization.
enum class ElementRole : std::uint8_t {
    Design = 0,   ///< Density is a design variable.
    NonDesign,    ///< Kept at the maximum density and excluded from the volume constraint.
    PassiveSolid, ///< Fixed at the maximum density.
    PassiveVoid   ///< Fixed at the minimum density.
};

/// @brief Coordinate system of the mesh.
enum class CoordinateSystem : std::uint8_t {
    GlobalCartesian = 0 ///< Global Cartesian coordinates.
};

/// @brief Kind of response reported by the FEM evaluator.
enum class ResponseKind : std::uint8_t {
    Compliance = 0, Volume, Mass, Displacement, Stress, Frequency, BucklingFactor, Custom
};

/// @brief Lifecycle status of an optimization run.
enum class OptimizationStatus : std::uint8_t {
    NotStarted = 0, ///< Not initialized.
    Running,        ///< Accepting updates.
    Converged,      ///< Largest density change is within tolerance. Terminal.
    MaxIterations,  ///< Iteration limit reached. Terminal.
    Failed,         ///< Run aborted after an error. Terminal.
    Cancelled       ///< Run cancelled by the caller. Terminal.
};

/// @brief Node of the finite-element mesh.
struct Node {
    NodeId id{0};     ///< Persistent identifier, nonzero and unique.
    Vec3 position{};  ///< Coordinates in the mesh's length unit.
};

/// @brief Element of the finite-element mesh.
struct Element {
    ElementId id{0};                       ///< Persistent identifier, nonzero and unique.
    ElementTopology topology{ElementTopology::Unknown}; ///< Shape of the element.
    std::vector<NodeId> connectivity;      ///< References to Node::id. Never array offsets.
    double physicalVolume{0.0};            ///< Volume in the model's declared volume unit. Must be positive.
    RegionId regionId{0};                  ///< Region this element belongs to.
    MaterialId materialId{0};              ///< Material assigned to this element.
    ElementRole role{ElementRole::Design}; ///< Must match the role of its region.
};

/// @brief Mesh of the design domain, identified by meshUid and revision.
struct MeshData {
    std::string meshUid;      ///< Mesh identity. Remeshing creates a new identity unless a validated mapping is supplied.
    Revision revision{0};     ///< Mesh revision.
    CoordinateSystem coordinates{CoordinateSystem::GlobalCartesian}; ///< Coordinate system of the nodes.
    std::string lengthUnit{"m"};    ///< Unit of node coordinates.
    std::string volumeUnit{"m^3"};  ///< Unit of element volumes.
    std::vector<Node> nodes;        ///< Mesh nodes.
    std::vector<Element> elements;  ///< Mesh elements.
};

/// @brief Isotropic linear-elastic material.
struct MaterialData {
    MaterialId id{0};       ///< Persistent identifier, nonzero and unique.
    std::string name;       ///< Human-readable name.
    double youngModulus{0.0}; ///< Young's modulus. Must be finite and positive.
    double poissonRatio{0.0}; ///< Poisson's ratio, in (-1, 0.5).
    double density{0.0};      ///< Mass density. Must be finite and nonnegative.
};

/// @brief Named region of the design domain.
struct RegionData {
    RegionId id{0};                         ///< Persistent identifier, nonzero and unique.
    std::string name;                       ///< Human-readable name.
    ElementRole role{ElementRole::Design};  ///< Role applied to every element of the region.
};

/// @brief Design domain: regions and the global volume target.
struct DesignDomainData {
    std::vector<RegionData> regions;     ///< Regions referenced by the elements.
    double targetVolumeFraction{0.5};    ///< Target fraction of design volume, in (0, 1].
};

/// @brief SIMP interpolation law: E(rho) = Emin + rho^p (E0 - Emin).
struct SIMPLaw {
    double penalization{3.0};              ///< Exponent p, at least 1.
    double minimumStiffnessRatio{1.0e-9}; ///< Emin / E0, in (0, 1).
};

/// @brief Numerical settings of the optimizer.
struct OptimizationSettings {
    std::uint64_t maximumIterations{200};   ///< Iteration limit. Must be positive.
    double densityMinimum{0.001};           ///< Lower density bound.
    double densityMaximum{1.0};             ///< Upper density bound.
    double moveLimit{0.2};                  ///< Maximum density change per iteration, in (0, 1].
    double convergenceTolerance{1.0e-3};    ///< Largest density change accepted as converged.
    double filterRadius{0.0};               ///< Filter radius in mesh length units. Zero disables filtering.
    /// @brief Apply the density filter: FEM receives filtered physical densities.
    /// Requires filterRadius greater than zero.
    bool densityFilterEnabled{false};
    /// @brief Apply the sensitivity filter. Enabled by default for backward compatibility
    /// whenever filterRadius is positive.
    bool sensitivityFilterEnabled{true};
};

/// @brief A complete optimization problem: mesh, materials, domain and settings.
struct OptimizationProblem {
    ContractVersion contractVersion{};         ///< Schema version of this problem.
    std::string problemUid;                    ///< Problem identity. Must not be empty.
    Revision problemRevision{0};               ///< Incremented whenever any input changes.
    MeshData mesh;                             ///< Finite-element mesh.
    std::vector<MaterialData> materials;       ///< Materials referenced by the elements.
    DesignDomainData designDomain;             ///< Regions and volume target.
    SIMPLaw materialLaw;                       ///< Interpolation law.
    OptimizationSettings settings;             ///< Optimizer settings.
};

/// @brief Request sent to the FEM evaluator for one design revision and iteration.
struct EvaluationRequest {
    ContractVersion contractVersion{};         ///< Schema version.
    std::string problemUid;                    ///< Must match the problem.
    Revision problemRevision{0};               ///< Must match the problem.
    Revision designRevision{0};                ///< Design revision the densities belong to.
    std::uint64_t iteration{0};                ///< Iteration index; echoed back by the evaluation.
    /// Physical densities of every design element, keyed by ElementId.
    std::vector<std::pair<ElementId, double>> elementDensities;
};

/// @brief One response value reported by the FEM evaluator.
struct ResponseValue {
    ResponseKind kind{ResponseKind::Compliance}; ///< Kind of response.
    std::string name;                            ///< Human-readable name.
    double value{0.0};                           ///< Value. Must be finite.
    std::string unit;                            ///< Unit of the value.
};

/// @brief Derivative of compliance with respect to the physical density of one element.
struct ElementSensitivity {
    ElementId elementId{0};          ///< Element the derivative refers to.
    double dCompliance_dDensity{0.0};///< Derivative with respect to the physical density. Must be finite.
};

/// @brief One constraint value reported by the FEM evaluator.
struct ConstraintValue {
    ConstraintId id{0};        ///< Constraint identifier.
    std::string name;          ///< Human-readable name.
    double value{0.0};         ///< Evaluated value. Must be finite.
    double limit{0.0};         ///< Limit. Must be finite.
    bool lowerBound{false};    ///< True when the limit is a lower bound.
};

/// @brief Result returned by the FEM evaluator for one request.
struct FEMEvaluation {
    ContractVersion contractVersion{};           ///< Schema version.
    std::string problemUid;                      ///< Must echo the request.
    Revision problemRevision{0};                 ///< Must echo the request.
    Revision evaluatedDesignRevision{0};         ///< Must echo the request's designRevision.
    std::uint64_t iteration{0};                  ///< Must echo the request's iteration.
    bool successful{false};                      ///< False reports a failed FEM run.
    std::string diagnostic;                      ///< Failure description when successful is false.
    std::vector<ResponseValue> responses;        ///< Must contain one compliance response.
    /// One sensitivity per design element, keyed by ElementId.
    std::vector<ElementSensitivity> sensitivities;
    std::vector<ConstraintValue> constraints;    ///< Optional constraint values.
};

/// @brief Final density of one design element.
struct DensityValue {
    ElementId elementId{0};   ///< Element identifier.
    double density{1.0};      ///< Design variable, not the filtered physical density.
};

/// @brief Public result of an optimization run.
struct OptimizationResult {
    ContractVersion contractVersion{};           ///< Schema version.
    std::string problemUid;                      ///< Problem identity.
    Revision problemRevision{0};                 ///< Problem revision.
    Revision designRevision{0};                  ///< Design revision of the densities below.
    std::uint64_t iterations{0};                 ///< Completed iterations.
    OptimizationStatus status{OptimizationStatus::NotStarted}; ///< Lifecycle status.
    double achievedVolumeFraction{0.0};          ///< Physical volume fraction actually achieved.
    /// Design densities of the design elements only, in mesh order.
    std::vector<DensityValue> densities;
    std::vector<ResponseValue> finalResponses;   ///< Responses of the last evaluation.
    std::vector<ConstraintValue> finalConstraints; ///< Constraints of the last evaluation.
    std::string diagnostic;                      ///< Free-form diagnostic text.
};

} // namespace simp::data
