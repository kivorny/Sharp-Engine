#include "Lexer.hpp"
#include <cctype>
#include <stdexcept>

namespace Sharp::Scripting {

const std::unordered_map<std::string, TokenType> Lexer::s_keywords = {
    {"var",      TokenType::Var},
    {"if",       TokenType::If},
    {"else",     TokenType::Else},
    {"while",    TokenType::While},
    {"for",      TokenType::For},
    {"return",   TokenType::Return},
    {"break",    TokenType::Break},
    {"continue", TokenType::Continue},
    {"true",     TokenType::True},
    {"false",    TokenType::False},
    {"nil",      TokenType::Nil},
    {"and",      TokenType::And},
    {"or",       TokenType::Or},
    {"not",      TokenType::Not},
    {"fun",      TokenType::Fun},
    {"self",     TokenType::Self},
    {"class",    TokenType::Class},
    {"import",   TokenType::Import},
};

Lexer::Lexer(std::string fileName,
             const std::string& source,
             DiagnosticEngine& diagnostics)
    : m_fileName(std::move(fileName)),
      m_source(source),
      m_diagnostics(diagnostics) {}

bool Lexer::IsAtEnd() const noexcept {
    return m_current >= m_source.size();
}

char Lexer::Peek() const noexcept {
    if (IsAtEnd()) return '\0';
    return m_source[m_current];
}

char Lexer::PeekNext() const noexcept {
    if (m_current + 1 >= m_source.size()) return '\0';
    return m_source[m_current + 1];
}

char Lexer::Advance() {
    char c = m_source[m_current++];
    if (c == '\n') {
        m_line++;
        m_column = 1;
    } else {
        m_column++;
    }
    return c;
}

bool Lexer::Match(char expected) {
    if (IsAtEnd()) return false;
    if (m_source[m_current] != expected) return false;
    Advance();
    return true;
}

SourceLocation Lexer::CurrentLocation() const {
    return SourceLocation(m_fileName, m_line, m_column,
                          static_cast<std::uint32_t>(m_current));
}

std::vector<Token> Lexer::Tokenize() {
    std::vector<Token> tokens;
    tokens.reserve(m_source.size() / 3);

    while (true) {
        SkipWhitespaceAndComments();
        if (IsAtEnd()) break;

        m_start = m_current;
        Token tok = ScanToken();
        if (tok.Type != TokenType::Invalid) {
            tokens.push_back(std::move(tok));
        }
    }

    tokens.push_back(Token(TokenType::Eof, "", CurrentLocation()));
    return tokens;
}

void Lexer::SkipWhitespaceAndComments() {
    while (!IsAtEnd()) {
        char c = Peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            Advance();
        } else if (c == '#') {
            while (!IsAtEnd() && Peek() != '\n') Advance();
        } else if (c == '/' && PeekNext() == '/') {
            Advance();
            Advance();
            while (!IsAtEnd() && Peek() != '\n') Advance();
        } else if (c == '/' && PeekNext() == '*') {
            const SourceLocation start = CurrentLocation();
            Advance();
            Advance();
            while (!IsAtEnd() && !(Peek() == '*' && PeekNext() == '/')) {
                Advance();
            }
            if (IsAtEnd()) {
                m_diagnostics.ReportError(start, "comentário de bloco não fechado");
                return;
            }
            Advance();
            Advance();
        } else {
            break;
        }
    }
}

Token Lexer::ScanToken() {
    SourceLocation loc = CurrentLocation();
    char c = Advance();

    switch (c) {
        case '(': return MakeToken(TokenType::LeftParen, loc);
        case ')': return MakeToken(TokenType::RightParen, loc);
        case '{': return MakeToken(TokenType::LeftBrace, loc);
        case '}': return MakeToken(TokenType::RightBrace, loc);
        case '[': return MakeToken(TokenType::LeftBracket, loc);
        case ']': return MakeToken(TokenType::RightBracket, loc);
        case ',': return MakeToken(TokenType::Comma, loc);
        case '.': return MakeToken(TokenType::Dot, loc);
        case ';': return MakeToken(TokenType::Semicolon, loc);
        case ':': return MakeToken(TokenType::Colon, loc);
        case '?': return MakeToken(TokenType::Question, loc);
        case '+':
            return Match('=') ? MakeToken(TokenType::PlusEqual, loc)
                              : MakeToken(TokenType::Plus, loc);
        case '-':
            return Match('=') ? MakeToken(TokenType::MinusEqual, loc)
                              : MakeToken(TokenType::Minus, loc);
        case '*':
            return Match('=') ? MakeToken(TokenType::StarEqual, loc)
                              : MakeToken(TokenType::Star, loc);
        case '/':
            return Match('=') ? MakeToken(TokenType::SlashEqual, loc)
                              : MakeToken(TokenType::Slash, loc);
        case '%': return MakeToken(TokenType::Percent, loc);

        case '=':
            return Match('=') ? MakeToken(TokenType::EqualEqual, loc)
                              : MakeToken(TokenType::Equal, loc);
        case '!':
            return Match('=') ? MakeToken(TokenType::BangEqual, loc)
                              : MakeToken(TokenType::Bang, loc);
        case '<':
            return Match('=') ? MakeToken(TokenType::LessEqual, loc)
                              : MakeToken(TokenType::Less, loc);
        case '>':
            return Match('=') ? MakeToken(TokenType::GreaterEqual, loc)
                              : MakeToken(TokenType::Greater, loc);

        case '"':
            return ScanString(loc);
    }

    if (std::isdigit(static_cast<unsigned char>(c))) {
        return ScanNumber(loc);
    }
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        return ScanIdentifier(loc);
    }

    m_diagnostics.ReportError(loc, std::string("caractere inesperado '") + c + "'");
    return Token(TokenType::Invalid, "", loc);
}

Token Lexer::ScanNumber(SourceLocation startLoc) {
    while (std::isdigit(static_cast<unsigned char>(Peek()))) {
        Advance();
    }

    // Parte fracionária: '.' seguido de dígito
    if (Peek() == '.' && std::isdigit(static_cast<unsigned char>(PeekNext()))) {
        Advance();  // consome '.'
        while (std::isdigit(static_cast<unsigned char>(Peek()))) {
            Advance();
        }
    }

    if (Peek() == 'e' || Peek() == 'E') {
        Advance();
        if (Peek() == '+' || Peek() == '-') Advance();
        if (!std::isdigit(static_cast<unsigned char>(Peek()))) {
            const std::string invalid = m_source.substr(m_start, m_current - m_start);
            m_diagnostics.ReportError(startLoc, "expoente inválido em número: " + invalid);
            return Token(TokenType::Invalid, invalid, startLoc);
        }
        while (std::isdigit(static_cast<unsigned char>(Peek()))) Advance();
    }

    std::string lexeme = m_source.substr(m_start, m_current - m_start);
    double value = 0.0;
    try {
        std::size_t parsed = 0;
        value = std::stod(lexeme, &parsed);
        if (parsed != lexeme.size()) throw std::invalid_argument("trailing characters");
    } catch (const std::exception&) {
        m_diagnostics.ReportError(startLoc, "número inválido: " + lexeme);
        return Token(TokenType::Invalid, std::move(lexeme), startLoc);
    }

    return Token(TokenType::Number, std::move(lexeme), startLoc, value);
}

Token Lexer::ScanString(SourceLocation startLoc) {
    std::string content;
    bool invalidEscape = false;
    while (!IsAtEnd() && Peek() != '"') {
        const char current = Advance();
        if (current == '\n') {
            m_diagnostics.ReportError(startLoc, "string não fechada");
            return Token(TokenType::Invalid, "", startLoc);
        }
        if (current != '\\') {
            content.push_back(current);
            continue;
        }
        if (IsAtEnd()) break;
        const char escaped = Advance();
        switch (escaped) {
            case '"': content.push_back('"'); break;
            case '\\': content.push_back('\\'); break;
            case 'n': content.push_back('\n'); break;
            case 'r': content.push_back('\r'); break;
            case 't': content.push_back('\t'); break;
            default:
                m_diagnostics.ReportError(
                    startLoc, std::string("sequência de escape inválida '\\") + escaped + "'");
                invalidEscape = true;
                break;
        }
    }

    if (IsAtEnd()) {
        m_diagnostics.ReportError(startLoc, "string não fechada");
        return Token(TokenType::Invalid, "", startLoc);
    }

    // Consome '"' final
    Advance();

    std::string lexeme = m_source.substr(m_start, m_current - m_start);
    if (invalidEscape) return Token(TokenType::Invalid, std::move(lexeme), startLoc);
    return Token(TokenType::String, std::move(lexeme), startLoc, std::move(content));
}

Token Lexer::ScanIdentifier(SourceLocation startLoc) {
    while (std::isalnum(static_cast<unsigned char>(Peek())) || Peek() == '_') {
        Advance();
    }

    std::string lexeme = m_source.substr(m_start, m_current - m_start);
    auto it = s_keywords.find(lexeme);
    TokenType type = (it != s_keywords.end()) ? it->second : TokenType::Identifier;
    return Token(type, std::move(lexeme), startLoc);
}

Token Lexer::MakeToken(TokenType type, SourceLocation loc) {
    std::string lexeme = m_source.substr(m_start, m_current - m_start);
    return Token(type, std::move(lexeme), std::move(loc));
}

} // namespace Sharp::Scripting
