#pragma once

#include "../Lexer/Token.hpp"
#include "../Diagnostics/DiagnosticEngine.hpp"
#include "../AST/Stmt.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace Sharp::Scripting {

class Parser {
public:
    Parser(std::vector<Token> tokens, DiagnosticEngine& diagnostics);

    // Parseia o vetor de tokens (deve terminar com Eof).
    // Retorna a lista de statements de topo. Em caso de erro, reporta no
    // DiagnosticEngine e tenta se recuperar pulando para o próximo statement.
    std::vector<std::unique_ptr<Stmt>> Parse();

private:
    // ---- Helpers de token ----
    const Token& Current() const;
    const Token& Previous() const;
    bool IsAtEnd() const;
    bool Check(TokenType type) const;
    bool Match(TokenType type);
    const Token& Advance();
    const Token& Consume(TokenType type, const char* message);
    void Synchronize();

    // ---- Statements ----
    std::unique_ptr<Stmt> Declaration();
    std::unique_ptr<Stmt> Statement();
    std::unique_ptr<FunctionStmt> FunctionDeclaration();
    std::unique_ptr<Stmt> ClassDeclaration();
    std::unique_ptr<Stmt> ImportStatement();
    std::unique_ptr<Stmt> VarDeclaration();
    std::unique_ptr<Stmt> IfStatement();
    std::unique_ptr<Stmt> WhileStatement();
    std::unique_ptr<Stmt> ForStatement();
    std::unique_ptr<Stmt> ReturnStatement();
    std::unique_ptr<Stmt> BreakStatement();
    std::unique_ptr<Stmt> ContinueStatement();
    std::unique_ptr<Stmt> BlockStatement();
    std::unique_ptr<Stmt> ExpressionStatement();

    // ---- Expressions (precedência crescente) ----
    std::unique_ptr<Expr> Expression();
    std::unique_ptr<Expr> Assignment();
    std::unique_ptr<Expr> Conditional();
    std::unique_ptr<Expr> Or();
    std::unique_ptr<Expr> And();
    std::unique_ptr<Expr> Equality();
    std::unique_ptr<Expr> Comparison();
    std::unique_ptr<Expr> Term();
    std::unique_ptr<Expr> Factor();
    std::unique_ptr<Expr> Unary();
    std::unique_ptr<Expr> Call();
    std::unique_ptr<Expr> Primary();

    std::vector<Token> m_tokens;
    std::size_t m_current = 0;
    DiagnosticEngine& m_diagnostics;
};

} // namespace Sharp::Scripting
