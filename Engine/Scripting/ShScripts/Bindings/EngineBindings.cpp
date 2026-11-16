#include "Bindings.hpp"

#include "../Runtime/ShRuntime.hpp"
#include <chrono>
#include <stdexcept>

namespace Sharp::Scripting {

void RegisterCoreBindings(ShRuntime& runtime) {
    runtime.DefineNative("print", -1, [&runtime](const std::vector<Value>& values) {
        std::string line;
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (i != 0) line += " ";
            line += values[i].ToString();
        }
        runtime.Emit(line);
        return Value();
    });
    runtime.DefineNative("str", 1, [](const std::vector<Value>& values) {
        return Value(values[0].ToString());
    });
    runtime.DefineNative("type", 1, [](const std::vector<Value>& values) {
        return Value(values[0].TypeName());
    });
    runtime.DefineNative("assert", -1, [](const std::vector<Value>& values) {
        if (values.empty() || values.size() > 2) {
            throw std::invalid_argument("assert espera 1 ou 2 argumentos");
        }
        if (!values[0].Truthy()) {
            throw std::runtime_error(values.size() == 2
                ? values[1].ToString() : "assertion failed");
        }
        return Value();
    });
    runtime.DefineNative("clock", 0, [](const std::vector<Value>&) {
        using Clock = std::chrono::steady_clock;
        static const auto started = Clock::now();
        return Value(std::chrono::duration<double>(Clock::now() - started).count());
    });
}

} // namespace Sharp::Scripting