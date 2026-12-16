#include "Engine/3D/Loaders/GLTFLoader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace Sharp::Loaders {
namespace {

struct JsonValue {
    enum class Type { Null, Boolean, Number, String, Array, Object };
    Type type = Type::Null;
    double number = 0.0;
    bool boolean = false;
    std::string string;
    std::vector<JsonValue> array;
    std::unordered_map<std::string, JsonValue> object;

    const JsonValue* Find(std::string_view key) const {
        if (type != Type::Object) return nullptr;
        const auto found = object.find(std::string(key));
        return found == object.end() ? nullptr : &found->second;
    }

    const JsonValue& At(std::size_t index) const {
        if (type != Type::Array || index >= array.size()) {
            throw std::runtime_error("Indice JSON fora do intervalo.");
        }
        return array[index];
    }

    std::size_t Size() const noexcept {
        return type == Type::Array ? array.size() : 0;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : m_Input(input) {}

    JsonValue Parse() {
        JsonValue value = ParseValue();
        SkipWhitespace();
        if (m_Position != m_Input.size()) Fail("Dados extras apos o JSON.");
        return value;
    }

private:
    [[noreturn]] void Fail(const char* message) const {
        throw std::runtime_error(std::string(message) + " (byte " +
                                 std::to_string(m_Position) + ").");
    }

    void SkipWhitespace() {
        while (m_Position < m_Input.size() &&
               (m_Input[m_Position] == ' ' || m_Input[m_Position] == '\t' ||
                m_Input[m_Position] == '\r' || m_Input[m_Position] == '\n')) {
            ++m_Position;
        }
    }

    bool Consume(char ch) {
        SkipWhitespace();
        if (m_Position >= m_Input.size() || m_Input[m_Position] != ch) return false;
        ++m_Position;
        return true;
    }

    static void AppendUtf8(std::string& output, std::uint32_t codepoint) {
        if (codepoint <= 0x7f) {
            output.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7ff) {
            output.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else if (codepoint <= 0xffff) {
            output.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        } else {
            output.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
    }

    std::uint32_t ParseHex4() {
        if (m_Position + 4 > m_Input.size()) Fail("Escape Unicode incompleto.");
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const char ch = m_Input[m_Position++];
            value <<= 4;
            if (ch >= '0' && ch <= '9') value |= static_cast<std::uint32_t>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') value |= static_cast<std::uint32_t>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') value |= static_cast<std::uint32_t>(ch - 'A' + 10);
            else Fail("Escape Unicode invalido.");
        }
        return value;
    }

    std::string ParseString() {
        if (m_Position >= m_Input.size() || m_Input[m_Position++] != '"') {
            Fail("String JSON esperado.");
        }
        std::string output;
        while (m_Position < m_Input.size()) {
            const unsigned char ch = static_cast<unsigned char>(m_Input[m_Position++]);
            if (ch == '"') return output;
            if (ch < 0x20) Fail("Caractere de controle em string JSON.");
            if (ch != '\\') {
                output.push_back(static_cast<char>(ch));
                continue;
            }
            if (m_Position >= m_Input.size()) Fail("Escape JSON incompleto.");
            switch (m_Input[m_Position++]) {
                case '"': output.push_back('"'); break;
                case '\\': output.push_back('\\'); break;
                case '/': output.push_back('/'); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;
                case 'u': {
                    std::uint32_t codepoint = ParseHex4();
                    if (codepoint >= 0xd800 && codepoint <= 0xdbff) {
                        if (m_Position + 2 > m_Input.size() ||
                            m_Input[m_Position++] != '\\' || m_Input[m_Position++] != 'u') {
                            Fail("Par substituto Unicode incompleto.");
                        }
                        const std::uint32_t low = ParseHex4();
                        if (low < 0xdc00 || low > 0xdfff) Fail("Par substituto Unicode invalido.");
                        codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (low - 0xdc00);
                    }
                    AppendUtf8(output, codepoint);
                    break;
                }
                default: Fail("Escape JSON invalido.");
            }
        }
        Fail("String JSON nao terminada.");
    }

    JsonValue ParseValue() {
        SkipWhitespace();
        if (m_Position >= m_Input.size()) Fail("Valor JSON esperado.");
        const char ch = m_Input[m_Position];
        if (ch == '"') {
            JsonValue value;
            value.type = JsonValue::Type::String;
            value.string = ParseString();
            return value;
        }
        if (ch == '{') {
            ++m_Position;
            JsonValue value;
            value.type = JsonValue::Type::Object;
            if (Consume('}')) return value;
            do {
                SkipWhitespace();
                if (m_Position >= m_Input.size() || m_Input[m_Position] != '"') {
                    Fail("Chave JSON esperada.");
                }
                std::string key = ParseString();
                if (!Consume(':')) Fail("Separador JSON esperado.");
                if (!value.object.emplace(std::move(key), ParseValue()).second) {
                    Fail("Chave JSON duplicada.");
                }
            } while (Consume(','));
            if (!Consume('}')) Fail("Objeto JSON nao terminado.");
            return value;
        }
        if (ch == '[') {
            ++m_Position;
            JsonValue value;
            value.type = JsonValue::Type::Array;
            if (Consume(']')) return value;
            do {
                value.array.push_back(ParseValue());
            } while (Consume(','));
            if (!Consume(']')) Fail("Array JSON nao terminado.");
            return value;
        }
        if (m_Input.substr(m_Position, 4) == "true") {
            m_Position += 4;
            JsonValue value;
            value.type = JsonValue::Type::Boolean;
            value.boolean = true;
            return value;
        }
        if (m_Input.substr(m_Position, 5) == "false") {
            m_Position += 5;
            JsonValue value;
            value.type = JsonValue::Type::Boolean;
            return value;
        }
        if (m_Input.substr(m_Position, 4) == "null") {
            m_Position += 4;
            return {};
        }

        const std::size_t start = m_Position;
        if (ch == '-') ++m_Position;
        if (m_Position >= m_Input.size()) Fail("Numero JSON incompleto.");
        if (m_Input[m_Position] == '0') {
            ++m_Position;
        } else {
            if (m_Input[m_Position] < '1' || m_Input[m_Position] > '9') {
                Fail("Numero JSON invalido.");
            }
            while (m_Position < m_Input.size() &&
                   m_Input[m_Position] >= '0' && m_Input[m_Position] <= '9') ++m_Position;
        }
        if (m_Position < m_Input.size() && m_Input[m_Position] == '.') {
            ++m_Position;
            const std::size_t fractionStart = m_Position;
            while (m_Position < m_Input.size() &&
                   m_Input[m_Position] >= '0' && m_Input[m_Position] <= '9') ++m_Position;
            if (fractionStart == m_Position) Fail("Fracao JSON invalida.");
        }
        if (m_Position < m_Input.size() &&
            (m_Input[m_Position] == 'e' || m_Input[m_Position] == 'E')) {
            ++m_Position;
            if (m_Position < m_Input.size() &&
                (m_Input[m_Position] == '+' || m_Input[m_Position] == '-')) ++m_Position;
            const std::size_t exponentStart = m_Position;
            while (m_Position < m_Input.size() &&
                   m_Input[m_Position] >= '0' && m_Input[m_Position] <= '9') ++m_Position;
            if (exponentStart == m_Position) Fail("Expoente JSON invalido.");
        }
        const std::string token(m_Input.substr(start, m_Position - start));
        std::size_t parsed = 0;
        JsonValue value;
        value.type = JsonValue::Type::Number;
        try {
            value.number = std::stod(token, &parsed);
        } catch (const std::exception&) {
            Fail("Numero JSON invalido.");
        }
        if (parsed != token.size() || !std::isfinite(value.number)) {
            Fail("Numero JSON invalido.");
        }
        return value;
    }

    std::string_view m_Input;
    std::size_t m_Position = 0;
};

const JsonValue& Required(const JsonValue& object, std::string_view key) {
    const JsonValue* value = object.Find(key);
    if (!value) throw std::runtime_error("Campo glTF ausente: " + std::string(key));
    return *value;
}

std::size_t AsIndex(const JsonValue& value, const char* field) {
    if (value.type != JsonValue::Type::Number || value.number < 0.0 ||
        value.number > 9007199254740991.0 ||
        std::floor(value.number) != value.number) {
        throw std::runtime_error(std::string("Indice glTF invalido: ") + field);
    }
    return static_cast<std::size_t>(value.number);
}

double AsNumber(const JsonValue* value, double fallback) {
    if (!value) return fallback;
    if (value->type != JsonValue::Type::Number) {
        throw std::runtime_error("Valor numerico glTF invalido.");
    }
    return value->number;
}

std::string AsString(const JsonValue* value, const std::string& fallback = {}) {
    if (!value) return fallback;
    if (value->type != JsonValue::Type::String) {
        throw std::runtime_error("String glTF invalida.");
    }
    return value->string;
}

using Matrix = std::array<float, 16>;

Matrix IdentityMatrix() {
    return {1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f};
}

Matrix Multiply(const Matrix& left, const Matrix& right) {
    Matrix result{};
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t k = 0; k < 4; ++k) {
                result[column * 4 + row] +=
                    left[k * 4 + row] * right[column * 4 + k];
            }
        }
    }
    return result;
}

Matrix NodeTransform(const JsonValue& node) {
    if (const JsonValue* matrix = node.Find("matrix")) {
        if (matrix->type != JsonValue::Type::Array || matrix->Size() != 16) {
            throw std::runtime_error("Transform matrix glTF invalido.");
        }
        Matrix result{};
        for (std::size_t i = 0; i < result.size(); ++i) {
            const double number = AsNumber(&matrix->At(i), 0.0);
            if (std::abs(number) > std::numeric_limits<float>::max()) {
                throw std::runtime_error("Transform glTF fora do intervalo.");
            }
            result[i] = static_cast<float>(number);
        }
        return result;
    }

    const JsonValue* translation = node.Find("translation");
    const JsonValue* rotation = node.Find("rotation");
    const JsonValue* scale = node.Find("scale");
    const auto component = [](const JsonValue* array, std::size_t i, double fallback) {
        if (!array) return fallback;
        if (array->type != JsonValue::Type::Array || array->Size() != 3) {
            throw std::runtime_error("Componente TRS glTF invalido.");
        }
        return AsNumber(&array->At(i), fallback);
    };

    const double tx = component(translation, 0, 0.0);
    const double ty = component(translation, 1, 0.0);
    const double tz = component(translation, 2, 0.0);
    const double sx = component(scale, 0, 1.0);
    const double sy = component(scale, 1, 1.0);
    const double sz = component(scale, 2, 1.0);
    double qx = 0.0, qy = 0.0, qz = 0.0, qw = 1.0;
    if (rotation) {
        if (rotation->type != JsonValue::Type::Array || rotation->Size() != 4) {
            throw std::runtime_error("Rotacao TRS glTF invalida.");
        }
        qx = AsNumber(&rotation->At(0), 0.0);
        qy = AsNumber(&rotation->At(1), 0.0);
        qz = AsNumber(&rotation->At(2), 0.0);
        qw = AsNumber(&rotation->At(3), 1.0);
    }
    const double quaternionLength = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    if (quaternionLength < 1e-12) throw std::runtime_error("Quaternion glTF invalido.");
    qx /= quaternionLength;
    qy /= quaternionLength;
    qz /= quaternionLength;
    qw /= quaternionLength;

    Matrix result{
        static_cast<float>((1 - 2 * (qy * qy + qz * qz)) * sx),
        static_cast<float>((2 * (qx * qy + qz * qw)) * sx),
        static_cast<float>((2 * (qx * qz - qy * qw)) * sx), 0.0f,
        static_cast<float>((2 * (qx * qy - qz * qw)) * sy),
        static_cast<float>((1 - 2 * (qx * qx + qz * qz)) * sy),
        static_cast<float>((2 * (qy * qz + qx * qw)) * sy), 0.0f,
        static_cast<float>((2 * (qx * qz + qy * qw)) * sz),
        static_cast<float>((2 * (qy * qz - qx * qw)) * sz),
        static_cast<float>((1 - 2 * (qx * qx + qy * qy)) * sz), 0.0f,
        static_cast<float>(tx), static_cast<float>(ty), static_cast<float>(tz), 1.0f
    };
    for (float value : result) {
        if (!std::isfinite(value)) throw std::runtime_error("Transform glTF invalido.");
    }
    return result;
}

Math::Vector3 TransformPoint(const Matrix& matrix, const Math::Vector3& point) {
    const float x = matrix[0] * point.x + matrix[4] * point.y +
                    matrix[8] * point.z + matrix[12];
    const float y = matrix[1] * point.x + matrix[5] * point.y +
                    matrix[9] * point.z + matrix[13];
    const float z = matrix[2] * point.x + matrix[6] * point.y +
                    matrix[10] * point.z + matrix[14];
    const float w = matrix[3] * point.x + matrix[7] * point.y +
                    matrix[11] * point.z + matrix[15];
    if (!std::isfinite(w) || std::abs(w) < 1e-8f) {
        throw std::runtime_error("Vertice glTF transformou para coordenada invalida.");
    }
    return {x / w, y / w, z / w};
}

Math::Vector3 TransformNormal(const Matrix& matrix, const Math::Vector3& normal) {
    const float a = matrix[0], b = matrix[4], c = matrix[8];
    const float d = matrix[1], e = matrix[5], f = matrix[9];
    const float g = matrix[2], h = matrix[6], i = matrix[10];
    const float A = e * i - f * h, B = f * g - d * i, C = d * h - e * g;
    const float determinant = a * A + b * B + c * C;
    if (std::abs(determinant) < 1e-12f) return normal;
    const float inverse = 1.0f / determinant;
    Math::Vector3 transformed{
        (A * normal.x + (c * h - b * i) * normal.y + (b * f - c * e) * normal.z) * inverse,
        (B * normal.x + (a * i - c * g) * normal.y + (c * d - a * f) * normal.z) * inverse,
        (C * normal.x + (b * g - a * h) * normal.y + (a * e - b * d) * normal.z) * inverse
    };
    const float length = transformed.Length();
    return length > 1e-8f ? transformed / length : normal;
}

std::uint32_t PackColor(float r, float g, float b, float a) {
    const auto byte = [](float value) {
        return static_cast<std::uint32_t>(
            std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return byte(r) | (byte(g) << 8) | (byte(b) << 16) | (byte(a) << 24);
}

std::vector<std::uint8_t> ReadFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Nao foi possivel abrir recurso glTF: " + path.string());
    file.seekg(0, std::ios::end);
    const std::streamoff length = file.tellg();
    constexpr std::streamoff kMaximumFileSize = 512ll * 1024ll * 1024ll;
    if (length < 0 || length > kMaximumFileSize) {
        throw std::runtime_error("Arquivo glTF excede o limite de 512 MiB.");
    }
    file.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    if (!bytes.empty() &&
        !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("Falha ao ler recurso glTF: " + path.string());
    }
    return bytes;
}

std::vector<std::uint8_t> DecodeBase64(std::string_view text) {
    static constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<std::uint8_t> output;
    output.reserve(text.size() * 3 / 4);
    std::uint32_t accumulator = 0;
    int bits = 0;
    bool padding = false;
    for (const unsigned char ch : text) {
        if (ch == '=' ) {
            padding = true;
            continue;
        }
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
        if (padding) throw std::runtime_error("Base64 glTF invalido.");
        const std::size_t value = alphabet.find(static_cast<char>(ch));
        if (value == std::string_view::npos) throw std::runtime_error("Base64 glTF invalido.");
        accumulator = (accumulator << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            output.push_back(static_cast<std::uint8_t>((accumulator >> bits) & 0xff));
        }
    }
    if (bits == 6) throw std::runtime_error("Base64 glTF incompleto.");
    return output;
}

std::string DecodeUriPath(std::string_view encoded) {
    std::string decoded;
    decoded.reserve(encoded.size());
    const auto hex = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] != '%') {
            decoded.push_back(encoded[i]);
            continue;
        }
        if (i + 2 >= encoded.size()) throw std::runtime_error("URI de buffer glTF invalida.");
        const int hi = hex(encoded[i + 1]), lo = hex(encoded[i + 2]);
        if (hi < 0 || lo < 0) throw std::runtime_error("URI de buffer glTF invalida.");
        decoded.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
    }
    return decoded;
}

std::uint32_t ReadU32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4) {
        throw std::runtime_error("Cabecalho GLB truncado.");
    }
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

struct AccessorData {
    const std::vector<std::uint8_t>* bytes = nullptr;
    std::size_t offset = 0;
    std::size_t stride = 0;
    std::size_t count = 0;
    std::size_t components = 0;
    int componentType = 0;
    bool normalized = false;
};

std::size_t ComponentSize(int componentType) {
    switch (componentType) {
        case 5120: case 5121: return 1;
        case 5122: case 5123: return 2;
        case 5125: case 5126: return 4;
        default: throw std::runtime_error("Tipo numerico de accessor glTF nao suportado.");
    }
}

std::size_t TypeComponents(const std::string& type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT2") return 4;
    if (type == "MAT3") return 9;
    if (type == "MAT4") return 16;
    throw std::runtime_error("Formato de accessor glTF invalido.");
}

std::int64_t ReadSigned(const std::uint8_t* data, int componentType) {
    if (componentType == 5120) return static_cast<std::int8_t>(*data);
    if (componentType == 5122) {
        std::int16_t value;
        std::memcpy(&value, data, sizeof(value));
        return value;
    }
    throw std::runtime_error("Componente assinado glTF invalido.");
}

std::uint64_t ReadUnsigned(const std::uint8_t* data, int componentType) {
    if (componentType == 5121) return *data;
    if (componentType == 5123) {
        std::uint16_t value;
        std::memcpy(&value, data, sizeof(value));
        return value;
    }
    if (componentType == 5125) {
        std::uint32_t value;
        std::memcpy(&value, data, sizeof(value));
        return value;
    }
    throw std::runtime_error("Componente sem sinal glTF invalido.");
}

double ReadComponent(const std::uint8_t* data, int componentType, bool normalized) {
    if (componentType == 5126) {
        float value;
        std::memcpy(&value, data, sizeof(value));
        if (!std::isfinite(value)) throw std::runtime_error("Accessor glTF contem valor nao finito.");
        return value;
    }
    if (componentType == 5120 || componentType == 5122) {
        const std::int64_t value = ReadSigned(data, componentType);
        if (!normalized) return static_cast<double>(value);
        const double maximum = componentType == 5120 ? 127.0 : 32767.0;
        return std::max(-1.0, static_cast<double>(value) / maximum);
    }
    const std::uint64_t value = ReadUnsigned(data, componentType);
    if (!normalized) return static_cast<double>(value);
    const double maximum = componentType == 5121 ? 255.0 :
                           componentType == 5123 ? 65535.0 : 4294967295.0;
    return static_cast<double>(value) / maximum;
}

AccessorData GetAccessor(const JsonValue& root,
                         const std::vector<std::vector<std::uint8_t>>& buffers,
                         std::size_t accessorIndex) {
    const JsonValue& accessors = Required(root, "accessors");
    const JsonValue& accessor = accessors.At(accessorIndex);
    if (accessor.Find("sparse")) {
        throw std::runtime_error("Accessors sparse de glTF ainda nao sao suportados.");
    }
    const std::size_t viewIndex = AsIndex(Required(accessor, "bufferView"), "bufferView");
    const JsonValue& views = Required(root, "bufferViews");
    const JsonValue& view = views.At(viewIndex);
    const std::size_t bufferIndex = AsIndex(Required(view, "buffer"), "buffer");
    if (bufferIndex >= buffers.size()) throw std::runtime_error("Buffer glTF inexistente.");
    const auto& buffer = buffers[bufferIndex];
    const JsonValue* viewOffsetValue = view.Find("byteOffset");
    const std::size_t viewOffset = viewOffsetValue
        ? AsIndex(*viewOffsetValue, "bufferView.byteOffset") : 0;
    const std::size_t accessorOffset = accessor.Find("byteOffset")
        ? AsIndex(*accessor.Find("byteOffset"), "accessor.byteOffset") : 0;
    if (viewOffset > buffer.size() || accessorOffset > buffer.size() - viewOffset) {
        throw std::runtime_error("Accessor glTF fora dos limites do buffer.");
    }

    AccessorData result;
    result.bytes = &buffer;
    result.offset = viewOffset + accessorOffset;
    result.count = AsIndex(Required(accessor, "count"), "count");
    result.componentType = static_cast<int>(
        AsIndex(Required(accessor, "componentType"), "componentType"));
    result.components = TypeComponents(AsString(&Required(accessor, "type")));
    result.normalized = accessor.Find("normalized") &&
        accessor.Find("normalized")->type == JsonValue::Type::Boolean &&
        accessor.Find("normalized")->boolean;
    const std::size_t packedSize = ComponentSize(result.componentType) * result.components;
    result.stride = view.Find("byteStride")
        ? AsIndex(*view.Find("byteStride"), "byteStride") : packedSize;
    if (result.stride < packedSize) throw std::runtime_error("Stride de accessor glTF invalido.");
    if (result.offset > buffer.size() || packedSize > buffer.size() - result.offset) {
        throw std::runtime_error("Accessor glTF fora dos limites.");
    }
    if (result.count > 0 &&
        result.count - 1 > (buffer.size() - result.offset - packedSize) / result.stride) {
        throw std::runtime_error("Accessor glTF fora dos limites.");
    }
    if (const JsonValue* viewLength = view.Find("byteLength")) {
        const std::size_t length = AsIndex(*viewLength, "bufferView.byteLength");
        if (viewOffset > buffer.size() || length > buffer.size() - viewOffset ||
            result.offset < viewOffset || result.offset - viewOffset > length ||
            packedSize > length - (result.offset - viewOffset) ||
            (result.count > 0 &&
             result.count - 1 >
                 (length - (result.offset - viewOffset) - packedSize) / result.stride)) {
            throw std::runtime_error("Accessor excede o bufferView glTF.");
        }
    }
    return result;
}

std::vector<float> ReadFloatAccessor(
    const JsonValue& root, const std::vector<std::vector<std::uint8_t>>& buffers,
    std::size_t index, std::size_t expectedComponents) {
    const AccessorData accessor = GetAccessor(root, buffers, index);
    if (accessor.components != expectedComponents) {
        throw std::runtime_error("Numero de componentes inesperado no accessor glTF.");
    }
    const std::size_t componentSize = ComponentSize(accessor.componentType);
    std::vector<float> values;
    if (accessor.count > std::numeric_limits<std::size_t>::max() / expectedComponents) {
        throw std::runtime_error("Accessor glTF muito grande.");
    }
    values.reserve(accessor.count * expectedComponents);
    for (std::size_t i = 0; i < accessor.count; ++i) {
        const std::uint8_t* item = accessor.bytes->data() + accessor.offset + i * accessor.stride;
        for (std::size_t component = 0; component < expectedComponents; ++component) {
            const double value = ReadComponent(
                item + component * componentSize, accessor.componentType, accessor.normalized);
            if (std::abs(value) > std::numeric_limits<float>::max()) {
                throw std::runtime_error("Accessor glTF fora do intervalo float.");
            }
            values.push_back(static_cast<float>(value));
        }
    }
    return values;
}

std::vector<std::uint32_t> ReadIndexAccessor(
    const JsonValue& root, const std::vector<std::vector<std::uint8_t>>& buffers,
    std::size_t index) {
    const AccessorData accessor = GetAccessor(root, buffers, index);
    if (accessor.components != 1 || accessor.normalized ||
        (accessor.componentType != 5121 && accessor.componentType != 5123 &&
         accessor.componentType != 5125)) {
        throw std::runtime_error("Accessor de indices glTF invalido.");
    }
    std::vector<std::uint32_t> values;
    values.reserve(accessor.count);
    for (std::size_t i = 0; i < accessor.count; ++i) {
        const auto value = ReadUnsigned(
            accessor.bytes->data() + accessor.offset + i * accessor.stride,
            accessor.componentType);
        if (value > std::numeric_limits<std::uint32_t>::max()) {
            throw std::runtime_error("Indice de malha glTF fora do intervalo.");
        }
        values.push_back(static_cast<std::uint32_t>(value));
    }
    return values;
}

std::vector<std::vector<std::uint8_t>> LoadBuffers(
    const JsonValue& root, const std::filesystem::path& modelPath,
    const std::vector<std::uint8_t>& glbBinary) {
    const JsonValue& descriptions = Required(root, "buffers");
    if (descriptions.type != JsonValue::Type::Array || descriptions.Size() > 64) {
        throw std::runtime_error("Lista de buffers glTF invalida.");
    }
    std::vector<std::vector<std::uint8_t>> buffers;
    buffers.reserve(descriptions.Size());
    for (std::size_t i = 0; i < descriptions.Size(); ++i) {
        const JsonValue& description = descriptions.At(i);
        const std::size_t expectedLength = AsIndex(
            Required(description, "byteLength"), "buffer.byteLength");
        if (expectedLength > 512u * 1024u * 1024u) {
            throw std::runtime_error("Buffer glTF excede 512 MiB.");
        }
        std::vector<std::uint8_t> data;
        const std::string uri = AsString(description.Find("uri"));
        if (uri.empty()) {
            if (i != 0 || glbBinary.empty()) {
                throw std::runtime_error("Buffer glTF sem URI ou chunk BIN correspondente.");
            }
            data = glbBinary;
        } else if (uri.rfind("data:", 0) == 0) {
            const std::size_t comma = uri.find(',');
            if (comma == std::string::npos ||
                uri.substr(0, comma).find(";base64") == std::string::npos) {
                throw std::runtime_error("URI de dados glTF deve usar base64.");
            }
            data = DecodeBase64(std::string_view(uri).substr(comma + 1));
        } else {
            if (uri.find(':') != std::string::npos || uri.rfind("//", 0) == 0) {
                throw std::runtime_error("Buffers glTF remotos nao sao suportados.");
            }
            const std::filesystem::path relativePath(DecodeUriPath(uri));
            if (relativePath.is_absolute() || relativePath.has_root_name()) {
                throw std::runtime_error("URI de buffer glTF deve ser relativa.");
            }
            data = ReadFile(modelPath.parent_path() / relativePath);
        }
        if (data.size() < expectedLength) {
            throw std::runtime_error("Buffer glTF menor que o byteLength declarado.");
        }
        data.resize(expectedLength);
        buffers.push_back(std::move(data));
    }
    return buffers;
}

void ComputeMissingNormals(Geometry::Mesh3D& mesh,
                           std::size_t vertexBegin, std::size_t indexBegin) {
    for (std::size_t i = vertexBegin; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].normal = Math::Vector3::Zero;
    }
    for (std::size_t i = indexBegin; i + 2 < mesh.indices.size(); i += 3) {
        auto& a = mesh.vertices[mesh.indices[i]];
        auto& b = mesh.vertices[mesh.indices[i + 1]];
        auto& c = mesh.vertices[mesh.indices[i + 2]];
        const Math::Vector3 normal = Math::Vector3::Cross(
            b.position - a.position, c.position - a.position).Normalized();
        a.normal += normal;
        b.normal += normal;
        c.normal += normal;
    }
    for (std::size_t i = vertexBegin; i < mesh.vertices.size(); ++i) {
        const float length = mesh.vertices[i].normal.Length();
        mesh.vertices[i].normal = length > 1e-8f
            ? mesh.vertices[i].normal / length : Math::Vector3::Up;
    }
}

std::string MeshName(const JsonValue& meshes, std::size_t index) {
    const JsonValue& mesh = meshes.At(index);
    const std::string name = AsString(mesh.Find("name"));
    return name.empty() ? "Mesh_" + std::to_string(index) : name;
}

void AppendMesh(const JsonValue& root, const JsonValue& meshes,
                const std::vector<std::vector<std::uint8_t>>& buffers,
                std::size_t meshIndex, const Matrix& transform,
                OBJResult& result) {
    const JsonValue& mesh = meshes.At(meshIndex);
    const JsonValue& primitives = Required(mesh, "primitives");
    if (primitives.type != JsonValue::Type::Array) {
        throw std::runtime_error("Primitives glTF invalidas.");
    }
    for (std::size_t primitiveIndex = 0; primitiveIndex < primitives.Size(); ++primitiveIndex) {
        const JsonValue& primitive = primitives.At(primitiveIndex);
        const std::size_t mode = primitive.Find("mode")
            ? AsIndex(*primitive.Find("mode"), "primitive.mode") : 4;
        if (mode != 4) {
            throw std::runtime_error(
                "A malha glTF usa modo nao suportado; apenas triangulos (mode 4) sao aceitos.");
        }
        const JsonValue& attributes = Required(primitive, "attributes");
        const JsonValue* positionAccessor = attributes.Find("POSITION");
        if (!positionAccessor) throw std::runtime_error("Primitive glTF sem POSITION.");
        const std::size_t positionAccessorIndex = AsIndex(*positionAccessor, "POSITION");
        const AccessorData positionInfo = GetAccessor(root, buffers, positionAccessorIndex);
        if (positionInfo.componentType != 5126 || positionInfo.normalized) {
            throw std::runtime_error("POSITION glTF deve usar float.");
        }
        const std::vector<float> positions =
            ReadFloatAccessor(root, buffers, positionAccessorIndex, 3);
        if (positions.empty()) continue;
        if (positions.size() / 3 > std::numeric_limits<std::uint32_t>::max() -
                                       result.mesh.vertices.size()) {
            throw std::runtime_error("Malha glTF excede o limite de vertices.");
        }

        std::vector<float> normals;
        if (const JsonValue* normalAccessor = attributes.Find("NORMAL")) {
            normals = ReadFloatAccessor(root, buffers,
                                        AsIndex(*normalAccessor, "NORMAL"), 3);
            if (normals.size() != positions.size()) {
                throw std::runtime_error("NORMAL glTF nao corresponde a POSITION.");
            }
        }
        std::vector<float> uvs;
        if (const JsonValue* uvAccessor = attributes.Find("TEXCOORD_0")) {
            uvs = ReadFloatAccessor(root, buffers, AsIndex(*uvAccessor, "TEXCOORD_0"), 2);
            if (uvs.size() / 2 != positions.size() / 3) {
                throw std::runtime_error("TEXCOORD_0 glTF nao corresponde a POSITION.");
            }
        }
        std::uint32_t color = 0xffffffffu;
        if (const JsonValue* materialIndexValue = primitive.Find("material")) {
            const JsonValue& materials = Required(root, "materials");
            const JsonValue& material = materials.At(AsIndex(*materialIndexValue, "material"));
            const JsonValue* pbr = material.Find("pbrMetallicRoughness");
            if (pbr) {
                if (const JsonValue* factor = pbr->Find("baseColorFactor")) {
                    if (factor->type != JsonValue::Type::Array || factor->Size() != 4) {
                        throw std::runtime_error("baseColorFactor glTF invalido.");
                    }
                    color = PackColor(
                        static_cast<float>(AsNumber(&factor->At(0), 1.0)),
                        static_cast<float>(AsNumber(&factor->At(1), 1.0)),
                        static_cast<float>(AsNumber(&factor->At(2), 1.0)),
                        static_cast<float>(AsNumber(&factor->At(3), 1.0)));
                }
            }
        }

        const std::size_t vertexBegin = result.mesh.vertices.size();
        const std::size_t indexBegin = result.mesh.indices.size();
        const std::size_t vertexCount = positions.size() / 3;
        result.mesh.vertices.reserve(vertexBegin + vertexCount);
        for (std::size_t vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
            const Math::Vector3 position = TransformPoint(
                transform, {positions[vertexIndex * 3], positions[vertexIndex * 3 + 1],
                            positions[vertexIndex * 3 + 2]});
            Math::Vector3 normal{0.0f, 1.0f, 0.0f};
            if (!normals.empty()) {
                normal = TransformNormal(transform, {
                    normals[vertexIndex * 3], normals[vertexIndex * 3 + 1],
                    normals[vertexIndex * 3 + 2]});
            }
            const Math::Vector2 uv = uvs.empty() ? Math::Vector2::Zero :
                Math::Vector2(uvs[vertexIndex * 2], uvs[vertexIndex * 2 + 1]);
            result.mesh.vertices.emplace_back(position, normal, uv, color);
        }

        std::vector<std::uint32_t> localIndices;
        if (const JsonValue* indices = primitive.Find("indices")) {
            localIndices = ReadIndexAccessor(root, buffers, AsIndex(*indices, "indices"));
        } else {
            localIndices.resize(vertexCount);
            for (std::size_t i = 0; i < vertexCount; ++i) {
                localIndices[i] = static_cast<std::uint32_t>(i);
            }
        }
        if (localIndices.size() < 3 || localIndices.size() % 3 != 0) {
            throw std::runtime_error("Indice de triangulos glTF invalido.");
        }
        result.mesh.indices.reserve(indexBegin + localIndices.size());
        for (std::uint32_t index : localIndices) {
            if (index >= vertexCount) throw std::runtime_error("Indice glTF fora da malha.");
            result.mesh.indices.push_back(
                static_cast<std::uint32_t>(vertexBegin) + index);
        }
        if (normals.empty()) ComputeMissingNormals(result.mesh, vertexBegin, indexBegin);

        std::string partName = MeshName(meshes, meshIndex);
        if (primitives.Size() > 1) {
            partName += "_" + std::to_string(primitiveIndex + 1);
        }
        const std::size_t partIndex = result.mesh.parts.size();
        result.mesh.parts.push_back(
            {partName, indexBegin, result.mesh.indices.size() - indexBegin});
        result.parts.push_back(
            {std::move(partName), indexBegin, result.mesh.indices.size() - indexBegin});
        if (partIndex >= static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw std::runtime_error("Modelo glTF possui partes demais.");
        }
    }
}

void VisitNode(const JsonValue& root, const JsonValue& nodes,
               const JsonValue& meshes,
               const std::vector<std::vector<std::uint8_t>>& buffers,
               std::size_t nodeIndex, const Matrix& parent,
               std::vector<bool>& path, OBJResult& result) {
    if (nodeIndex >= nodes.Size()) throw std::runtime_error("Node glTF inexistente.");
    if (path[nodeIndex]) throw std::runtime_error("A hierarquia de nodes glTF contem ciclo.");
    path[nodeIndex] = true;
    const JsonValue& node = nodes.At(nodeIndex);
    const Matrix world = Multiply(parent, NodeTransform(node));
    if (const JsonValue* mesh = node.Find("mesh")) {
        AppendMesh(root, meshes, buffers, AsIndex(*mesh, "node.mesh"), world, result);
    }
    if (const JsonValue* children = node.Find("children")) {
        if (children->type != JsonValue::Type::Array) {
            throw std::runtime_error("Lista de filhos glTF invalida.");
        }
        for (const JsonValue& child : children->array) {
            VisitNode(root, nodes, meshes, buffers,
                      AsIndex(child, "node.children"), world, path, result);
        }
    }
    path[nodeIndex] = false;
}

std::vector<std::uint8_t> ReadGlbBinary(
    const std::vector<std::uint8_t>& bytes, std::string& jsonText) {
    constexpr std::uint32_t kGlbMagic = 0x46546c67;
    constexpr std::uint32_t kJsonChunk = 0x4e4f534a;
    constexpr std::uint32_t kBinChunk = 0x004e4942;
    if (bytes.size() < 12 || ReadU32(bytes, 0) != kGlbMagic ||
        ReadU32(bytes, 4) != 2 || ReadU32(bytes, 8) != bytes.size()) {
        throw std::runtime_error("Cabecalho GLB invalido (esperado glTF 2.0).");
    }
    bool foundJson = false;
    std::vector<std::uint8_t> binary;
    std::size_t offset = 12;
    while (offset < bytes.size()) {
        if (bytes.size() - offset < 8) throw std::runtime_error("Chunk GLB truncado.");
        const std::size_t length = ReadU32(bytes, offset);
        const std::uint32_t type = ReadU32(bytes, offset + 4);
        offset += 8;
        if (length > bytes.size() - offset) throw std::runtime_error("Chunk GLB excede o arquivo.");
        if (type == kJsonChunk && !foundJson) {
            jsonText.assign(reinterpret_cast<const char*>(bytes.data() + offset), length);
            while (!jsonText.empty() &&
                   (jsonText.back() == '\0' || jsonText.back() == ' ' ||
                    jsonText.back() == '\r' || jsonText.back() == '\n' ||
                    jsonText.back() == '\t')) jsonText.pop_back();
            foundJson = true;
        } else if (type == kBinChunk && binary.empty()) {
            binary.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                          bytes.begin() + static_cast<std::ptrdiff_t>(offset + length));
        }
        offset += length;
    }
    if (!foundJson) throw std::runtime_error("Chunk JSON ausente no GLB.");
    return binary;
}

OBJResult LoadGLTFInternal(const std::string& filePath) {
    const std::filesystem::path modelPath(filePath);
    const std::vector<std::uint8_t> fileBytes = ReadFile(modelPath);
    if (fileBytes.empty()) throw std::runtime_error("Arquivo glTF vazio.");
    std::string jsonText;
    std::vector<std::uint8_t> glbBinary;
    if (fileBytes.size() >= 4 && ReadU32(fileBytes, 0) == 0x46546c67) {
        glbBinary = ReadGlbBinary(fileBytes, jsonText);
    } else {
        jsonText.assign(reinterpret_cast<const char*>(fileBytes.data()), fileBytes.size());
    }
    if (jsonText.size() > 64u * 1024u * 1024u) {
        throw std::runtime_error("JSON glTF excede o limite de 64 MiB.");
    }
    JsonValue root = JsonParser(jsonText).Parse();
    if (root.type != JsonValue::Type::Object) throw std::runtime_error("JSON glTF invalido.");
    const JsonValue& asset = Required(root, "asset");
    const std::string version = AsString(asset.Find("version"));
    if (version.rfind("2.", 0) != 0) {
        throw std::runtime_error("Apenas glTF 2.x e suportado.");
    }

    const auto buffers = LoadBuffers(root, modelPath, glbBinary);
    const JsonValue& meshes = Required(root, "meshes");
    if (meshes.type != JsonValue::Type::Array) {
        throw std::runtime_error("Lista de meshes glTF invalida.");
    }
    OBJResult result;
    const JsonValue* nodes = root.Find("nodes");
    const JsonValue* scenes = root.Find("scenes");
    if (nodes && scenes && scenes->Size() > 0) {
        const JsonValue* sceneIndex = root.Find("scene");
        const std::size_t selectedScene = sceneIndex
            ? AsIndex(*sceneIndex, "scene") : 0;
        const JsonValue& scene = scenes->At(selectedScene);
        const JsonValue& roots = Required(scene, "nodes");
        if (roots.type != JsonValue::Type::Array) {
            throw std::runtime_error("Raizes da cena glTF invalidas.");
        }
        std::vector<bool> path(nodes->Size(), false);
        for (const JsonValue& node : roots.array) {
            VisitNode(root, *nodes, meshes, buffers, AsIndex(node, "scene.nodes"),
                      IdentityMatrix(), path, result);
        }
    } else {
        for (std::size_t i = 0; i < meshes.Size(); ++i) {
            AppendMesh(root, meshes, buffers, i, IdentityMatrix(), result);
        }
    }
    if (result.mesh.vertices.empty() || result.mesh.indices.empty()) {
        throw std::runtime_error("O arquivo glTF nao contem triangulos carregaveis.");
    }
    result.mesh.CalculateTangents();
    result.success = true;
    return result;
}

} // namespace

OBJResult LoadGLTF(const std::string& filePath) {
    try {
        return LoadGLTFInternal(filePath);
    } catch (const std::exception& exception) {
        OBJResult result;
        result.errorMessage = exception.what();
        return result;
    }
}

} // namespace Sharp::Loaders
