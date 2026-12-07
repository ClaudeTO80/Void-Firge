#include "voidforge/optimization/optimizer.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <unordered_map>
#include <array>
#include <cstdint>

namespace voidforge::optimization {
using namespace simp::data;
namespace {
bool finite(double x) { return std::isfinite(x); }
double clampValue(double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); }

struct CellKey {
    std::int64_t x{}, y{}, z{};
    bool operator==(const CellKey& other) const noexcept {
        return x == other.x && y == other.y && z == other.z;
    }
};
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

bool cellCoordinate(double value, double width, std::int64_t& out) {
    const long double q = std::floor(static_cast<long double>(value) / static_cast<long double>(width));
    if (q < static_cast<long double>(std::numeric_limits<std::int64_t>::min() + 1) ||
        q > static_cast<long double>(std::numeric_limits<std::int64_t>::max() - 1)) return false;
    out = static_cast<std::int64_t>(q);
    return true;
}
CellKey cellFor(const Vec3& p, double width, bool& valid) {
    CellKey key;
    valid = cellCoordinate(p.x, width, key.x) && cellCoordinate(p.y, width, key.y) &&
            cellCoordinate(p.z, width, key.z);
    return key;
}
}

ValidationReport SimpOptimizer::initialize(const OptimizationProblem& problem) {
    initialized_ = false;
    auto validation = validate(problem);
    if (!validation) return validation;
    problem_ = problem;
    densities_.clear(); centroids_.clear();
    std::unordered_map<NodeId, Vec3> nodes;
    for (const auto& n : problem_.mesh.nodes) nodes.emplace(n.id, n.position);
    for (const auto& e : problem_.mesh.elements) {
        double rho = problem_.settings.densityMaximum;
        if (e.role == ElementRole::PassiveSolid) rho = problem_.settings.densityMaximum;
        else if (e.role == ElementRole::PassiveVoid) rho = problem_.settings.densityMinimum;
        else if (e.role == ElementRole::Design) rho = problem_.designDomain.targetVolumeFraction;
        densities_.emplace(e.id, clampValue(rho, problem_.settings.densityMinimum, problem_.settings.densityMaximum));
        Vec3 c{};
        for (auto id : e.connectivity) { const auto& p = nodes.at(id); c.x += p.x; c.y += p.y; c.z += p.z; }
        const double inv = 1.0 / static_cast<double>(e.connectivity.size());
        c.x *= inv; c.y *= inv; c.z *= inv; centroids_.emplace(e.id, c);
    }
    designRevision_ = 0;
    result_ = {};
    result_.problemUid = problem_.problemUid;
    result_.problemRevision = problem_.problemRevision;
    result_.status = OptimizationStatus::Running;
    for (const auto& kv : densities_) result_.densities.push_back({kv.first, kv.second});
    result_.achievedVolumeFraction = volumeFraction(densities_);
    initialized_ = true;
    return validation;
}

EvaluationRequest SimpOptimizer::request() const {
    EvaluationRequest r;
    if (!initialized_) return r;
    r.problemUid = problem_.problemUid; r.problemRevision = problem_.problemRevision;
    r.designRevision = designRevision_; r.iteration = result_.iterations;
    r.elementDensities.reserve(densities_.size());
    const auto physical = physicalDensities();
    for (const auto& e : problem_.mesh.elements)
        if (e.role == ElementRole::Design) r.elementDensities.emplace_back(e.id, physical.at(e.id));
    return r;
}

std::unordered_map<ElementId, double> SimpOptimizer::physicalDensities() const {
    return physicalDensities(densities_);
}

std::unordered_map<ElementId, double> SimpOptimizer::physicalDensities(
    const std::unordered_map<ElementId, double>& designDensities) const {
    if (!problem_.settings.densityFilterEnabled || problem_.settings.filterRadius <= 0.0)
        return designDensities;
    const double radius = problem_.settings.filterRadius;
    std::unordered_map<ElementId, double> physical = designDensities;
    // H_ij=max(0,radius-distance(i,j)); row-normalized density filter.
    // This reference implementation is O(n^2); the spatial index used by the
    // sensitivity filter will be factored into a shared neighbour-search module later.
    for (const auto& i : problem_.mesh.elements) {
        if (i.role != ElementRole::Design) continue;
        double numerator = 0.0, denominator = 0.0;
        const auto ci = centroids_.at(i.id);
        for (const auto& j : problem_.mesh.elements) {
            if (j.role != ElementRole::Design) continue;
            const auto cj = centroids_.at(j.id);
            const double dx=ci.x-cj.x, dy=ci.y-cj.y, dz=ci.z-cj.z;
            const double distance=std::sqrt(dx*dx+dy*dy+dz*dz);
            const double weight=std::max(0.0,radius-distance);
            numerator += weight * designDensities.at(j.id);
            denominator += weight;
        }
        if (denominator > 0.0) physical[i.id] = numerator / denominator;
    }
    return physical;
}

const Element* SimpOptimizer::findElement(ElementId id) const {
    for (const auto& e : problem_.mesh.elements) if (e.id == id) return &e;
    return nullptr;
}

double SimpOptimizer::volumeFraction(const std::unordered_map<ElementId, double>& values) const {
    double designVolume = 0.0, used = 0.0;
    const auto physical = physicalDensities(values);
    for (const auto& e : problem_.mesh.elements) {
        if (e.role != ElementRole::Design) continue;
        designVolume += e.physicalVolume;
        const auto it = physical.find(e.id);
        if (it != physical.end()) used += e.physicalVolume * it->second;
    }
    return designVolume > 0.0 ? used / designVolume : 0.0;
}

StepReport SimpOptimizer::update(const FEMEvaluation& evaluation) {
    StepReport out;
    if (!initialized_) { out.diagnostic = "Optimizer is not initialized."; return out; }
    const auto req = request();
    const auto checked = validate(evaluation, req, problem_);
    if (!checked) { out.diagnostic = checked.issues.empty() ? "Invalid FEM evaluation." : checked.issues.front().message; return out; }
    if (!evaluation.successful) { out.diagnostic = evaluation.diagnostic.empty() ? "FEM evaluation failed." : evaluation.diagnostic; return out; }
    const ResponseValue* compliance = nullptr;
    for (const auto& response : evaluation.responses)
        if (response.kind == ResponseKind::Compliance) { compliance = &response; break; }
    if (!compliance || !finite(compliance->value) || compliance->value < 0.0) {
        out.diagnostic = "A finite, non-negative compliance response is required."; return out;
    }
    std::unordered_map<ElementId, double> raw;
    for (const auto& s : evaluation.sensitivities) raw.emplace(s.elementId, s.dCompliance_dDensity);
    if (problem_.settings.densityFilterEnabled) {
        // Chain rule for rhoPhysical_i = sum_j(H_ij*rhoDesign_j)/sum_j(H_ij):
        // dc/drhoDesign_j = sum_i (H_ij/sum_k H_ik) * dc/drhoPhysical_i.
        std::vector<ElementId> ids;
        for (const auto& element : problem_.mesh.elements)
            if (element.role == ElementRole::Design) ids.push_back(element.id);
        const double r = problem_.settings.filterRadius;
        std::vector<double> rowSums(ids.size(), 0.0);
        for (std::size_t i=0; i<ids.size(); ++i) {
            const auto ci=centroids_.at(ids[i]);
            for (std::size_t k=0; k<ids.size(); ++k) {
                const auto ck=centroids_.at(ids[k]);
                const double dx=ci.x-ck.x, dy=ci.y-ck.y, dz=ci.z-ck.z;
                rowSums[i] += std::max(0.0,r-std::sqrt(dx*dx+dy*dy+dz*dz));
            }
        }
        std::unordered_map<ElementId, double> transformed;
        for (std::size_t j=0; j<ids.size(); ++j) {
            double derivative=0.0;
            const auto cj=centroids_.at(ids[j]);
            for (std::size_t i=0; i<ids.size(); ++i) if (rowSums[i]>0.0) {
                const auto ci=centroids_.at(ids[i]);
                const double dx=ci.x-cj.x, dy=ci.y-cj.y, dz=ci.z-cj.z;
                const double hij=std::max(0.0,r-std::sqrt(dx*dx+dy*dy+dz*dz));
                derivative += (hij/rowSums[i])*raw.at(ids[i]);
            }
            transformed.emplace(ids[j],derivative);
        }
        raw.swap(transformed);
    }
    std::unordered_map<ElementId, double> filtered;
    const double radius = problem_.settings.filterRadius;
    if (radius <= 0.0 || !problem_.settings.sensitivityFilterEnabled) {
        for (const auto& e : problem_.mesh.elements)
            if (e.role == ElementRole::Design) filtered.emplace(e.id, raw.at(e.id));
    } else {
        // Uniform spatial hash: only the 27 cells touching the current cell can
        // contain centroids within a radius-sized Euclidean neighbourhood.
        // If coordinates cannot be represented safely as cell indices, fall back
        // to the reference all-pairs calculation rather than overflow.
        std::unordered_map<CellKey, std::vector<ElementId>, CellHash> cells;
        bool indexable = true;
        for (const auto& e : problem_.mesh.elements) if (e.role == ElementRole::Design) {
            bool valid = false;
            const auto key = cellFor(centroids_.at(e.id), radius, valid);
            if (!valid) { indexable = false; break; }
            cells[key].push_back(e.id);
        }
        for (const auto& e : problem_.mesh.elements) {
            if (e.role != ElementRole::Design) continue;
            double numerator = 0.0, denominator = 0.0;
            const auto ci = centroids_.at(e.id);
            const auto accumulate = [&](ElementId neighbour) {
                const auto cj = centroids_.at(neighbour);
                const double dx=ci.x-cj.x, dy=ci.y-cj.y, dz=ci.z-cj.z;
                const double distance = std::sqrt(dx*dx+dy*dy+dz*dz);
                const double weight = std::max(0.0, radius-distance);
                if (weight <= 0.0) return;
                numerator += weight * densities_.at(neighbour) * raw.at(neighbour);
                denominator += weight;
            };
            if (indexable) {
                bool valid = false;
                const auto center = cellFor(ci, radius, valid);
                if (!valid) { indexable = false; }
                else {
                    for (int dx=-1; dx<=1; ++dx)
                        for (int dy=-1; dy<=1; ++dy)
                            for (int dz=-1; dz<=1; ++dz) {
                                const CellKey key{center.x+dx, center.y+dy, center.z+dz};
                                const auto found = cells.find(key);
                                if (found != cells.end()) for (const auto id : found->second) accumulate(id);
                            }
                }
            }
            if (!indexable) {
                numerator = denominator = 0.0;
                for (const auto& n : problem_.mesh.elements)
                    if (n.role == ElementRole::Design) accumulate(n.id);
            }
            const double currentDensity = densities_.at(e.id);
            filtered[e.id] = denominator > 0.0 && currentDensity > 0.0
                ? numerator / (currentDensity * denominator) : raw.at(e.id);
        }
    }

    const double target = problem_.designDomain.targetVolumeFraction;
    const double loBound = problem_.settings.densityMinimum;
    const double hiBound = problem_.settings.densityMaximum;
    const double move = problem_.settings.moveLimit;
    std::unordered_map<ElementId, double> volumeGradient;
    if (problem_.settings.densityFilterEnabled) {
        std::vector<ElementId> ids;
        double totalVolume = 0.0;
        for (const auto& element : problem_.mesh.elements) if (element.role == ElementRole::Design) {
            ids.push_back(element.id);
            totalVolume += element.physicalVolume;
        }
        const double r = problem_.settings.filterRadius;
        std::vector<double> rowSums(ids.size(), 0.0);
        for (std::size_t i=0; i<ids.size(); ++i) {
            const auto ci=centroids_.at(ids[i]);
            for (std::size_t k=0; k<ids.size(); ++k) {
                const auto ck=centroids_.at(ids[k]);
                const double dx=ci.x-ck.x, dy=ci.y-ck.y, dz=ci.z-ck.z;
                rowSums[i] += std::max(0.0,r-std::sqrt(dx*dx+dy*dy+dz*dz));
            }
        }
        for (std::size_t j=0; j<ids.size(); ++j) {
            double gradient=0.0;
            const auto cj=centroids_.at(ids[j]);
            for (std::size_t i=0; i<ids.size(); ++i) if (rowSums[i]>0.0) {
                const auto ci=centroids_.at(ids[i]);
                const double dx=ci.x-cj.x, dy=ci.y-cj.y, dz=ci.z-cj.z;
                const double weight=std::max(0.0,r-std::sqrt(dx*dx+dy*dy+dz*dz));
                const auto* source=findElement(ids[i]);
                gradient += source->physicalVolume * weight / rowSums[i];
            }
            volumeGradient.emplace(ids[j],gradient);
        }
    } else {
        for (const auto& element : problem_.mesh.elements)
            if (element.role == ElementRole::Design) volumeGradient.emplace(element.id,element.physicalVolume);
    }
    auto trial = [&](double lambda, ElementId id) {
        const double old = densities_.at(id);
        const double derivative = filtered.at(id);
        const double constraintDerivative = volumeGradient.at(id);
        if (derivative >= 0.0 || !(constraintDerivative > 0.0)) return clampValue(old-move, loBound, hiBound);
        const double candidate = old * std::sqrt(-derivative / (lambda * constraintDerivative));
        return clampValue(candidate, std::max(loBound, old-move), std::min(hiBound, old+move));
    };
    double lambdaLow = 0.0, lambdaHigh = 1.0;
    std::unordered_map<ElementId, double> next;
    // Find a finite upper bracket before bisection; a huge fixed bound converges too slowly.
    for (int bracket=0; bracket<100; ++bracket) {
        next = densities_;
        for (const auto& e : problem_.mesh.elements)
            if (e.role == ElementRole::Design) next[e.id] = trial(lambdaHigh, e.id);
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
    for (int iter=0; iter<100; ++iter) {
        const double lambda = 0.5 * (lambdaLow + lambdaHigh);
        next = densities_;
        for (const auto& e : problem_.mesh.elements)
            if (e.role == ElementRole::Design) next[e.id] = trial(lambda, e.id);
        const double vf = volumeFraction(next);
        if (vf > target) lambdaLow = lambda; else lambdaHigh = lambda;
        if (std::abs(vf-target) < 1.0e-9) break;
    }
    double maxChange = 0.0;
    for (const auto& e : problem_.mesh.elements) if (e.role == ElementRole::Design)
        maxChange = std::max(maxChange, std::abs(next.at(e.id)-densities_.at(e.id)));
    densities_.swap(next);
    ++designRevision_; ++result_.iterations;
    result_.designRevision = designRevision_;
    result_.finalResponses = evaluation.responses;
    result_.finalConstraints = evaluation.constraints;
    result_.achievedVolumeFraction = volumeFraction(densities_);
    result_.densities.clear();
    for (const auto& e : problem_.mesh.elements) result_.densities.push_back({e.id, densities_.at(e.id)});
    const bool converged = maxChange <= problem_.settings.convergenceTolerance;
    if (converged) result_.status = OptimizationStatus::Converged;
    else if (result_.iterations >= problem_.settings.maximumIterations) result_.status = OptimizationStatus::MaxIterations;
    else result_.status = OptimizationStatus::Running;
    out.successful = true; out.converged = converged; out.maximumDensityChange = maxChange;
    out.achievedVolumeFraction = result_.achievedVolumeFraction; out.result = result_;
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
    for (const auto& e : problem_.mesh.elements)
        cp.densities.emplace_back(e.id, densities_.at(e.id));
    return cp;
}

ValidationReport SimpOptimizer::restore(const OptimizationProblem& problem,
                                        const OptimizerCheckpoint& cp) {
    auto report = validate(problem);
    auto issue = [&](const std::string& message) {
        report.issues.push_back({"checkpoint", message});
    };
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
    for (const auto& e : problem.mesh.elements) {
        const auto it = restored.find(e.id);
        if (it == restored.end()) issue("Checkpoint is missing a mesh element density.");
        else if (e.role == ElementRole::PassiveSolid && it->second != problem.settings.densityMaximum)
            issue("Passive-solid density differs from the prescribed maximum.");
        else if (e.role == ElementRole::PassiveVoid && it->second != problem.settings.densityMinimum)
            issue("Passive-void density differs from the prescribed minimum.");
    }
    if (!report) return report;
    const auto computedVolume = [&]() {
        double volume = 0.0, used = 0.0;
        std::unordered_map<ElementId, Vec3> centers;
        std::unordered_map<NodeId, Vec3> nodePositions;
        for (const auto& node : problem.mesh.nodes) nodePositions.emplace(node.id,node.position);
        for (const auto& element : problem.mesh.elements) if (element.role == ElementRole::Design) {
            Vec3 center{};
            for (auto nodeId : element.connectivity) { const auto& pos=nodePositions.at(nodeId); center.x+=pos.x; center.y+=pos.y; center.z+=pos.z; }
            const double inv=1.0/static_cast<double>(element.connectivity.size());
            center.x*=inv; center.y*=inv; center.z*=inv; centers.emplace(element.id,center);
        }
        std::unordered_map<ElementId,double> physical=restored;
        if (problem.settings.densityFilterEnabled) {
            const double radius=problem.settings.filterRadius;
            for (const auto& i : problem.mesh.elements) if (i.role==ElementRole::Design) {
                double numerator=0.0,denominator=0.0; const auto ci=centers.at(i.id);
                for (const auto& j : problem.mesh.elements) if (j.role==ElementRole::Design) {
                    const auto cj=centers.at(j.id); const double dx=ci.x-cj.x,dy=ci.y-cj.y,dz=ci.z-cj.z;
                    const double w=std::max(0.0,radius-std::sqrt(dx*dx+dy*dy+dz*dz));
                    numerator+=w*restored.at(j.id); denominator+=w;
                }
                if (denominator>0.0) physical[i.id]=numerator/denominator;
            }
        }
        for (const auto& e : problem.mesh.elements) if (e.role == ElementRole::Design) {
            volume += e.physicalVolume;
            used += e.physicalVolume * physical.at(e.id);
        }
        return volume > 0.0 ? used / volume : 0.0;
    }();
    if (!finite(cp.result.achievedVolumeFraction) ||
        std::abs(computedVolume - cp.result.achievedVolumeFraction) > 1.0e-8)
        issue("Checkpoint volume fraction is inconsistent with its densities.");
    if (cp.result.densities.size() != problem.mesh.elements.size())
        issue("Checkpoint result density list has an unexpected size.");
    std::unordered_map<ElementId, double> resultDensities;
    for (const auto& item : cp.result.densities) {
        if (!resultDensities.emplace(item.elementId, item.density).second)
            issue("Checkpoint result contains duplicate element IDs.");
        const auto it = restored.find(item.elementId);
        if (it == restored.end() || !finite(item.density) ||
            std::abs(it->second - item.density) > 1.0e-12)
            issue("Checkpoint result densities do not match the optimizer state.");
    }
    if (!report) return report;

    const auto initialized = initialize(problem);
    if (!initialized) return initialized;
    densities_.swap(restored);
    designRevision_ = cp.designRevision;
    result_ = cp.result;
    return report;
}

double SimpOptimizer::density(ElementId id) const { const auto it=densities_.find(id); return it==densities_.end()?std::numeric_limits<double>::quiet_NaN():it->second; }
double SimpOptimizer::effectiveYoungModulus(ElementId id) const {
    const auto* e=findElement(id); if (!e) return std::numeric_limits<double>::quiet_NaN();
    for (const auto& m : problem_.materials) if (m.id == e->materialId) {
        const auto physical = physicalDensities();
        const auto it = physical.find(id);
        const double rho = it == physical.end() ? density(id) : it->second;
        const double p=problem_.materialLaw.penalization;
        return problem_.materialLaw.minimumStiffnessRatio*m.youngModulus + std::pow(rho,p)*(m.youngModulus*(1.0-problem_.materialLaw.minimumStiffnessRatio));
    }
    return std::numeric_limits<double>::quiet_NaN();
}
} // namespace voidforge::optimization
