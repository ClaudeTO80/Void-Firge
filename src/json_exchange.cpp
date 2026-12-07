#include <voidforge/json/exchange.hpp>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace voidforge::json {
namespace {
FileOperationResult writeText(const std::filesystem::path& path, const std::string& text) {
    FileOperationResult result;
    if (path.empty()) { result.error = "output path is empty"; return result; }
    auto temporary = path;
    temporary += ".tmp";
    try {
        if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            if (!out) { result.error = "cannot open temporary output file: " + temporary.string(); return result; }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.flush();
            if (!out) { result.error = "failed while writing temporary output file"; out.close(); std::filesystem::remove(temporary); return result; }
        }
#ifdef _WIN32
        // Replace atomically when possible. MOVEFILE_WRITE_THROUGH flushes the
        // rename to disk before returning. Nothing is deleted beforehand, so a
        // failed commit leaves the previous destination intact.
        const bool committed = MoveFileExW(temporary.c_str(), path.c_str(),
                                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        if (!committed) {
            result.error = "cannot commit output file (MoveFileExW failed, error " +
                           std::to_string(GetLastError()) + ")";
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return result;
        }
#else
        // POSIX rename() replaces the destination atomically. No pre-delete is
        // needed, and a failure must not remove the existing file.
        std::error_code ec;
        std::filesystem::rename(temporary, path, ec);
        if (ec) {
            result.error = "cannot commit output file: " + ec.message();
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return result;
        }
#endif
        result.successful = true;
    } catch (const std::exception& e) {
        result.error = e.what();
        std::error_code ignored; std::filesystem::remove(temporary, ignored);
    }
    return result;
}
std::string readText(const std::filesystem::path& path, std::uintmax_t maxBytes, std::string& error) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) { error = "cannot inspect input file: " + ec.message(); return {}; }
    if (size > maxBytes) { error = "input file exceeds configured size limit"; return {}; }
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "cannot open input file: " + path.string(); return {}; }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!in.eof() && in.fail()) { error = "failed while reading input file"; return {}; }
    return text;
}
template<class T, class Decoder>
DecodeResult<T> readDecoded(const std::filesystem::path& path, std::uintmax_t maxBytes, Decoder decoder) {
    std::string error;
    auto text = readText(path, maxBytes, error);
    if (!error.empty()) { DecodeResult<T> r; r.error = std::move(error); return r; }
    return decoder(text);
}
template<class T> FileOperationResult writeEncoded(const std::filesystem::path& p, const T& value) {
    try { return writeText(p, encode(value)); }
    catch (const std::exception& e) { return {false, e.what()}; }
}
}
FileOperationResult writeProblemFile(const std::filesystem::path& p, const data::OptimizationProblem& v) { return writeEncoded(p,v); }
FileOperationResult writeRequestFile(const std::filesystem::path& p, const data::EvaluationRequest& v) { return writeEncoded(p,v); }
FileOperationResult writeEvaluationFile(const std::filesystem::path& p, const data::FEMEvaluation& v) { return writeEncoded(p,v); }
FileOperationResult writeResultFile(const std::filesystem::path& p, const data::OptimizationResult& v) { return writeEncoded(p,v); }
DecodeResult<data::OptimizationProblem> readProblemFile(const std::filesystem::path& p, std::uintmax_t m) { return readDecoded<data::OptimizationProblem>(p,m,decodeOptimizationProblem); }
DecodeResult<data::EvaluationRequest> readRequestFile(const std::filesystem::path& p, std::uintmax_t m) { return readDecoded<data::EvaluationRequest>(p,m,decodeEvaluationRequest); }
DecodeResult<data::FEMEvaluation> readEvaluationFile(const std::filesystem::path& p, std::uintmax_t m) { return readDecoded<data::FEMEvaluation>(p,m,decodeFEMEvaluation); }
DecodeResult<data::OptimizationResult> readResultFile(const std::filesystem::path& p, std::uintmax_t m) { return readDecoded<data::OptimizationResult>(p,m,decodeOptimizationResult); }
FileOperationResult writeCheckpoint(const std::filesystem::path& p, const data::OptimizationResult& r, const data::OptimizationProblem& problem) {
    const auto report = data::validate(r, problem);
    if (!report.ok()) return {false, "checkpoint validation failed: " + report.issues.front().message};
    return writeResultFile(p, r);
}
DecodeResult<data::OptimizationResult> readCheckpoint(const std::filesystem::path& p, const data::OptimizationProblem& problem, std::uintmax_t maxBytes) {
    auto result = readResultFile(p, maxBytes);
    if (!result) return result;
    if (result.value.problemUid != problem.problemUid || result.value.problemRevision != problem.problemRevision) {
        result.successful = false; result.error = "checkpoint belongs to a different problem UID/revision"; return result;
    }
    const auto report = data::validate(result.value, problem);
    if (!report.ok()) { result.successful = false; result.error = "checkpoint validation failed: " + report.issues.front().message; }
    return result;
}
} // namespace voidforge::json
