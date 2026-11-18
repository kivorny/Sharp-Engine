#pragma once

#include "../Diagnostics/Diagnostic.hpp"
#include "../Value.hpp"
#include <memory>
#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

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
        const Environment* current = this;
        while (current) {
            const auto value = current->m_values.find(name);
            if (value != current->m_values.end()) return value->second;
            current = current->m_enclosing.get();
        }
        const auto suggestion = FindSuggestion(name);
        throw RuntimeError(location, "variável não definida: '" + name + "'" +
            (suggestion ? ". Você quis dizer '" + *suggestion + "'?" : ""));
    }

    void Assign(const std::string& name, Value value,
                const SourceLocation& location) {
        Environment* current = this;
        while (current) {
            const auto existing = current->m_values.find(name);
            if (existing != current->m_values.end()) {
                existing->second = std::move(value);
                return;
            }
            current = current->m_enclosing.get();
        }
        const auto suggestion = FindSuggestion(name);
        throw RuntimeError(location, "variável não definida: '" + name + "'" +
            (suggestion ? ". Você quis dizer '" + *suggestion + "'?" : ""));
    }

    const std::shared_ptr<Environment>& Enclosing() const noexcept {
        return m_enclosing;
    }

private:
    static std::size_t EditDistance(const std::string& left, const std::string& right) {
        std::vector<std::size_t> previous(right.size() + 1);
        std::vector<std::size_t> current(right.size() + 1);
        for (std::size_t j = 0; j <= right.size(); ++j) previous[j] = j;
        for (std::size_t i = 1; i <= left.size(); ++i) {
            current[0] = i;
            for (std::size_t j = 1; j <= right.size(); ++j) {
                current[j] = std::min({
                    previous[j] + 1,
                    current[j - 1] + 1,
                    previous[j - 1] + (left[i - 1] == right[j - 1] ? 0u : 1u)
                });
            }
            previous.swap(current);
        }
        return previous.back();
    }

    std::optional<std::string> FindSuggestion(const std::string& name) const {
        std::optional<std::string> best;
        const std::size_t maxDistance = std::max<std::size_t>(1, name.size() / 3);
        std::size_t bestDistance = maxDistance + 1;
        if (m_enclosing) {
            best = m_enclosing->FindSuggestion(name);
            if (best) bestDistance = EditDistance(name, *best);
        }
        for (const auto& entry : m_values) {
            const std::size_t distance = EditDistance(name, entry.first);
            if (distance <= maxDistance && (distance < bestDistance ||
                (distance == bestDistance && best && entry.first < *best))) {
                best = entry.first;
                bestDistance = distance;
            }
        }
        return best;
    }

    std::unordered_map<std::string, Value> m_values;
    std::shared_ptr<Environment> m_enclosing;
};

} // namespace Sharp::Scripting