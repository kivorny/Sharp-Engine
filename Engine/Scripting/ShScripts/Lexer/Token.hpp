#pragma once

#include "../Diagnostics/SourceLocation.hpp"
#include <string>
#include <utility>
#include <variant>

namespace Sharp::Scripting {

enum class TokenType {
    // Literais
    Number,
    String,
    Identifier,

    // Palavras-chave
    Var, If, Else, While, For,
    Return, Break, Continue,
    True, False, Nil,
    And, Or, Not,
    Fun, Self, Class, Import,

    // Operadores
    Plus, Minus, Star, Slash, Percent,
    PlusEqual, MinusEqual, StarEqual, SlashEqual,
    Equal, EqualEqual,
    Bang, BangEqual,
    Less, LessEqual,
    Greater, GreaterEqual,

    // Pontuação
    LeftParen, RightParen,
    LeftBrace, RightBrace,
    LeftBracket, RightBracket,
    Comma, Dot, Semicolon, Colon,
    Question,

    // Especiais
    Invalid,
    Eof
};

struct Token {
    TokenType Type = TokenType::Eof;
    std::string Lexeme;
    SourceLocation Location;
    // Literal: double (Number) ou std::string (String). monostate = sem valor.
    std::variant<std::monostate, double, std::string> Literal;

    Token() = default;

    Token(TokenType t, std::string lex, SourceLocation loc)
        : Type(t), Lexeme(std::move(lex)), Location(std::move(loc)) {}

    Token(TokenType t, std::string lex, SourceLocation loc, double num)
        : Type(t), Lexeme(std::move(lex)), Location(std::move(loc)), Literal(num) {}

    Token(TokenType t, std::string lex, SourceLocation loc, std::string str)
        : Type(t), Lexeme(std::move(lex)), Location(std::move(loc)), Literal(std::move(str)) {}

    bool IsLiteral() const noexcept {
        return std::holds_alternative<double>(Literal) ||
               std::holds_alternative<std::string>(Literal);
    }

    double AsNumber() const { return std::get<double>(Literal); }
    const std::string& AsString() const { return std::get<std::string>(Literal); }
};

} // namespace Sharp::Scripting
