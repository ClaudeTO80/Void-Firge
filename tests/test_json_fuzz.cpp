/// @file test_json_fuzz.cpp
/// @brief Deterministic mutation test for the JSON decoders.
///
/// Starts from valid documents, applies pseudo-random mutations (byte edits,
/// deletions, insertions, truncations) and checks three properties:
///   - no decoder throws or crashes; errors are reported through DecodeResult;
///   - an accepted document re-encodes to a fixed point (encode(decode(x)) is stable);
///   - the run is reproducible: the seed is fixed.
/// Run under AddressSanitizer and UndefinedBehaviorSanitizer for full value.

#include <voidforge/json/codec.hpp>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace simp::data;
namespace json = voidforge::json;

namespace {

/// Small deterministic generator (xorshift64*), independent of the standard library.
struct Rng {
    std::uint64_t state;
    std::uint64_t next() {
        state ^= state >> 12; state ^= state << 25; state ^= state >> 27;
        return state * UINT64_C(2685821657736338717);
    }
    std::size_t below(std::size_t n) { return n == 0 ? 0 : static_cast<std::size_t>(next() % n); }
};

std::string mutate(const std::string& input, Rng& rng) {
    static const std::string alphabet = "{}[],:\"\\0123456789-+.eEtrufalsn \t\n\xc3\xa9";
    std::string s = input;
    const std::size_t operations = 1 + rng.below(4);
    for (std::size_t op = 0; op < operations && !s.empty(); ++op) {
        switch (rng.below(5)) {
            case 0: s[rng.below(s.size())] = alphabet[rng.below(alphabet.size())]; break;
            case 1: s.erase(rng.below(s.size()), 1 + rng.below(8)); break;
            case 2: s.insert(rng.below(s.size() + 1), 1, alphabet[rng.below(alphabet.size())]); break;
            case 3: s.resize(rng.below(s.size() + 1)); break;
            default: s[rng.below(s.size())] ^= static_cast<char>(1u << rng.below(8)); break;
        }
    }
    return s;
}

OptimizationProblem sampleProblem() {
    OptimizationProblem p;
    p.problemUid = "fuzz-problem";
    p.problemRevision = 7;
    p.mesh.meshUid = "fuzz-mesh";
    p.mesh.revision = 2;
    p.materials = {{1, "Steel \"S235\"", 210.0e9, 0.3, 7850.0}};
    p.designDomain.regions = {{1, "Design", ElementRole::Design}};
    p.designDomain.targetVolumeFraction = 0.4;
    p.settings.filterRadius = 1.5;
    p.settings.densityFilterEnabled = true;
    p.mesh.nodes = {{1, {0, 0, 0}}, {2, {1, 0, 0}}, {3, {0, 1, 0}}, {4, {0, 0, 1}}};
    p.mesh.elements = {{100, ElementTopology::Tet4, {1, 2, 3, 4}, 0.5, 1, 1, ElementRole::Design}};
    return p;
}

/// Decodes a mutated document of one type and checks the properties above.
/// Returns true when the document was accepted.
template <class T, class Decode, class Encode>
bool exercise(const std::string& document, Decode decode, Encode encode) {
    // Must not throw; the decoder reports errors through DecodeResult.
    auto decoded = decode(document);
    if (!decoded) {
        assert(!decoded.error.empty());
        return false;
    }
    const std::string first = encode(decoded.value);
    auto again = decode(first);
    assert(again.successful);
    assert(encode(again.value) == first);
    return true;
}

} // namespace

int main() {
    const auto problem = sampleProblem();
    EvaluationRequest request;
    request.problemUid = problem.problemUid;
    request.problemRevision = problem.problemRevision;
    request.designRevision = 3;
    request.iteration = 9;
    request.elementDensities = {{100, 0.25}};
    FEMEvaluation evaluation;
    evaluation.problemUid = problem.problemUid;
    evaluation.problemRevision = problem.problemRevision;
    evaluation.evaluatedDesignRevision = 3;
    evaluation.iteration = 9;
    evaluation.successful = true;
    evaluation.responses = {{ResponseKind::Compliance, "c", 12.5, "J"}};
    evaluation.sensitivities = {{100, -0.75}};
    OptimizationResult result;
    result.problemUid = problem.problemUid;
    result.problemRevision = problem.problemRevision;
    result.designRevision = 3;
    result.iterations = 9;
    result.densities = {{100, 0.4}};
    result.achievedVolumeFraction = 0.4;

    const std::vector<std::string> seeds = {
        json::encode(problem), json::encode(request), json::encode(evaluation), json::encode(result)};
    Rng rng{UINT64_C(0x9e3779b97f4a7c15)};
    const std::size_t iterationsPerSeed = 5000;
    std::size_t accepted = 0, attempts = 0;

    for (std::size_t s = 0; s < seeds.size(); ++s) {
        for (std::size_t i = 0; i < iterationsPerSeed; ++i) {
            const std::string doc = mutate(seeds[s], rng);
            ++attempts;
            switch (s) {
                case 0: accepted += exercise<OptimizationProblem>(doc, json::decodeOptimizationProblem, [](const OptimizationProblem& v) { return json::encode(v); }); break;
                case 1: accepted += exercise<EvaluationRequest>(doc, json::decodeEvaluationRequest, [](const EvaluationRequest& v) { return json::encode(v); }); break;
                case 2: accepted += exercise<FEMEvaluation>(doc, json::decodeFEMEvaluation, [](const FEMEvaluation& v) { return json::encode(v); }); break;
                default: accepted += exercise<OptimizationResult>(doc, json::decodeOptimizationResult, [](const OptimizationResult& v) { return json::encode(v); }); break;
            }
        }
    }
    // The unmodified seeds must be accepted.
    assert(json::decodeOptimizationProblem(seeds[0]).successful);
    assert(json::decodeEvaluationRequest(seeds[1]).successful);
    assert(json::decodeFEMEvaluation(seeds[2]).successful);
    assert(json::decodeOptimizationResult(seeds[3]).successful);

    std::printf("json fuzz: %zu mutated documents, %zu accepted, no crashes\n", attempts, accepted);
    return 0;
}
