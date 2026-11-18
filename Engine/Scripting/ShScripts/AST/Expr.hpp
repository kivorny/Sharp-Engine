#pragma once

#include "AstNode.hpp"
#include "../Value.hpp"
#include <string>
#include <vector>

namespace Sharp::Scripting {

class Expr : public AstNode { using AstNode::AstNode; };

enum class AssignOp { Set, Add, Subtract, Multiply, Divide };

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
               std::unique_ptr<Expr> value,
               AssignOp op = AssignOp::Set)
        : Expr(std::move(loc)),
          m_target(std::move(target)),
          m_value(std::move(value)),
          m_op(op) {}

    void Accept(AstVisitor& v) override;

    Expr* GetTarget() const noexcept { return m_target.get(); }
    Expr* GetValue()  const noexcept { return m_value.get(); }
    AssignOp GetOp() const noexcept { return m_op; }

private:
    std::unique_ptr<Expr> m_target;
    std::unique_ptr<Expr> m_value;
    AssignOp m_op;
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

class ConditionalExpr : public Expr {
public:
    ConditionalExpr(SourceLocation loc,
                    std::unique_ptr<Expr> condition,
                    std::unique_ptr<Expr> thenBranch,
                    std::unique_ptr<Expr> elseBranch)
        : Expr(std::move(loc)),
          m_condition(std::move(condition)),
          m_then(std::move(thenBranch)),
          m_else(std::move(elseBranch)) {}

    void Accept(AstVisitor& v) override;
    Expr* GetCondition() const noexcept { return m_condition.get(); }
    Expr* GetThen() const noexcept { return m_then.get(); }
    Expr* GetElse() const noexcept { return m_else.get(); }

private:
    std::unique_ptr<Expr> m_condition;
    std::unique_ptr<Expr> m_then;
    std::unique_ptr<Expr> m_else;
};

class ArrayExpr : public Expr {
public:
    ArrayExpr(SourceLocation loc, std::vector<std::unique_ptr<Expr>> elements)
        : Expr(std::move(loc)), m_elements(std::move(elements)) {}

    void Accept(AstVisitor& v) override;
    const std::vector<std::unique_ptr<Expr>>& GetElements() const noexcept {
        return m_elements;
    }

private:
    std::vector<std::unique_ptr<Expr>> m_elements;
};

class IndexExpr : public Expr {
public:
    IndexExpr(SourceLocation loc, std::unique_ptr<Expr> object, std::unique_ptr<Expr> index)
        : Expr(std::move(loc)), m_object(std::move(object)), m_index(std::move(index)) {}

    void Accept(AstVisitor& v) override;
    Expr* GetObject() const noexcept { return m_object.get(); }
    Expr* GetIndex() const noexcept { return m_index.get(); }

private:
    std::unique_ptr<Expr> m_object;
    std::unique_ptr<Expr> m_index;
};

class IndexAssignExpr : public Expr {
public:
    IndexAssignExpr(SourceLocation loc, std::unique_ptr<IndexExpr> target,
                    std::unique_ptr<Expr> value, AssignOp op = AssignOp::Set)
        : Expr(std::move(loc)), m_target(std::move(target)),
          m_value(std::move(value)), m_op(op) {}

    void Accept(AstVisitor& v) override;
    IndexExpr* GetTarget() const noexcept { return m_target.get(); }
    Expr* GetValue() const noexcept { return m_value.get(); }
    AssignOp GetOp() const noexcept { return m_op; }

private:
    std::unique_ptr<IndexExpr> m_target;
    std::unique_ptr<Expr> m_value;
    AssignOp m_op;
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
