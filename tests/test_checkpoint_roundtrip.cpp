/// @file test_checkpoint_roundtrip.cpp
/// @brief Persists an optimizer result with passive elements and restores it.
///
/// Regression test for a bug where writeCheckpoint() rejected every result from a
/// problem containing passive elements, because the result listed passive IDs.

#include <voidforge/json/exchange.hpp>
#include <voidforge/optimization/optimizer.hpp>
#include <cassert>
#include <cstdio>
#include <filesystem>

using namespace simp::data;
using voidforge::optimization::SimpOptimizer;
using voidforge::optimization::checkpointFromResult;
namespace fs = std::filesystem;

namespace {
OptimizationProblem passiveProblem() {
    OptimizationProblem p;
    p.problemUid = "roundtrip";
    p.problemRevision = 3;
    p.mesh.meshUid = "roundtrip-mesh";
    p.mesh.revision = 2;
    p.materials = {{1, "M", 1.0, 0.3, 1.0}};
    p.designDomain.regions = {{1, "Design", ElementRole::Design},
                              {2, "Solid", ElementRole::PassiveSolid},
                              {3, "Void", ElementRole::PassiveVoid}};
    p.designDomain.targetVolumeFraction = 0.5;
    p.settings.filterRadius = 1.1;
    p.settings.densityFilterEnabled = true;
    p.mesh.nodes = {{1, {0, 0, 0}}, {2, {1, 0, 0}}, {3, {0, 1, 0}}, {4, {0, 0, 1}},
                    {5, {2, 0, 0}}, {6, {2, 1, 0}}, {7, {3, 0, 0}}, {8, {3, 1, 0}}};
    p.mesh.elements = {
        {100, ElementTopology::Tet4, {1, 2, 3, 4}, 1.0, 1, 1, ElementRole::Design},
        {200, ElementTopology::Tet4, {2, 5, 6, 4}, 1.0, 1, 1, ElementRole::Design},
        {300, ElementTopology::Tet4, {5, 7, 8, 6}, 1.0, 2, 1, ElementRole::PassiveSolid},
        {400, ElementTopology::Tet4, {7, 8, 6, 4}, 1.0, 3, 1, ElementRole::PassiveVoid}};
    return p;
}
} // namespace

int main() {
    const auto problem = passiveProblem();
    SimpOptimizer optimizer;
    assert(optimizer.initialize(problem));
    const auto request = optimizer.request();
    FEMEvaluation fem;
    fem.problemUid = request.problemUid;
    fem.problemRevision = request.problemRevision;
    fem.evaluatedDesignRevision = request.designRevision;
    fem.iteration = request.iteration;
    fem.successful = true;
    fem.responses = {{ResponseKind::Compliance, "compliance", 10.0, "J"}};
    fem.sensitivities = {{100, -1.0}, {200, -4.0}};
    const auto step = optimizer.update(fem);
    assert(step.successful);
    assert(step.result.densities.size() == 2);  // design elements only

    const fs::path dir = fs::temp_directory_path() / "voidforge-checkpoint-roundtrip";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "checkpoint.json";

    const auto written = voidforge::json::writeCheckpoint(file, step.result, problem);
    assert(written.successful);   // previously failed with "unknown or non-design ElementId"
    const auto loaded = voidforge::json::readCheckpoint(file, problem);
    assert(loaded.successful);

    // Rebuilding from the persisted result must reproduce the in-memory checkpoint.
    const auto rebuilt = checkpointFromResult(problem, loaded.value);
    const auto inMemory = optimizer.checkpoint();
    assert(rebuilt.densities.size() == inMemory.densities.size());
    for (std::size_t k = 0; k < rebuilt.densities.size(); ++k) {
        assert(rebuilt.densities[k].first == inMemory.densities[k].first);
        assert(rebuilt.densities[k].second == inMemory.densities[k].second);
    }

    SimpOptimizer restored;
    const auto report = restored.restore(problem, rebuilt);
    assert(report);
    assert(restored.result().iterations == optimizer.result().iterations);
    assert(restored.density(100) == optimizer.density(100));
    assert(restored.density(300) == 1.0);  // passive solid stays at the maximum
    assert(restored.density(400) == problem.settings.densityMinimum);  // passive void at the minimum

    // A checkpoint built against a different problem revision is rejected.
    auto changed = problem;
    changed.problemRevision += 1;
    SimpOptimizer rejected;
    assert(!rejected.restore(changed, rebuilt));
    assert(!rejected.initialized());

    fs::remove_all(dir);
    std::puts("checkpoint round-trip tests passed");
    return 0;
}
