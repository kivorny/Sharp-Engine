#include "Value.hpp"

#include "Runtime/ScriptInstance.hpp"
#include "Evaluator/Evaluator.hpp"
#include "AST/Stmt.hpp"
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace Sharp::Scripting {

ValueType Value::Type() const noexcept {
    switch (m_data.index()) {
        case 0: return ValueType::Nil;
        case 1: return ValueType::Bool;
        case 2: return ValueType::Number;
        case 3: return ValueType::String;
        case 4: return ValueType::NativeFunction;
        case 5: return ValueType::Function;
        case 6: return ValueType::Instance;
        case 7: return ValueType::Array;
        case 8: return ValueType::Class;
        default: return ValueType::Nil;
    }
}

const char* Value::TypeName() const noexcept {
    switch (Type()) {
        case ValueType::Nil: return "nil";
        case ValueType::Bool: return "boolean";
        case ValueType::Number: return "number";
        case ValueType::String: return "string";
        case ValueType::NativeFunction:
        case ValueType::Function: return "function";
        case ValueType::Instance: return "instance";
        case ValueType::Array: return "array";
        case ValueType::Class: return "class";
    }
    return "unknown";
}

bool Value::AsBool() const {
    if (!IsBool()) throw std::logic_error("value is not a boolean");
    return std::get<bool>(m_data);
}

double Value::AsNumber() const {
    if (!IsNumber()) throw std::logic_error("value is not a number");
    return std::get<double>(m_data);
}

int Value::AsInt() const {
    const double number = AsNumber();
    if (!std::isfinite(number) ||
        number < static_cast<double>(std::numeric_limits<int>::min()) ||
        number > static_cast<double>(std::numeric_limits<int>::max())) {
        throw std::out_of_range("number cannot be represented as int");
    }
    return static_cast<int>(number);
}

const std::string& Value::AsString() const {
    if (!IsString()) throw std::logic_error("value is not a string");
    return std::get<std::string>(m_data);
}

std::shared_ptr<NativeFunction> Value::AsNativeFunction() const {
    if (!IsNativeFunction()) throw std::logic_error("value is not a native function");
    return std::get<std::shared_ptr<NativeFunction>>(m_data);
}

std::shared_ptr<ScriptFunction> Value::AsFunction() const {
    if (!IsFunction()) throw std::logic_error("value is not a script function");
    return std::get<std::shared_ptr<ScriptFunction>>(m_data);
}

std::shared_ptr<ScriptInstance> Value::AsInstance() const {
    if (!IsInstance()) throw std::logic_error("value is not an instance");
    return std::get<std::shared_ptr<ScriptInstance>>(m_data);
}

std::shared_ptr<ScriptArray> Value::AsArray() const {
    if (!IsArray()) throw std::logic_error("value is not an array");
    return std::get<std::shared_ptr<ScriptArray>>(m_data);
}

std::shared_ptr<ShClass> Value::AsClass() const {
    if (!IsClass()) throw std::logic_error("value is not a class");
    return std::get<std::shared_ptr<ShClass>>(m_data);
}

bool Value::Truthy() const noexcept {
    if (IsNil()) return false;
    if (IsBool()) return std::get<bool>(m_data);
    return true;
}

bool Value::Equals(const Value& other) const {
    if (Type() != other.Type()) return false;
    switch (Type()) {
        case ValueType::Nil: return true;
        case ValueType::Bool: return AsBool() == other.AsBool();
        case ValueType::Number: return AsNumber() == other.AsNumber();
        case ValueType::String: return AsString() == other.AsString();
        case ValueType::NativeFunction:
            return AsNativeFunction() == other.AsNativeFunction();
        case ValueType::Function:
            return AsFunction() == other.AsFunction();
        case ValueType::Instance:
            return AsInstance() == other.AsInstance();
        case ValueType::Array:
            return AsArray() == other.AsArray();
        case ValueType::Class:
            return AsClass() == other.AsClass();
    }
    return false;
}

std::string Value::ToString() const {
    std::unordered_set<const ScriptArray*> visiting;
    const auto stringify = [&visiting](const auto& self, const Value& value) -> std::string {
        switch (value.Type()) {
            case ValueType::Nil: return "nil";
            case ValueType::Bool: return value.AsBool() ? "true" : "false";
            case ValueType::Number: {
                std::ostringstream stream;
                stream << std::setprecision(15) << value.AsNumber();
                return stream.str();
            }
            case ValueType::String: return value.AsString();
            case ValueType::NativeFunction: {
                const auto function = value.AsNativeFunction();
                return function ? "<native " + function->Name + ">" : "<native function>";
            }
            case ValueType::Function: {
                const auto function = value.AsFunction();
                if (function && function->Declaration) {
                    return "<fun " + function->Declaration->GetName() + ">";
                }
                return "<function>";
            }
            case ValueType::Instance: {
                const auto instance = value.AsInstance();
                return instance ? "<" + instance->TypeName() + " instance>" : "<instance>";
            }
            case ValueType::Array: {
                const auto array = value.AsArray();
                if (!array) return "[]";
                if (!visiting.insert(array.get()).second) return "[...]";
                std::string result = "[";
                for (std::size_t i = 0; i < array->Elements.size(); ++i) {
                    if (i) result += ", ";
                    result += self(self, array->Elements[i]);
                }
                result += "]";
                visiting.erase(array.get());
                return result;
            }
            case ValueType::Class: {
                const auto klass = value.AsClass();
                return klass ? "<class " + klass->Name + ">" : "<class>";
            }
        }
        return "nil";
    };
    return stringify(stringify, *this);
}

} // namespace Sharp::Scripting
