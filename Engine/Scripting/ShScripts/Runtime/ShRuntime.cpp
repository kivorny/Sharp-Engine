#include "ShRuntime.hpp"

#include "../Bindings/Bindings.hpp"
#include "../Evaluator/Evaluator.hpp"
#include "../Lexer/Lexer.hpp"
#include "../Parser/Parser.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace Sharp::Scripting {

ShRuntime::ShRuntime()
    : m_globals(std::make_shared<Environment>()),
      m_output([](const std::string& text) { std::cout << text << '\n'; }) {
    InstallBuiltins();
}

ShRuntime::~ShRuntime() {
    m_globals->Clear();
}

bool ShRuntime::Run(const std::string& source, std::string fileName) {
    m_diagnostics.Clear();
    std::string loadingKey;
    if (!fileName.empty() && fileName.front() != '<') {
        std::error_code ec;
        auto entryPath = std::filesystem::weakly_canonical(fileName, ec);
        if (!ec) {
            loadingKey = entryPath.generic_string();
            m_loadingImports.insert(loadingKey);
        }
    }
    const bool success = RunInternal(source, fileName);
    if (!loadingKey.empty()) {
        m_loadingImports.erase(loadingKey);
        if (success) m_loadedImports.insert(loadingKey);
    }
    return success;
}

bool ShRuntime::RunInternal(const std::string& source, std::string fileName) {
    Lexer lexer(fileName, source, m_diagnostics);
    auto tokens = lexer.Tokenize();
    Parser parser(std::move(tokens), m_diagnostics);
    auto statements = parser.Parse();
    if (m_diagnostics.HasErrors()) return false;

    m_programs.push_back(std::move(statements));
    Evaluator evaluator(m_globals,
        [this, &fileName](const std::string& path, const SourceLocation& location) {
            return ImportFile(path, fileName, location);
        });
    try {
        evaluator.Interpret(m_programs.back());
    } catch (const ImportFailureSignal&) {
        return false;
    } catch (const RuntimeError& error) {
        std::string message = error.what();
        const auto& stack = error.StackTrace();
        for (auto frame = stack.rbegin(); frame != stack.rend(); ++frame) {
            message += "\n  at " + frame->first + " (" + frame->second.ToString() + ")";
        }
        m_diagnostics.ReportError(error.Location(), std::move(message));
        return false;
    }
    return !m_diagnostics.HasErrors();
}

bool ShRuntime::ImportFile(
    const std::string& importPath,
    const std::string& importerFile,
    const SourceLocation& location
) {
    const std::filesystem::path requested(importPath);
    if (requested.extension() != ".shscripts") {
        m_diagnostics.ReportError(location,
            "imports devem apontar para arquivos com extensão .shscripts");
        return false;
    }

    std::filesystem::path base = std::filesystem::current_path();
    if (!importerFile.empty() && importerFile.front() != '<') {
        const std::filesystem::path importer(importerFile);
        if (!importer.parent_path().empty()) {
            base = importer.is_absolute()
                ? importer.parent_path()
                : base / importer.parent_path();
        }
    }
    std::error_code ec;
    const std::filesystem::path resolved = std::filesystem::weakly_canonical(
        requested.is_absolute() ? requested : base / requested, ec);
    if (ec) {
        m_diagnostics.ReportError(location,
            "não foi possível resolver o arquivo importado: '" + importPath + "'");
        return false;
    }
    const std::string key = resolved.generic_string();
    if (m_loadingImports.find(key) != m_loadingImports.end()) {
        m_diagnostics.ReportWarning(location,
            "importação circular ignorada: '" + resolved.string() + "'");
        return true;
    }
    if (m_loadedImports.find(key) != m_loadedImports.end()) {
        m_diagnostics.ReportWarning(location,
            "arquivo já importado; execução duplicada ignorada: '" + resolved.string() + "'");
        return true;
    }

    std::ifstream input(resolved, std::ios::binary);
    if (!input.is_open()) {
        m_diagnostics.ReportError(location,
            "não foi possível abrir o arquivo importado: '" + resolved.string() + "'");
        return false;
    }
    const std::string importedSource(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad()) {
        m_diagnostics.ReportError(location,
            "falha ao ler o arquivo importado: '" + resolved.string() + "'");
        return false;
    }

    m_loadingImports.insert(key);
    const bool success = RunInternal(importedSource, resolved.string());
    m_loadingImports.erase(key);
    if (success) m_loadedImports.insert(key);
    return success;
}

void ShRuntime::DefineNative(
    std::string name, int arity,
    std::function<Value(const std::vector<Value>&)> function) {
    if (name.empty()) throw std::invalid_argument("native function name cannot be empty");
    if (arity < -1) throw std::invalid_argument("native function arity must be -1 or greater");
    if (!function) throw std::invalid_argument("native function callback cannot be empty");

    auto native = std::make_shared<NativeFunction>();
    native->Name = name;
    native->Arity = arity;
    native->Call = std::move(function);
    m_globals->Define(std::move(name), Value(std::move(native)));
}

Value ShRuntime::GetGlobal(const std::string& name) const {
    return m_globals->Get(name, SourceLocation{});
}

void ShRuntime::SetGlobal(std::string name, Value value) {
    m_globals->Define(std::move(name), std::move(value));
}

bool ShRuntime::HasGlobal(const std::string& name) const {
    try {
        (void)m_globals->Get(name, SourceLocation{});
        return true;
    } catch (const RuntimeError&) {
        return false;
    }
}

bool ShRuntime::CallGlobal(const std::string& name,
                           const std::vector<Value>& arguments) {
    Value callee;
    try {
        callee = m_globals->Get(name, SourceLocation{});
    } catch (const RuntimeError&) {
        return false; // funcao opcional: nao existe, nada a chamar
    }
    if (!callee.IsCallable()) return false;
    m_diagnostics.Clear();
    Evaluator evaluator(m_globals);
    try {
        evaluator.CallValue(callee, arguments, SourceLocation{});
    } catch (const RuntimeError& error) {
        std::string message = error.what();
        const auto& stack = error.StackTrace();
        for (auto frame = stack.rbegin(); frame != stack.rend(); ++frame) {
            message += "\n  at " + frame->first + " (" +
                       frame->second.ToString() + ")";
        }
        m_diagnostics.ReportError(error.Location(), std::move(message));
        return false;
    }
    return !m_diagnostics.HasErrors();
}

void ShRuntime::SetOutput(Output output) {
    if (!output) throw std::invalid_argument("output callback cannot be empty");
    m_output = std::move(output);
}

void ShRuntime::Reset() {
    m_globals->Clear();
    m_programs.clear();
    m_loadedImports.clear();
    m_loadingImports.clear();
    m_globals = std::make_shared<Environment>();
    InstallBuiltins();
}

void ShRuntime::InstallBuiltins() {
    RegisterCoreBindings(*this);
    RegisterMathBindings(*this);
}

} // namespace Sharp::Scripting