#include "Engine/Scripting/ShScripts/ShScripts.hpp"
#include "Engine/Scripting/ShScripts/Compiler/CppTranspiler.hpp"
#include "Engine/Scripting/ShScripts/AST/AstPrinter.hpp"
#include "Engine/Scripting/ShScripts/Diagnostics/DiagnosticEngine.hpp"
#include "Engine/Scripting/ShScripts/Export/CodeGen/ScriptCodeGen.hpp"
#include "Engine/Scripting/ShScripts/Lexer/Lexer.hpp"
#include "Engine/Scripting/ShScripts/Parser/Parser.hpp"
#include "Functions/Editor/ScriptNodeBindings.hpp"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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

void TestArraysStringsAndExpressions() {
    Sharp::Scripting::ShRuntime runtime;
    const std::string source = R"(
        var lista = [1, 2, "texto", true,];
        lista[0] = 99;
        lista[1] += 3;
        push(lista, "fim");
        insert(lista, 1, 7);
        var removed = remove(lista, 1);
        var popped = pop(lista);
        var nome = "Ana";
        var mensagem = "Olá {nome}, vida: {lista[0]}";
        var escaped = "chaves {{nome}}";
        var score = 10;
        score += 5;
        score -= 2;
        score *= 2;
        score /= 2;
        var categoria = score >= 13 ? "alta" : "baixa";
        var lazy = true ? 42 : undefinedName;
        var capitalizada = maiusculo("Sharp");
        var minuscula = minusculo("SCRIPT");
        var capitalizadaUtf8 = maiusculo("ação");
        var minusculaUtf8 = minusculo("AÇÃO");
        var substituida = substituir("abracadabra", "abra", "X");
        var contains = contem(mensagem, "Ana");
        var stringSize = tamanho("sharp");
        var unicodeSize = tamanho("ação");
        var unicodeLen = len("ação");
        var arraySize = len(lista);
    )";
    Check(runtime.Run(source, "arrays.shscripts"),
          "arrays, interpolation, compound assignments, and ternary execute");
    const auto array = runtime.GetGlobal("lista").AsArray();
    Check(array && array->Elements.size() == 4 &&
          array->Elements[0].AsNumber() == 99 &&
          array->Elements[1].AsNumber() == 5,
          "array indexing and assignment mutate the original array");
    Check(runtime.GetGlobal("removed").AsNumber() == 7 &&
          runtime.GetGlobal("popped").AsString() == "fim",
          "array insert/remove/pop return the expected values");
    Check(runtime.GetGlobal("arraySize").AsNumber() == 4 &&
          runtime.GetGlobal("stringSize").AsNumber() == 5 &&
          runtime.GetGlobal("unicodeSize").AsNumber() == 4 &&
          runtime.GetGlobal("unicodeLen").AsNumber() == 4,
          "array and string lengths are available");
    Check(runtime.GetGlobal("mensagem").AsString() == "Olá Ana, vida: 99" &&
          runtime.GetGlobal("escaped").AsString() == "chaves {nome}",
          "string interpolation evaluates expressions and escaped braces stay literal");
    Check(runtime.GetGlobal("score").AsNumber() == 13 &&
          runtime.GetGlobal("categoria").AsString() == "alta" &&
          runtime.GetGlobal("lazy").AsNumber() == 42,
          "compound assignment and lazy ternary select the right result");
    Check(runtime.GetGlobal("capitalizada").AsString() == "SHARP" &&
          runtime.GetGlobal("minuscula").AsString() == "script" &&
          runtime.GetGlobal("capitalizadaUtf8").AsString() == "AÇÃO" &&
          runtime.GetGlobal("minusculaUtf8").AsString() == "ação" &&
          runtime.GetGlobal("substituida").AsString() == "XcadX" &&
          runtime.GetGlobal("contains").AsBool(),
          "string utility functions return expected values");

    Check(!runtime.Run("var valores = [1]; valores[1];", "bad-index.shscripts"),
          "out-of-range array access reports a runtime diagnostic");
    Check(!runtime.Run("var valores = []; pop(valores);", "empty-pop.shscripts"),
          "popping an empty array reports a runtime diagnostic");
}

void TestClassesAndBoundMethods() {
    Sharp::Scripting::ShRuntime runtime;
    const std::string source = R"(
        class Jogador {
            fun init(nome, vida) {
                self.nome = nome;
                self.vida = vida;
            }
            fun atacar(dano) {
                self.vida -= dano;
            }
            fun descricao() {
                return "{self.nome}: {self.vida}";
            }
        }
        var jogador = Jogador("Hero", 100);
        var ataque = jogador.atacar;
        ataque(30);
        var descricao = jogador.descricao();
    )";
    Check(runtime.Run(source, "classes.shscripts"),
          "classes construct instances, initialize fields, and bind methods");
    const auto instance = runtime.GetGlobal("jogador").AsInstance();
    Check(instance && instance->TypeName() == "Jogador" &&
          instance->Get("nome") && instance->Get("nome")->AsString() == "Hero" &&
          instance->Get("vida") && instance->Get("vida")->AsNumber() == 70,
          "class fields and self assignment are stored in ScriptInstance");
    Check(runtime.GetGlobal("descricao").AsString() == "Hero: 70",
          "bound methods keep self when stored in a variable");
    Check(!runtime.Run(
              "class SemInit { fun executar() { return 1; } } SemInit(1);",
              "class-arity.shscripts"),
          "classes without init reject constructor arguments");
    Check(!runtime.Run(
              "class ComInit { fun init(valor) { self.valor = valor; } } ComInit();",
              "init-arity.shscripts"),
          "init argument count is checked");
}

void TestImportsAndDiagnostics() {
    namespace fs = std::filesystem;
    const fs::path directory = fs::current_path() / "tests" / "temp_shscripts_import";
    std::error_code ec;
    fs::remove_all(directory, ec);
    fs::create_directories(directory / "Nested");
    {
        std::ofstream(directory / "Utils.shscripts")
            << "fun soma(a, b) { return a + b; }\n"
               "import \"Nested/Inner.shscripts\";\n";
        std::ofstream(directory / "Nested" / "Inner.shscripts")
            << "var nested = 40;\n";
        std::ofstream(directory / "CycleA.shscripts")
            << "var cycleA = 10;\nimport \"CycleB.shscripts\";\n";
        std::ofstream(directory / "CycleB.shscripts")
            << "var cycleB = 20;\nimport \"CycleA.shscripts\";\n";
    }

    Sharp::Scripting::ShRuntime runtime;
    const std::string source =
        "import \"Utils.shscripts\";\n"
        "import \"Utils.shscripts\";\n"
        "import \"CycleA.shscripts\";\n"
        "var result = soma(2, 3) + nested + cycleA + cycleB;\n";
    Check(runtime.Run(source, (directory / "Main.shscripts").string()),
          "imports resolve relative paths, share globals, and break cycles");
    Check(runtime.GetGlobal("result").AsNumber() == 75,
          "imported declarations execute in the same global environment");
    Check(runtime.Diagnostics().WarningCount() >= 2,
          "duplicate and circular imports produce warnings without failing");
    Check(!runtime.Run("import \"Missing.shscripts\";",
                       (directory / "Main.shscripts").string()),
          "missing imports produce an error");
    Check(!runtime.Run("import \"Legacy.sharp\";",
                       (directory / "Main.shscripts").string()),
          "imports reject extensions other than .shscripts");

    Check(!runtime.Run("pront(\"typo\");", "suggestion.shscripts"),
          "undefined variable remains a runtime error");
    Check(!runtime.Diagnostics().All().empty() &&
          runtime.Diagnostics().All().front().Message.find("Você quis dizer 'print'?") !=
              std::string::npos,
          "undefined-variable diagnostics suggest a similar global name");

    Check(!runtime.Run(
              "fun outer() { inner(); } "
              "fun inner() { var value = 1 / 0; } outer();",
              "stack.shscripts"),
          "nested runtime failures remain errors");
    const std::string stackMessage = runtime.Diagnostics().All().front().Message;
    Check(stackMessage.find("at outer") != std::string::npos &&
          stackMessage.find("at inner") != std::string::npos,
          "runtime diagnostics include the function call stack");
    fs::remove_all(directory, ec);
}

void TestCppEmitter() {
    namespace fs = std::filesystem;
    Sharp::Scripting::CppEmitter emitter;
    const auto result = emitter.Generate(
        "var values = [1, 2]; values[0] += 3; "
        "class Counter { fun init(value) { self.value = value; } } "
        "fun twice(n) { return n * 2; }",
        "Generated.shscripts",
        "RunGenerated"
    );
    Check(result.Success, "CppEmitter accepts valid ShScripts source");
    Check(result.Source.find("static bool RunGenerated") != std::string::npos &&
          result.Source.find("values[0] += 3") != std::string::npos &&
          result.Source.find("class Counter") != std::string::npos,
          "CppEmitter emits a static C++ bridge containing the complete AST source");

    const fs::path directory = fs::current_path() / "tests" / "temp_shscripts_codegen";
    std::error_code ec;
    fs::create_directories(directory, ec);
    const fs::path cppPath = directory / "Generated.cpp";
    const fs::path objectPath = directory / "Generated.o";
    {
        std::ofstream output(cppPath, std::ios::binary);
        output << result.Source;
    }
    const std::string command =
        "c++ -std=c++20 -I\"" + fs::current_path().string() +
        "\" -c \"" + cppPath.string() + "\" -o \"" + objectPath.string() + "\"";
    Check(std::system(command.c_str()) == 0 && fs::is_regular_file(objectPath),
          "CppEmitter output compiles as valid C++20");
    const auto invalid = emitter.Generate("var broken = ;", "broken.shscripts");
    Check(!invalid.Success && !invalid.Diagnostics.empty(),
          "CppEmitter returns syntax diagnostics for invalid scripts");
    fs::remove_all(directory, ec);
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

// Script controla o node + todos os descendentes (Cena3D = tudo).
void TestNodeHierarchyBindings() {
    using namespace Sharp::Functions;
    auto cena = std::make_shared<SceneNode>(1, "Cena3D", "Cena3D");
    auto corpo = std::make_shared<SceneNode>(2, "Corpo", "Node3D");
    auto braco = std::make_shared<SceneNode>(3, "Braco", "Node3D");
    auto mao = std::make_shared<SceneNode>(4, "Mao", "Node3D");
    auto pe = std::make_shared<SceneNode>(5, "Pe", "Node3D");
    cena->AddChild(corpo);
    corpo->AddChild(braco);
    braco->AddChild(mao);
    corpo->AddChild(pe);
    cena->scriptPath = "Scripts/Cena.shscripts";

    std::vector<std::shared_ptr<SceneNode>> scripts;
    CollectScriptNodes(cena, scripts);
    Check(scripts.size() == 1 && scripts[0] == cena,
          "script nodes collected parent-first");

    std::vector<NodeTransformSnapshot> snapshot;
    SnapshotTransforms(cena, snapshot);

    Sharp::Scripting::ShRuntime runtime;
    std::vector<std::string> output;
    runtime.SetOutput([&output](const std::string& line) {
        output.push_back(line);
    });
    InstallNodeScriptBindings(runtime, cena);
    Check(runtime.Run(R"(
        eu.definirPosicao(0, 1, 0);
        var m = descendente("Corpo/Braco/Mao");
        m.definirPosicao(1, 2, 3);
        m.mover(0, 0.5, 0);
        descendente("Pe").esconder();
        filho("Corpo").girar(0, 90, 0);
        print(eu.nome(), m.nome(), m.posicao()[1],
              descendente("Pe").visivel());
        print(len(descendentes()), len(filhos()));
        fun atualizar(delta) { descendente("Mao").mover(delta, 0, 0); }
    )", "Scripts/Cena.shscripts"),
          "hierarchy script runs from Cena3D");
    Check(cena->position[1] == 1.0f && mao->position[1] == 2.5f &&
              !pe->visible && corpo->rotation[1] == 90.0f,
          "script controls self, grandchildren and great-grandchildren");
    Check(output.size() == 2 && output[0] == "Cena3D Mao 2.5 false" &&
              output[1] == "4 1",
          "descendentes()/filhos() list the whole subtree");
    Check(runtime.CallGlobal(
              "atualizar", {Sharp::Scripting::Value(0.25)}) &&
              mao->position[0] == 1.25f,
          "atualizar(delta) is callable per frame");
    Check(!runtime.CallGlobal("naoExiste", {}),
          "missing optional function is not an error");

    // Escopo: script do Corpo nao alcanca o pai (Cena3D).
    Sharp::Scripting::ShRuntime childRuntime;
    InstallNodeScriptBindings(childRuntime, corpo);
    Check(!childRuntime.Run("descendente(\"Cena3D\").mostrar();",
                            "Scripts/Corpo.shscripts"),
          "script cannot reach nodes above its owner");

    RestoreTransforms(snapshot);
    Check(mao->position[0] == 0.0f && pe->visible &&
              corpo->rotation[1] == 0.0f,
          "snapshot restores transforms after Play");
}

} // namespace

int main() {
    TestExecutionAndFunctions();
    TestErrorsAndState();
    TestNativeAndMembers();
    TestArraysStringsAndExpressions();
    TestClassesAndBoundMethods();
    TestImportsAndDiagnostics();
    TestCppEmitter();
    TestLexerAndPrinter();
    TestCppTranspiler();
    TestNodeHierarchyBindings();
    if (failures != 0) {
        std::cerr << failures << " ShScripts test(s) failed\n";
        return 1;
    }
    std::cout << "All ShScripts tests passed\n";
    return 0;
}
