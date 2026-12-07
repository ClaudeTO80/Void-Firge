#include <voidforge/json/codec.hpp>
#include <cassert>
#include <cstdint>
#include <string>

using namespace voidforge::data;

static OptimizationProblem makeProblem() {
    OptimizationProblem p;
    p.problemUid = "void-forge-json-test";
    p.problemRevision = 12;
    p.mesh.meshUid = "mesh-utf8-π";
    p.mesh.revision = 4;
    p.materials = {{11, "Steel", 210.0e9, 0.3, 7850.0}};
    p.designDomain.regions = {{21, "Design", ElementRole::Design}};
    constexpr NodeId base = UINT64_C(9007199254740993); // beyond exact IEEE-754 integer range
    p.mesh.nodes = {{base,{0,0,0}},{base+1,{1,0,0}},{base+2,{0,1,0}},{base+3,{0,0,1}}};
    p.mesh.elements = {{UINT64_C(18446744073709550000), ElementTopology::Tet4,
                        {base,base+1,base+2,base+3}, 1.0/6.0, 21, 11, ElementRole::Design}};
    return p;
}

int main() {
    auto p = makeProblem();
    p.settings.filterRadius = 2.0;
    p.settings.densityFilterEnabled = true;
    p.settings.sensitivityFilterEnabled = false;
    const auto encodedProblem = voidforge::json::encode(p);
    auto p2 = voidforge::json::decodeOptimizationProblem(encodedProblem);
    assert(p2 && p2.value.problemUid == p.problemUid);
    assert(validate(p2.value));
    assert(p2.value.settings.densityFilterEnabled);
    assert(!p2.value.settings.sensitivityFilterEnabled);
    assert(p2.value.mesh.nodes.front().id == p.mesh.nodes.front().id);
    assert(p2.value.mesh.elements.front().id == p.mesh.elements.front().id);
    assert(p2.value.mesh.elements.front().connectivity == p.mesh.elements.front().connectivity);

    EvaluationRequest q;
    q.problemUid = p.problemUid; q.problemRevision = p.problemRevision;
    q.designRevision = 8; q.iteration = 3;
    q.elementDensities = {{p.mesh.elements.front().id, 0.42}};
    auto q2 = voidforge::json::decodeEvaluationRequest(voidforge::json::encode(q));
    assert(q2 && q2.value.elementDensities == q.elementDensities);
    assert(validate(q2.value, p2.value));

    FEMEvaluation e;
    e.problemUid = p.problemUid; e.problemRevision = p.problemRevision;
    e.evaluatedDesignRevision = q.designRevision; e.iteration = q.iteration;
    e.successful = true; e.responses = {{ResponseKind::Compliance,"compliance",123.5,"J"}};
    e.sensitivities = {{p.mesh.elements.front().id,-4.25}};
    e.constraints = {{7,"max_displacement",0.002,0.003,false}};
    auto e2 = voidforge::json::decodeFEMEvaluation(voidforge::json::encode(e));
    assert(e2 && e2.value.sensitivities.front().elementId == e.sensitivities.front().elementId);
    assert(e2.value.responses.front().value == 123.5);

    OptimizationResult r;
    r.problemUid = p.problemUid; r.problemRevision = p.problemRevision;
    r.designRevision = q.designRevision; r.iterations = 3;
    r.status = OptimizationStatus::Running; r.achievedVolumeFraction = 0.42;
    r.densities = {{p.mesh.elements.front().id,0.42}};
    r.finalResponses = e.responses; r.finalConstraints = e.constraints;
    auto r2 = voidforge::json::decodeOptimizationResult(voidforge::json::encode(r));
    assert(r2 && r2.value.densities.front().elementId == r.densities.front().elementId);
    assert(r2.value.status == r.status);

    auto badType = voidforge::json::decodeFEMEvaluation(encodedProblem);
    assert(!badType && !badType.error.empty());
    auto malformed = voidforge::json::decodeEvaluationRequest("{not-json}");
    assert(!malformed);
    auto duplicateKey = voidforge::json::decodeEvaluationRequest(
        "{\"schema\":\"voidforge-json\",\"schema\":\"voidforge-json\"}");
    assert(!duplicateKey);
    auto unsupported = voidforge::json::decodeEvaluationRequest(
        "{\"schema\":\"voidforge-json\",\"schemaVersion\":2,\"payloadType\":\"EvaluationRequest\",\"payload\":{}}");
    assert(!unsupported);
    return 0;
}
