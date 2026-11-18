#include "Engine/Scripting/ShScripts/ShScripts.hpp"
#include "Engine/Scripting/ShScripts/Compiler/CppTranspiler.hpp"
#include "Engine/Scripting/ShScripts/AST/AstPrinter.hpp"
#include "Engine/Scripting/ShScripts/Diagnostics/DiagnosticEngine.hpp"
#include "Engine/Scripting/ShScripts/Lexer/Lexer.hpp"
#include "Engine/Scripting/ShScripts/Parser/Parser.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void TestExecutionAndFunctions() {
    Sharp::Scripting::ShRuntime runtime;
    std::vector<std::string> output;
    runtime.SetOutput([&output](const std::string& line) { output.push_back(line); });

    const std::string source = R"(
        var total = 0;
        fun sum(n) {
            var result = 0;
            for (var i = 0; i < n; i = i + 1) {
                if (i == 2) continue;
                result = result + i;
            }
            return result;
        }
        fun factorial(n) {
            if (n <= 1) return 1;
            return n * factorial(n - 1);
        }
        var closure = nil;
        {
            var base = 40;
            fun addBase(value) { return base + value; }
            closure = addBase;
        }
        total = sum(5);
        var result = factorial(5) + closure(2);
        print("result", result);
    )";

    Check(runtime.Run(source, "functions.sharp"), "functions, scopes and loops execute");
    Check(std::abs(runtime.GetGlobal("total").AsNumber() - 8.0) < 1e-9,
          "for-loop continue executes increment");
    Check(std::abs(runtime.GetGlobal("result").AsNumber() - 162.0) < 1e-9,
          "recursion and closures return values");
    Check(output.size() == 1 && output[0] == "result 162",
          "print supports output redirection");
}

void TestErrorsAndState() {
    Sharp::Scripting::ShRuntime runtime;
    Check(runtime.Run("var value = 5;"), "valid script runs");
    Check(!runtime.Run("value = 1 / 0;", "division.sharp"),
          "division by zero is reported as a runtime failure");
    Check(runtime.Diagnostics().HasErrors(), "runtime diagnostics are retained");
    Check(runtime.Diagnostics().All().front().Location.File == "division.sharp",
          "runtime failures retain their source file");
    Check(!runtime.Run("var broken = ;", "syntax.sharp"),
          "syntax errors prevent script execution");
    Check(runtime.Diagnostics().HasErrors() &&
          runtime.Diagnostics().All().front().Location.File == "syntax.sharp",
          "syntax diagnostics include the source file");
    Check(runtime.Run("value = value + 1;"), "globals persist across script runs");
    Check(runtime.GetGlobal("value").AsNumber() == 6.0,
          "persistent globals keep their values");
    Check(runtime.Run(
              "var shortAnd = false and missing; "
              "var shortOr = true or missing;"),
          "logical operators short-circuit");
    Check(runtime.GetGlobal("shortAnd").AsBool() == false &&
          runtime.GetGlobal("shortOr").AsBool(),
          "short-circuited expressions preserve operand values");
    Check(runtime.Run(
              "var count = 0; "
              "while (count < 5) { count = count + 1; "
              "if (count == 2) continue; if (count == 4) break; }"),
          "while loops support continue and break");
    Check(runtime.GetGlobal("count").AsNumber() == 4.0,
          "while loop control changes the expected iteration count");
    Check(!runtime.Run("break;"), "break outside a loop is rejected");
    Check(!runtime.Run("fun invalidBreak() { break; } "
                       "while (false) { } invalidBreak();"),
          "a caller's loop does not legalize break inside a function");
    Check(!runtime.Run("fun duplicate(parameter, parameter) { }"),
          "duplicate parameters are rejected during parsing");
}

void TestNativeAndMembers() {
    Sharp::Scripting::ShRuntime runtime;
    auto object = std::make_shared<Sharp::Scripting::ScriptInstance>("TestObject");
    runtime.DefineNative("makeObject", 0,
        [object](const std::vector<Sharp::Scripting::Value>&) {
            return Sharp::Scripting::Value(object);
        });
    Check(runtime.Run("var item = makeObject(); item.answer = sqrt(81);"),
          "host native functions and instance members work");
    Check(object->Get("answer") && object->Get("answer")->AsNumber() == 9.0,
          "native objects can receive script-assigned fields");
    Check(!runtime.Run("makeObject(1);"), "native arity errors are reported");
    Check(!runtime.Run("sqrt(\"wrong type\");"),
          "native type errors become source-located runtime diagnostics");
}

void TestLexerAndPrinter() {
    Sharp::Scripting::ShRuntime runtime;
    std::vector<std::string> output;
    runtime.SetOutput([&output](const std::string& line) { output.push_back(line); });
    const std::string source =
        "# line comment\n"
        "/* block\n comment */ var value = 1.5e2; // trailing comment\n"
        "print(\"line\\n\\\"quoted\\\"\");";
    Check(runtime.Run(source, "lexer.sharp"),
          "comments, scientific notation, and escaped strings are supported");
    Check(runtime.GetGlobal("value").AsNumber() == 150.0,
          "scientific notation has the expected value");
    Check(output.size() == 1 && output[0] == "line\n\"quoted\"",
          "string escapes are decoded");

    Sharp::Scripting::DiagnosticEngine diagnostics;
    Sharp::Scripting::Lexer lexer("printer.sharp", "1 + 2;", diagnostics);
    Sharp::Scripting::Parser parser(lexer.Tokenize(), diagnostics);
    auto statements = parser.Parse();
    Sharp::Scripting::AstPrinter printer;
    Check(!statements.empty() &&
          printer.Print(*statements.front()) == "(expr (+ 1 2))",
          "AST printer renders expression trees");
}

void TestCppTranspiler() {
    Sharp::Scripting::CppTranspiler transpiler;
    const auto result = transpiler.Transpile(
        "var message = \"hello\\nworld\"; print(message);",
        "Scripts/Main.sharp",
        "RunMain"
    );
    Check(result.Success, "valid ShScripts source generates C++");
    Check(result.Source.find("bool RunMain(Sharp::Scripting::ShRuntime& runtime)") != std::string::npos,
          "generated C++ provides an executable runtime bridge");
    Check(result.Source.find("\\n") != std::string::npos &&
          result.Source.find("Scripts/Main.sharp") != std::string::npos,
          "generated C++ safely preserves source and diagnostic filename");

    const auto invalid = transpiler.Transpile("var broken = ;", "broken.sharp", "RunBroken");
    Check(!invalid.Success && !invalid.Diagnostics.empty(),
          "invalid ShScripts source returns parser diagnostics instead of C++");
    const auto invalidName = transpiler.Transpile("print(1);", "name.sharp", "bad-name");
    Check(!invalidName.Success, "invalid C++ function identifiers are rejected");
}

} // namespace

int main() {
    TestExecutionAndFunctions();
    TestErrorsAndState();
    TestNativeAndMembers();
    TestLexerAndPrinter();
    TestCppTranspiler();
    if (failures != 0) {
        std::cerr << failures << " ShScripts test(s) failed\n";
        return 1;
    }
    std::cout << "All ShScripts tests passed\n";
    return 0;
}
