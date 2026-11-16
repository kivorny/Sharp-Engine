#pragma once

#include "AstNode.hpp"
#include "../Value.hpp"
#include <string>
#include <vector>

namespace Sharp::Scripting {

class Expr : public AstNode { using AstNode::AstNode; };

class LiteralExpr : public Expr {
public:
    LiteralExpr(SourceLocation loc, Value value)
        : Expr(std::move(loc)), m_value(std::move(value)) {}

    void Accept(AstVisitor& v) override;

    const Value& GetValue() const noexcept { return m_value; }

private:
    Value m_value;
};

class VariableExpr : public Expr {
public:
    VariableExpr(SourceLocation loc, std::string name)
        : Expr(std::move(loc)), m_name(std::move(name)) {}

    void Accept(AstVisitor& v) override;

    const std::string& GetName() const noexcept { return m_name; }

private:
    std::string m_name;
};

class AssignExpr : public Expr {
public:
    AssignExpr(SourceLocation loc,
               std::unique_ptr<Expr> target,
               std::unique_ptr<Expr> value)
        : Expr(std::move(loc)),
          m_target(std::move(target)),
          m_value(std::move(value)) {}

    void Accept(AstVisitor& v) override;

    Expr* GetTarget() const noexcept { return m_target.get(); }
    Expr* GetValue()  const noexcept { return m_value.get(); }

private:
    std::unique_ptr<Expr> m_target;
    std::unique_ptr<Expr> m_value;
};

enum class UnaryOp { Negate, Not };

class UnaryExpr : public Expr {
public:
    UnaryExpr(SourceLocation loc, UnaryOp op, std::unique_ptr<Expr> operand)
        : Expr(std::move(loc)), m_op(op), m_operand(std::move(operand)) {}

    void Accept(AstVisitor& v) override;

    UnaryOp       GetOp()      const noexcept { return m_op; }
    Expr*         GetOperand() const noexcept { return m_operand.get(); }

private:
    UnaryOp m_op;
    std::unique_ptr<Expr> m_operand;
};

enum class BinaryOp {
    Add, Sub, Mul, Div, Mod,
    Equal, NotEqual,
    Less, LessEqual, Greater, GreaterEqual,
    And, Or
};

class BinaryExpr : public Expr {
public:
    BinaryExpr(SourceLocation loc,
               std::unique_ptr<Expr> left,
               BinaryOp op,
               std::unique_ptr<Expr> right)
        : Expr(std::move(loc)),
          m_left(std::move(left)),
          m_op(op),
          m_right(std::move(right)) {}

    void Accept(AstVisitor& v) override;

    Expr*    GetLeft()  const noexcept { return m_left.get(); }
    BinaryOp GetOp()    const noexcept { return m_op; }
    Expr*    GetRight() const noexcept { return m_right.get(); }

private:
    std::unique_ptr<Expr> m_left;
    BinaryOp m_op;
    std::unique_ptr<Expr> m_right;
};

class CallExpr : public Expr {
public:
    CallExpr(SourceLocation loc,
             std::unique_ptr<Expr> callee,
             std::vector<std::unique_ptr<Expr>> arguments)
        : Expr(std::move(loc)),
          m_callee(std::move(callee)),
          m_arguments(std::move(arguments)) {}

    void Accept(AstVisitor& v) override;

    Expr* GetCallee() const noexcept { return m_callee.get(); }
    const std::vector<std::unique_ptr<Expr>>& GetArguments() const noexcept {
        return m_arguments;
    }

private:
    std::unique_ptr<Expr> m_callee;
    std::vector<std::unique_ptr<Expr>> m_arguments;
};

class MemberExpr : public Expr {
public:
    MemberExpr(SourceLocation loc, std::unique_ptr<Expr> object, std::string name)
        : Expr(std::move(loc)),
          m_object(std::move(object)),
          m_name(std::move(name)) {}

    void Accept(AstVisitor& v) override;

    Expr* GetObject() const noexcept { return m_object.get(); }
    const std::string& GetName() const noexcept { return m_name; }

private:
    std::unique_ptr<Expr> m_object;
    std::string m_name;
};

} // namespace Sharp::Scripting
