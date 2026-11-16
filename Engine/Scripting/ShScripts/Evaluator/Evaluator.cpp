#include "Evaluator.hpp"

#include "../AST/Expr.hpp"
#include "../AST/Stmt.hpp"
#include "../Runtime/ScriptInstance.hpp"
#include <cmath>
#include <utility>

namespace Sharp::Scripting {
namespace {

struct ReturnSignal {
    Value value;
};
struct BreakSignal {};
struct ContinueSignal {};

void RequireNumber(const Value& value, const SourceLocation& location,
                   const char* operation) {
    if (!value.IsNumber()) {
        throw RuntimeError(location, std::string("operador '") + operation +
                                     "' requer números; recebeu " + value.TypeName());
    }
}

} // namespace

Evaluator::Evaluator(std::shared_ptr<Environment> globals)
    : m_environment(std::move(globals)) {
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
}

void Evaluator::VisitVariableExpr(VariableExpr& expression) {
    m_result = m_environment->Get(expression.GetName(), expression.Location());
}

void Evaluator::VisitAssignExpr(AssignExpr& expression) {
    auto* member = dynamic_cast<MemberExpr*>(expression.GetTarget());
    Value object;
    if (member) object = Evaluate(*member->GetObject());
    Value value = Evaluate(*expression.GetValue());
    if (auto* variable = dynamic_cast<VariableExpr*>(expression.GetTarget())) {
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
    if (!field) {
        throw RuntimeError(expression.Location(), "membro não definido: '" +
                         expression.GetName() + "'");
    }
    m_result = *field;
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