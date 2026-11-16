#include "Bindings.hpp"

#include "../Runtime/ShRuntime.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Sharp::Scripting {
namespace {

double Number(const Value& value, const char* name) {
    if (!value.IsNumber()) {
        throw std::invalid_argument(std::string(name) + " expects numeric arguments");
    }
    return value.AsNumber();
}

} // namespace

void RegisterMathBindings(ShRuntime& runtime) {
    runtime.DefineNative("abs", 1, [](const std::vector<Value>& values) {
        return Value(std::abs(Number(values[0], "abs")));
    });
    runtime.DefineNative("sqrt", 1, [](const std::vector<Value>& values) {
        const double value = Number(values[0], "sqrt");
        if (value < 0.0) throw std::invalid_argument("sqrt expects a non-negative number");
        return Value(std::sqrt(value));
    });
    runtime.DefineNative("floor", 1, [](const std::vector<Value>& values) {
        return Value(std::floor(Number(values[0], "floor")));
    });
    runtime.DefineNative("ceil", 1, [](const std::vector<Value>& values) {
        return Value(std::ceil(Number(values[0], "ceil")));
    });
    runtime.DefineNative("round", 1, [](const std::vector<Value>& values) {
        return Value(std::round(Number(values[0], "round")));
    });
    runtime.DefineNative("pow", 2, [](const std::vector<Value>& values) {
        return Value(std::pow(Number(values[0], "pow"), Number(values[1], "pow")));
    });
    runtime.DefineNative("min", 2, [](const std::vector<Value>& values) {
        return Value(std::min(Number(values[0], "min"), Number(values[1], "min")));
    });
    runtime.DefineNative("max", 2, [](const std::vector<Value>& values) {
        return Value(std::max(Number(values[0], "max"), Number(values[1], "max")));
    });
}

} // namespace Sharp::Scripting