#pragma once

namespace Sharp::Scripting {

class LiteralExpr;
class VariableExpr;
class AssignExpr;
class UnaryExpr;
class BinaryExpr;
class ConditionalExpr;
class ArrayExpr;
class IndexExpr;
class IndexAssignExpr;
class CallExpr;
class MemberExpr;

class ExpressionStmt;
class VarStmt;
class FunctionStmt;
class ClassStmt;
class ImportStmt;
class BlockStmt;
class IfStmt;
class WhileStmt;
class ForStmt;
class ReturnStmt;
class BreakStmt;
class ContinueStmt;

class AstVisitor {
public:
    virtual ~AstVisitor() = default;

    virtual void VisitLiteralExpr(LiteralExpr&)   = 0;
    virtual void VisitVariableExpr(VariableExpr&) = 0;
    virtual void VisitAssignExpr(AssignExpr&)     = 0;
    virtual void VisitUnaryExpr(UnaryExpr&)       = 0;
    virtual void VisitBinaryExpr(BinaryExpr&)     = 0;
    virtual void VisitConditionalExpr(ConditionalExpr&) = 0;
    virtual void VisitArrayExpr(ArrayExpr&) = 0;
    virtual void VisitIndexExpr(IndexExpr&) = 0;
    virtual void VisitIndexAssignExpr(IndexAssignExpr&) = 0;
    virtual void VisitCallExpr(CallExpr&)         = 0;
    virtual void VisitMemberExpr(MemberExpr&)     = 0;

    virtual void VisitExpressionStmt(ExpressionStmt&) = 0;
    virtual void VisitVarStmt(VarStmt&)               = 0;
    virtual void VisitFunctionStmt(FunctionStmt&)      = 0;
    virtual void VisitClassStmt(ClassStmt&)            = 0;
    virtual void VisitImportStmt(ImportStmt&)          = 0;
    virtual void VisitBlockStmt(BlockStmt&)           = 0;
    virtual void VisitIfStmt(IfStmt&)                 = 0;
    virtual void VisitWhileStmt(WhileStmt&)           = 0;
    virtual void VisitForStmt(ForStmt&)               = 0;
    virtual void VisitReturnStmt(ReturnStmt&)         = 0;
    virtual void VisitBreakStmt(BreakStmt&)           = 0;
    virtual void VisitContinueStmt(ContinueStmt&)     = 0;
};

} // namespace Sharp::Scripting
