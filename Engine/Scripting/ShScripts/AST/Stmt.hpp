#pragma once

#include "AstNode.hpp"
#include "Expr.hpp"
#include <string>
#include <utility>
#include <vector>

namespace Sharp::Scripting {

class Stmt : public AstNode { using AstNode::AstNode; };

class ExpressionStmt : public Stmt {
public:
    ExpressionStmt(SourceLocation loc, std::unique_ptr<Expr> expr)
        : Stmt(std::move(loc)), m_expr(std::move(expr)) {}

    void Accept(AstVisitor& v) override;
    Expr* GetExpr() const noexcept { return m_expr.get(); }

private:
    std::unique_ptr<Expr> m_expr;
};

class VarStmt : public Stmt {
public:
    VarStmt(SourceLocation loc,
            std::string name,
            std::unique_ptr<Expr> initializer)
        : Stmt(std::move(loc)),
          m_name(std::move(name)),
          m_initializer(std::move(initializer)) {}

    void Accept(AstVisitor& v) override;

    const std::string& GetName() const noexcept { return m_name; }
    Expr* GetInitializer() const noexcept { return m_initializer.get(); }

private:
    std::string m_name;
    std::unique_ptr<Expr> m_initializer;
};

class FunctionStmt : public Stmt {
public:
    FunctionStmt(SourceLocation loc, std::string name,
                 std::vector<std::string> parameters,
                 std::unique_ptr<Stmt> body)
        : Stmt(std::move(loc)), m_name(std::move(name)),
          m_parameters(std::move(parameters)), m_body(std::move(body)) {}

    void Accept(AstVisitor& v) override;
    const std::string& GetName() const noexcept { return m_name; }
    const std::vector<std::string>& GetParameters() const noexcept { return m_parameters; }
    Stmt* GetBody() const noexcept { return m_body.get(); }

private:
    std::string m_name;
    std::vector<std::string> m_parameters;
    std::unique_ptr<Stmt> m_body;
};

class ClassStmt : public Stmt {
public:
    ClassStmt(SourceLocation loc, std::string name,
              std::vector<std::unique_ptr<FunctionStmt>> methods)
        : Stmt(std::move(loc)), m_name(std::move(name)),
          m_methods(std::move(methods)) {}

    void Accept(AstVisitor& v) override;
    const std::string& GetName() const noexcept { return m_name; }
    const std::vector<std::unique_ptr<FunctionStmt>>& GetMethods() const noexcept {
        return m_methods;
    }

private:
    std::string m_name;
    std::vector<std::unique_ptr<FunctionStmt>> m_methods;
};

class ImportStmt : public Stmt {
public:
    ImportStmt(SourceLocation loc, std::string path)
        : Stmt(std::move(loc)), m_path(std::move(path)) {}

    void Accept(AstVisitor& v) override;
    const std::string& GetPath() const noexcept { return m_path; }

private:
    std::string m_path;
};

class BlockStmt : public Stmt {
public:
    BlockStmt(SourceLocation loc, std::vector<std::unique_ptr<Stmt>> statements)
        : Stmt(std::move(loc)), m_statements(std::move(statements)) {}

    void Accept(AstVisitor& v) override;
    const std::vector<std::unique_ptr<Stmt>>& GetStatements() const noexcept {
        return m_statements;
    }

private:
    std::vector<std::unique_ptr<Stmt>> m_statements;
};

class IfStmt : public Stmt {
public:
    IfStmt(SourceLocation loc,
           std::unique_ptr<Expr> condition,
           std::unique_ptr<Stmt> thenBranch,
           std::unique_ptr<Stmt> elseBranch)
        : Stmt(std::move(loc)),
          m_condition(std::move(condition)),
          m_then(std::move(thenBranch)),
          m_else(std::move(elseBranch)) {}

    void Accept(AstVisitor& v) override;

    Expr* GetCondition() const noexcept { return m_condition.get(); }
    Stmt* GetThen()      const noexcept { return m_then.get(); }
    Stmt* GetElse()      const noexcept { return m_else.get(); }

private:
    std::unique_ptr<Expr> m_condition;
    std::unique_ptr<Stmt> m_then;
    std::unique_ptr<Stmt> m_else;
};

class WhileStmt : public Stmt {
public:
    WhileStmt(SourceLocation loc, std::unique_ptr<Expr> condition, std::unique_ptr<Stmt> body)
        : Stmt(std::move(loc)),
          m_condition(std::move(condition)),
          m_body(std::move(body)) {}

    void Accept(AstVisitor& v) override;
    Expr* GetCondition() const noexcept { return m_condition.get(); }
    Stmt* GetBody()      const noexcept { return m_body.get(); }

private:
    std::unique_ptr<Expr> m_condition;
    std::unique_ptr<Stmt> m_body;
};

class ForStmt : public Stmt {
public:
    ForStmt(SourceLocation loc, std::unique_ptr<Stmt> initializer,
            std::unique_ptr<Expr> condition, std::unique_ptr<Expr> increment,
            std::unique_ptr<Stmt> body)
        : Stmt(std::move(loc)), m_initializer(std::move(initializer)),
          m_condition(std::move(condition)), m_increment(std::move(increment)),
          m_body(std::move(body)) {}

    void Accept(AstVisitor& v) override;
    Stmt* GetInitializer() const noexcept { return m_initializer.get(); }
    Expr* GetCondition() const noexcept { return m_condition.get(); }
    Expr* GetIncrement() const noexcept { return m_increment.get(); }
    Stmt* GetBody() const noexcept { return m_body.get(); }

private:
    std::unique_ptr<Stmt> m_initializer;
    std::unique_ptr<Expr> m_condition;
    std::unique_ptr<Expr> m_increment;
    std::unique_ptr<Stmt> m_body;
};

class ReturnStmt : public Stmt {
public:
    ReturnStmt(SourceLocation loc, std::unique_ptr<Expr> value)
        : Stmt(std::move(loc)), m_value(std::move(value)) {}

    void Accept(AstVisitor& v) override;
    Expr* GetValue() const noexcept { return m_value.get(); }

private:
    std::unique_ptr<Expr> m_value;
};

class BreakStmt : public Stmt {
public:
    explicit BreakStmt(SourceLocation loc) : Stmt(std::move(loc)) {}
    void Accept(AstVisitor& v) override;
};

class ContinueStmt : public Stmt {
public:
    explicit ContinueStmt(SourceLocation loc) : Stmt(std::move(loc)) {}
    void Accept(AstVisitor& v) override;
};

} // namespace Sharp::Scripting
