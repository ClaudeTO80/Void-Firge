/// @file test_optimizer_regression.cpp
/// @brief Regression and behaviour tests for SimpOptimizer.
///
/// Covers: numerical equivalence with the pre-refactoring optimizer, the density
/// filter forward operator against a brute-force reference, the terminal-status
/// guard, and the all-pairs fallback for non-indexable coordinates.

#include <voidforge/optimization/optimizer.hpp>
#include "optimizer_golden.hpp"
#include <algorithm>
#include <cassert>
#include <string>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace simp::data;
using voidforge::optimization::SimpOptimizer;

namespace {

/// Square grid of n x n Quad4-like elements with unit spacing. Element k = j*n + i has ID k+1.
OptimizationProblem gridProblem(int n, double radius, bool densityFilter, double scale = 1.0) {
    OptimizationProblem p;
    p.problemUid = "regression-grid";
    p.problemRevision = 1;
    p.mesh.meshUid = "regression-mesh";
    p.mesh.revision = 1;
    p.materials = {{1, "M", 1.0, 0.3, 1.0}};
    p.designDomain.regions = {{1, "Design", ElementRole::Design}};
    p.designDomain.targetVolumeFraction = 0.4;
    p.settings.maximumIterations = 1000;
    p.settings.convergenceTolerance = 1.0e-12;
    p.settings.moveLimit = 0.2;
    p.settings.filterRadius = radius;
    p.settings.densityFilterEnabled = densityFilter;
    p.settings.sensitivityFilterEnabled = true;
    NodeId nid = 1;
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i)
            p.mesh.nodes.push_back({nid++, {scale * i, scale * j, 0.0}});
    ElementId eid = 1;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const NodeId a = 1 + static_cast<NodeId>(j) * (n + 1) + i;
            p.mesh.elements.push_back({eid++, ElementTopology::Quad4,
                                       {a, a + 1, a + n + 2, a + n + 1}, 1.0, 1, 1, ElementRole::Design});
        }
    return p;
}

/// Deterministic synthetic FEM used by the golden references. Do not change it:
/// the reference densities depend on it.
FEMEvaluation syntheticFem(const EvaluationRequest& req) {
    FEMEvaluation fem;
    fem.problemUid = req.problemUid;
    fem.problemRevision = req.problemRevision;
    fem.evaluatedDesignRevision = req.designRevision;
    fem.iteration = req.iteration;
    fem.successful = true;
    double compliance = 0.0;
    for (const auto& d : req.elementDensities) {
        const double rho = d.second;
        const double k = 1.0 + 0.5 * std::sin(0.3 * static_cast<double>(d.first));
        compliance += k / rho;
        fem.sensitivities.push_back({d.first, -3.0 * k * rho * rho});
    }
    fem.responses.push_back({ResponseKind::Compliance, "compliance", compliance, "J"});
    return fem;
}

void runSynthetic(SimpOptimizer& optimizer, int iterations) {
    for (int it = 0; it < iterations; ++it) {
        const auto step = optimizer.update(syntheticFem(optimizer.request()));
        assert(step.successful);
    }
}

/// Brute-force density filter: rhoPhysical_i = sum_j(max(0,r-d_ij) rho_j) / sum_j(max(0,r-d_ij)).
std::vector<double> bruteForcePhysical(int n, double radius, const std::vector<double>& rho) {
    std::vector<double> out(rho.size());
    for (int ki = 0; ki < n * n; ++ki) {
        const double xi = ki % n + 0.5, yi = ki / n + 0.5;
        double num = 0.0, den = 0.0;
        for (int kj = 0; kj < n * n; ++kj) {
            const double dx = xi - (kj % n + 0.5), dy = yi - (kj / n + 0.5);
            const double w = std::max(0.0, radius - std::sqrt(dx * dx + dy * dy));
            num += w * rho[kj];
            den += w;
        }
        out[ki] = num / den;
    }
    return out;
}

void checkGolden(int mode, const std::array<double, 36>& golden) {
    const double radius = mode == 0 ? 0.0 : 2.5;
    SimpOptimizer optimizer;
    assert(optimizer.initialize(gridProblem(6, radius, mode == 2)));
    runSynthetic(optimizer, 3);
    const auto result = optimizer.result();
    assert(result.densities.size() == 36);
    for (std::size_t k = 0; k < 36; ++k) {
        assert(result.densities[k].elementId == k + 1);
        if (std::abs(result.densities[k].density - golden[k]) > 1.0e-12) {
            std::fprintf(stderr, "golden mismatch mode=%d element=%zu got=%.17g expected=%.17g\n",
                         mode, k + 1, result.densities[k].density, golden[k]);
            assert(false);
        }
    }
}

} // namespace

int main() {
    // 1. Numerical equivalence with the reference implementation.
    checkGolden(0, voidforge::golden::kNoFilter);
    checkGolden(1, voidforge::golden::kSensitivityFilter);
    checkGolden(2, voidforge::golden::kDensityAndSensitivityFilter);

    // 2. Density filter forward operator matches a brute-force reference.
    {
        const int n = 6;
        const double radius = 2.5;
        SimpOptimizer optimizer;
        assert(optimizer.initialize(gridProblem(n, radius, true)));
        runSynthetic(optimizer, 2);
        std::vector<double> design;
        for (const auto& d : optimizer.result().densities) design.push_back(d.density);
        const auto expected = bruteForcePhysical(n, radius, design);
        const auto request = optimizer.request();
        assert(request.elementDensities.size() == expected.size());
        double worst = 0.0;
        for (std::size_t k = 0; k < expected.size(); ++k)
            worst = std::max(worst, std::abs(request.elementDensities[k].second - expected[k]));
        assert(worst < 1.0e-12);
    }

    // 3. A finished optimization refuses further updates and leaves the state unchanged.
    {
        auto p = gridProblem(4, 0.0, false);
        p.settings.maximumIterations = 1;
        SimpOptimizer optimizer;
        assert(optimizer.initialize(p));
        const auto first = optimizer.update(syntheticFem(optimizer.request()));
        assert(first.successful);
        assert(optimizer.result().status == OptimizationStatus::MaxIterations);
        const auto before = optimizer.result();
        const auto refused = optimizer.update(syntheticFem(optimizer.request()));
        assert(!refused.successful);
        assert(refused.diagnostic.find("already finished") != std::string::npos);
        assert(optimizer.result().iterations == before.iterations);
        assert(optimizer.result().densities.size() == before.densities.size());
    }

    // 4. Non-indexable coordinates take the all-pairs fallback without overflow.
    //    Each element is then its own only neighbour, so the sensitivity filter is the identity.
    {
        SimpOptimizer optimizer;
        assert(optimizer.initialize(gridProblem(3, 2.5, false, 1.0e300)));
        const auto step = optimizer.update(syntheticFem(optimizer.request()));
        assert(step.successful);
        assert(std::isfinite(step.achievedVolumeFraction));
        assert(std::abs(step.achievedVolumeFraction - 0.4) < 1.0e-6);
    }

    // 5. Zero radius: no filtering at all, the request equals the design variables.
    {
        SimpOptimizer optimizer;
        assert(optimizer.initialize(gridProblem(3, 0.0, false)));
        runSynthetic(optimizer, 1);
        const auto request = optimizer.request();
        const auto result = optimizer.result();
        for (std::size_t k = 0; k < request.elementDensities.size(); ++k)
            assert(request.elementDensities[k].second == result.densities[k].density);
    }

    std::puts("optimizer regression tests passed");
    return 0;
}
