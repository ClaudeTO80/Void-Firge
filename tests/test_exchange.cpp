#include <voidforge/json/exchange.hpp>
#include <cassert>
#include <filesystem>

using namespace voidforge::data;

static OptimizationProblem makeProblem() {
    OptimizationProblem p;
    p.problemUid = "exchange-test"; p.problemRevision = 3; p.mesh.meshUid = "mesh-A";
    p.mesh.nodes = {{1,{0,0,0}},{2,{1,0,0}},{3,{0,1,0}},{4,{0,0,1}}};
    p.materials = {{1,"Steel",210e9,0.3,7850.0}};
    p.designDomain.regions = {{1,"Design",ElementRole::Design}};
    p.mesh.elements = {{42,ElementTopology::Tet4,{1,2,3,4},1.0,1,1,ElementRole::Design}};
    return p;
}
int main() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "voidforge-exchange-test";
    fs::remove_all(root); fs::create_directories(root);
    const auto problem = makeProblem();
    assert(validate(problem));
    const auto problemPath = root / "input" / "problem.json";
    assert(voidforge::json::writeProblemFile(problemPath, problem));
    auto loadedProblem = voidforge::json::readProblemFile(problemPath);
    assert(loadedProblem && loadedProblem.value.problemUid == problem.problemUid);

    EvaluationRequest request;
    request.problemUid = problem.problemUid; request.problemRevision = problem.problemRevision;
    request.designRevision = 9; request.iteration = 5; request.elementDensities = {{42,0.6}};
    const auto requestPath = root / "request.json";
    assert(voidforge::json::writeRequestFile(requestPath, request));
    auto loadedRequest = voidforge::json::readRequestFile(requestPath);
    assert(loadedRequest && validate(loadedRequest.value, problem));

    FEMEvaluation evaluation;
    evaluation.problemUid = problem.problemUid; evaluation.problemRevision = problem.problemRevision;
    evaluation.evaluatedDesignRevision = request.designRevision; evaluation.iteration = request.iteration;
    evaluation.successful = true;
    evaluation.responses = {{ResponseKind::Compliance,"compliance",12.0,"J"}};
    evaluation.sensitivities = {{42,-2.0}};
    const auto evaluationPath = root / "evaluation.json";
    assert(voidforge::json::writeEvaluationFile(evaluationPath, evaluation));
    auto loadedEvaluation = voidforge::json::readEvaluationFile(evaluationPath);
    assert(loadedEvaluation && loadedEvaluation.value.sensitivities.front().elementId == 42);

    OptimizationResult checkpoint;
    checkpoint.problemUid = problem.problemUid; checkpoint.problemRevision = problem.problemRevision;
    checkpoint.designRevision = 9; checkpoint.iterations = 5;
    checkpoint.status = OptimizationStatus::Running; checkpoint.achievedVolumeFraction = 0.6;
    checkpoint.densities = {{42,0.6}};
    const auto checkpointPath = root / "checkpoint.json";
    assert(voidforge::json::writeCheckpoint(checkpointPath, checkpoint, problem));
    auto resumed = voidforge::json::readCheckpoint(checkpointPath, problem);
    assert(resumed && resumed.value.iterations == 5 && resumed.value.densities.front().density == 0.6);

    auto changedProblem = problem; ++changedProblem.problemRevision;
    auto rejected = voidforge::json::readCheckpoint(checkpointPath, changedProblem);
    assert(!rejected && rejected.error.find("different problem") != std::string::npos);
    auto tooSmall = voidforge::json::readProblemFile(problemPath, 2);
    assert(!tooSmall && tooSmall.error.find("size limit") != std::string::npos);
    // A destination that is an empty directory must not be deleted by a failed write.
    const auto directoryTarget = root / "directory-target";
    fs::create_directories(directoryTarget);
    const auto directoryWrite = voidforge::json::writeProblemFile(directoryTarget, problem);
    assert(!directoryWrite.successful);
    assert(fs::is_directory(directoryTarget));
    assert(!fs::exists(fs::path(directoryTarget).concat(".tmp")));

    // Overwriting an existing file replaces it and leaves no temporary behind.
    assert(voidforge::json::writeProblemFile(problemPath, problem));
    assert(!fs::exists(fs::path(problemPath).concat(".tmp")));
    fs::remove_all(root);
    return 0;
}
