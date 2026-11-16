#pragma once

#include "../Diagnostics/Diagnostic.hpp"
#include "../Value.hpp"
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace Sharp::Scripting {

class Environment {
public:
    explicit Environment(std::shared_ptr<Environment> enclosing = nullptr)
        : m_enclosing(std::move(enclosing)) {}

    void Define(std::string name, Value value) {
        m_values[std::move(name)] = std::move(value);
    }

    void Clear() { m_values.clear(); }

    Value Get(const std::string& name, const SourceLocation& location) const {
        const auto value = m_values.find(name);
        if (value != m_values.end()) return value->second;
        if (m_enclosing) return m_enclosing->Get(name, location);
        throw RuntimeError(location, "variável não definida: '" + name + "'");
    }

    void Assign(const std::string& name, Value value,
                const SourceLocation& location) {
        const auto current = m_values.find(name);
        if (current != m_values.end()) {
            current->second = std::move(value);
            return;
        }
        if (m_enclosing) {
            m_enclosing->Assign(name, std::move(value), location);
            return;
        }
        throw RuntimeError(location, "variável não definida: '" + name + "'");
    }

    const std::shared_ptr<Environment>& Enclosing() const noexcept {
        return m_enclosing;
    }

private:
    std::unordered_map<std::string, Value> m_values;
    std::shared_ptr<Environment> m_enclosing;
};

} // namespace Sharp::Scripting