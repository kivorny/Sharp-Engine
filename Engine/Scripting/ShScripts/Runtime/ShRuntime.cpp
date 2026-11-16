#include "ShRuntime.hpp"

#include "../Bindings/Bindings.hpp"
#include "../Evaluator/Evaluator.hpp"
#include "../Lexer/Lexer.hpp"
#include "../Parser/Parser.hpp"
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
    Lexer lexer(std::move(fileName), source, m_diagnostics);
    auto tokens = lexer.Tokenize();
    Parser parser(std::move(tokens), m_diagnostics);
    auto statements = parser.Parse();
    if (m_diagnostics.HasErrors()) return false;

    m_programs.push_back(std::move(statements));
    Evaluator evaluator(m_globals);
    try {
        evaluator.Interpret(m_programs.back());
    } catch (const RuntimeError& error) {
        m_diagnostics.ReportError(error.Location(), error.what());
        return false;
    }
    return !m_diagnostics.HasErrors();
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

void ShRuntime::SetOutput(Output output) {
    if (!output) throw std::invalid_argument("output callback cannot be empty");
    m_output = std::move(output);
}

void ShRuntime::Reset() {
    m_globals->Clear();
    m_programs.clear();
    m_globals = std::make_shared<Environment>();
    InstallBuiltins();
}

void ShRuntime::InstallBuiltins() {
    RegisterCoreBindings(*this);
    RegisterMathBindings(*this);
}

} // namespace Sharp::Scripting