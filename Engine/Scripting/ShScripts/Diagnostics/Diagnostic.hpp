#pragma once

#include "SourceLocation.hpp"
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Sharp::Scripting {

enum class Severity {
    Info,
    Warning,
    Error,
    Fatal
};

struct Diagnostic {
    Severity SeverityLevel = Severity::Error;
    std::string Message;
    SourceLocation Location;

    Diagnostic() = default;
    Diagnostic(Severity sev, std::string msg, SourceLocation loc)
        : SeverityLevel(sev),
          Message(std::move(msg)),
          Location(std::move(loc)) {}

    std::string Format() const {
        const char* prefix = "error";
        switch (SeverityLevel) {
            case Severity::Info:    prefix = "info";    break;
            case Severity::Warning: prefix = "warning"; break;
            case Severity::Error:   prefix = "error";   break;
            case Severity::Fatal:   prefix = "fatal";   break;
        }
        return std::string(prefix) + " [" + Location.ToString() + "]: " + Message;
    }
};

// Exceção lançada pelo Evaluator quando algo falha em runtime
// (divisão por zero, variável inexistente, tipo errado, etc.)
class RuntimeError : public std::runtime_error {
public:
    RuntimeError(SourceLocation loc, std::string message)
        : std::runtime_error(message), m_location(std::move(loc)) {}

    const SourceLocation& Location() const noexcept { return m_location; }
    void AddFrame(std::string functionName, SourceLocation callLocation) {
        m_stackTrace.emplace_back(std::move(functionName), std::move(callLocation));
    }
    const std::vector<std::pair<std::string, SourceLocation>>& StackTrace() const noexcept {
        return m_stackTrace;
    }

private:
    SourceLocation m_location;
    std::vector<std::pair<std::string, SourceLocation>> m_stackTrace;
};

} // namespace Sharp::Scripting
