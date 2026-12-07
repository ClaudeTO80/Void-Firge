/// @file optimizer.cpp
/// @brief Implementation of the SIMP/OC optimizer.
///
/// Filter neighbourhoods are computed once in initialize() with a uniform
/// spatial hash, so each filter application costs O(n + k) where k is the number
/// of neighbour pairs. Design variables are stored per mesh element in mesh
/// order; the design-element list is an index map into that storage.

#include "voidforge/optimization/optimizer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>

namespace voidforge::optimization {
using namespace simp::data;
namespace {

/// @brief Returns true when @p x is neither NaN nor infinite.
bool finite(double x) { return std::isfinite(x); }

/// @brief Clamps @p x to the closed interval [lo, hi].
double clampValue(double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); }

/// @brief Euclidean distance between two points.
double distance(const Vec3& a, const Vec3& b) {
    const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/// @brief Integer cell index of a uniform spatial hash.
struct CellKey {
    std::int64_t x{}, y{}, z{};
    bool operator==(const CellKey& other) const noexcept {
        return x == other.x && y == other.y && z == other.z;
    }
};

/// @brief Hash for CellKey using a splitmix64-style finaliser per axis.
struct CellHash {
    std::size_t operator()(const CellKey& c) const noexcept {
        const auto mix = [](std::uint64_t x) {
            x ^= x >> 30; x *= UINT64_C(0xbf58476d1ce4e5b9);
            x ^= x >> 27; x *= UINT64_C(0x94d049bb133111eb);
            return x ^ (x >> 31);
        };
        const auto a = mix(static_cast<std::uint64_t>(c.x));
        const auto b = mix(static_cast<std::uint64_t>(c.y));
        const auto d = mix(static_cast<std::uint64_t>(c.z));
        return static_cast<std::size_t>(a ^ (b + UINT64_C(0x9e3779b97f4a7c15) + (a << 6) + (a >> 2)) ^
                                        (d + UINT64_C(0x517cc1b727220a95)));
    }
};

/// @brief Computes floor(value / width) as a 64-bit cell index.
/// @return False when the result is outside the safe integer range.
bool cellCoordinate(double value, double width, std::int64_t& out) {
    const long double q = std::floor(static_cast<long double>(value) / static_cast<long double>(width));
    if (q < static_cast<long double>(std::numeric_limits<std::int64_t>::min() + 1) ||
        q > static_cast<long double>(std::numeric_limits<std::int64_t>::max() - 1)) return false;
    out = static_cast<std::int64_t>(q);
    return true;
}

/// @brief Spatial-hash cell containing @p p. @p valid is false when any axis overflows.
CellKey cellFor(const Vec3& p, double width, bool& valid) {
    CellKey key;
    valid = cellCoordinate(p.x, width, key.x) && cellCoordinate(p.y, width, key.y) &&
            cellCoordinate(p.z, width, key.z);
    return key;
}

} // namespace

bool SimpOptimizer::densityFilterActive() const noexcept {
    return problem_.settings.densityFilterEnabled && problem_.settings.filterRadius > 0.0;
}

ValidationReport SimpOptimizer::initialize(const OptimizationProblem& problem) {
    initialized_ = false;
    auto validation = validate(problem);
    if (!validation) return validation;
    problem_ = problem;
    elementIndex_.clear();
    designIndices_.clear();
    designVolumes_.clear();
    densities_.assign(problem_.mesh.elements.size(), 0.0);

    std::unordered_map<NodeId, Vec3> nodes;
    for (const auto& n : problem_.mesh.nodes) nodes.emplace(n.id, n.position);

    const auto& settings = problem_.settings;
    std::vector<Vec3> centroids;
    for (std::size_t k = 0; k < problem_.mesh.elements.size(); ++k) {
        const auto& e = problem_.mesh.elements[k];
        elementIndex_.emplace(e.id, k);
        double rho = settings.densityMaximum;
        if (e.role == ElementRole::PassiveVoid) rho = settings.densityMinimum;
        else if (e.role == ElementRole::Design) rho = problem_.designDomain.targetVolumeFraction;
        densities_[k] = clampValue(rho, settings.densityMinimum, settings.densityMaximum);
        if (e.role != ElementRole::Design) continue;

        designIndices_.push_back(k);
        designVolumes_.push_back(e.physicalVolume);
        Vec3 c{};
        for (auto id : e.connectivity) {
            const auto& p = nodes.at(id);  // validate() guarantees every node exists.
            c.x += p.x; c.y += p.y; c.z += p.z;
        }
        const double inv = 1.0 / static_cast<double>(e.connectivity.size());
        centroids.push_back({c.x * inv, c.y * inv, c.z * inv});
    }
    buildNeighbours(centroids);

    designRevision_ = 0;
    result_ = {};
    result_.problemUid = problem_.problemUid;
    result_.problemRevision = problem_.problemRevision;
    result_.status = OptimizationStatus::Running;
    result_.densities = designDensityList();
    result_.achievedVolumeFraction = volumeFraction(densities_);
    initialized_ = true;
    return validation;
}

void SimpOptimizer::buildNeighbours(const std::vector<Vec3>& centroids) {
    const std::size_t m = centroids.size();
    neighbours_.assign(m, {});
    rowSums_.assign(m, 0.0);
    const double radius = problem_.settings.filterRadius;
    if (radius <= 0.0) return;

    // Cells of width radius: any centroid within radius lies in one of the 27
    // cells around the centre cell. If any centroid cannot be indexed safely,
    // every element falls back to the all-pairs search.
    std::unordered_map<CellKey, std::vector<std::size_t>, CellHash> cells;
    std::vector<CellKey> keys(m);
    bool indexable = true;
    for (std::size_t i = 0; i < m && indexable; ++i) {
        bool valid = false;
        keys[i] = cellFor(centroids[i], radius, valid);
        if (!valid) indexable = false;
        else cells[keys[i]].push_back(i);
    }

    for (std::size_t i = 0; i < m; ++i) {
        const auto consider = [&](std::size_t j) {
            const double weight = std::max(0.0, radius - distance(centroids[i], centroids[j]));
            if (weight <= 0.0) return;
            neighbours_[i].push_back({j, weight});
            rowSums_[i] += weight;
        };
        if (!indexable) {
            for (std::size_t j = 0; j < m; ++j) consider(j);
            continue;
        }
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dz = -1; dz <= 1; ++dz) {
                    const CellKey key{keys[i].x + dx, keys[i].y + dy, keys[i].z + dz};
                    const auto found = cells.find(key);
                    if (found != cells.end())
                        for (const auto j : found->second) consider(j);
                }
    }
}

std::vector<double> SimpOptimizer::physicalDensities(const std::vector<double>& meshDensities) const {
    std::vector<double> physical = meshDensities;
    if (!densityFilterActive()) return physical;
    // rhoPhysical_i = sum_j(H_ij * rhoDesign_j) / sum_j(H_ij), with H_ij = max(0, r - d_ij).
    for (std::size_t i = 0; i < designIndices_.size(); ++i) {
        double numerator = 0.0;
        for (const auto& nb : neighbours_[i])
            numerator += nb.weight * meshDensities[designIndices_[nb.index]];
        physical[designIndices_[i]] = numerator / rowSums_[i];
    }
    return physical;
}

double SimpOptimizer::physicalDensityOfDesign(std::size_t designIndex) const {
    const std::size_t meshIndex = designIndices_[designIndex];
    if (!densityFilterActive()) return densities_[meshIndex];
    double numerator = 0.0;
    for (const auto& nb : neighbours_[designIndex])
        numerator += nb.weight * densities_[designIndices_[nb.index]];
    return numerator / rowSums_[designIndex];
}

double SimpOptimizer::volumeFraction(const std::vector<double>& meshDensities) const {
    const auto physical = physicalDensities(meshDensities);
    double designVolume = 0.0, used = 0.0;
    for (std::size_t i = 0; i < designIndices_.size(); ++i) {
        designVolume += designVolumes_[i];
        used += designVolumes_[i] * physical[designIndices_[i]];
    }
    return designVolume > 0.0 ? used / designVolume : 0.0;
}

std::vector<DensityValue> SimpOptimizer::designDensityList() const {
    std::vector<DensityValue> list;
    list.reserve(designIndices_.size());
    for (std::size_t i = 0; i < designIndices_.size(); ++i)
        list.push_back({problem_.mesh.elements[designIndices_[i]].id, densities_[designIndices_[i]]});
    return list;
}

EvaluationRequest SimpOptimizer::request() const {
    EvaluationRequest r;
    if (!initialized_) return r;
    r.problemUid = problem_.problemUid;
    r.problemRevision = problem_.problemRevision;
    r.designRevision = designRevision_;
    r.iteration = result_.iterations;
    r.elementDensities.reserve(designIndices_.size());
    for (std::size_t i = 0; i < designIndices_.size(); ++i)
        r.elementDensities.emplace_back(problem_.mesh.elements[designIndices_[i]].id,
                                        physicalDensityOfDesign(i));
    return r;
}

StepReport SimpOptimizer::update(const FEMEvaluation& evaluation) {
    StepReport out;
    if (!initialized_) { out.diagnostic = "Optimizer is not initialized."; return out; }
    if (result_.status != OptimizationStatus::Running && result_.status != OptimizationStatus::NotStarted) {
        out.diagnostic = "Optimization has already finished; no further updates are accepted.";
        return out;
    }
    const auto req = request();
    const auto checked = validate(evaluation, req, problem_);
    if (!checked) {
        out.diagnostic = checked.issues.empty() ? "Invalid FEM evaluation." : checked.issues.front().message;
        return out;
    }
    if (!evaluation.successful) {
        out.diagnostic = evaluation.diagnostic.empty() ? "FEM evaluation failed." : evaluation.diagnostic;
        return out;
    }
    const ResponseValue* compliance = nullptr;
    for (const auto& response : evaluation.responses)
        if (response.kind == ResponseKind::Compliance) { compliance = &response; break; }
    if (!compliance || !finite(compliance->value) || compliance->value < 0.0) {
        out.diagnostic = "A finite, non-negative compliance response is required.";
        return out;
    }

    const std::size_t m = designIndices_.size();
    const double radius = problem_.settings.filterRadius;
    const auto& settings = problem_.settings;

    // Raw sensitivities in design-list order (validate() guarantees one per design element).
    std::unordered_map<ElementId, double> sensitivityById;
    for (const auto& s : evaluation.sensitivities) sensitivityById.emplace(s.elementId, s.dCompliance_dDensity);
    std::vector<double> raw(m);
    for (std::size_t i = 0; i < m; ++i)
        raw[i] = sensitivityById.at(problem_.mesh.elements[designIndices_[i]].id);

    if (densityFilterActive()) {
        // Chain rule through rhoPhysical = H * rhoDesign / rowSum. H is symmetric, so
        // the transpose sum runs over the neighbour list of each element.
        std::vector<double> transformed(m, 0.0);
        for (std::size_t j = 0; j < m; ++j)
            for (const auto& nb : neighbours_[j])
                transformed[j] += nb.weight / rowSums_[nb.index] * raw[nb.index];
        raw.swap(transformed);
    }

    // Sigmund sensitivity filter: dc_i = sum_j(H_ij rho_j dc_j) / (rho_i sum_j H_ij).
    std::vector<double> filtered(m);
    if (radius <= 0.0 || !settings.sensitivityFilterEnabled) {
        filtered = raw;
    } else {
        for (std::size_t i = 0; i < m; ++i) {
            const double rho = densities_[designIndices_[i]];
            double numerator = 0.0;
            for (const auto& nb : neighbours_[i])
                numerator += nb.weight * densities_[designIndices_[nb.index]] * raw[nb.index];
            const double denominator = rowSums_[i];
            filtered[i] = (denominator > 0.0 && rho > 0.0) ? numerator / (rho * denominator) : raw[i];
        }
    }

    // Gradient of the physical volume with respect to each design variable.
    std::vector<double> volumeGradient(m);
    if (densityFilterActive()) {
        for (std::size_t j = 0; j < m; ++j) {
            double gradient = 0.0;
            for (const auto& nb : neighbours_[j])
                gradient += designVolumes_[nb.index] * nb.weight / rowSums_[nb.index];
            volumeGradient[j] = gradient;
        }
    } else {
        volumeGradient = designVolumes_;
    }

    const double target = problem_.designDomain.targetVolumeFraction;
    const double loBound = settings.densityMinimum;
    const double hiBound = settings.densityMaximum;
    const double move = settings.moveLimit;

    const auto trial = [&](double lambda, std::size_t i) {
        const double old = densities_[designIndices_[i]];
        const double derivative = filtered[i];
        const double constraintDerivative = volumeGradient[i];
        if (derivative >= 0.0 || !(constraintDerivative > 0.0)) return clampValue(old - move, loBound, hiBound);
        const double candidate = old * std::sqrt(-derivative / (lambda * constraintDerivative));
        return clampValue(candidate, std::max(loBound, old - move), std::min(hiBound, old + move));
    };
    const auto candidateFor = [&](double lambda) {
        std::vector<double> candidate = densities_;
        for (std::size_t i = 0; i < m; ++i) candidate[designIndices_[i]] = trial(lambda, i);
        return candidate;
    };

    // Find a finite upper bracket for the OC multiplier, then bisect it.
    double lambdaLow = 0.0, lambdaHigh = 1.0;
    std::vector<double> next;
    for (int bracket = 0; bracket < 100; ++bracket) {
        next = candidateFor(lambdaHigh);
        if (volumeFraction(next) <= target) break;
        lambdaHigh *= 2.0;
        if (!finite(lambdaHigh)) {
            out.diagnostic = "OC multiplier bracketing overflowed; optimizer state was not modified.";
            return out;
        }
    }
    if (volumeFraction(next) > target + 1.0e-10) {
        out.diagnostic = "OC update could not bracket the target volume fraction; optimizer state was not modified.";
        return out;
    }
    for (int iter = 0; iter < 100; ++iter) {
        const double lambda = 0.5 * (lambdaLow + lambdaHigh);
        next = candidateFor(lambda);
        const double vf = volumeFraction(next);
        if (vf > target) lambdaLow = lambda; else lambdaHigh = lambda;
        if (std::abs(vf - target) < 1.0e-9) break;
    }

    double maxChange = 0.0;
    for (std::size_t i = 0; i < m; ++i)
        maxChange = std::max(maxChange, std::abs(next[designIndices_[i]] - densities_[designIndices_[i]]));
    densities_.swap(next);
    ++designRevision_;
    ++result_.iterations;
    result_.designRevision = designRevision_;
    result_.finalResponses = evaluation.responses;
    result_.finalConstraints = evaluation.constraints;
    result_.achievedVolumeFraction = volumeFraction(densities_);
    result_.densities = designDensityList();
    const bool converged = maxChange <= settings.convergenceTolerance;
    if (converged) result_.status = OptimizationStatus::Converged;
    else if (result_.iterations >= settings.maximumIterations) result_.status = OptimizationStatus::MaxIterations;
    else result_.status = OptimizationStatus::Running;

    out.successful = true;
    out.converged = converged;
    out.maximumDensityChange = maxChange;
    out.achievedVolumeFraction = result_.achievedVolumeFraction;
    out.result = result_;
    return out;
}

OptimizationResult SimpOptimizer::result() const { return result_; }

OptimizerCheckpoint SimpOptimizer::checkpoint() const {
    OptimizerCheckpoint cp;
    if (!initialized_) return cp;
    cp.problemUid = problem_.problemUid;
    cp.problemRevision = problem_.problemRevision;
    cp.meshUid = problem_.mesh.meshUid;
    cp.meshRevision = problem_.mesh.revision;
    cp.designRevision = designRevision_;
    cp.result = result_;
    cp.densities.reserve(problem_.mesh.elements.size());
    for (std::size_t k = 0; k < problem_.mesh.elements.size(); ++k)
        cp.densities.emplace_back(problem_.mesh.elements[k].id, densities_[k]);
    return cp;
}

OptimizerCheckpoint checkpointFromResult(const OptimizationProblem& problem, const OptimizationResult& result) {
    OptimizerCheckpoint cp;
    cp.problemUid = problem.problemUid;
    cp.problemRevision = problem.problemRevision;
    cp.meshUid = problem.mesh.meshUid;
    cp.meshRevision = problem.mesh.revision;
    cp.designRevision = result.designRevision;
    cp.result = result;

    std::unordered_map<ElementId, double> designDensities;
    for (const auto& d : result.densities) designDensities.emplace(d.elementId, d.density);
    cp.densities.reserve(problem.mesh.elements.size());
    for (const auto& e : problem.mesh.elements) {
        double rho = problem.settings.densityMaximum;
        if (e.role == ElementRole::PassiveVoid) {
            rho = problem.settings.densityMinimum;
        } else if (e.role == ElementRole::Design) {
            const auto it = designDensities.find(e.id);
            rho = it == designDensities.end() ? std::numeric_limits<double>::quiet_NaN() : it->second;
        }
        cp.densities.emplace_back(e.id, rho);
    }
    return cp;
}

ValidationReport SimpOptimizer::restore(const OptimizationProblem& problem, const OptimizerCheckpoint& cp) {
    auto report = validate(problem);
    const auto issue = [&](const std::string& message) { report.issues.push_back({"checkpoint", message}); };
    if (!report) return report;
    if (cp.formatMajor != 1 || cp.formatMinor > 0) issue("Unsupported optimizer checkpoint version.");
    if (cp.problemUid != problem.problemUid || cp.problemRevision != problem.problemRevision)
        issue("Checkpoint belongs to a different problem identity or revision.");
    if (cp.meshUid != problem.mesh.meshUid || cp.meshRevision != problem.mesh.revision)
        issue("Checkpoint belongs to a different mesh identity or revision.");
    if (cp.result.problemUid != problem.problemUid || cp.result.problemRevision != problem.problemRevision)
        issue("Checkpoint result identity does not match the problem.");
    if (cp.result.designRevision != cp.designRevision)
        issue("Checkpoint design revision is inconsistent.");
    if (cp.densities.size() != problem.mesh.elements.size())
        issue("Checkpoint must contain exactly one density per mesh element.");

    std::unordered_map<ElementId, double> restored;
    for (const auto& item : cp.densities) {
        if (!restored.emplace(item.first, item.second).second) issue("Checkpoint contains duplicate element IDs.");
        if (!finite(item.second) || item.second < problem.settings.densityMinimum ||
            item.second > problem.settings.densityMaximum) issue("Checkpoint contains an invalid density.");
    }
    std::unordered_map<ElementId, ElementRole> roles;
    for (const auto& e : problem.mesh.elements) {
        roles.emplace(e.id, e.role);
        const auto it = restored.find(e.id);
        if (it == restored.end()) issue("Checkpoint is missing a mesh element density.");
        else if (e.role == ElementRole::PassiveSolid && it->second != problem.settings.densityMaximum)
            issue("Passive-solid density differs from the prescribed maximum.");
        else if (e.role == ElementRole::PassiveVoid && it->second != problem.settings.densityMinimum)
            issue("Passive-void density differs from the prescribed minimum.");
    }
    if (!report) return report;

    std::size_t designCount = 0;
    for (const auto& e : problem.mesh.elements) if (e.role == ElementRole::Design) ++designCount;
    if (cp.result.densities.size() != designCount)
        issue("Checkpoint result density list has an unexpected size.");
    std::unordered_map<ElementId, double> resultDensities;
    for (const auto& item : cp.result.densities) {
        if (!resultDensities.emplace(item.elementId, item.density).second)
            issue("Checkpoint result contains duplicate element IDs.");
        const auto role = roles.find(item.elementId);
        if (role == roles.end() || role->second != ElementRole::Design)
            issue("Checkpoint result contains a non-design element.");
        const auto it = restored.find(item.elementId);
        if (it == restored.end() || !finite(item.density) ||
            std::abs(it->second - item.density) > 1.0e-12)
            issue("Checkpoint result densities do not match the optimizer state.");
    }
    if (!report) return report;

    // Build the candidate state in a separate object so a failed restore leaves *this untouched.
    SimpOptimizer candidate;
    const auto initialized = candidate.initialize(problem);
    if (!initialized) return initialized;
    std::vector<double> meshDensities(problem.mesh.elements.size());
    for (std::size_t k = 0; k < problem.mesh.elements.size(); ++k)
        meshDensities[k] = restored.at(problem.mesh.elements[k].id);
    const double computedVolume = candidate.volumeFraction(meshDensities);
    if (!finite(cp.result.achievedVolumeFraction) ||
        std::abs(computedVolume - cp.result.achievedVolumeFraction) > 1.0e-8)
        issue("Checkpoint volume fraction is inconsistent with its densities.");
    if (!report) return report;

    candidate.densities_ = std::move(meshDensities);
    candidate.designRevision_ = cp.designRevision;
    candidate.result_ = cp.result;
    *this = std::move(candidate);
    return report;
}

double SimpOptimizer::density(ElementId id) const {
    const auto it = elementIndex_.find(id);
    return it == elementIndex_.end() ? std::numeric_limits<double>::quiet_NaN() : densities_[it->second];
}

double SimpOptimizer::effectiveYoungModulus(ElementId id) const {
    const auto it = elementIndex_.find(id);
    if (it == elementIndex_.end()) return std::numeric_limits<double>::quiet_NaN();
    const auto& element = problem_.mesh.elements[it->second];
    for (const auto& m : problem_.materials) {
        if (m.id != element.materialId) continue;
        double rho = densities_[it->second];
        if (element.role == ElementRole::Design) {
            const auto pos = std::find(designIndices_.begin(), designIndices_.end(), it->second);
            rho = physicalDensityOfDesign(static_cast<std::size_t>(pos - designIndices_.begin()));
        }
        const double p = problem_.materialLaw.penalization;
        const double ratio = problem_.materialLaw.minimumStiffnessRatio;
        return ratio * m.youngModulus + std::pow(rho, p) * (m.youngModulus * (1.0 - ratio));
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace voidforge::optimization
