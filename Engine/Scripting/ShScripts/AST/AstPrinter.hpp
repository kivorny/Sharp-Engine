#pragma once

#include "AstVisitor.hpp"
#include "Expr.hpp"
#include "Stmt.hpp"
#include <sstream>
#include <string>

namespace Sharp::Scripting {

class AstPrinter final : public AstVisitor {
public:
    std::string Print(AstNode& node);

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
    void PrintNode(AstNode* node);
    static const char* BinaryOperator(BinaryOp op);

    std::ostringstream m_output;
};

} // namespace Sharp::Scripting