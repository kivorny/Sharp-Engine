#include "Expr.hpp"
#include "Stmt.hpp"
#include "AstVisitor.hpp"

namespace Sharp::Scripting {

// ---- Expr ----
void LiteralExpr::Accept(AstVisitor& v)  { v.VisitLiteralExpr(*this); }
void VariableExpr::Accept(AstVisitor& v) { v.VisitVariableExpr(*this); }
void AssignExpr::Accept(AstVisitor& v)   { v.VisitAssignExpr(*this); }
void UnaryExpr::Accept(AstVisitor& v)    { v.VisitUnaryExpr(*this); }
void BinaryExpr::Accept(AstVisitor& v)   { v.VisitBinaryExpr(*this); }
void ConditionalExpr::Accept(AstVisitor& v) { v.VisitConditionalExpr(*this); }
void ArrayExpr::Accept(AstVisitor& v)    { v.VisitArrayExpr(*this); }
void IndexExpr::Accept(AstVisitor& v)    { v.VisitIndexExpr(*this); }
void IndexAssignExpr::Accept(AstVisitor& v) { v.VisitIndexAssignExpr(*this); }
void CallExpr::Accept(AstVisitor& v)     { v.VisitCallExpr(*this); }
void MemberExpr::Accept(AstVisitor& v)   { v.VisitMemberExpr(*this); }

// ---- Stmt ----
void ExpressionStmt::Accept(AstVisitor& v) { v.VisitExpressionStmt(*this); }
void VarStmt::Accept(AstVisitor& v)        { v.VisitVarStmt(*this); }
void FunctionStmt::Accept(AstVisitor& v)   { v.VisitFunctionStmt(*this); }
void ClassStmt::Accept(AstVisitor& v)      { v.VisitClassStmt(*this); }
void ImportStmt::Accept(AstVisitor& v)     { v.VisitImportStmt(*this); }
void BlockStmt::Accept(AstVisitor& v)      { v.VisitBlockStmt(*this); }
void IfStmt::Accept(AstVisitor& v)         { v.VisitIfStmt(*this); }
void WhileStmt::Accept(AstVisitor& v)      { v.VisitWhileStmt(*this); }
void ForStmt::Accept(AstVisitor& v)        { v.VisitForStmt(*this); }
void ReturnStmt::Accept(AstVisitor& v)     { v.VisitReturnStmt(*this); }
void BreakStmt::Accept(AstVisitor& v)      { v.VisitBreakStmt(*this); }
void ContinueStmt::Accept(AstVisitor& v)   { v.VisitContinueStmt(*this); }

} // namespace Sharp::Scripting
