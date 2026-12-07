#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <limits>
#include <utility>

namespace simp::data {

// Contract schema version. Major changes are incompatible; minor changes are additive.
struct ContractVersion {
    std::uint16_t major{1};
    std::uint16_t minor{0};
};

using NodeId = std::uint64_t;
using ElementId = std::uint64_t;
using MaterialId = std::uint64_t;
using RegionId = std::uint64_t;
using ConstraintId = std::uint64_t;
using LoadCaseId = std::uint64_t;
using Revision = std::uint64_t;

struct Vec3 { double x{0.0}, y{0.0}, z{0.0}; };

enum class ElementTopology : std::uint8_t {
    Unknown = 0, Tri3, Tri6, Quad4, Quad8, Tet4, Tet10,
    Hex8, Hex20, Wedge6, Wedge15, Pyramid5, Beam2, Beam3, Shell3, Shell4
};
enum class ElementRole : std::uint8_t { Design = 0, NonDesign, PassiveSolid, PassiveVoid };
enum class CoordinateSystem : std::uint8_t { GlobalCartesian = 0 };
enum class ResponseKind : std::uint8_t { Compliance = 0, Volume, Mass, Displacement, Stress, Frequency, BucklingFactor, Custom };
enum class OptimizationStatus : std::uint8_t { NotStarted = 0, Running, Converged, MaxIterations, Failed, Cancelled };

struct Node { NodeId id{0}; Vec3 position{}; };
struct Element {
    ElementId id{0};
    ElementTopology topology{ElementTopology::Unknown};
    std::vector<NodeId> connectivity; // references Node::id, never an array offset
    double physicalVolume{0.0};       // in the model's declared unit system
    RegionId regionId{0};
    MaterialId materialId{0};
    ElementRole role{ElementRole::Design};
};
struct MeshData {
    std::string meshUid;              // identity of this mesh; remeshing creates a new identity unless an explicit mapping is supplied
    Revision revision{0};
    CoordinateSystem coordinates{CoordinateSystem::GlobalCartesian};
    std::string lengthUnit{"m"};
    std::string volumeUnit{"m^3"};
    std::vector<Node> nodes;
    std::vector<Element> elements;
};
struct MaterialData {
    MaterialId id{0};
    std::string name;
    double youngModulus{0.0};
    double poissonRatio{0.0};
    double density{0.0};
};
struct RegionData { RegionId id{0}; std::string name; ElementRole role{ElementRole::Design}; };
struct DesignDomainData {
    std::vector<RegionData> regions;
    double targetVolumeFraction{0.5};
};
struct SIMPLaw {
    double penalization{3.0};
    double minimumStiffnessRatio{1.0e-9};
};
struct OptimizationSettings {
    std::uint64_t maximumIterations{200};
    double densityMinimum{0.001};
    double densityMaximum{1.0};
    double moveLimit{0.2};
    double convergenceTolerance{1.0e-3};
    double filterRadius{0.0};
    // When enabled, FEM receives spatially filtered physical densities.
    // filterRadius is shared with the sensitivity filter for backward compatibility.
    bool densityFilterEnabled{false};
    // Existing sensitivity filtering remains enabled by default when radius > 0.
    bool sensitivityFilterEnabled{true};
};
struct OptimizationProblem {
    ContractVersion contractVersion{};
    std::string problemUid;
    Revision problemRevision{0};
    MeshData mesh;
    std::vector<MaterialData> materials;
    DesignDomainData designDomain;
    SIMPLaw materialLaw;
    OptimizationSettings settings;
};

// Sent by SIMP to an external evaluator. The evaluator may be in-process or file-based.
struct EvaluationRequest {
    ContractVersion contractVersion{};
    std::string problemUid;
    Revision problemRevision{0};
    Revision designRevision{0};
    std::uint64_t iteration{0};
    std::vector<std::pair<ElementId, double>> elementDensities;
};
struct ResponseValue { ResponseKind kind{ResponseKind::Compliance}; std::string name; double value{0.0}; std::string unit; };
struct ElementSensitivity { ElementId elementId{0}; double dCompliance_dDensity{0.0}; };
struct ConstraintValue { ConstraintId id{0}; std::string name; double value{0.0}; double limit{0.0}; bool lowerBound{false}; };
// Returned by the FEM evaluator. Sensitivities are keyed by persistent ElementId.
struct FEMEvaluation {
    ContractVersion contractVersion{};
    std::string problemUid;
    Revision problemRevision{0};
    Revision evaluatedDesignRevision{0};
    std::uint64_t iteration{0};
    bool successful{false};
    std::string diagnostic;
    std::vector<ResponseValue> responses;
    std::vector<ElementSensitivity> sensitivities;
    std::vector<ConstraintValue> constraints;
};
struct DensityValue { ElementId elementId{0}; double density{1.0}; };
struct OptimizationResult {
    ContractVersion contractVersion{};
    std::string problemUid;
    Revision problemRevision{0};
    Revision designRevision{0};
    std::uint64_t iterations{0};
    OptimizationStatus status{OptimizationStatus::NotStarted};
    double achievedVolumeFraction{0.0};
    std::vector<DensityValue> densities;
    std::vector<ResponseValue> finalResponses;
    std::vector<ConstraintValue> finalConstraints;
    std::string diagnostic;
};

} // namespace simp::data
