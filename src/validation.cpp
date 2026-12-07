#include "simp/data/validation.hpp"
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace simp::data {
namespace {
void issue(ValidationReport& r, const char* code, const std::string& msg) { r.issues.push_back({code, msg}); }
bool finite(double x) { return std::isfinite(x); }
bool versionSupported(ContractVersion v) { return v.major == 1 && v.minor <= 0; }
}

ValidationReport validate(const OptimizationProblem& p) {
    ValidationReport r;
    if (!versionSupported(p.contractVersion)) issue(r,"version.unsupported","Unsupported contract version.");
    if (p.problemUid.empty()) issue(r,"problem.uid.empty","problemUid must not be empty.");
    if (p.mesh.meshUid.empty()) issue(r,"mesh.uid.empty","meshUid must not be empty.");
    if (p.mesh.nodes.empty()) issue(r,"mesh.nodes.empty","Mesh must contain nodes.");
    if (p.mesh.elements.empty()) issue(r,"mesh.elements.empty","Mesh must contain elements.");
    std::unordered_set<NodeId> nodes;
    for (const auto& n : p.mesh.nodes) {
        if (n.id == 0 || !nodes.insert(n.id).second) issue(r,"mesh.node.id","Node IDs must be nonzero and unique.");
        if (!finite(n.position.x)||!finite(n.position.y)||!finite(n.position.z)) issue(r,"mesh.node.coordinate","Node coordinates must be finite.");
    }
    std::unordered_set<MaterialId> materials;
    for (const auto& m : p.materials) {
        if (m.id == 0 || !materials.insert(m.id).second) issue(r,"material.id","Material IDs must be nonzero and unique.");
        if (!(finite(m.youngModulus)&&m.youngModulus>0.0)) issue(r,"material.young","Young modulus must be finite and positive.");
        if (!(finite(m.poissonRatio)&&m.poissonRatio>-1.0&&m.poissonRatio<0.5)) issue(r,"material.poisson","Poisson ratio must be in (-1, 0.5).");
        if (!(finite(m.density)&&m.density>=0.0)) issue(r,"material.density","Material density must be finite and nonnegative.");
    }
    std::unordered_set<RegionId> regions;
    std::unordered_map<RegionId, ElementRole> regionRoles;
    for (const auto& region : p.designDomain.regions) {
        if (region.id==0 || !regions.insert(region.id).second) issue(r,"region.id","Region IDs must be nonzero and unique.");
        regionRoles.emplace(region.id, region.role);
    }
    std::unordered_set<ElementId> elements;
    for (const auto& e : p.mesh.elements) {
        if (e.id==0 || !elements.insert(e.id).second) issue(r,"mesh.element.id","Element IDs must be nonzero and unique.");
        if (e.connectivity.empty()) issue(r,"mesh.element.connectivity.empty","Element connectivity must not be empty.");
        for (NodeId id : e.connectivity) if (nodes.find(id)==nodes.end()) issue(r,"mesh.element.node.missing","Element references an unknown NodeId.");
        if (!(finite(e.physicalVolume)&&e.physicalVolume>0.0)) issue(r,"mesh.element.volume","Element physicalVolume must be finite and positive.");
        const auto regionIt = regionRoles.find(e.regionId);
        if (regionIt==regionRoles.end()) issue(r,"mesh.element.region","Element references an unknown region.");
        else if (regionIt->second != e.role) issue(r,"mesh.element.role.mismatch","Element role differs from its region role.");
        if (materials.find(e.materialId)==materials.end()) issue(r,"mesh.element.material","Element references an unknown material.");
    }
    const auto& s=p.settings;
    if (!(finite(s.densityMinimum)&&finite(s.densityMaximum)&&s.densityMinimum>=0.0&&s.densityMaximum<=1.0&&s.densityMinimum<s.densityMaximum)) issue(r,"settings.density.bounds","Density bounds must satisfy 0 <= min < max <= 1.");
    if (!(finite(s.moveLimit)&&s.moveLimit>0.0&&s.moveLimit<=1.0)) issue(r,"settings.move.limit","Move limit must be in (0,1].");
    if (!(finite(s.convergenceTolerance)&&s.convergenceTolerance>0.0)) issue(r,"settings.tolerance","Convergence tolerance must be positive.");
    if (!(finite(s.filterRadius)&&s.filterRadius>=0.0)) issue(r,"settings.filter.radius","Filter radius must be nonnegative.");
    if (s.densityFilterEnabled && s.filterRadius <= 0.0) issue(r,"settings.filter.radius.required","Enabled filtering requires a strictly positive filter radius.");
    if (!(finite(p.designDomain.targetVolumeFraction)&&p.designDomain.targetVolumeFraction>0.0&&p.designDomain.targetVolumeFraction<=1.0)) issue(r,"domain.volume.fraction","Target volume fraction must be in (0,1].");
    if (!(finite(p.materialLaw.penalization)&&p.materialLaw.penalization>=1.0)) issue(r,"simp.penalization","SIMP penalization must be >= 1.");
    if (!(finite(p.materialLaw.minimumStiffnessRatio)&&p.materialLaw.minimumStiffnessRatio>0.0&&p.materialLaw.minimumStiffnessRatio<1.0)) issue(r,"simp.minimum.stiffness","Minimum stiffness ratio must be in (0,1).");
    if (s.maximumIterations==0) issue(r,"settings.iterations","maximumIterations must be greater than zero.");
    return r;
}

ValidationReport validate(const EvaluationRequest& q, const OptimizationProblem& p) {
    ValidationReport r;
    if (!versionSupported(q.contractVersion)) issue(r,"version.unsupported","Unsupported request contract version.");
    if (q.problemUid!=p.problemUid || q.problemRevision!=p.problemRevision) issue(r,"request.problem.revision","Request does not identify this problem revision.");
    if (q.elementDensities.empty()) issue(r,"request.densities.empty","Request contains no element densities.");
    std::unordered_set<ElementId> expected, seen;
    for (const auto& e:p.mesh.elements) if(e.role==ElementRole::Design) expected.insert(e.id);
    for (const auto& d:q.elementDensities) {
        if (!seen.insert(d.first).second) issue(r,"request.density.duplicate","Duplicate ElementId in density request.");
        if (expected.find(d.first)==expected.end()) issue(r,"request.density.element","Density supplied for an unknown or non-design element.");
        if (!finite(d.second)||d.second<p.settings.densityMinimum-1e-12||d.second>p.settings.densityMaximum+1e-12) issue(r,"request.density.range","Density is outside configured bounds or non-finite.");
    }
    if(seen.size()!=expected.size()) issue(r,"request.density.missing","Request must contain exactly one density for each design element.");
    return r;
}

ValidationReport validate(const FEMEvaluation& e, const EvaluationRequest& q, const OptimizationProblem& p) {
    ValidationReport r;
    if (!versionSupported(e.contractVersion)) issue(r,"version.unsupported","Unsupported evaluation contract version.");
    if(e.problemUid!=q.problemUid||e.problemRevision!=q.problemRevision||e.evaluatedDesignRevision!=q.designRevision||e.iteration!=q.iteration)
        issue(r,"evaluation.revision.mismatch","FEM evaluation does not correspond to the requested problem/design revision and iteration.");
    if(!e.successful) issue(r,"evaluation.failed",e.diagnostic.empty()?"FEM evaluation failed.":e.diagnostic);
    std::unordered_set<ElementId> expected,seen;
    for(const auto& d:q.elementDensities) expected.insert(d.first);
    for(const auto& s:e.sensitivities) {
        if(!seen.insert(s.elementId).second) issue(r,"sensitivity.duplicate","Duplicate sensitivity ElementId.");
        if(expected.find(s.elementId)==expected.end()) issue(r,"sensitivity.element","Sensitivity references an element not present in the design request.");
        if(!finite(s.dCompliance_dDensity)) issue(r,"sensitivity.nonfinite","Sensitivity must be finite.");
    }
    if(seen.size()!=expected.size()) issue(r,"sensitivity.missing","Exactly one compliance sensitivity is required for every design element.");
    bool compliance=false;
    for(const auto& v:e.responses) { if(!finite(v.value)) issue(r,"response.nonfinite","Response values must be finite."); if(v.kind==ResponseKind::Compliance) compliance=true; }
    if(!compliance) issue(r,"response.compliance.missing","A compliance response is required by the baseline SIMP contract.");
    for(const auto& c:e.constraints) if(!finite(c.value)||!finite(c.limit)) issue(r,"constraint.nonfinite","Constraint values and limits must be finite.");
    (void)p;
    return r;
}

ValidationReport validate(const OptimizationResult& x, const OptimizationProblem& p) {
    ValidationReport r;
    if(!versionSupported(x.contractVersion)) issue(r,"version.unsupported","Unsupported result contract version.");
    if(x.problemUid!=p.problemUid||x.problemRevision!=p.problemRevision) issue(r,"result.problem.revision","Result belongs to a different problem revision.");
    std::unordered_set<ElementId> expected,seen;
    for(const auto& e:p.mesh.elements) if(e.role==ElementRole::Design) expected.insert(e.id);
    for(const auto& d:x.densities) {
        if(!seen.insert(d.elementId).second) issue(r,"result.density.duplicate","Duplicate result density ElementId.");
        if(expected.find(d.elementId)==expected.end()) issue(r,"result.density.element","Result contains an unknown or non-design ElementId.");
        if(!finite(d.density)||d.density<p.settings.densityMinimum-1e-12||d.density>p.settings.densityMaximum+1e-12) issue(r,"result.density.range","Result density outside configured bounds.");
    }
    if(seen.size()!=expected.size()) issue(r,"result.density.missing","Result must contain exactly one density for every design element.");
    if(!finite(x.achievedVolumeFraction)||x.achievedVolumeFraction<0.0||x.achievedVolumeFraction>1.0) issue(r,"result.volume.fraction","Achieved volume fraction must be in [0,1].");
    return r;
}
} // namespace simp::data
