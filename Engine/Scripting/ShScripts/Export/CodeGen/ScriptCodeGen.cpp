#include "ScriptCodeGen.hpp"

#include "../../AST/Expr.hpp"
#include "../../AST/Stmt.hpp"
#include "../../Lexer/Lexer.hpp"
#include "../../Parser/Parser.hpp"
#include <cctype>
#include <unordered_set>

namespace Sharp::Scripting {
namespace {

const char* AssignmentOperator(AssignOp op) {
    switch (op) {
        case AssignOp::Set: return "=";
        case AssignOp::Add: return "+=";
        case AssignOp::Subtract: return "-=";
        case AssignOp::Multiply: return "*=";
        case AssignOp::Divide: return "/=";
    }
    return "=";
}

const char* BinaryOperator(BinaryOp op) {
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

} // namespace

ScriptCodeGenResult CppEmitter::Generate(
    const std::string& source,
    const std::string& sourceName,
    const std::string& functionName
) {
    ScriptCodeGenResult result;
    if (!IsCppIdentifier(functionName)) {
        result.Diagnostics.emplace_back("Nome de função C++ inválido.");
        return result;
    }

    DiagnosticEngine diagnostics;
    Lexer lexer(sourceName, source, diagnostics);
    Parser parser(lexer.Tokenize(), diagnostics);
    auto statements = parser.Parse();
    for (const auto& diagnostic : diagnostics.All()) {
        result.Diagnostics.push_back(diagnostic.Format());
    }
    if (diagnostics.HasErrors()) return result;

    m_output.str({});
    m_output.clear();
    for (const auto& statement : statements) {
        PrintNode(statement.get());
        m_output << '\n';
    }
    const std::string generatedScript = m_output.str();
    result.Source =
        "#include \"Engine/Scripting/ShScripts/Runtime/ShRuntime.hpp\"\n"
        "#include <string>\n\n"
        "namespace Sharp::Scripting::Generated {\n"
        "static bool " + functionName + "(Sharp::Scripting::ShRuntime& runtime) {\n"
        "    static const char sourceData[] = \"" + EscapeCppString(generatedScript) + "\";\n"
        "    static const std::string source(sourceData, sizeof(sourceData) - 1);\n"
        "    static const std::string sourceName = \"" + EscapeCppString(sourceName) + "\";\n"
        "    return runtime.Run(source, sourceName);\n"
        "}\n"
        "} // namespace Sharp::Scripting::Generated\n";
    result.Success = true;
    return result;
}

void CppEmitter::PrintNode(AstNode* node) {
    if (node) node->Accept(*this);
}

std::string CppEmitter::EscapeScriptString(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char character : value) {
        switch (character) {
            case '\\': escaped += "\\\\"; break;
            case '"': escaped += "\\\""; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default: escaped.push_back(character); break;
        }
    }
    return escaped;
}

std::string CppEmitter::EscapeCppString(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (unsigned char character : value) {
        switch (character) {
            case '\\': escaped += "\\\\"; break;
            case '"': escaped += "\\\""; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default:
                if (character < 32 || character == 127) {
                    constexpr char octal[] = "01234567";
                    escaped.push_back('\\');
                    escaped.push_back(octal[(character >> 6) & 7]);
                    escaped.push_back(octal[(character >> 3) & 7]);
                    escaped.push_back(octal[character & 7]);
                } else {
                    escaped.push_back(static_cast<char>(character));
                }
                break;
        }
    }
    return escaped;
}

bool CppEmitter::IsCppIdentifier(const std::string& name) {
    if (name.empty() ||
        !(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) {
        return false;
    }
    for (unsigned char character : name) {
        if (!std::isalnum(character) && character != '_') return false;
    }
    static const std::unordered_set<std::string> keywords = {
        "alignas", "alignof", "asm", "auto", "bool", "break", "case", "catch",
        "char", "class", "const", "constexpr", "continue", "default", "delete",
        "do", "double", "else", "enum", "explicit", "export", "extern", "false",
        "float", "for", "friend", "goto", "if", "inline", "int", "long",
        "namespace", "new", "noexcept", "nullptr", "operator", "private",
        "protected", "public", "register", "return", "short", "signed", "sizeof",
        "static", "struct", "switch", "template", "this", "throw", "true", "try",
        "typedef", "typename", "union", "unsigned", "using", "virtual", "void",
        "volatile", "while"
    };
    return keywords.find(name) == keywords.end();
}

void CppEmitter::VisitLiteralExpr(LiteralExpr& node) {
    const Value& value = node.GetValue();
    if (value.IsString()) m_output << '"' << EscapeScriptString(value.AsString()) << '"';
    else m_output << value.ToString();
}

void CppEmitter::VisitVariableExpr(VariableExpr& node) {
    m_output << node.GetName();
}

void CppEmitter::VisitAssignExpr(AssignExpr& node) {
    m_output << '(';
    PrintNode(node.GetTarget());
    m_output << ' ' << AssignmentOperator(node.GetOp()) << ' ';
    PrintNode(node.GetValue());
    m_output << ')';
}

void CppEmitter::VisitUnaryExpr(UnaryExpr& node) {
    m_output << '(' << (node.GetOp() == UnaryOp::Negate ? "-" : "not ");
    PrintNode(node.GetOperand());
    m_output << ')';
}

void CppEmitter::VisitBinaryExpr(BinaryExpr& node) {
    m_output << '(';
    PrintNode(node.GetLeft());
    m_output << ' ' << BinaryOperator(node.GetOp()) << ' ';
    PrintNode(node.GetRight());
    m_output << ')';
}

void CppEmitter::VisitConditionalExpr(ConditionalExpr& node) {
    m_output << '(';
    PrintNode(node.GetCondition());
    m_output << " ? ";
    PrintNode(node.GetThen());
    m_output << " : ";
    PrintNode(node.GetElse());
    m_output << ')';
}

void CppEmitter::VisitArrayExpr(ArrayExpr& node) {
    m_output << '[';
    for (std::size_t i = 0; i < node.GetElements().size(); ++i) {
        if (i) m_output << ", ";
        PrintNode(node.GetElements()[i].get());
    }
    m_output << ']';
}

void CppEmitter::VisitIndexExpr(IndexExpr& node) {
    PrintNode(node.GetObject());
    m_output << '[';
    PrintNode(node.GetIndex());
    m_output << ']';
}

void CppEmitter::VisitIndexAssignExpr(IndexAssignExpr& node) {
    m_output << '(';
    PrintNode(node.GetTarget());
    m_output << ' ' << AssignmentOperator(node.GetOp()) << ' ';
    PrintNode(node.GetValue());
    m_output << ')';
}

void CppEmitter::VisitCallExpr(CallExpr& node) {
    PrintNode(node.GetCallee());
    m_output << '(';
    for (std::size_t i = 0; i < node.GetArguments().size(); ++i) {
        if (i) m_output << ", ";
        PrintNode(node.GetArguments()[i].get());
    }
    m_output << ')';
}

void CppEmitter::VisitMemberExpr(MemberExpr& node) {
    PrintNode(node.GetObject());
    m_output << '.' << node.GetName();
}

void CppEmitter::VisitExpressionStmt(ExpressionStmt& node) {
    PrintNode(node.GetExpr());
    m_output << ';';
}

void CppEmitter::VisitVarStmt(VarStmt& node) {
    m_output << "var " << node.GetName();
    if (node.GetInitializer()) {
        m_output << " = ";
        PrintNode(node.GetInitializer());
    }
    m_output << ';';
}

void CppEmitter::VisitFunctionStmt(FunctionStmt& node) {
    m_output << "fun " << node.GetName() << '(';
    for (std::size_t i = 0; i < node.GetParameters().size(); ++i) {
        if (i) m_output << ", ";
        m_output << node.GetParameters()[i];
    }
    m_output << ") ";
    PrintNode(node.GetBody());
}

void CppEmitter::VisitClassStmt(ClassStmt& node) {
    m_output << "class " << node.GetName() << " {\n";
    for (const auto& method : node.GetMethods()) {
        PrintNode(method.get());
        m_output << '\n';
    }
    m_output << '}';
}

void CppEmitter::VisitImportStmt(ImportStmt& node) {
    m_output << "import \"" << EscapeScriptString(node.GetPath()) << "\";";
}

void CppEmitter::VisitBlockStmt(BlockStmt& node) {
    m_output << "{\n";
    for (const auto& statement : node.GetStatements()) {
        PrintNode(statement.get());
        m_output << '\n';
    }
    m_output << '}';
}

void CppEmitter::VisitIfStmt(IfStmt& node) {
    m_output << "if (";
    PrintNode(node.GetCondition());
    m_output << ") ";
    PrintNode(node.GetThen());
    if (node.GetElse()) {
        m_output << " else ";
        PrintNode(node.GetElse());
    }
}

void CppEmitter::VisitWhileStmt(WhileStmt& node) {
    m_output << "while (";
    PrintNode(node.GetCondition());
    m_output << ") ";
    PrintNode(node.GetBody());
}

void CppEmitter::VisitForStmt(ForStmt& node) {
    m_output << "for (";
    PrintNode(node.GetInitializer());
    m_output << ' ';
    PrintNode(node.GetCondition());
    m_output << "; ";
    PrintNode(node.GetIncrement());
    m_output << ") ";
    PrintNode(node.GetBody());
}

void CppEmitter::VisitReturnStmt(ReturnStmt& node) {
    m_output << "return";
    if (node.GetValue()) {
        m_output << ' ';
        PrintNode(node.GetValue());
    }
    m_output << ';';
}

void CppEmitter::VisitBreakStmt(BreakStmt&) {
    m_output << "break;";
}

void CppEmitter::VisitContinueStmt(ContinueStmt&) {
    m_output << "continue;";
}

} // namespace Sharp::Scripting
