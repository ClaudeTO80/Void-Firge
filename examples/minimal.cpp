#include <simp/data/contract.hpp>
#include <iostream>

int main() {
    using namespace simp::data;
    OptimizationProblem p;
    p.problemUid="cantilever-demo"; p.problemRevision=1; p.mesh.meshUid="mesh-001"; p.mesh.revision=1;
    p.materials.push_back({1,"Steel",210e9,0.3,7850.0});
    p.designDomain.regions.push_back({1,"Design",ElementRole::Design});
    p.mesh.nodes={ {10,{0,0,0}}, {20,{1,0,0}}, {30,{0,1,0}}, {40,{0,0,1}} };
    p.mesh.elements.push_back({100,ElementTopology::Tet4,{10,20,30,40},1.0/6.0,1,1,ElementRole::Design});
    const auto report=validate(p);
    if(!report) { for(const auto& e:report.issues) std::cerr<<e.code<<": "<<e.message<<'\n'; return 1; }
    EvaluationRequest request; request.problemUid=p.problemUid; request.problemRevision=p.problemRevision;
    request.designRevision=1; request.iteration=0; request.elementDensities={{100,1.0}};
    const auto requestReport=validate(request,p);
    std::cout << "Problem valid: " << std::boolalpha << report.ok() << "\n"
              << "Request valid: " << requestReport.ok() << "\n"
              << "Design element ID: " << request.elementDensities.front().first << "\n";
    return requestReport ? 0 : 1;
}
