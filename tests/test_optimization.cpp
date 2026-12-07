#include <voidforge/optimization/optimizer.hpp>
#include <cassert>
#include <cmath>
using namespace simp::data;
using voidforge::optimization::SimpOptimizer;

static OptimizationProblem makeProblem() {
    OptimizationProblem p; p.problemUid="simp-oc-test"; p.problemRevision=1;
    p.mesh.meshUid="mesh-1"; p.mesh.revision=1;
    p.materials={{1,"Aluminium",70.0e9,0.33,2700.0}};
    p.designDomain.regions={{1,"Design",ElementRole::Design}};
    p.designDomain.targetVolumeFraction=0.5;
    p.settings.filterRadius=0.0; p.settings.moveLimit=0.2;
    p.mesh.nodes={{10,{0,0,0}},{20,{1,0,0}},{30,{0,1,0}},{40,{0,0,1}},
                  {50,{2,0,0}},{60,{2,1,0}}};
    p.mesh.elements={{100,ElementTopology::Tet4,{10,20,30,40},1.0,1,1,ElementRole::Design},
                     {200,ElementTopology::Tet4,{20,50,60,40},1.0,1,1,ElementRole::Design}};
    return p;
}
int main() {
    auto p=makeProblem(); SimpOptimizer optimizer;
    assert(optimizer.initialize(p));
    auto req=optimizer.request();
    assert(req.elementDensities.size()==2 && req.elementDensities[0].second==0.5);
    const double e0=optimizer.effectiveYoungModulus(100);
    assert(e0>0.0 && e0<70.0e9);
    FEMEvaluation fem; fem.problemUid=req.problemUid; fem.problemRevision=req.problemRevision;
    fem.evaluatedDesignRevision=req.designRevision; fem.iteration=req.iteration; fem.successful=true;
    fem.responses={{ResponseKind::Compliance,"compliance",123.0,"J"}};
    fem.sensitivities={{100,-1.0},{200,-4.0}};
    auto step=optimizer.update(fem);
    assert(step.successful);
    assert(step.result.iterations==1);
    assert(step.result.densities.size()==2);
    assert(optimizer.density(200)>optimizer.density(100));
    assert(std::abs(step.achievedVolumeFraction-0.5)<1.0e-6);
    auto bad=fem; bad.evaluatedDesignRevision=999;
    assert(!optimizer.update(bad).successful);

    const auto saved = optimizer.checkpoint();
    SimpOptimizer resumed;
    assert(resumed.restore(p, saved));
    assert(resumed.result().iterations == optimizer.result().iterations);
    assert(resumed.result().designRevision == optimizer.result().designRevision);
    assert(std::abs(resumed.density(100) - optimizer.density(100)) < 1.0e-14);
    assert(std::abs(resumed.density(200) - optimizer.density(200)) < 1.0e-14);

    auto stale = saved;
    stale.meshRevision += 1;
    SimpOptimizer rejected;
    assert(!rejected.restore(p, stale));

    // Exercise the accelerated spatial filter with a radius spanning the
    // neighbouring tetrahedra. The result must remain finite and volume-feasible.
    auto filteredProblem = makeProblem();
    filteredProblem.settings.filterRadius = 1.1;
    SimpOptimizer filteredOptimizer;
    assert(filteredOptimizer.initialize(filteredProblem));
    auto filteredRequest = filteredOptimizer.request();
    FEMEvaluation filteredFem;
    filteredFem.problemUid = filteredRequest.problemUid;
    filteredFem.problemRevision = filteredRequest.problemRevision;
    filteredFem.evaluatedDesignRevision = filteredRequest.designRevision;
    filteredFem.iteration = filteredRequest.iteration;
    filteredFem.successful = true;
    filteredFem.responses = {{ResponseKind::Compliance,"compliance",123.0,"J"}};
    filteredFem.sensitivities = {{100,-1.0},{200,-4.0}};
    const auto filteredStep = filteredOptimizer.update(filteredFem);
    assert(filteredStep.successful);
    assert(std::isfinite(filteredStep.result.densities[0].density));
    assert(std::isfinite(filteredStep.result.densities[1].density));
    assert(std::abs(filteredStep.achievedVolumeFraction-0.5)<1.0e-6);
    assert(std::abs(filteredOptimizer.density(100)-optimizer.density(100))>1.0e-8);

    // Density filtering separates design variables from physical FEM densities.
    auto densityProblem = makeProblem();
    densityProblem.settings.filterRadius = 1.1;
    densityProblem.settings.densityFilterEnabled = true;
    densityProblem.settings.sensitivityFilterEnabled = false;
    SimpOptimizer densityOptimizer;
    assert(densityOptimizer.initialize(densityProblem));
    auto densityRequest = densityOptimizer.request();
    FEMEvaluation densityFem;
    densityFem.problemUid=densityRequest.problemUid;
    densityFem.problemRevision=densityRequest.problemRevision;
    densityFem.evaluatedDesignRevision=densityRequest.designRevision;
    densityFem.iteration=densityRequest.iteration;
    densityFem.successful=true;
    densityFem.responses={{ResponseKind::Compliance,"compliance",123.0,"J"}};
    densityFem.sensitivities={{100,-1.0},{200,-4.0}};
    assert(densityOptimizer.update(densityFem).successful);
    const auto physicalRequest=densityOptimizer.request();
    assert(physicalRequest.elementDensities.size()==2);
    assert(std::abs(physicalRequest.elementDensities[0].second-densityOptimizer.density(100))>1.0e-8);
    assert(std::abs(physicalRequest.elementDensities[1].second-densityOptimizer.density(200))>1.0e-8);
    assert(std::abs(densityOptimizer.result().densities[0].density-densityOptimizer.density(100))<1.0e-14);
    auto unequalProblem = densityProblem;
    unequalProblem.mesh.elements[1].physicalVolume = 2.0;
    SimpOptimizer unequalOptimizer;
    assert(unequalOptimizer.initialize(unequalProblem));
    auto unequalRequest=unequalOptimizer.request();
    FEMEvaluation unequalFem=densityFem;
    unequalFem.problemUid=unequalRequest.problemUid;
    unequalFem.problemRevision=unequalRequest.problemRevision;
    unequalFem.evaluatedDesignRevision=unequalRequest.designRevision;
    unequalFem.iteration=unequalRequest.iteration;
    const auto unequalStep=unequalOptimizer.update(unequalFem);
    assert(unequalStep.successful);
    assert(std::abs(unequalStep.achievedVolumeFraction-0.5)<1.0e-6);
    SimpOptimizer unequalResumed;
    assert(unequalResumed.restore(unequalProblem,unequalOptimizer.checkpoint()));
    return 0;
}
