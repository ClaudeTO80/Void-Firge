// Minimal external consumer: links the installed VoidForge targets and uses
// the optimizer and the JSON codec. Exits 0 when both are usable.
#include <voidforge/json/codec.hpp>
#include <voidforge/optimization/optimizer.hpp>
#include <voidforge/version.hpp>
#include <cstdio>

int main() {
    voidforge::optimization::SimpOptimizer optimizer;
    const bool uninitialized = !optimizer.initialized();
    const auto empty = voidforge::json::decodeOptimizationProblem("{}");
    std::printf("VoidForge %s, uninitialized=%d, decode-rejects-empty=%d\n",
                VOIDFORGE_VERSION_STRING, uninitialized, !empty.successful);
    return uninitialized && !empty.successful ? 0 : 1;
}
