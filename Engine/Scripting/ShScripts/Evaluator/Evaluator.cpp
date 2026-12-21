#include "Evaluator.hpp"

#include "../AST/Expr.hpp"
#include "../AST/Stmt.hpp"
#include "../Lexer/Lexer.hpp"
#include "../Parser/Parser.hpp"
#include "../Runtime/ScriptInstance.hpp"
#include <cmath>
#include <limits>
#include <utility>

namespace Sharp::Scripting {
namespace {

struct ReturnSignal {
    Value value;
};
struct BreakSignal {};
struct ContinueSignal {};

BinaryOp ToBinaryOp(AssignOp op) {
    switch (op) {
        case AssignOp::Add: return BinaryOp::Add;
        case AssignOp::Subtract: return BinaryOp::Sub;
        case AssignOp::Multiply: return BinaryOp::Mul;
        case AssignOp::Divide: return BinaryOp::Div;
        case AssignOp::Set: break;
    }
    return BinaryOp::Add;
}

Value ApplyAssignment(Evaluator& evaluator, AssignOp op, const Value& previous,
                      Value next, const SourceLocation& location) {
    if (op == AssignOp::Set) return next;
    auto left = std::make_unique<LiteralExpr>(location, previous);
    auto right = std::make_unique<LiteralExpr>(location, std::move(next));
    BinaryExpr expression(location, std::move(left), ToBinaryOp(op), std::move(right));
    return evaluator.Evaluate(expression);
}

std::size_t ArrayIndex(const Value& index, std::size_t size,
                       const SourceLocation& location, bool allowEnd = false) {
    if (!index.IsNumber()) {
        throw RuntimeError(location, "índice de array precisa ser um número inteiro");
    }
    const double number = index.AsNumber();
    const double upperBound = static_cast<double>(size);
    if (!std::isfinite(number) || std::floor(number) != number || number < 0.0 ||
        (allowEnd ? number > upperBound : number >= upperBound)) {
        throw RuntimeError(location, "índice de array fora dos limites");
    }
    return static_cast<std::size_t>(number);
}

void RequireNumber(const Value& value, const SourceLocation& location,
                   const char* operation) {
    if (!value.IsNumber()) {
        throw RuntimeError(location, std::string("operador '") + operation +
                                     "' requer números; recebeu " + value.TypeName());
    }
}

std::shared_ptr<ScriptFunction> BindMethod(
    const std::shared_ptr<ScriptFunction>& method,
    const std::shared_ptr<ScriptInstance>& instance
) {
    if (!method || !instance) return nullptr;
    auto bound = std::make_shared<ScriptFunction>(*method);
    auto closure = std::make_shared<Environment>(method->Closure);
    closure->Define("self", Value(instance));
    bound->Closure = std::move(closure);
    return bound;
}

} // namespace

Evaluator::Evaluator(std::shared_ptr<Environment> globals, ImportHandler importHandler)
    : m_environment(std::move(globals)), m_importHandler(std::move(importHandler)) {
    if (!m_environment) m_environment = std::make_shared<Environment>();
}

void Evaluator::Interpret(const std::vector<std::unique_ptr<Stmt>>& statements) {
    for (const auto& statement : statements) {
        if (statement) Execute(*statement);
    }
}

Value Evaluator::Evaluate(Expr& expression) {
    expression.Accept(*this);
    return m_result;
}

std::string Evaluator::InterpolateString(
    const std::string& value,
    const SourceLocation& location
) {
    std::string result;
    std::size_t offset = 0;
    while (offset < value.size()) {
        if (value.compare(offset, 2, "{{") == 0) {
            result.push_back('{');
            offset += 2;
            continue;
        }
        if (value.compare(offset, 2, "}}") == 0) {
            result.push_back('}');
            offset += 2;
            continue;
        }
        if (value[offset] != '{') {
            result.push_back(value[offset++]);
            continue;
        }

        const std::size_t expressionStart = ++offset;
        bool insideString = false;
        bool escaped = false;
        while (offset < value.size()) {
            const char character = value[offset];
            if (insideString) {
                if (escaped) escaped = false;
                else if (character == '\\') escaped = true;
                else if (character == '"') insideString = false;
            } else if (character == '"') {
                insideString = true;
            } else if (character == '}') {
                break;
            }
            ++offset;
        }
        if (offset >= value.size()) {
            throw RuntimeError(location, "interpolação de string sem '}'");
        }
        const std::string expressionSource =
            value.substr(expressionStart, offset - expressionStart);
        ++offset;
        if (expressionSource.empty()) {
            throw RuntimeError(location, "expressão vazia em interpolação de string");
        }

        DiagnosticEngine diagnostics;
        const std::string wrappedSource =
            "var __shscripts_interpolation = (" + expressionSource + ");";
        Lexer lexer(location.File, wrappedSource, diagnostics);
        Parser parser(lexer.Tokenize(), diagnostics);
        auto statements = parser.Parse();
        if (diagnostics.HasErrors() || statements.size() != 1) {
            throw RuntimeError(location, "expressão inválida em interpolação de string");
        }
        auto interpolationEnvironment = std::make_shared<Environment>(m_environment);
        try {
            Evaluator interpolation(interpolationEnvironment, m_importHandler);
            interpolation.Interpret(statements);
            result += interpolationEnvironment->Get("__shscripts_interpolation", location).ToString();
        } catch (const RuntimeError& error) {
            throw RuntimeError(location, "erro na interpolação: " + std::string(error.what()));
        }
    }
    return result;
}

void Evaluator::Execute(Stmt& statement) {
    statement.Accept(*this);
}

void Evaluator::ExecuteBlock(const std::vector<std::unique_ptr<Stmt>>& statements,
                             std::shared_ptr<Environment> environment) {
    auto previous = m_environment;
    m_environment = std::move(environment);
    try {
        Interpret(statements);
    } catch (...) {
        m_environment = std::move(previous);
        throw;
    }
    m_environment = std::move(previous);
}

Value Evaluator::CallValue(const Value& callee,
                           const std::vector<Value>& arguments,
                           const SourceLocation& location) {
    if (callee.IsFunction())
        return CallFunction(callee.AsFunction(), arguments, location);
    if (callee.IsNativeFunction()) {
        auto function = callee.AsNativeFunction();
        if (!function || !function->Call)
            throw RuntimeError(location, "função nativa inválida");
        if (function->Arity >= 0 &&
            arguments.size() != static_cast<std::size_t>(function->Arity))
            throw RuntimeError(location, "a função '" + function->Name +
                               "' espera " + std::to_string(function->Arity) +
                               " argumento(s)");
        try {
            return function->Call(arguments);
        } catch (const RuntimeError&) {
            throw;
        } catch (const std::exception& error) {
            throw RuntimeError(location, "erro na função nativa '" +
                               function->Name + "': " + error.what());
        }
    }
    throw RuntimeError(location, "valor do tipo " +
                       std::string(callee.TypeName()) +
                       " não pode ser chamado");
}

Value Evaluator::CallFunction(const std::shared_ptr<ScriptFunction>& function,
                              const std::vector<Value>& arguments,
                              const SourceLocation& location) {
    if (!function || !function->Declaration || !function->Closure) {
        throw RuntimeError(location, "função de script inválida");
    }
    const auto& declaration = *function->Declaration;
    const auto& parameters = declaration.GetParameters();
    if (arguments.size() != parameters.size()) {
        throw RuntimeError(location, "a função '" + declaration.GetName() +
                         "' espera " + std::to_string(parameters.size()) +
                         " argumento(s), recebeu " +
                         std::to_string(arguments.size()));
    }

    auto callEnvironment = std::make_shared<Environment>(function->Closure);
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        callEnvironment->Define(parameters[i], arguments[i]);
    }
    auto previous = m_environment;
    const std::size_t previousLoopDepth = m_loopDepth;
    m_environment = std::move(callEnvironment);
    m_loopDepth = 0;
    ++m_functionDepth;
    try {
        Execute(*declaration.GetBody());
    } catch (const ReturnSignal& returned) {
        --m_functionDepth;
        m_loopDepth = previousLoopDepth;
        m_environment = std::move(previous);
        return returned.value;
    } catch (RuntimeError& error) {
        error.AddFrame(declaration.GetName(), location);
        --m_functionDepth;
        m_loopDepth = previousLoopDepth;
        m_environment = std::move(previous);
        throw;
    } catch (...) {
        --m_functionDepth;
        m_loopDepth = previousLoopDepth;
        m_environment = std::move(previous);
        throw;
    }
    --m_functionDepth;
    m_loopDepth = previousLoopDepth;
    m_environment = std::move(previous);
    return Value();
}

void Evaluator::VisitLiteralExpr(LiteralExpr& expression) {
    m_result = expression.GetValue();
    if (m_result.IsString() && m_result.AsString().find('{') != std::string::npos) {
        m_result = Value(InterpolateString(m_result.AsString(), expression.Location()));
    }
}

void Evaluator::VisitVariableExpr(VariableExpr& expression) {
    m_result = m_environment->Get(expression.GetName(), expression.Location());
}

void Evaluator::VisitAssignExpr(AssignExpr& expression) {
    auto* member = dynamic_cast<MemberExpr*>(expression.GetTarget());
    auto* variable = dynamic_cast<VariableExpr*>(expression.GetTarget());
    Value object;
    if (member) object = Evaluate(*member->GetObject());
    Value previous;
    if (expression.GetOp() != AssignOp::Set) {
        if (variable) {
            previous = m_environment->Get(variable->GetName(), expression.Location());
        } else if (member) {
            if (!object.IsInstance() || !object.AsInstance()) {
                throw RuntimeError(expression.Location(),
                                   "somente instâncias aceitam atribuição de membros");
            }
            const Value* field = object.AsInstance()->Get(member->GetName());
            if (!field) {
                throw RuntimeError(expression.Location(), "membro não definido: '" +
                                   member->GetName() + "'");
            }
            previous = *field;
        }
    }
    Value value = Evaluate(*expression.GetValue());
    value = ApplyAssignment(*this, expression.GetOp(), previous, std::move(value),
                            expression.Location());
    if (variable) {
        m_environment->Assign(variable->GetName(), value, expression.Location());
    } else if (member) {
        if (!object.IsInstance() || !object.AsInstance()) {
            throw RuntimeError(expression.Location(),
                               "somente instâncias aceitam atribuição de membros");
        }
        object.AsInstance()->Set(member->GetName(), value);
    } else {
        throw RuntimeError(expression.Location(), "alvo de atribuição inválido");
    }
    m_result = std::move(value);
}

void Evaluator::VisitIndexAssignExpr(IndexAssignExpr& expression) {
    const Value object = Evaluate(*expression.GetTarget()->GetObject());
    const Value indexValue = Evaluate(*expression.GetTarget()->GetIndex());
    if (!object.IsArray() || !object.AsArray()) {
        throw RuntimeError(expression.Location(), "atribuição por índice requer um array");
    }
    const auto array = object.AsArray();
    const std::size_t index = ArrayIndex(indexValue, array->Elements.size(), expression.Location());
    Value previous;
    if (expression.GetOp() != AssignOp::Set) previous = array->Elements[index];
    Value value = Evaluate(*expression.GetValue());
    value = ApplyAssignment(*this, expression.GetOp(), previous, std::move(value),
                            expression.Location());
    array->Elements[index] = value;
    m_result = std::move(value);
}

void Evaluator::VisitUnaryExpr(UnaryExpr& expression) {
    Value operand = Evaluate(*expression.GetOperand());
    if (expression.GetOp() == UnaryOp::Not) {
        m_result = Value(!operand.Truthy());
        return;
    }
    RequireNumber(operand, expression.Location(), "-");
    m_result = Value(-operand.AsNumber());
}

void Evaluator::VisitBinaryExpr(BinaryExpr& expression) {
    Value left = Evaluate(*expression.GetLeft());
    if (expression.GetOp() == BinaryOp::And && !left.Truthy()) {
        m_result = std::move(left);
        return;
    }
    if (expression.GetOp() == BinaryOp::Or && left.Truthy()) {
        m_result = std::move(left);
        return;
    }
    Value right = Evaluate(*expression.GetRight());

    switch (expression.GetOp()) {
        case BinaryOp::Add:
            if (left.IsNumber() && right.IsNumber()) {
                m_result = Value(left.AsNumber() + right.AsNumber());
            } else if (left.IsString() && right.IsString()) {
                m_result = Value(left.AsString() + right.AsString());
            } else {
                throw RuntimeError(expression.Location(),
                                   "'+' requer dois números ou duas strings");
            }
            return;
        case BinaryOp::Sub:
            RequireNumber(left, expression.Location(), "-");
            RequireNumber(right, expression.Location(), "-");
            m_result = Value(left.AsNumber() - right.AsNumber());
            return;
        case BinaryOp::Mul:
            RequireNumber(left, expression.Location(), "*");
            RequireNumber(right, expression.Location(), "*");
            m_result = Value(left.AsNumber() * right.AsNumber());
            return;
        case BinaryOp::Div:
            RequireNumber(left, expression.Location(), "/");
            RequireNumber(right, expression.Location(), "/");
            if (right.AsNumber() == 0.0) {
                throw RuntimeError(expression.Location(), "divisão por zero");
            }
            m_result = Value(left.AsNumber() / right.AsNumber());
            return;
        case BinaryOp::Mod:
            RequireNumber(left, expression.Location(), "%");
            RequireNumber(right, expression.Location(), "%");
            if (right.AsNumber() == 0.0) {
                throw RuntimeError(expression.Location(), "módulo por zero");
            }
            m_result = Value(std::fmod(left.AsNumber(), right.AsNumber()));
            return;
        case BinaryOp::Equal:
            m_result = Value(left.Equals(right));
            return;
        case BinaryOp::NotEqual:
            m_result = Value(!left.Equals(right));
            return;
        case BinaryOp::Less:
        case BinaryOp::LessEqual:
        case BinaryOp::Greater:
        case BinaryOp::GreaterEqual:
            if (left.IsNumber() && right.IsNumber()) {
                const double a = left.AsNumber();
                const double b = right.AsNumber();
                if (expression.GetOp() == BinaryOp::Less) m_result = Value(a < b);
                else if (expression.GetOp() == BinaryOp::LessEqual) m_result = Value(a <= b);
                else if (expression.GetOp() == BinaryOp::Greater) m_result = Value(a > b);
                else m_result = Value(a >= b);
            } else if (left.IsString() && right.IsString()) {
                const auto& a = left.AsString();
                const auto& b = right.AsString();
                if (expression.GetOp() == BinaryOp::Less) m_result = Value(a < b);
                else if (expression.GetOp() == BinaryOp::LessEqual) m_result = Value(a <= b);
                else if (expression.GetOp() == BinaryOp::Greater) m_result = Value(a > b);
                else m_result = Value(a >= b);
            } else {
                throw RuntimeError(expression.Location(),
                                   "comparação requer dois números ou duas strings");
            }
            return;
        case BinaryOp::And:
        case BinaryOp::Or:
            m_result = std::move(right);
            return;
    }
}

void Evaluator::VisitConditionalExpr(ConditionalExpr& expression) {
    m_result = Evaluate(*expression.GetCondition()).Truthy()
        ? Evaluate(*expression.GetThen())
        : Evaluate(*expression.GetElse());
}

void Evaluator::VisitArrayExpr(ArrayExpr& expression) {
    auto array = std::make_shared<ScriptArray>();
    array->Elements.reserve(expression.GetElements().size());
    for (const auto& element : expression.GetElements()) {
        array->Elements.push_back(Evaluate(*element));
    }
    m_result = Value(std::move(array));
}

void Evaluator::VisitIndexExpr(IndexExpr& expression) {
    const Value object = Evaluate(*expression.GetObject());
    const Value indexValue = Evaluate(*expression.GetIndex());
    if (object.IsArray() && object.AsArray()) {
        const auto array = object.AsArray();
        m_result = array->Elements[
            ArrayIndex(indexValue, array->Elements.size(), expression.Location())];
        return;
    }
    if (object.IsString()) {
        const std::string& string = object.AsString();
        const std::size_t index = ArrayIndex(indexValue, string.size(), expression.Location());
        m_result = Value(std::string(1, string[index]));
        return;
    }
    throw RuntimeError(expression.Location(), "acesso por índice requer um array ou string");
}

void Evaluator::VisitCallExpr(CallExpr& expression) {
    Value callee = Evaluate(*expression.GetCallee());
    std::vector<Value> arguments;
    arguments.reserve(expression.GetArguments().size());
    for (const auto& argument : expression.GetArguments()) {
        arguments.push_back(Evaluate(*argument));
    }

    if (callee.IsNativeFunction()) {
        auto function = callee.AsNativeFunction();
        if (!function || !function->Call) {
            throw RuntimeError(expression.Location(), "função nativa inválida");
        }
        if (function->Arity >= 0 &&
            arguments.size() != static_cast<std::size_t>(function->Arity)) {
            throw RuntimeError(expression.Location(), "a função '" + function->Name +
                             "' espera " + std::to_string(function->Arity) +
                             " argumento(s), recebeu " +
                             std::to_string(arguments.size()));
        }
        try {
            m_result = function->Call(arguments);
        } catch (const RuntimeError&) {
            throw;
        } catch (const std::exception& error) {
            throw RuntimeError(expression.Location(),
                               "erro na função nativa '" + function->Name +
                               "': " + error.what());
        }
        return;
    }
    if (callee.IsFunction()) {
        m_result = CallFunction(callee.AsFunction(), arguments, expression.Location());
        return;
    }
    if (callee.IsClass()) {
        const auto klass = callee.AsClass();
        if (!klass) throw RuntimeError(expression.Location(), "classe inválida");
        auto instance = std::make_shared<ScriptInstance>(klass);
        const auto initializer = klass->Methods.find("init");
        if (initializer == klass->Methods.end()) {
            if (!arguments.empty()) {
                throw RuntimeError(expression.Location(), "classe '" + klass->Name +
                    "' não possui init e não aceita argumentos");
            }
        } else {
            CallFunction(BindMethod(initializer->second, instance),
                         arguments, expression.Location());
        }
        m_result = Value(std::move(instance));
        return;
    }
    throw RuntimeError(expression.Location(),
                       "valor do tipo " + std::string(callee.TypeName()) +
                       " não pode ser chamado");
}

void Evaluator::VisitMemberExpr(MemberExpr& expression) {
    Value object = Evaluate(*expression.GetObject());
    if (!object.IsInstance() || !object.AsInstance()) {
        throw RuntimeError(expression.Location(), "valor não possui membros acessíveis");
    }
    const Value* field = object.AsInstance()->Get(expression.GetName());
    if (field) {
        m_result = *field;
        return;
    }
    const auto method = object.AsInstance()->FindMethod(expression.GetName());
    if (method) {
        m_result = Value(BindMethod(method, object.AsInstance()));
        return;
    }
    throw RuntimeError(expression.Location(), "membro não definido: '" +
                       expression.GetName() + "'");
}

void Evaluator::VisitExpressionStmt(ExpressionStmt& statement) {
    m_result = Evaluate(*statement.GetExpr());
}

void Evaluator::VisitVarStmt(VarStmt& statement) {
    Value value;
    if (statement.GetInitializer()) value = Evaluate(*statement.GetInitializer());
    m_environment->Define(statement.GetName(), std::move(value));
}

void Evaluator::VisitFunctionStmt(FunctionStmt& statement) {
    auto function = std::make_shared<ScriptFunction>();
    function->Declaration = &statement;
    function->Closure = m_environment;
    m_environment->Define(statement.GetName(), Value(std::move(function)));
}

void Evaluator::VisitClassStmt(ClassStmt& statement) {
    auto klass = std::make_shared<ShClass>();
    klass->Name = statement.GetName();
    m_environment->Define(statement.GetName(), Value(klass));
    for (const auto& methodDeclaration : statement.GetMethods()) {
        auto method = std::make_shared<ScriptFunction>();
        method->Declaration = methodDeclaration.get();
        method->Closure = m_environment;
        klass->Methods.emplace(methodDeclaration->GetName(), std::move(method));
    }
}

void Evaluator::VisitImportStmt(ImportStmt& statement) {
    if (!m_importHandler) {
        throw RuntimeError(statement.Location(), "import não está disponível neste evaluator");
    }
    if (!m_importHandler(statement.GetPath(), statement.Location())) {
        throw ImportFailureSignal{};
    }
}

void Evaluator::VisitBlockStmt(BlockStmt& statement) {
    ExecuteBlock(statement.GetStatements(),
                 std::make_shared<Environment>(m_environment));
}

void Evaluator::VisitIfStmt(IfStmt& statement) {
    if (Evaluate(*statement.GetCondition()).Truthy()) {
        Execute(*statement.GetThen());
    } else if (statement.GetElse()) {
        Execute(*statement.GetElse());
    }
}

void Evaluator::VisitWhileStmt(WhileStmt& statement) {
    ++m_loopDepth;
    try {
        while (Evaluate(*statement.GetCondition()).Truthy()) {
            try {
                Execute(*statement.GetBody());
            } catch (const ContinueSignal&) {
                continue;
            } catch (const BreakSignal&) {
                break;
            }
        }
    } catch (...) {
        --m_loopDepth;
        throw;
    }
    --m_loopDepth;
}

void Evaluator::VisitForStmt(ForStmt& statement) {
    auto previous = m_environment;
    m_environment = std::make_shared<Environment>(m_environment);
    try {
        if (statement.GetInitializer()) Execute(*statement.GetInitializer());
        ++m_loopDepth;
        try {
            while (!statement.GetCondition() ||
                   Evaluate(*statement.GetCondition()).Truthy()) {
                bool shouldBreak = false;
                try {
                    Execute(*statement.GetBody());
                } catch (const ContinueSignal&) {
                    // The increment expression still runs after continue.
                } catch (const BreakSignal&) {
                    shouldBreak = true;
                }
                if (shouldBreak) break;
                if (statement.GetIncrement()) Evaluate(*statement.GetIncrement());
            }
        } catch (...) {
            --m_loopDepth;
            throw;
        }
        --m_loopDepth;
    } catch (...) {
        m_environment = std::move(previous);
        throw;
    }
    m_environment = std::move(previous);
}

void Evaluator::VisitReturnStmt(ReturnStmt& statement) {
    if (m_functionDepth == 0) {
        throw RuntimeError(statement.Location(), "'return' fora de uma função");
    }
    Value value;
    if (statement.GetValue()) value = Evaluate(*statement.GetValue());
    throw ReturnSignal{std::move(value)};
}

void Evaluator::VisitBreakStmt(BreakStmt& statement) {
    if (m_loopDepth == 0) {
        throw RuntimeError(statement.Location(), "'break' fora de um laço");
    }
    throw BreakSignal{};
}

void Evaluator::VisitContinueStmt(ContinueStmt& statement) {
    if (m_loopDepth == 0) {
        throw RuntimeError(statement.Location(), "'continue' fora de um laço");
    }
    throw ContinueSignal{};
}

} // namespace Sharp::Scripting