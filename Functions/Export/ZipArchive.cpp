#include "Functions/Export/ZipArchive.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <vector>

namespace fs = std::filesystem;

namespace Sharp::Functions {
namespace {

struct Entry {
    std::string name;
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t offset = 0;
};

void SetError(std::string* outError, const std::string& message) {
    if (outError) *outError = message;
}

void Write16(std::ostream& output, uint16_t value) {
    output.put(static_cast<char>(value & 0xff));
    output.put(static_cast<char>((value >> 8) & 0xff));
}

void Write32(std::ostream& output, uint32_t value) {
    Write16(output, static_cast<uint16_t>(value & 0xffff));
    Write16(output, static_cast<uint16_t>(value >> 16));
}

uint32_t CalculateCrc32(const std::vector<uint8_t>& data) {
    uint32_t crc = 0xffffffffu;
    for (uint8_t byte : data) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

bool ReadFile(const fs::path& path, std::vector<uint8_t>& bytes) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    input.seekg(0, std::ios::end);
    const auto length = input.tellg();
    if (length < 0 || static_cast<uint64_t>(length) >
                          std::numeric_limits<uint32_t>::max()) {
        return false;
    }
    bytes.resize(static_cast<std::size_t>(length));
    input.seekg(0, std::ios::beg);
    if (!bytes.empty()) input.read(reinterpret_cast<char*>(bytes.data()), length);
    return static_cast<bool>(input);
}

} // namespace

bool CreateZipFromDirectory(
    const std::string& directory,
    const std::string& archivePath,
    std::string* outError
) {
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(directory, ec);
    if (ec || !fs::is_directory(root, ec) || ec) {
        SetError(outError, "A pasta a compactar não existe ou não pode ser lida.");
        return false;
    }

    std::vector<Entry> entries;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) {
            SetError(outError, "Não foi possível listar os arquivos do pacote.");
            return false;
        }
        if (it->is_symlink(ec)) {
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec) || ec) continue;
        if (entries.size() == std::numeric_limits<uint16_t>::max()) {
            SetError(outError, "O pacote contém arquivos demais para o formato ZIP suportado.");
            return false;
        }
        const std::string name = it->path().lexically_relative(root).generic_string();
        if (name.empty() || name.size() > std::numeric_limits<uint16_t>::max()) {
            SetError(outError, "Um caminho dentro do pacote não pode ser representado em ZIP.");
            return false;
        }
        entries.push_back({name});
    }
    if (ec) {
        SetError(outError, "Não foi possível listar os arquivos do pacote.");
        return false;
    }

    std::ofstream output(archivePath, std::ios::binary | std::ios::trunc);
    if (!output) {
        SetError(outError, "Não foi possível criar o arquivo ZIP.");
        return false;
    }

    for (auto& entry : entries) {
        const fs::path filePath = root / fs::path(entry.name);
        std::vector<uint8_t> data;
        if (!ReadFile(filePath, data)) {
            SetError(outError, "Não foi possível ler o arquivo do pacote: " + entry.name);
            return false;
        }
        const auto position = output.tellp();
        if (position < 0 || static_cast<uint64_t>(position) >
                                std::numeric_limits<uint32_t>::max()) {
            SetError(outError, "O pacote excede o limite ZIP de 4 GiB.");
            return false;
        }
        entry.offset = static_cast<uint32_t>(position);
        entry.size = static_cast<uint32_t>(data.size());
        entry.crc = CalculateCrc32(data);

        Write32(output, 0x04034b50u);
        Write16(output, 20);
        Write16(output, 0x0800);
        Write16(output, 0);
        Write16(output, 0);
        Write16(output, 0);
        Write32(output, entry.crc);
        Write32(output, entry.size);
        Write32(output, entry.size);
        Write16(output, static_cast<uint16_t>(entry.name.size()));
        Write16(output, 0);
        output.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
        if (!data.empty()) {
            output.write(reinterpret_cast<const char*>(data.data()),
                         static_cast<std::streamsize>(data.size()));
        }
        if (!output) {
            SetError(outError, "Falha ao gravar um arquivo no pacote ZIP.");
            return false;
        }
    }

    const auto centralPosition = output.tellp();
    if (centralPosition < 0 || static_cast<uint64_t>(centralPosition) >
                                   std::numeric_limits<uint32_t>::max()) {
        SetError(outError, "O pacote excede o limite ZIP de 4 GiB.");
        return false;
    }
    for (const auto& entry : entries) {
        Write32(output, 0x02014b50u);
        Write16(output, 20);
        Write16(output, 20);
        Write16(output, 0x0800);
        Write16(output, 0);
        Write16(output, 0);
        Write16(output, 0);
        Write32(output, entry.crc);
        Write32(output, entry.size);
        Write32(output, entry.size);
        Write16(output, static_cast<uint16_t>(entry.name.size()));
        Write16(output, 0);
        Write16(output, 0);
        Write16(output, 0);
        Write16(output, 0);
        Write32(output, 0);
        Write32(output, entry.offset);
        output.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
    }
    const auto endPosition = output.tellp();
    if (endPosition < 0 || static_cast<uint64_t>(endPosition) >
                               std::numeric_limits<uint32_t>::max()) {
        SetError(outError, "O pacote excede o limite ZIP de 4 GiB.");
        return false;
    }
    const auto centralSize = static_cast<uint32_t>(endPosition - centralPosition);
    Write32(output, 0x06054b50u);
    Write16(output, 0);
    Write16(output, 0);
    Write16(output, static_cast<uint16_t>(entries.size()));
    Write16(output, static_cast<uint16_t>(entries.size()));
    Write32(output, centralSize);
    Write32(output, static_cast<uint32_t>(centralPosition));
    Write16(output, 0);
    if (!output) {
        SetError(outError, "Falha ao finalizar o arquivo ZIP.");
        return false;
    }
    if (outError) outError->clear();
    return true;
}

} // namespace Sharp::Functions
