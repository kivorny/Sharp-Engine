#pragma once

#include "../AST/Expr.hpp"
#include "../AST/Stmt.hpp"
#include "../AST/AstVisitor.hpp"
#include "../Diagnostics/Diagnostic.hpp"
#include "Environment.hpp"
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace Sharp::Scripting {

class FunctionStmt;

struct ScriptFunction {
    const FunctionStmt* Declaration = nullptr;
    std::shared_ptr<Environment> Closure;
};

struct ImportFailureSignal {};

class Evaluator final : public AstVisitor {
public:
    using ImportHandler = std::function<bool(const std::string&, const SourceLocation&)>;
    explicit Evaluator(std::shared_ptr<Environment> globals,
                       ImportHandler importHandler = {});

    void Interpret(const std::vector<std::unique_ptr<Stmt>>& statements);
    Value Evaluate(Expr& expression);
    // Chama um valor chamavel (funcao do script ou nativa) de fora
    // do interpretador - e assim que a Engine roda o atualizar(delta)
    // de cada script a cada frame do Play.
    Value CallValue(const Value& callee,
                    const std::vector<Value>& arguments,
                    const SourceLocation& location);

    void VisitLiteralExpr(LiteralExpr&) override;
    void VisitVariableExpr(VariableExpr&) override;
    void VisitAssignExpr(AssignExpr&) override;
    void VisitUnaryExpr(UnaryExpr&) override;
    void VisitBinaryExpr(BinaryExpr&) override;
    void VisitConditionalExpr(ConditionalExpr&) override;
    void VisitArrayExpr(ArrayExpr&) override;
    void VisitIndexExpr(IndexExpr&) override;
    void VisitIndexAssignExpr(IndexAssignExpr&) override;
    void VisitCallExpr(CallExpr&) override;
    void VisitMemberExpr(MemberExpr&) override;
    void VisitExpressionStmt(ExpressionStmt&) override;
    void VisitVarStmt(VarStmt&) override;
    void VisitFunctionStmt(FunctionStmt&) override;
    void VisitClassStmt(ClassStmt&) override;
    void VisitImportStmt(ImportStmt&) override;
    void VisitBlockStmt(BlockStmt&) override;
    void VisitIfStmt(IfStmt&) override;
    void VisitWhileStmt(WhileStmt&) override;
    void VisitForStmt(ForStmt&) override;
    void VisitReturnStmt(ReturnStmt&) override;
    void VisitBreakStmt(BreakStmt&) override;
    void VisitContinueStmt(ContinueStmt&) override;

private:
    void Execute(Stmt& statement);
    void ExecuteBlock(const std::vector<std::unique_ptr<Stmt>>& statements,
                      std::shared_ptr<Environment> environment);
    Value CallFunction(const std::shared_ptr<ScriptFunction>& function,
                       const std::vector<Value>& arguments,
                       const SourceLocation& location);
    std::string InterpolateString(const std::string& value,
                                  const SourceLocation& location);

    std::shared_ptr<Environment> m_environment;
    ImportHandler m_importHandler;
    Value m_result;
    std::size_t m_loopDepth = 0;
    std::size_t m_functionDepth = 0;
};

} // namespace Sharp::Scripting