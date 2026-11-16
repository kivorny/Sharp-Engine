#pragma once

#include "../Value.hpp"
#include <string>
#include <unordered_map>
#include <utility>

namespace Sharp::Scripting {

class ScriptInstance {
public:
    explicit ScriptInstance(std::string typeName = "Object")
        : m_typeName(std::move(typeName)) {}

    const std::string& TypeName() const noexcept { return m_typeName; }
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
    std::unordered_map<std::string, Value> m_fields;
};

} // namespace Sharp::Scripting