#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace Sharp::Scripting {

struct NativeFunction;
struct ScriptFunction;
struct ShClass;
struct ScriptArray;
class  ScriptInstance;

enum class ValueType : std::uint8_t {
    Nil, Bool, Number, String,
    NativeFunction, Function, Instance, Array, Class
};

class Value {
public:
    Value() : m_data(std::monostate{}) {}
    Value(std::nullptr_t) : m_data(std::monostate{}) {}
    Value(bool b) : m_data(b) {}
    Value(double n) : m_data(n) {}
    Value(int n) : m_data(static_cast<double>(n)) {}
    Value(std::string s) : m_data(std::move(s)) {}
    Value(const char* s) : m_data(s ? std::string(s) : std::string()) {}
    Value(std::shared_ptr<NativeFunction> fn) : m_data(std::move(fn)) {}
    Value(std::shared_ptr<ScriptFunction> fn) : m_data(std::move(fn)) {}
    Value(std::shared_ptr<ScriptInstance> inst) : m_data(std::move(inst)) {}
    Value(std::shared_ptr<ScriptArray> array) : m_data(std::move(array)) {}
    Value(std::shared_ptr<ShClass> klass) : m_data(std::move(klass)) {}

    ValueType Type() const noexcept;
    const char* TypeName() const noexcept;

    bool IsNil()            const noexcept { return std::holds_alternative<std::monostate>(m_data); }
    bool IsBool()           const noexcept { return std::holds_alternative<bool>(m_data); }
    bool IsNumber()         const noexcept { return std::holds_alternative<double>(m_data); }
    bool IsString()         const noexcept { return std::holds_alternative<std::string>(m_data); }
    bool IsNativeFunction() const noexcept { return std::holds_alternative<std::shared_ptr<NativeFunction>>(m_data); }
    bool IsFunction()       const noexcept { return std::holds_alternative<std::shared_ptr<ScriptFunction>>(m_data); }
    bool IsInstance()       const noexcept { return std::holds_alternative<std::shared_ptr<ScriptInstance>>(m_data); }
    bool IsArray()          const noexcept { return std::holds_alternative<std::shared_ptr<ScriptArray>>(m_data); }
    bool IsClass()          const noexcept { return std::holds_alternative<std::shared_ptr<ShClass>>(m_data); }
    bool IsCallable()       const noexcept { return IsNativeFunction() || IsFunction() || IsClass(); }

    bool AsBool()    const;
    double AsNumber() const;
    int AsInt()      const;
    const std::string& AsString() const;
    std::shared_ptr<NativeFunction> AsNativeFunction() const;
    std::shared_ptr<ScriptFunction> AsFunction()       const;
    std::shared_ptr<ScriptInstance> AsInstance()       const;
    std::shared_ptr<ScriptArray> AsArray() const;
    std::shared_ptr<ShClass> AsClass() const;

    bool Truthy() const noexcept;
    bool Equals(const Value& other) const;
    std::string ToString() const;

private:
    std::variant<
        std::monostate,
        bool,
        double,
        std::string,
        std::shared_ptr<NativeFunction>,
        std::shared_ptr<ScriptFunction>,
        std::shared_ptr<ScriptInstance>,
        std::shared_ptr<ScriptArray>,
        std::shared_ptr<ShClass>
    > m_data;
};

struct NativeFunction {
    std::string Name;
    int Arity = -1;
    std::function<Value(const std::vector<Value>&)> Call;
};

struct ScriptArray {
    std::vector<Value> Elements;
};

struct ShClass {
    std::string Name;
    std::unordered_map<std::string, std::shared_ptr<ScriptFunction>> Methods;
};

} // namespace Sharp::Scripting
