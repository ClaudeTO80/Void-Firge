#pragma once

#include <voidforge/json/codec.hpp>
#include <filesystem>
#include <string>

namespace voidforge::json {

struct FileOperationResult {
    bool successful{false};
    std::string error;
    explicit operator bool() const noexcept { return successful; }
};

// File exchange is deliberately separate from the in-process data contract.
// Writes use a sibling temporary file followed by rename (single writer per path).
FileOperationResult writeProblemFile(const std::filesystem::path&, const data::OptimizationProblem&);
FileOperationResult writeRequestFile(const std::filesystem::path&, const data::EvaluationRequest&);
FileOperationResult writeEvaluationFile(const std::filesystem::path&, const data::FEMEvaluation&);
FileOperationResult writeResultFile(const std::filesystem::path&, const data::OptimizationResult&);

DecodeResult<data::OptimizationProblem> readProblemFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
DecodeResult<data::EvaluationRequest> readRequestFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
DecodeResult<data::FEMEvaluation> readEvaluationFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
DecodeResult<data::OptimizationResult> readResultFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);

// A checkpoint is an OptimizationResult tied to the exact problem UID/revision.
// Resume is rejected if the supplied problem has changed.
FileOperationResult writeCheckpoint(const std::filesystem::path&,
                                    const data::OptimizationResult&,
                                    const data::OptimizationProblem&);
DecodeResult<data::OptimizationResult> readCheckpoint(
    const std::filesystem::path&, const data::OptimizationProblem&,
    std::uintmax_t maxBytes = 256u * 1024u * 1024u);

} // namespace voidforge::json
