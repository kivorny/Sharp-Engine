#include "DiagnosticEngine.hpp"
#include <algorithm>
#include <utility>

namespace Sharp::Scripting {

void DiagnosticEngine::SetSink(Sink sink) {
    m_sink = std::move(sink);
}

void DiagnosticEngine::Report(const Diagnostic& diag) {
    m_diagnostics.push_back(diag);
    if (m_sink) {
        m_sink(diag);
    }
}

void DiagnosticEngine::ReportError(const SourceLocation& loc, std::string message) {
    Report(Diagnostic(Severity::Error, std::move(message), loc));
}

void DiagnosticEngine::ReportWarning(const SourceLocation& loc, std::string message) {
    Report(Diagnostic(Severity::Warning, std::move(message), loc));
}

void DiagnosticEngine::ReportInfo(const SourceLocation& loc, std::string message) {
    Report(Diagnostic(Severity::Info, std::move(message), loc));
}

bool DiagnosticEngine::HasErrors() const noexcept {
    return std::any_of(m_diagnostics.begin(), m_diagnostics.end(),
        [](const Diagnostic& d) {
            return d.SeverityLevel == Severity::Error ||
                   d.SeverityLevel == Severity::Fatal;
        });
}

bool DiagnosticEngine::HasFatal() const noexcept {
    return std::any_of(m_diagnostics.begin(), m_diagnostics.end(),
        [](const Diagnostic& d) { return d.SeverityLevel == Severity::Fatal; });
}

std::size_t DiagnosticEngine::ErrorCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        m_diagnostics.begin(), m_diagnostics.end(),
        [](const Diagnostic& d) {
            return d.SeverityLevel == Severity::Error ||
                   d.SeverityLevel == Severity::Fatal;
        }));
}

std::size_t DiagnosticEngine::WarningCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        m_diagnostics.begin(), m_diagnostics.end(),
        [](const Diagnostic& d) { return d.SeverityLevel == Severity::Warning; }));
}

void DiagnosticEngine::Clear() {
    m_diagnostics.clear();
}

} // namespace Sharp::Scripting
