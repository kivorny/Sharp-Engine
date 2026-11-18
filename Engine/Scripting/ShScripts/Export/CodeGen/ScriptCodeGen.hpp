#pragma once

#include "../../AST/AstVisitor.hpp"
#include "../../AST/AstNode.hpp"
#include "../../Diagnostics/DiagnosticEngine.hpp"
#include <sstream>
#include <string>

namespace Sharp::Scripting {

struct ScriptCodeGenResult {
    bool Success = false;
    std::string Source;
    std::vector<std::string> Diagnostics;
};

class CppEmitter final : public AstVisitor {
public:
    [[nodiscard]] ScriptCodeGenResult Generate(
        const std::string& source,
        const std::string& sourceName,
        const std::string& functionName = "RunShScript"
    );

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
    static std::string EscapeScriptString(const std::string& value);
    static std::string EscapeCppString(const std::string& value);
    static bool IsCppIdentifier(const std::string& name);

    std::ostringstream m_output;
};

} // namespace Sharp::Scripting
