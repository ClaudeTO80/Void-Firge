/// @file test_gradient_fd.cpp
/// @brief Checks the chain rule of SimpOptimizer against finite differences.
///
/// The reference below is independent of src/optimization/optimizer.cpp. It rebuilds
/// the density filter naively in O(n^2), differentiates the compliance and the volume
/// fraction numerically through that filter, and applies the Optimality Criteria update.
/// The optimizer's result after update() must match this reference. Two properties are
/// checked on every step:
///   - the physical densities sent to the FEM match the reference forward model;
///   - the mock FEM sensitivities match finite differences of the compliance.

#include <voidforge/optimization/optimizer.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <vector>

using namespace simp::data;
using voidforge::optimization::SimpOptimizer;

namespace {

constexpr std::size_t kElements = 8;
constexpr double kTarget = 0.5;
constexpr double kMoveLimit = 0.3;
constexpr double kDensityMin = 1.0e-3;
constexpr double kDensityMax = 1.0;
constexpr double kFilterRadius = 1.2;
constexpr double kFiniteDifferenceStep = 1.0e-7;
constexpr double kTolerance = 1.0e-6;

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

double clampValue(double x, double lo, double hi) { return std::min(std::max(x, lo), hi); }

/// @brief Problem with a row of Tet4 elements that share nodes; all elements are design elements.
OptimizationProblem makeProblem(bool densityFilter, bool variedVolumes) {
    OptimizationProblem p;
    p.problemUid = "gradient-fd";
    p.problemRevision = 1;
    p.mesh.meshUid = "gradient-fd-mesh";
    p.mesh.revision = 1;
    p.materials = {{1, "Aluminium", 70.0e9, 0.33, 2700.0}};
    p.designDomain.regions = {{1, "Design", ElementRole::Design}};
    p.designDomain.targetVolumeFraction = kTarget;
    p.settings.densityMinimum = kDensityMin;
    p.settings.densityMaximum = kDensityMax;
    p.settings.moveLimit = kMoveLimit;
    p.settings.filterRadius = densityFilter ? kFilterRadius : 0.0;
    p.settings.densityFilterEnabled = densityFilter;
    p.settings.sensitivityFilterEnabled = false;
    for (std::size_t k = 1; k <= kElements + 3; ++k) {
        const double x = 0.5 * static_cast<double>(k);
        const double y = 0.3 * static_cast<double>(k % 3);
        const double z = 0.4 * static_cast<double>((k * 7) % 5);
        p.mesh.nodes.push_back({static_cast<NodeId>(k), {x, y, z}});
    }
    for (std::size_t i = 0; i < kElements; ++i) {
        const double volume = variedVolumes ? 1.0 + 0.1 * static_cast<double>(i) : 1.0;
        const auto base = static_cast<NodeId>(i + 1);
        p.mesh.elements.push_back({static_cast<ElementId>(100 + i), ElementTopology::Tet4,
                                   {base, base + 1, base + 2, base + 3}, volume, 1, 1, ElementRole::Design});
    }
    return p;
}

/// @brief Naive forward model used only by the reference.
struct Model {
    std::size_t n{0};
    std::vector<double> weights;      ///< Row-major H_ij; identity when the filter is off.
    std::vector<double> rowSum;       ///< Sum of H_ij over j.
    std::vector<double> coefficient;  ///< Compliance coefficient a_i of the mock FEM.
    std::vector<double> volume;       ///< Physical volume of each element.

    std::vector<double> physical(const std::vector<double>& rho) const {
        std::vector<double> p(n);
        for (std::size_t i = 0; i < n; ++i) {
            double numerator = 0.0;
            for (std::size_t j = 0; j < n; ++j) numerator += weights[i * n + j] * rho[j];
            p[i] = numerator / rowSum[i];
        }
        return p;
    }

    /// Mock compliance C(p) = sum_i a_i / p_i, evaluated at physical densities p.
    double compliance(const std::vector<double>& p) const {
        double c = 0.0;
        for (std::size_t i = 0; i < n; ++i) c += coefficient[i] / p[i];
        return c;
    }

    /// Unnormalized physical volume sum_i V_i p_i.
    double usedVolume(const std::vector<double>& rho) const {
        const auto p = physical(rho);
        double used = 0.0;
        for (std::size_t i = 0; i < n; ++i) used += volume[i] * p[i];
        return used;
    }

    double volumeFraction(const std::vector<double>& rho) const {
        double total = 0.0;
        for (const double v : volume) total += v;
        return usedVolume(rho) / total;
    }
};

Model buildModel(const OptimizationProblem& problem, bool densityFilter) {
    Model m;
    m.n = problem.mesh.elements.size();
    std::map<NodeId, Vec3> nodes;
    for (const auto& node : problem.mesh.nodes) nodes.emplace(node.id, node.position);

    std::vector<Vec3> centroids(m.n);
    for (std::size_t i = 0; i < m.n; ++i) {
        const auto& e = problem.mesh.elements[i];
        Vec3 c{};
        for (const auto id : e.connectivity) {
            const auto& p = nodes.at(id);
            c.x += p.x; c.y += p.y; c.z += p.z;
        }
        const double inv = 1.0 / static_cast<double>(e.connectivity.size());
        centroids[i] = {c.x * inv, c.y * inv, c.z * inv};
        m.coefficient.push_back(1.0 + 0.5 * static_cast<double>(i));
        m.volume.push_back(e.physicalVolume);
    }

    m.weights.assign(m.n * m.n, 0.0);
    m.rowSum.assign(m.n, 0.0);
    for (std::size_t i = 0; i < m.n; ++i) {
        for (std::size_t j = 0; j < m.n; ++j) {
            double h = 0.0;
            if (!densityFilter) {
                h = (i == j) ? 1.0 : 0.0;
            } else {
                const double dx = centroids[i].x - centroids[j].x;
                const double dy = centroids[i].y - centroids[j].y;
                const double dz = centroids[i].z - centroids[j].z;
                h = std::max(0.0, kFilterRadius - std::sqrt(dx * dx + dy * dy + dz * dz));
            }
            m.weights[i * m.n + j] = h;
            m.rowSum[i] += h;
        }
    }
    return m;
}

/// @brief Central finite differences of f at x.
std::vector<double> fdGradient(const std::function<double(const std::vector<double>&)>& f,
                               const std::vector<double>& x) {
    std::vector<double> g(x.size());
    for (std::size_t j = 0; j < x.size(); ++j) {
        auto xp = x, xm = x;
        xp[j] += kFiniteDifferenceStep;
        xm[j] -= kFiniteDifferenceStep;
        g[j] = (f(xp) - f(xm)) / (2.0 * kFiniteDifferenceStep);
    }
    return g;
}

/// @brief One OC update, mirroring the bracketing and bisection of the optimizer.
std::vector<double> ocUpdate(const Model& m, const std::vector<double>& rho,
                             const std::vector<double>& gC, const std::vector<double>& gV) {
    const auto candidate = [&](double lambda) {
        std::vector<double> next(m.n);
        for (std::size_t i = 0; i < m.n; ++i) {
            const double old = rho[i];
            if (gC[i] >= 0.0 || !(gV[i] > 0.0)) {
                next[i] = clampValue(old - kMoveLimit, kDensityMin, kDensityMax);
            } else {
                next[i] = clampValue(old * std::sqrt(-gC[i] / (lambda * gV[i])),
                                     std::max(kDensityMin, old - kMoveLimit),
                                     std::min(kDensityMax, old + kMoveLimit));
            }
        }
        return next;
    };

    double low = 0.0, high = 1.0;
    std::vector<double> next;
    for (int b = 0; b < 100; ++b) {
        next = candidate(high);
        if (m.volumeFraction(next) <= kTarget) break;
        high *= 2.0;
    }
    for (int it = 0; it < 100; ++it) {
        const double lambda = 0.5 * (low + high);
        next = candidate(lambda);
        const double vf = m.volumeFraction(next);
        if (vf > kTarget) low = lambda; else high = lambda;
        if (std::abs(vf - kTarget) < 1.0e-9) break;
    }
    return next;
}

void runScenario(const char* name, bool densityFilter, bool variedVolumes) {
    std::printf("== %s ==\n", name);
    const auto problem = makeProblem(densityFilter, variedVolumes);
    const Model model = buildModel(problem, densityFilter);
    const std::size_t n = model.n;

    SimpOptimizer optimizer;
    check(static_cast<bool>(optimizer.initialize(problem)), "initialize accepted the problem");

    for (int stepIndex = 0; stepIndex < 3; ++stepIndex) {
        // update() refuses steps after a terminal status; stop where the optimizer stops.
        if (optimizer.result().status != OptimizationStatus::Running) {
            std::printf("  stopped before step %d: status is terminal\n", stepIndex);
            break;
        }
        const auto request = optimizer.request();
        std::vector<double> rho(n);
        for (std::size_t i = 0; i < n; ++i) rho[i] = optimizer.density(problem.mesh.elements[i].id);

        // 1. Forward model: physical densities sent to the FEM match the reference filter.
        const auto p = model.physical(rho);
        double forwardError = 0.0;
        for (std::size_t i = 0; i < n; ++i)
            forwardError = std::max(forwardError, std::abs(request.elementDensities[i].second - p[i]));
        std::printf("  step %d: forward model max error = %.3e\n", stepIndex, forwardError);
        check(forwardError < 1.0e-12, "physical densities match the reference forward model");

        // 2. Mock FEM: compliance and analytic sensitivities with respect to physical density.
        std::vector<double> pr(n);
        for (std::size_t i = 0; i < n; ++i) pr[i] = request.elementDensities[i].second;
        const double compliance = model.compliance(pr);
        const auto fdPhysical = fdGradient([&](const std::vector<double>& q) { return model.compliance(q); }, pr);
        double mockError = 0.0;
        FEMEvaluation fem;
        fem.problemUid = request.problemUid;
        fem.problemRevision = request.problemRevision;
        fem.evaluatedDesignRevision = request.designRevision;
        fem.iteration = request.iteration;
        fem.successful = true;
        fem.responses = {{ResponseKind::Compliance, "compliance", compliance, "J"}};
        for (std::size_t i = 0; i < n; ++i) {
            const double analytic = -model.coefficient[i] / (pr[i] * pr[i]);
            mockError = std::max(mockError, std::abs(analytic - fdPhysical[i]) / std::max(1.0, std::abs(analytic)));
            fem.sensitivities.push_back({problem.mesh.elements[i].id, analytic});
        }
        std::printf("  step %d: mock sensitivity max relative error = %.3e\n", stepIndex, mockError);
        check(mockError < 1.0e-6, "mock sensitivities match finite differences of compliance");

        // 3. Reference step: finite differences through the naive filter, then OC.
        const auto fdCompliance = fdGradient(
            [&](const std::vector<double>& r) { return model.compliance(model.physical(r)); }, rho);
        // Unnormalized physical volume, the same quantity the optimizer differentiates.
        const auto fdVolume = fdGradient(
            [&](const std::vector<double>& r) { return model.usedVolume(r); }, rho);
        const auto expected = ocUpdate(model, rho, fdCompliance, fdVolume);

        // 4. Optimizer step must agree with the reference.
        const auto step = optimizer.update(fem);
        check(step.successful, "optimizer accepted the evaluation");
        double maxError = 0.0;
        for (std::size_t i = 0; i < n; ++i)
            maxError = std::max(maxError, std::abs(optimizer.density(problem.mesh.elements[i].id) - expected[i]));
        std::printf("  step %d: max |optimizer - reference| = %.3e, volume = %.9f\n",
                    stepIndex, maxError, step.achievedVolumeFraction);
        check(maxError < kTolerance, "optimizer update matches the finite-difference reference");
        check(std::abs(step.achievedVolumeFraction - kTarget) < 1.0e-6, "volume constraint is met");
    }
}

/// @brief The chain rule through the filter must change the gradient; otherwise the check is vacuous.
void checkFilterChangesGradient() {
    const auto problem = makeProblem(true, false);
    const Model filtered = buildModel(problem, true);
    const Model plain = buildModel(problem, false);
    const std::vector<double> rho(filtered.n, kTarget);
    const auto g = fdGradient([&](const std::vector<double>& r) { return filtered.compliance(filtered.physical(r)); }, rho);
    const auto gPlain = fdGradient([&](const std::vector<double>& r) { return plain.compliance(plain.physical(r)); }, rho);
    double difference = 0.0;
    for (std::size_t i = 0; i < g.size(); ++i) difference = std::max(difference, std::abs(g[i] - gPlain[i]));
    std::printf("== filter effect on gradient: max difference = %.3e ==\n", difference);
    check(difference > 1.0e-3, "density filter changes the gradient (non-vacuous check)");
}

} // namespace

int main() {
    runScenario("density filter, uniform volumes", true, false);
    runScenario("density filter, varied volumes", true, true);
    runScenario("no filter, varied volumes", false, true);
    checkFilterChangesGradient();
    if (failures == 0) {
        std::printf("gradient FD checks: all passed\n");
        return 0;
    }
    std::fprintf(stderr, "gradient FD checks: %d failure(s)\n", failures);
    return 1;
}
