#pragma once

#include "../Diagnostics/DiagnosticEngine.hpp"
#include "../Evaluator/Environment.hpp"
#include "../AST/Stmt.hpp"
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace Sharp::Scripting {

class ShRuntime {
public:
    using Output = std::function<void(const std::string&)>;

    ShRuntime();
    ~ShRuntime();
    ShRuntime(const ShRuntime&) = delete;
    ShRuntime& operator=(const ShRuntime&) = delete;
    ShRuntime(ShRuntime&&) = delete;
    ShRuntime& operator=(ShRuntime&&) = delete;

    bool Run(const std::string& source, std::string fileName = "<script>");
    void DefineNative(std::string name, int arity,
                      std::function<Value(const std::vector<Value>&)> function);
    Value GetGlobal(const std::string& name) const;
    // Global que nao e funcao (ex.: o objeto `eu` do node dono do
    // script). DefineNative cobre so funcoes nativas.
    void SetGlobal(std::string name, Value value);
    bool HasGlobal(const std::string& name) const;
    // Chama uma funcao global do script (ex.: atualizar(delta) a
    // cada frame). Retorna false se ela nao existe ou deu erro
    // (o erro fica em Diagnostics()).
    bool CallGlobal(const std::string& name,
                    const std::vector<Value>& arguments);
    void SetOutput(Output output);
    void Emit(const std::string& text) const { m_output(text); }
    const DiagnosticEngine& Diagnostics() const noexcept { return m_diagnostics; }
    void Reset();

private:
    void InstallBuiltins();
    bool RunInternal(const std::string& source, std::string fileName);
    bool ImportFile(const std::string& importPath,
                    const std::string& importerFile,
                    const SourceLocation& location);

    DiagnosticEngine m_diagnostics;
    std::shared_ptr<Environment> m_globals;
    std::vector<std::vector<std::unique_ptr<Stmt>>> m_programs;
    std::unordered_set<std::string> m_loadedImports;
    std::unordered_set<std::string> m_loadingImports;
    Output m_output;
};

} // namespace Sharp::Scripting