#include "Bindings.hpp"

#include "../Runtime/ShRuntime.hpp"
#include <chrono>
#include <cmath>
#include <cctype>
#include <stdexcept>

namespace Sharp::Scripting {
namespace {

std::size_t Index(const Value& value, std::size_t size, const char* functionName,
                  bool allowEnd = false) {
    if (!value.IsNumber()) {
        throw std::invalid_argument(std::string(functionName) + " expects an integer index");
    }
    const double number = value.AsNumber();
    if (!std::isfinite(number) || std::floor(number) != number || number < 0.0 ||
        (allowEnd ? number > static_cast<double>(size)
                  : number >= static_cast<double>(size))) {
        throw std::out_of_range(std::string(functionName) + " index is out of range");
    }
    return static_cast<std::size_t>(number);
}

const std::string& String(const Value& value, const char* functionName) {
    if (!value.IsString()) {
        throw std::invalid_argument(std::string(functionName) + " expects string arguments");
    }
    return value.AsString();
}

std::size_t Utf8Length(const std::string& value) {
    std::size_t count = 0;
    for (unsigned char character : value) {
        if ((character & 0xC0) != 0x80) ++count;
    }
    return count;
}

std::string ChangeCase(const std::string& value, bool uppercase) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        const unsigned char character = static_cast<unsigned char>(value[i]);
        if (character < 0x80) {
            result.push_back(static_cast<char>(
                uppercase ? std::toupper(character) : std::tolower(character)));
            continue;
        }
        if (character == 0xC3 && i + 1 < value.size()) {
            const unsigned char second = static_cast<unsigned char>(value[i + 1]);
            if (uppercase && second == 0x9F) {
                result += "SS";
                ++i;
                continue;
            }
            if (uppercase && ((second >= 0xA0 && second <= 0xB6) ||
                              (second >= 0xB8 && second <= 0xBE))) {
                result.push_back(static_cast<char>(0xC3));
                result.push_back(static_cast<char>(second - 0x20));
                ++i;
                continue;
            }
            if (!uppercase && ((second >= 0x80 && second <= 0x96) ||
                               (second >= 0x98 && second <= 0x9E))) {
                result.push_back(static_cast<char>(0xC3));
                result.push_back(static_cast<char>(second + 0x20));
                ++i;
                continue;
            }
            if (uppercase && second == 0xBF) {
                result += "\xC5\xB8";
                ++i;
                continue;
            }
        } else if (character == 0xC5 && i + 1 < value.size() &&
                   static_cast<unsigned char>(value[i + 1]) == 0xB8 && !uppercase) {
            result += "\xC3\xBF";
            ++i;
            continue;
        }
        result.push_back(static_cast<char>(character));
    }
    return result;
}

} // namespace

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
    runtime.DefineNative("len", 1, [](const std::vector<Value>& values) {
        if (values[0].IsArray() && values[0].AsArray()) {
            return Value(static_cast<double>(values[0].AsArray()->Elements.size()));
        }
        if (values[0].IsString()) {
            return Value(static_cast<double>(Utf8Length(values[0].AsString())));
        }
        throw std::invalid_argument("len expects an array or string");
    });
    runtime.DefineNative("push", 2, [](const std::vector<Value>& values) {
        if (!values[0].IsArray() || !values[0].AsArray()) {
            throw std::invalid_argument("push expects an array");
        }
        auto& elements = values[0].AsArray()->Elements;
        elements.push_back(values[1]);
        return Value(static_cast<double>(elements.size()));
    });
    runtime.DefineNative("pop", 1, [](const std::vector<Value>& values) {
        if (!values[0].IsArray() || !values[0].AsArray()) {
            throw std::invalid_argument("pop expects an array");
        }
        auto& elements = values[0].AsArray()->Elements;
        if (elements.empty()) throw std::out_of_range("pop cannot remove from an empty array");
        Value result = std::move(elements.back());
        elements.pop_back();
        return result;
    });
    runtime.DefineNative("insert", 3, [](const std::vector<Value>& values) {
        if (!values[0].IsArray() || !values[0].AsArray()) {
            throw std::invalid_argument("insert expects an array");
        }
        auto& elements = values[0].AsArray()->Elements;
        const std::size_t index = Index(values[1], elements.size(), "insert", true);
        elements.insert(elements.begin() + static_cast<std::ptrdiff_t>(index), values[2]);
        return Value(static_cast<double>(elements.size()));
    });
    runtime.DefineNative("remove", 2, [](const std::vector<Value>& values) {
        if (!values[0].IsArray() || !values[0].AsArray()) {
            throw std::invalid_argument("remove expects an array");
        }
        auto& elements = values[0].AsArray()->Elements;
        const std::size_t index = Index(values[1], elements.size(), "remove");
        Value removed = std::move(elements[index]);
        elements.erase(elements.begin() + static_cast<std::ptrdiff_t>(index));
        return removed;
    });
    runtime.DefineNative("tamanho", 1, [](const std::vector<Value>& values) {
        return Value(static_cast<double>(Utf8Length(String(values[0], "tamanho"))));
    });
    runtime.DefineNative("maiusculo", 1, [](const std::vector<Value>& values) {
        return Value(ChangeCase(String(values[0], "maiusculo"), true));
    });
    runtime.DefineNative("minusculo", 1, [](const std::vector<Value>& values) {
        return Value(ChangeCase(String(values[0], "minusculo"), false));
    });
    runtime.DefineNative("contem", 2, [](const std::vector<Value>& values) {
        return Value(String(values[0], "contem").find(
            String(values[1], "contem")) != std::string::npos);
    });
    runtime.DefineNative("substituir", 3, [](const std::vector<Value>& values) {
        std::string result = String(values[0], "substituir");
        const std::string& from = String(values[1], "substituir");
        const std::string& to = String(values[2], "substituir");
        if (from.empty()) return Value(std::move(result));
        std::size_t position = 0;
        while ((position = result.find(from, position)) != std::string::npos) {
            result.replace(position, from.size(), to);
            position += to.size();
        }
        return Value(std::move(result));
    });
}

} // namespace Sharp::Scripting