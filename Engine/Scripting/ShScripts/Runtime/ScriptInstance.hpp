#pragma once

#include "../Value.hpp"
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace Sharp::Scripting {

class ScriptInstance {
public:
    explicit ScriptInstance(std::string typeName = "Object")
        : m_typeName(std::move(typeName)) {}
    explicit ScriptInstance(std::shared_ptr<ShClass> klass)
        : m_typeName(klass ? klass->Name : "Object"), m_class(std::move(klass)) {}

    const std::string& TypeName() const noexcept { return m_typeName; }
    const std::shared_ptr<ShClass>& Class() const noexcept { return m_class; }
    std::shared_ptr<ScriptFunction> FindMethod(const std::string& name) const {
        if (!m_class) return nullptr;
        const auto method = m_class->Methods.find(name);
        return method == m_class->Methods.end() ? nullptr : method->second;
    }
    bool Has(const std::string& name) const {
        return m_fields.find(name) != m_fields.end();
    }
    const Value* Get(const std::string& name) const {
        const auto field = m_fields.find(name);
        return field == m_fields.end() ? nullptr : &field->second;
    }
    void Set(std::string name, Value value) {
        m_fields[std::move(name)] = std::move(value);
    }

private:
    std::string m_typeName;
    std::shared_ptr<ShClass> m_class;
    std::unordered_map<std::string, Value> m_fields;
};

} // namespace Sharp::Scripting