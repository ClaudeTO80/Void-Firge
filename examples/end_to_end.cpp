#include <voidforge/optimization/optimizer.hpp>
#include <iostream>

using namespace simp::data;
using namespace voidforge::optimization;

class DeterministicFakeFEM {
public:
    FEMEvaluation evaluate(const EvaluationRequest& request) const {
        FEMEvaluation out;
        out.problemUid = request.problemUid;
        out.problemRevision = request.problemRevision;
        out.evaluatedDesignRevision = request.designRevision;
        out.iteration = request.iteration;
        out.successful = true;
        double compliance = 0.0;
        for (const auto& density : request.elementDensities) {
            const double rho = density.second;
            const double coefficient = density.first == 100 ? 1.0 : 4.0;
            compliance += coefficient / (rho + 1.0e-9);
            out.sensitivities.push_back({density.first,
                -coefficient / (rho * rho + 1.0e-9)});
        }
        out.responses.push_back({ResponseKind::Compliance, "compliance", compliance, "J"});
        return out;
    }
};

int main() {
    OptimizationProblem p;
    p.problemUid = "voidforge-demo"; p.problemRevision = 1;
    p.mesh.meshUid = "demo-mesh"; p.mesh.revision = 1;
    p.materials = {{1, "Generic", 1.0, 0.3, 1.0}};
    p.designDomain.regions = {{1, "Design", ElementRole::Design}};
    p.designDomain.targetVolumeFraction = 0.5;
    p.settings.maximumIterations = 30;
    p.settings.convergenceTolerance = 1.0e-4;
    p.mesh.nodes = {{1,{0,0,0}}, {2,{1,0,0}}, {3,{0,1,0}}, {4,{0,0,1}},
                    {5,{2,0,0}}, {6,{2,1,0}}};
    p.mesh.elements = {
        {100,ElementTopology::Tet4,{1,2,3,4},1.0,1,1,ElementRole::Design},
        {200,ElementTopology::Tet4,{2,5,6,4},1.0,1,1,ElementRole::Design}};

    SimpOptimizer optimizer;
    const auto initialized = optimizer.initialize(p);
    if (!initialized) { std::cerr << initialized.issues.front().message << '\n'; return 1; }
    DeterministicFakeFEM fem;
    for (std::uint64_t i = 0; i < p.settings.maximumIterations; ++i) {
        const auto response = fem.evaluate(optimizer.request());
        const auto step = optimizer.update(response);
        if (!step.successful) { std::cerr << step.diagnostic << '\n'; return 2; }
        std::cout << "iteration=" << step.result.iterations
                  << " volume_fraction=" << step.achievedVolumeFraction
                  << " max_density_change=" << step.maximumDensityChange << '\n';
        if (step.converged || step.result.status == OptimizationStatus::MaxIterations) break;
    }
    const auto final = optimizer.result();
    std::cout << "final status=" << static_cast<int>(final.status)
              << " compliance=" << (final.finalResponses.empty() ? 0.0 : final.finalResponses.front().value)
              << '\n';
    return 0;
}
