#pragma once

#include "Token.hpp"
#include "../Diagnostics/DiagnosticEngine.hpp"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Sharp::Scripting {

class Lexer {
public:
    Lexer(std::string fileName,
          const std::string& source,
          DiagnosticEngine& diagnostics);

    // Converte o source inteiro em tokens. Sempre termina com TokenType::Eof.
    // Caracteres inválidos são reportados via DiagnosticEngine e omitidos.
    std::vector<Token> Tokenize();

private:
    bool IsAtEnd() const noexcept;
    char Peek() const noexcept;
    char PeekNext() const noexcept;
    char Advance();
    bool Match(char expected);

    void SkipWhitespaceAndComments();
    Token ScanToken();

    Token ScanNumber(SourceLocation startLoc);
    Token ScanString(SourceLocation startLoc);
    Token ScanIdentifier(SourceLocation startLoc);
    Token MakeToken(TokenType type, SourceLocation loc);

    SourceLocation CurrentLocation() const;

    std::string m_fileName;
    const std::string& m_source;
    DiagnosticEngine& m_diagnostics;

    std::size_t m_start = 0;
    std::size_t m_current = 0;
    std::uint32_t m_line = 1;
    std::uint32_t m_column = 1;

    static const std::unordered_map<std::string, TokenType> s_keywords;
};

} // namespace Sharp::Scripting
