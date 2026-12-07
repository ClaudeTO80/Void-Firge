#include <simp/data/contract.hpp>
#include <cassert>
#include <algorithm>
using namespace simp::data;

class FakeEvaluator final : public IFEMEvaluator {
public:
    bool stale{false};
    ValidationReport initialize(const OptimizationProblem& problem) override { return validate(problem); }
    FEMEvaluation evaluate(const EvaluationRequest& request) override {
        FEMEvaluation e; e.problemUid=request.problemUid; e.problemRevision=request.problemRevision;
        e.evaluatedDesignRevision=stale ? request.designRevision-1 : request.designRevision;
        e.iteration=request.iteration; e.successful=true;
        e.responses={{ResponseKind::Compliance,"compliance",10.0,"J"}};
        e.sensitivities={{101,-2.0}}; return e;
    }
};

static OptimizationProblem makeProblem() {
    OptimizationProblem p; p.problemUid="test"; p.problemRevision=7; p.mesh.meshUid="mesh-A"; p.mesh.revision=3;
    p.materials={{11,"Steel",210e9,0.3,7850}};
    p.designDomain.regions={{21,"Design",ElementRole::Design},{22,"Fixed",ElementRole::PassiveSolid}};
    p.mesh.nodes={{1,{0,0,0}},{2,{1,0,0}},{3,{0,1,0}},{4,{0,0,1}},{5,{1,1,1}}};
    p.mesh.elements={{101,ElementTopology::Tet4,{1,2,3,4},1.0/6.0,21,11,ElementRole::Design},
                     {202,ElementTopology::Tet4,{2,3,4,5},1.0/6.0,22,11,ElementRole::PassiveSolid}};
    return p;
}
int main() {
    auto p=makeProblem(); assert(validate(p));
    EvaluationRequest q; q.problemUid=p.problemUid; q.problemRevision=p.problemRevision; q.designRevision=9; q.iteration=4; q.elementDensities={{101,0.7}};
    assert(validate(q,p));
    q.elementDensities={{999,0.7}}; assert(!validate(q,p));
    q.elementDensities={{101,0.7},{101,0.8}}; assert(!validate(q,p));
    q.elementDensities={{101,0.7}};
    FEMEvaluation e; e.problemUid=q.problemUid; e.problemRevision=q.problemRevision; e.evaluatedDesignRevision=q.designRevision; e.iteration=q.iteration; e.successful=true;
    e.responses={{ResponseKind::Compliance,"compliance",12.5,"J"}}; e.sensitivities={{101,-3.0}};
    assert(validate(e,q,p));
    e.sensitivities={{202,-3.0}}; assert(!validate(e,q,p));
    e.sensitivities={{101,-3.0},{101,-4.0}}; assert(!validate(e,q,p));
    OptimizationResult out; out.problemUid=p.problemUid; out.problemRevision=p.problemRevision; out.densities={{101,0.6}}; out.achievedVolumeFraction=0.6;
    assert(validate(out,p));
    out.densities={{202,0.6}}; assert(!validate(out,p));
    // The mapping is keyed by ElementId: changing input order does not change identity.
    q.elementDensities={{101,0.4}}; e.sensitivities={{101,-1.0}}; assert(validate(e,q,p));
    FakeEvaluator solver;
    EvaluatorSession session(solver);
    q.elementDensities={{101,0.5}}; q.designRevision=10; q.iteration=5;
    auto beforeInit = session.evaluate(q, p);
    assert(!beforeInit.successful && !beforeInit.validation.ok());
    assert(session.initialize(p));
    assert(session.initialized());
    auto exchange = session.evaluate(q, p);
    assert(exchange.successful && exchange.validation.ok());
    solver.stale = true;
    auto stale = session.evaluate(q, p);
    assert(!stale.successful && !stale.validation.ok());
    solver.stale = false;
    auto changedProblem = p;
    changedProblem.problemRevision += 1;
    auto changed = session.evaluate(q, changedProblem);
    assert(!changed.successful && !changed.validation.ok());
    assert(!session.initialized());
    assert(session.initialize(changedProblem));
    session.requestCancel();
    session.reset();
    assert(!session.initialized());
    return 0;
}
