/// @file exchange.hpp
/// @brief Typed file operations for the JSON exchange documents.

#pragma once

#include <voidforge/json/codec.hpp>
#include <voidforge/export.hpp>
#include <cstdint>
#include <filesystem>
#include <string>

namespace voidforge::json {

/// @brief Outcome of a file write.
struct FileOperationResult {
    bool successful{false};  ///< True when the file was committed.
    std::string error;       ///< Failure description; empty on success.
    explicit operator bool() const noexcept { return successful; }
};

/// @name File writes
/// Each write stages the document in a sibling `<path>.tmp` file and commits it by
/// rename. The destination is replaced atomically on POSIX systems and with
/// MoveFileExW(MOVEFILE_REPLACE_EXISTING) on Windows. A failed write never deletes
/// the existing destination. Use one writer per destination path.
/// @{
VOIDFORGE_JSON_API FileOperationResult writeProblemFile(const std::filesystem::path&, const data::OptimizationProblem&);
VOIDFORGE_JSON_API FileOperationResult writeRequestFile(const std::filesystem::path&, const data::EvaluationRequest&);
VOIDFORGE_JSON_API FileOperationResult writeEvaluationFile(const std::filesystem::path&, const data::FEMEvaluation&);
VOIDFORGE_JSON_API FileOperationResult writeResultFile(const std::filesystem::path&, const data::OptimizationResult&);
/// @}

/// @name File reads
/// Reads reject files larger than maxBytes before parsing (default 256 MiB).
/// @{
VOIDFORGE_JSON_API DecodeResult<data::OptimizationProblem> readProblemFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
VOIDFORGE_JSON_API DecodeResult<data::EvaluationRequest> readRequestFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
VOIDFORGE_JSON_API DecodeResult<data::FEMEvaluation> readEvaluationFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
VOIDFORGE_JSON_API DecodeResult<data::OptimizationResult> readResultFile(const std::filesystem::path&, std::uintmax_t maxBytes = 256u * 1024u * 1024u);
/// @}

/// @name Checkpoints
/// A checkpoint is a persisted OptimizationResult bound to a problem UID and revision.
/// writeCheckpoint() validates the result against the problem before writing.
/// readCheckpoint() rejects a checkpoint for another problem. To resume, pass the
/// read result to voidforge::optimization::checkpointFromResult() and then to
/// SimpOptimizer::restore(). The file does not store the optimizer's internal state.
/// @{
/// @brief Writes a checkpoint after validating the result against the problem.
VOIDFORGE_JSON_API FileOperationResult writeCheckpoint(const std::filesystem::path&,
                                    const data::OptimizationResult&,
                                    const data::OptimizationProblem&);
/// @brief Reads a checkpoint and checks its problem identity and validity.
VOIDFORGE_JSON_API DecodeResult<data::OptimizationResult> readCheckpoint(
    const std::filesystem::path&, const data::OptimizationProblem&,
    std::uintmax_t maxBytes = 256u * 1024u * 1024u);
/// @}

} // namespace voidforge::json
