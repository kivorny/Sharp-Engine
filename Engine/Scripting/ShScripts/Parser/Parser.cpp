#include "Parser.hpp"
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
      m_diagnostics(diagnostics) {}

// ============================================================================
// Helpers de token
// ============================================================================

const Token& Parser::Current() const {
    return m_tokens[m_current];
}

const Token& Parser::Previous() const {
    return m_tokens[m_current - 1];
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
    if (Match(TokenType::Var)) return VarDeclaration();
    return Statement();
}

std::unique_ptr<Stmt> Parser::Statement() {
    if (Match(TokenType::LeftBrace)) return BlockStatement();
    if (Match(TokenType::If))        return IfStatement();
    if (Match(TokenType::While))     return WhileStatement();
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
    auto expr = Or();

    if (Match(TokenType::Equal)) {
        SourceLocation loc = Previous().Location;  // token '='
        auto value = Assignment();  // right-associative

        // Target válido: VariableExpr ou MemberExpr
        bool validTarget = dynamic_cast<VariableExpr*>(expr.get()) != nullptr ||
                           dynamic_cast<MemberExpr*>(expr.get()) != nullptr;

        if (!validTarget) {
            m_diagnostics.ReportError(loc, "alvo de atribuição inválido");
            throw ParseError{};
        }

        return std::make_unique<AssignExpr>(std::move(loc), std::move(expr), std::move(value));
    }

    return expr;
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

    m_diagnostics.ReportError(Current().Location, "expressão esperada");
    throw ParseError{};
}

} // namespace Sharp::Scripting