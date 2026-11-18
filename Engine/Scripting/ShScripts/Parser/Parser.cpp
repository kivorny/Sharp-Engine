#include "Parser.hpp"
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace Sharp::Scripting {

// Exceção interna usada para desenrolar a pilha de parsing em caso de erro.
// Nunca vaza para fora de Parse().
namespace {
    struct ParseError {};
}

Parser::Parser(std::vector<Token> tokens, DiagnosticEngine& diagnostics)
    : m_tokens(std::move(tokens)),
      m_current(0),
      m_diagnostics(diagnostics) {
    if (m_tokens.empty() || m_tokens.back().Type != TokenType::Eof) {
        SourceLocation location = m_tokens.empty() ? SourceLocation{} : m_tokens.back().Location;
        m_tokens.emplace_back(TokenType::Eof, "", std::move(location));
    }
}

// ============================================================================
// Helpers de token
// ============================================================================

const Token& Parser::Current() const {
    return m_tokens[std::min(m_current, m_tokens.size() - 1)];
}

const Token& Parser::Previous() const {
    return m_tokens[m_current == 0 ? 0 : m_current - 1];
}

bool Parser::IsAtEnd() const {
    return Current().Type == TokenType::Eof;
}

bool Parser::Check(TokenType type) const {
    if (IsAtEnd()) return type == TokenType::Eof;
    return Current().Type == type;
}

bool Parser::Match(TokenType type) {
    if (!Check(type)) return false;
    Advance();
    return true;
}

const Token& Parser::Advance() {
    if (!IsAtEnd()) m_current++;
    return Previous();
}

const Token& Parser::Consume(TokenType type, const char* message) {
    if (Check(type)) return Advance();
    m_diagnostics.ReportError(Current().Location, message);
    throw ParseError{};
}

void Parser::Synchronize() {
    if (!IsAtEnd()) Advance();

    while (!IsAtEnd()) {
        if (Previous().Type == TokenType::Semicolon) return;

        switch (Current().Type) {
            case TokenType::Var:
            case TokenType::Class:
            case TokenType::Import:
            case TokenType::Fun:
            case TokenType::If:
            case TokenType::While:
            case TokenType::For:
            case TokenType::Return:
            case TokenType::Break:
            case TokenType::Continue:
            case TokenType::RightBrace:
                return;
            default:
                break;
        }
        Advance();
    }
}

// ============================================================================
// Ponto de entrada
// ============================================================================

std::vector<std::unique_ptr<Stmt>> Parser::Parse() {
    std::vector<std::unique_ptr<Stmt>> statements;

    while (!IsAtEnd()) {
        try {
            statements.push_back(Declaration());
        } catch (ParseError&) {
            Synchronize();
        }
    }

    return statements;
}

// ============================================================================
// Statements
// ============================================================================

std::unique_ptr<Stmt> Parser::Declaration() {
    if (Match(TokenType::Fun)) return FunctionDeclaration();
    if (Match(TokenType::Var)) return VarDeclaration();
    if (Match(TokenType::Class)) return ClassDeclaration();
    if (Match(TokenType::Import)) return ImportStatement();
    return Statement();
}

std::unique_ptr<FunctionStmt> Parser::FunctionDeclaration() {
    const SourceLocation loc = Previous().Location;
    Token name = Consume(TokenType::Identifier, "esperado nome da função");
    Consume(TokenType::LeftParen, "esperado '(' após nome da função");

    std::vector<std::string> parameters;
    std::unordered_set<std::string> parameterNames;
    if (!Check(TokenType::RightParen)) {
        do {
            if (parameters.size() >= 255) {
                m_diagnostics.ReportError(Current().Location,
                                          "uma função pode ter no máximo 255 parâmetros");
                throw ParseError{};
            }
            Token parameter =
                Consume(TokenType::Identifier, "esperado nome de parâmetro");
            if (!parameterNames.insert(parameter.Lexeme).second) {
                m_diagnostics.ReportError(parameter.Location,
                                          "parâmetro duplicado: '" + parameter.Lexeme + "'");
                throw ParseError{};
            }
            parameters.push_back(std::move(parameter.Lexeme));
        } while (Match(TokenType::Comma));
    }
    Consume(TokenType::RightParen, "esperado ')' após parâmetros");
    Consume(TokenType::LeftBrace, "esperado '{' antes do corpo da função");
    auto body = BlockStatement();
    return std::make_unique<FunctionStmt>(loc, name.Lexeme,
                                          std::move(parameters), std::move(body));
}

std::unique_ptr<Stmt> Parser::ClassDeclaration() {
    const SourceLocation loc = Previous().Location;
    Token name = Consume(TokenType::Identifier, "esperado nome da classe");
    Consume(TokenType::LeftBrace, "esperado '{' antes dos métodos da classe");
    std::vector<std::unique_ptr<FunctionStmt>> methods;
    std::unordered_set<std::string> methodNames;
    while (!Check(TokenType::RightBrace) && !IsAtEnd()) {
        Consume(TokenType::Fun, "esperado 'fun' antes do método");
        auto method = FunctionDeclaration();
        if (!methodNames.insert(method->GetName()).second) {
            m_diagnostics.ReportError(method->Location(),
                "método duplicado na classe: '" + method->GetName() + "'");
            throw ParseError{};
        }
        methods.push_back(std::move(method));
    }
    Consume(TokenType::RightBrace, "esperado '}' após métodos da classe");
    return std::make_unique<ClassStmt>(loc, name.Lexeme, std::move(methods));
}

std::unique_ptr<Stmt> Parser::ImportStatement() {
    const SourceLocation loc = Previous().Location;
    const Token path = Consume(TokenType::String, "esperado caminho entre aspas após 'import'");
    Match(TokenType::Semicolon);
    return std::make_unique<ImportStmt>(loc, path.AsString());
}

std::unique_ptr<Stmt> Parser::Statement() {
    if (Match(TokenType::LeftBrace)) return BlockStatement();
    if (Match(TokenType::If))        return IfStatement();
    if (Match(TokenType::While))     return WhileStatement();
    if (Match(TokenType::For))       return ForStatement();
    if (Match(TokenType::Return))    return ReturnStatement();
    if (Match(TokenType::Break))     return BreakStatement();
    if (Match(TokenType::Continue))  return ContinueStatement();
    return ExpressionStatement();
}

std::unique_ptr<Stmt> Parser::VarDeclaration() {
    SourceLocation loc = Previous().Location;  // token 'var'
    Token name = Consume(TokenType::Identifier, "esperado nome de variável após 'var'");

    std::unique_ptr<Expr> initializer;
    if (Match(TokenType::Equal)) {
        initializer = Expression();
    }

    Match(TokenType::Semicolon);  // opcional
    return std::make_unique<VarStmt>(std::move(loc), name.Lexeme, std::move(initializer));
}

std::unique_ptr<Stmt> Parser::IfStatement() {
    SourceLocation loc = Previous().Location;  // token 'if'
    Consume(TokenType::LeftParen, "esperado '(' após 'if'");
    auto condition = Expression();
    Consume(TokenType::RightParen, "esperado ')' após condição do 'if'");

    auto thenBranch = Statement();
    std::unique_ptr<Stmt> elseBranch;
    if (Match(TokenType::Else)) {
        elseBranch = Statement();
    }

    return std::make_unique<IfStmt>(std::move(loc), std::move(condition),
                                    std::move(thenBranch), std::move(elseBranch));
}

std::unique_ptr<Stmt> Parser::WhileStatement() {
    SourceLocation loc = Previous().Location;  // token 'while'
    Consume(TokenType::LeftParen, "esperado '(' após 'while'");
    auto condition = Expression();
    Consume(TokenType::RightParen, "esperado ')' após condição do 'while'");

    auto body = Statement();
    return std::make_unique<WhileStmt>(std::move(loc), std::move(condition), std::move(body));
}

std::unique_ptr<Stmt> Parser::ForStatement() {
    const SourceLocation loc = Previous().Location;
    Consume(TokenType::LeftParen, "esperado '(' após 'for'");

    std::unique_ptr<Stmt> initializer;
    if (Match(TokenType::Semicolon)) {
        // Empty initializer.
    } else if (Match(TokenType::Var)) {
        initializer = VarDeclaration();
    } else {
        initializer = ExpressionStatement();
    }

    std::unique_ptr<Expr> condition;
    if (!Check(TokenType::Semicolon)) condition = Expression();
    Consume(TokenType::Semicolon, "esperado ';' após condição do 'for'");

    std::unique_ptr<Expr> increment;
    if (!Check(TokenType::RightParen)) increment = Expression();
    Consume(TokenType::RightParen, "esperado ')' após cláusulas do 'for'");

    auto body = Statement();
    return std::make_unique<ForStmt>(loc, std::move(initializer),
                                     std::move(condition), std::move(increment),
                                     std::move(body));
}

std::unique_ptr<Stmt> Parser::ReturnStatement() {
    SourceLocation loc = Previous().Location;  // token 'return'
    std::unique_ptr<Expr> value;

    if (!Check(TokenType::Semicolon) &&
        !Check(TokenType::RightBrace) &&
        !IsAtEnd()) {
        value = Expression();
    }

    Match(TokenType::Semicolon);  // opcional
    return std::make_unique<ReturnStmt>(std::move(loc), std::move(value));
}

std::unique_ptr<Stmt> Parser::BreakStatement() {
    SourceLocation loc = Previous().Location;  // token 'break'
    Match(TokenType::Semicolon);  // opcional
    return std::make_unique<BreakStmt>(std::move(loc));
}

std::unique_ptr<Stmt> Parser::ContinueStatement() {
    SourceLocation loc = Previous().Location;  // token 'continue'
    Match(TokenType::Semicolon);  // opcional
    return std::make_unique<ContinueStmt>(std::move(loc));
}

std::unique_ptr<Stmt> Parser::BlockStatement() {
    SourceLocation loc = Previous().Location;  // token '{'
    std::vector<std::unique_ptr<Stmt>> statements;

    while (!Check(TokenType::RightBrace) && !IsAtEnd()) {
        try {
            statements.push_back(Declaration());
        } catch (ParseError&) {
            Synchronize();
        }
    }

    Consume(TokenType::RightBrace, "esperado '}' para fechar bloco");
    return std::make_unique<BlockStmt>(std::move(loc), std::move(statements));
}

std::unique_ptr<Stmt> Parser::ExpressionStatement() {
    auto expr = Expression();
    SourceLocation loc = expr->Location();
    Match(TokenType::Semicolon);  // opcional
    return std::make_unique<ExpressionStmt>(std::move(loc), std::move(expr));
}

// ============================================================================
// Expressions
// ============================================================================

std::unique_ptr<Expr> Parser::Expression() {
    return Assignment();
}

std::unique_ptr<Expr> Parser::Assignment() {
    auto expr = Conditional();

    AssignOp assignOp = AssignOp::Set;
    bool isAssignment = true;
    if (Match(TokenType::Equal)) {
        assignOp = AssignOp::Set;
    } else if (Match(TokenType::PlusEqual)) {
        assignOp = AssignOp::Add;
    } else if (Match(TokenType::MinusEqual)) {
        assignOp = AssignOp::Subtract;
    } else if (Match(TokenType::StarEqual)) {
        assignOp = AssignOp::Multiply;
    } else if (Match(TokenType::SlashEqual)) {
        assignOp = AssignOp::Divide;
    } else {
        isAssignment = false;
    }

    if (isAssignment) {
        const SourceLocation loc = Previous().Location;
        auto value = Assignment();
        if (dynamic_cast<VariableExpr*>(expr.get()) ||
            dynamic_cast<MemberExpr*>(expr.get())) {
            return std::make_unique<AssignExpr>(
                std::move(loc), std::move(expr), std::move(value), assignOp);
        }
        if (dynamic_cast<IndexExpr*>(expr.get())) {
            std::unique_ptr<IndexExpr> target(
                static_cast<IndexExpr*>(expr.release()));
            return std::make_unique<IndexAssignExpr>(
                std::move(loc), std::move(target), std::move(value), assignOp);
        }
        m_diagnostics.ReportError(loc, "alvo de atribuição inválido");
        throw ParseError{};
    }

    return expr;
}

std::unique_ptr<Expr> Parser::Conditional() {
    auto condition = Or();
    if (!Match(TokenType::Question)) return condition;
    const SourceLocation loc = Previous().Location;
    auto thenBranch = Assignment();
    Consume(TokenType::Colon, "esperado ':' após o ramo verdadeiro do ternário");
    auto elseBranch = Assignment();
    return std::make_unique<ConditionalExpr>(
        loc, std::move(condition), std::move(thenBranch), std::move(elseBranch));
}

std::unique_ptr<Expr> Parser::Or() {
    auto expr = And();
    while (Match(TokenType::Or)) {
        SourceLocation loc = Previous().Location;
        auto right = And();
        expr = std::make_unique<BinaryExpr>(std::move(loc), std::move(expr),
                                            BinaryOp::Or, std::move(right));
    }
    return expr;
}

std::unique_ptr<Expr> Parser::And() {
    auto expr = Equality();
    while (Match(TokenType::And)) {
        SourceLocation loc = Previous().Location;
        auto right = Equality();
        expr = std::make_unique<BinaryExpr>(std::move(loc), std::move(expr),
                                            BinaryOp::And, std::move(right));
    }
    return expr;
}

std::unique_ptr<Expr> Parser::Equality() {
    auto expr = Comparison();
    while (Match(TokenType::EqualEqual) || Match(TokenType::BangEqual)) {
        Token op = Previous();
        auto right = Comparison();
        BinaryOp binOp = (op.Type == TokenType::EqualEqual) ? BinaryOp::Equal
                                                            : BinaryOp::NotEqual;
        expr = std::make_unique<BinaryExpr>(op.Location, std::move(expr),
                                            binOp, std::move(right));
    }
    return expr;
}

std::unique_ptr<Expr> Parser::Comparison() {
    auto expr = Term();
    while (Match(TokenType::Less) || Match(TokenType::LessEqual) ||
           Match(TokenType::Greater) || Match(TokenType::GreaterEqual)) {
        Token op = Previous();
        auto right = Term();
        BinaryOp binOp;
        switch (op.Type) {
            case TokenType::Less:         binOp = BinaryOp::Less;         break;
            case TokenType::LessEqual:    binOp = BinaryOp::LessEqual;    break;
            case TokenType::Greater:      binOp = BinaryOp::Greater;      break;
            case TokenType::GreaterEqual: binOp = BinaryOp::GreaterEqual; break;
            default:                      binOp = BinaryOp::Less;         break;
        }
        expr = std::make_unique<BinaryExpr>(op.Location, std::move(expr),
                                            binOp, std::move(right));
    }
    return expr;
}

std::unique_ptr<Expr> Parser::Term() {
    auto expr = Factor();
    while (Match(TokenType::Plus) || Match(TokenType::Minus)) {
        Token op = Previous();
        auto right = Factor();
        BinaryOp binOp = (op.Type == TokenType::Plus) ? BinaryOp::Add : BinaryOp::Sub;
        expr = std::make_unique<BinaryExpr>(op.Location, std::move(expr),
                                            binOp, std::move(right));
    }
    return expr;
}

std::unique_ptr<Expr> Parser::Factor() {
    auto expr = Unary();
    while (Match(TokenType::Star) || Match(TokenType::Slash) || Match(TokenType::Percent)) {
        Token op = Previous();
        auto right = Unary();
        BinaryOp binOp;
        switch (op.Type) {
            case TokenType::Star:    binOp = BinaryOp::Mul; break;
            case TokenType::Slash:   binOp = BinaryOp::Div; break;
            case TokenType::Percent: binOp = BinaryOp::Mod; break;
            default:                 binOp = BinaryOp::Mul; break;
        }
        expr = std::make_unique<BinaryExpr>(op.Location, std::move(expr),
                                            binOp, std::move(right));
    }
    return expr;
}

std::unique_ptr<Expr> Parser::Unary() {
    if (Match(TokenType::Minus) || Match(TokenType::Bang) || Match(TokenType::Not)) {
        Token op = Previous();
        auto operand = Unary();
        UnaryOp unOp = (op.Type == TokenType::Minus) ? UnaryOp::Negate : UnaryOp::Not;
        return std::make_unique<UnaryExpr>(op.Location, unOp, std::move(operand));
    }
    return Call();
}

std::unique_ptr<Expr> Parser::Call() {
    auto expr = Primary();

    while (true) {
        if (Match(TokenType::LeftParen)) {
            Token paren = Previous();
            std::vector<std::unique_ptr<Expr>> arguments;
            if (!Check(TokenType::RightParen)) {
                do {
                    arguments.push_back(Expression());
                } while (Match(TokenType::Comma));
            }
            Consume(TokenType::RightParen, "esperado ')' após argumentos da chamada");
            expr = std::make_unique<CallExpr>(paren.Location, std::move(expr),
                                              std::move(arguments));
        } else if (Match(TokenType::Dot)) {
            Token name = Consume(TokenType::Identifier, "esperado nome de membro após '.'");
            expr = std::make_unique<MemberExpr>(name.Location, std::move(expr), name.Lexeme);
        } else if (Match(TokenType::LeftBracket)) {
            const SourceLocation loc = Previous().Location;
            auto index = Expression();
            Consume(TokenType::RightBracket, "esperado ']' após índice");
            expr = std::make_unique<IndexExpr>(loc, std::move(expr), std::move(index));
        } else {
            break;
        }
    }

    return expr;
}

std::unique_ptr<Expr> Parser::Primary() {
    if (Match(TokenType::False)) {
        return std::make_unique<LiteralExpr>(Previous().Location, Value(false));
    }
    if (Match(TokenType::True)) {
        return std::make_unique<LiteralExpr>(Previous().Location, Value(true));
    }
    if (Match(TokenType::Nil)) {
        return std::make_unique<LiteralExpr>(Previous().Location, Value());
    }
    if (Match(TokenType::Number)) {
        return std::make_unique<LiteralExpr>(Previous().Location, Value(Previous().AsNumber()));
    }
    if (Match(TokenType::String)) {
        return std::make_unique<LiteralExpr>(Previous().Location, Value(Previous().AsString()));
    }
    if (Match(TokenType::Identifier)) {
        return std::make_unique<VariableExpr>(Previous().Location, Previous().Lexeme);
    }
    if (Match(TokenType::Self)) {
        return std::make_unique<VariableExpr>(Previous().Location, std::string("self"));
    }
    if (Match(TokenType::LeftParen)) {
        auto expr = Expression();
        Consume(TokenType::RightParen, "esperado ')' após expressão");
        return expr;
    }
    if (Match(TokenType::LeftBracket)) {
        const SourceLocation loc = Previous().Location;
        std::vector<std::unique_ptr<Expr>> elements;
        if (!Check(TokenType::RightBracket)) {
            do {
                elements.push_back(Expression());
            } while (Match(TokenType::Comma) && !Check(TokenType::RightBracket));
        }
        Consume(TokenType::RightBracket, "esperado ']' após elementos do array");
        return std::make_unique<ArrayExpr>(loc, std::move(elements));
    }

    m_diagnostics.ReportError(Current().Location, "expressão esperada");
    throw ParseError{};
}

} // namespace Sharp::Scripting