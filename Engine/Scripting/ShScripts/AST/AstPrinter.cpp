#include "AstPrinter.hpp"

namespace Sharp::Scripting {

std::string AstPrinter::Print(AstNode& node) {
    m_output.str({});
    m_output.clear();
    node.Accept(*this);
    return m_output.str();
}

void AstPrinter::PrintNode(AstNode* node) {
    if (node) node->Accept(*this);
    else m_output << "nil";
}

const char* AstPrinter::BinaryOperator(BinaryOp op) {
    switch (op) {
        case BinaryOp::Add: return "+";
        case BinaryOp::Sub: return "-";
        case BinaryOp::Mul: return "*";
        case BinaryOp::Div: return "/";
        case BinaryOp::Mod: return "%";
        case BinaryOp::Equal: return "==";
        case BinaryOp::NotEqual: return "!=";
        case BinaryOp::Less: return "<";
        case BinaryOp::LessEqual: return "<=";
        case BinaryOp::Greater: return ">";
        case BinaryOp::GreaterEqual: return ">=";
        case BinaryOp::And: return "and";
        case BinaryOp::Or: return "or";
    }
    return "?";
}

void AstPrinter::VisitLiteralExpr(LiteralExpr& node) {
    if (node.GetValue().IsString()) m_output << '"' << node.GetValue().AsString() << '"';
    else m_output << node.GetValue().ToString();
}

void AstPrinter::VisitVariableExpr(VariableExpr& node) {
    m_output << node.GetName();
}

void AstPrinter::VisitAssignExpr(AssignExpr& node) {
    const char* op = "=";
    switch (node.GetOp()) {
        case AssignOp::Set: break;
        case AssignOp::Add: op = "+="; break;
        case AssignOp::Subtract: op = "-="; break;
        case AssignOp::Multiply: op = "*="; break;
        case AssignOp::Divide: op = "/="; break;
    }
    m_output << '(' << op << ' ';
    PrintNode(node.GetTarget());
    m_output << ' ';
    PrintNode(node.GetValue());
    m_output << ')';
}

void AstPrinter::VisitUnaryExpr(UnaryExpr& node) {
    m_output << '(' << (node.GetOp() == UnaryOp::Negate ? "-" : "not") << ' ';
    PrintNode(node.GetOperand());
    m_output << ')';
}

void AstPrinter::VisitBinaryExpr(BinaryExpr& node) {
    m_output << '(' << BinaryOperator(node.GetOp()) << ' ';
    PrintNode(node.GetLeft());
    m_output << ' ';
    PrintNode(node.GetRight());
    m_output << ')';
}

void AstPrinter::VisitConditionalExpr(ConditionalExpr& node) {
    m_output << "(?: ";
    PrintNode(node.GetCondition());
    m_output << ' ';
    PrintNode(node.GetThen());
    m_output << ' ';
    PrintNode(node.GetElse());
    m_output << ')';
}

void AstPrinter::VisitArrayExpr(ArrayExpr& node) {
    m_output << "(array";
    for (const auto& element : node.GetElements()) {
        m_output << ' ';
        PrintNode(element.get());
    }
    m_output << ')';
}

void AstPrinter::VisitIndexExpr(IndexExpr& node) {
    m_output << "(index ";
    PrintNode(node.GetObject());
    m_output << ' ';
    PrintNode(node.GetIndex());
    m_output << ')';
}

void AstPrinter::VisitIndexAssignExpr(IndexAssignExpr& node) {
    m_output << "(index-assign ";
    PrintNode(node.GetTarget());
    m_output << ' ';
    PrintNode(node.GetValue());
    m_output << ')';
}

void AstPrinter::VisitCallExpr(CallExpr& node) {
    m_output << "(call ";
    PrintNode(node.GetCallee());
    for (const auto& argument : node.GetArguments()) {
        m_output << ' ';
        PrintNode(argument.get());
    }
    m_output << ')';
}

void AstPrinter::VisitMemberExpr(MemberExpr& node) {
    m_output << "(member ";
    PrintNode(node.GetObject());
    m_output << ' ' << node.GetName() << ')';
}

void AstPrinter::VisitExpressionStmt(ExpressionStmt& node) {
    m_output << "(expr ";
    PrintNode(node.GetExpr());
    m_output << ')';
}

void AstPrinter::VisitVarStmt(VarStmt& node) {
    m_output << "(var " << node.GetName();
    if (node.GetInitializer()) {
        m_output << ' ';
        PrintNode(node.GetInitializer());
    }
    m_output << ')';
}

void AstPrinter::VisitFunctionStmt(FunctionStmt& node) {
    m_output << "(fun " << node.GetName() << " (";
    for (std::size_t i = 0; i < node.GetParameters().size(); ++i) {
        if (i) m_output << ' ';
        m_output << node.GetParameters()[i];
    }
    m_output << ") ";
    PrintNode(node.GetBody());
    m_output << ')';
}

void AstPrinter::VisitClassStmt(ClassStmt& node) {
    m_output << "(class " << node.GetName();
    for (const auto& method : node.GetMethods()) {
        m_output << ' ';
        PrintNode(method.get());
    }
    m_output << ')';
}

void AstPrinter::VisitImportStmt(ImportStmt& node) {
    m_output << "(import \"" << node.GetPath() << "\")";
}

void AstPrinter::VisitBlockStmt(BlockStmt& node) {
    m_output << "(block";
    for (const auto& statement : node.GetStatements()) {
        m_output << ' ';
        PrintNode(statement.get());
    }
    m_output << ')';
}

void AstPrinter::VisitIfStmt(IfStmt& node) {
    m_output << "(if ";
    PrintNode(node.GetCondition());
    m_output << ' ';
    PrintNode(node.GetThen());
    if (node.GetElse()) {
        m_output << ' ';
        PrintNode(node.GetElse());
    }
    m_output << ')';
}

void AstPrinter::VisitWhileStmt(WhileStmt& node) {
    m_output << "(while ";
    PrintNode(node.GetCondition());
    m_output << ' ';
    PrintNode(node.GetBody());
    m_output << ')';
}

void AstPrinter::VisitForStmt(ForStmt& node) {
    m_output << "(for ";
    PrintNode(node.GetInitializer());
    m_output << ' ';
    PrintNode(node.GetCondition());
    m_output << ' ';
    PrintNode(node.GetIncrement());
    m_output << ' ';
    PrintNode(node.GetBody());
    m_output << ')';
}

void AstPrinter::VisitReturnStmt(ReturnStmt& node) {
    m_output << "(return";
    if (node.GetValue()) {
        m_output << ' ';
        PrintNode(node.GetValue());
    }
    m_output << ')';
}

void AstPrinter::VisitBreakStmt(BreakStmt&) {
    m_output << "(break)";
}

void AstPrinter::VisitContinueStmt(ContinueStmt&) {
    m_output << "(continue)";
}

} // namespace Sharp::Scripting
