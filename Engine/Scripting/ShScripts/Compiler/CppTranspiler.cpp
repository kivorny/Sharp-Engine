#include "CppTranspiler.hpp"

#include "../Diagnostics/DiagnosticEngine.hpp"
#include "../Lexer/Lexer.hpp"
#include "../Parser/Parser.hpp"

#include <cctype>
#include <sstream>
#include <unordered_set>

namespace Sharp::Scripting {
namespace {

std::string EscapeCppString(const std::string& value) {
    std::ostringstream escaped;
    for (unsigned char ch : value) {
        switch (ch) {
            case '\\': escaped << "\\\\"; break;
            case '"': escaped << "\\\""; break;
            case '\n': escaped << "\\n"; break;
            case '\r': escaped << "\\r"; break;
            case '\t': escaped << "\\t"; break;
            default:
                if (ch < 32 || ch == 127) {
                    escaped << '\\'
                            << static_cast<char>('0' + ((ch >> 6) & 7))
                            << static_cast<char>('0' + ((ch >> 3) & 7))
                            << static_cast<char>('0' + (ch & 7));
                } else {
                    escaped << static_cast<char>(ch);
                }
                break;
        }
    }
    return escaped.str();
}

bool IsCppIdentifier(const std::string& name) {
    if (name.empty() ||
        !(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) {
        return false;
    }
    for (unsigned char ch : name) {
        if (!(std::isalnum(ch) || ch == '_')) return false;
    }
    static const std::unordered_set<std::string> keywords = {
        "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor",
        "bool", "break", "case", "catch", "char", "char16_t", "char32_t", "class",
        "compl", "concept", "const", "constexpr", "const_cast", "continue", "co_await",
        "co_return", "co_yield", "decltype", "default", "delete", "do", "double",
        "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false",
        "float", "for", "friend", "goto", "if", "inline", "int", "long", "mutable",
        "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or",
        "or_eq", "private", "protected", "public", "register", "reinterpret_cast",
        "requires", "return", "short", "signed", "sizeof", "static", "static_assert",
        "static_cast", "struct", "switch", "template", "this", "thread_local", "throw",
        "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using",
        "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq"
    };
    return keywords.find(name) == keywords.end();
}

} // namespace

CppTranspileResult CppTranspiler::Transpile(
    const std::string& source,
    const std::string& sourceName,
    const std::string& functionName
) const {
    CppTranspileResult result;
    if (!IsCppIdentifier(functionName)) {
        result.Diagnostics.emplace_back(
            "Nome de função C++ inválido: use apenas letras, números e '_'."
        );
        return result;
    }

    DiagnosticEngine diagnostics;
    Lexer lexer(sourceName, source, diagnostics);
    auto tokens = lexer.Tokenize();
    Parser parser(std::move(tokens), diagnostics);
    (void)parser.Parse();

    for (const auto& diagnostic : diagnostics.All()) {
        result.Diagnostics.push_back(diagnostic.Format());
    }
    if (diagnostics.HasErrors()) return result;

    result.Source =
        "#include \"Engine/Scripting/ShScripts/ShScripts.hpp\"\n"
        "#include <string>\n\n"
        "namespace Sharp::Scripting::Generated {\n"
        "bool " + functionName + "(Sharp::Scripting::ShRuntime& runtime) {\n"
        "    static const std::string source = \"" + EscapeCppString(source) + "\";\n"
        "    return runtime.Run(source, \"" + EscapeCppString(sourceName) + "\");\n"
        "}\n"
        "} // namespace Sharp::Scripting::Generated\n";
    result.Success = true;
    return result;
}

} // namespace Sharp::Scripting
