#pragma once

#include "Diagnostic.hpp"
#include <cstddef>
#include <functional>
#include <vector>

namespace Sharp::Scripting {

class DiagnosticEngine {
public:
    // Callback chamado a cada Report — o editor usa para mandar
    // o erro pro Console & Logs em tempo real.
    using Sink = std::function<void(const Diagnostic&)>;

    void SetSink(Sink sink);

    void Report(const Diagnostic& diag);
    void ReportError(const SourceLocation& loc, std::string message);
    void ReportWarning(const SourceLocation& loc, std::string message);
    void ReportInfo(const SourceLocation& loc, std::string message);

    bool HasErrors() const noexcept;
    bool HasFatal()  const noexcept;
    std::size_t ErrorCount()   const noexcept;
    std::size_t WarningCount() const noexcept;

    const std::vector<Diagnostic>& All() const noexcept { return m_diagnostics; }
    void Clear();

private:
    std::vector<Diagnostic> m_diagnostics;
    Sink m_sink;
};

} // namespace Sharp::Scripting
