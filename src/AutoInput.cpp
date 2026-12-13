#include "AutoInput.hpp"
#include "../auto/vendor/zlib/zlib.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace clothing::automatic {
namespace {
void Require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

View Slice(View data, std::size_t offset, std::size_t length) {
    Require(offset <= data.size() && length <= data.size() - offset, "truncated asset");
    return data.subspan(offset, length);
}

struct Member {
    std::string name;
    unsigned position, method, flags, compressed, size, crc;
};

Bytes ReadMember(const fs::path& path, const Member& file) {
    constexpr unsigned LocalMagic = 0x04034B50;
    constexpr auto ZipLimit = 2 * MaxAsset + 1024 * 1024;
    Require(file.size != 0 && file.size <= MaxAsset && file.compressed <= ZipLimit, "ZIP asset exceeds allowed size");
    std::ifstream stream(path, std::ios::binary);
    std::array<Byte, 30> header;
    stream.seekg(file.position);
    Require(static_cast<bool>(stream.read(reinterpret_cast<char*>(header.data()), header.size())), "truncated ZIP member");
    Require(U32(header, 0) == LocalMagic && U16(header, 8) == file.method && !(file.flags & 1),
            "unsupported ZIP member");
    std::string name(U16(header, 26), '\0');
    Require(static_cast<bool>(stream.read(name.data(), name.size())) && name == file.name, "ZIP member name mismatch");
    stream.seekg(U16(header, 28), std::ios::cur);
    Bytes payload(file.compressed);
    Require(static_cast<bool>(stream.read(reinterpret_cast<char*>(payload.data()), payload.size())), "truncated ZIP data");
    Bytes result(file.size);
    if (file.method == 0) {
        Require(result.size() == payload.size(), "invalid ZIP stored length");
        std::ranges::copy(payload, result.begin());
    } else if (file.method == Z_DEFLATED) {
        z_stream z{};
        z.zalloc = [](voidpf, uInt count, uInt size) -> voidpf { return std::calloc(count, size); };
        z.zfree = [](voidpf, voidpf memory) { std::free(memory); };
        z.next_in = payload.data();
        z.avail_in = static_cast<uInt>(payload.size());
        z.next_out = result.data();
        z.avail_out = static_cast<uInt>(result.size());
        Require(inflateInit2(&z, -MAX_WBITS) == Z_OK, "cannot start ZIP decompression");
        const auto resultCode = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        Require(resultCode == Z_STREAM_END && z.total_out == result.size() && z.total_in == payload.size(),
                "invalid ZIP deflate stream");
    } else {
        throw std::runtime_error("ZIP compression method unsupported");
    }
    Require(crc32(0, result.data(), static_cast<uInt>(result.size())) == file.crc, "ZIP CRC mismatch");
    return result;
}

std::string Extension(std::string_view name) {
    const auto offset = name.find_last_of('.');
    if (offset == std::string_view::npos) return {};
    std::string ext(name.substr(offset));
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return ext;
}

fs::path VariantName(std::string_view fullName) {
    try {
        const auto* utf8 = reinterpret_cast<const char8_t*>(fullName.data());
        return fs::path(std::u8string(utf8, fullName.size()));
    } catch (const fs::filesystem_error&) {
        std::string display(fullName);
        for (auto& ch : display) if (static_cast<unsigned char>(ch) >= 128) ch = '_';
        return fs::path(display);
    }
}

Pack ReadZip(const fs::path& path) {
    const auto archive = ReadFile(path, 2 * MaxAsset + 1024 * 1024);
    Require(archive.size() >= 22, "ZIP missing directory");
    const std::size_t minEnd = archive.size() > 65557 ? archive.size() - 65557 : 0;
    auto end = archive.size() - 22;
    while (U32(archive, end) != 0x06054B50 || end + 22 + U16(archive, end + 20) != archive.size()) {
        Require(end > minEnd, "ZIP missing directory");
        --end;
    }
    const auto count = U16(archive, end + 10);
    Require(U16(archive, end + 4) == 0 && U16(archive, end + 6) == 0 &&
            U16(archive, end + 8) == count && count <= 4096, "multipart or large ZIP unsupported");
    const auto central = Slice(archive, U32(archive, end + 16), U32(archive, end + 12));
    Member dff{};
    std::vector<Member> textures;
    std::size_t offset = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto header = Slice(central, offset, 46);
        Require(U32(header, 0) == 0x02014B50, "invalid ZIP central directory");
        const auto nameBytes = Slice(central, offset + header.size(), U16(header, 28));
        const std::string name(reinterpret_cast<const char*>(nameBytes.data()), nameBytes.size());
        offset += header.size() + nameBytes.size() + U16(header, 30) + U16(header, 32);
        Require(offset <= central.size(), "truncated central directory");
        if (name.starts_with("__MACOSX/") || name.find("/._") != std::string::npos || name.starts_with("._")) continue;
        const auto ext = Extension(name);
        if (ext != ".dff" && ext != ".txd") continue;
        Require(U16(header, 34) == 0, "multipart ZIP not supported");
        Member asset{name, U32(header, 42), U16(header, 10), U16(header, 8),
                     U32(header, 20), U32(header, 24), U32(header, 16)};
        if (ext == ".dff") {
            Require(dff.name.empty(), "a ZIP must contain one DFF for all TXD variants");
            dff = std::move(asset);
        } else textures.push_back(std::move(asset));
    }
    Require(!dff.name.empty() && !textures.empty(), "a ZIP must contain one DFF and at least one TXD");
    std::ranges::sort(textures, {}, &Member::name);
    const auto variant = [&](Member member) {
        auto name = VariantName(member.name);
        return Variant{std::move(name), [path, member = std::move(member)] { return ReadMember(path, member); }, {}};
    };
    Pack pack{variant(std::move(dff)), {}};
    for (auto& texture : textures) pack.variants.push_back(variant(std::move(texture)));
    return pack;
}

struct Chunk { unsigned type; View data; };
std::vector<Chunk> Chunks(View data) {
    std::vector<Chunk> chunks;
    while (!data.empty()) {
        Require(data.size() >= 12 && chunks.size() < 4096, "invalid RenderWare chunks");
        const auto body = Slice(data, 12, U32(data, 4));
        chunks.push_back({U32(data, 0), body});
        data = data.subspan(12 + body.size());
    }
    return chunks;
}

View FindChunk(const std::vector<Chunk>& chunks, unsigned type) {
    const auto found = std::ranges::find(chunks, type, &Chunk::type);
    Require(found != chunks.end(), "missing RenderWare chunk");
    return found->data;
}

}

std::uint16_t U16(View data, std::size_t offset) {
    const auto part = Slice(data, offset, 2);
    return static_cast<std::uint16_t>(part[0] | part[1] << 8);
}

std::uint32_t U32(View data, std::size_t offset) {
    return U16(data, offset) | static_cast<std::uint32_t>(U16(data, offset + 2)) << 16;
}

Bytes ReadFile(const fs::path& path, std::size_t limit) {
    const auto size = fs::file_size(path);
    Require(size && size <= limit, "asset exceeds allowed size or is empty");
    Bytes bytes(static_cast<std::size_t>(size));
    std::ifstream stream(path, std::ios::binary);
    Require(static_cast<bool>(stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size())), "could not read asset");
    return bytes;
}

Pack ReadPack(const fs::path& path) {
    if (fs::is_regular_file(path) && Extension(path.filename().string()) == ".zip") return ReadZip(path);
    fs::path dff;
    std::vector<fs::path> textures;
    for (const auto& entry : fs::directory_iterator(path)) {
        if (!entry.is_regular_file() || entry.is_symlink()) continue;
        const auto name = entry.path().filename().string();
        if (name.starts_with("._")) continue;
        const auto ext = Extension(name);
        if (ext == ".dff") {
            Require(dff.empty(), "a folder must contain one DFF for all TXD variants");
            dff = entry.path();
        } else if (ext == ".txd") textures.push_back(entry.path());
    }
    Require(!dff.empty() && !textures.empty(), "a folder must contain one DFF and at least one TXD");
    std::ranges::sort(textures);
    const auto variant = [](const fs::path& file) {
        return Variant{file.filename(), [file] { return ReadFile(file, MaxAsset); }, file};
    };
    Pack pack{variant(dff), {}};
    for (const auto& texture : textures) pack.variants.push_back(variant(texture));
    return pack;
}

void CheckModel(View data) {
    const auto clumps = Chunks(data);
    Require(clumps.size() == 3, "DFF must have the three CJ body variants");
    for (const auto& clump : clumps) {
        Require(clump.type == 0x10, "invalid DFF clump");
        const auto contents = Chunks(clump.data);
        FindChunk(contents, 0x1A);
        FindChunk(contents, 0x14);
    }
}

void CheckTexture(View data) {
    const auto root = Chunks(data);
    Require(root.size() == 1 && root.front().type == 0x16, "invalid TXD dictionary");
    const auto entries = Chunks(root.front().data);
    Require(std::ranges::count(entries, 0x15u, &Chunk::type) == 1, "TXD must contain one texture");
    const auto texture = FindChunk(Chunks(FindChunk(entries, 0x15)), 1);
    Require(texture.size() >= 92 && U32(texture, 0) == 9 && texture[85], "expected a PC D3D9 TXD");
    const auto format = U32(texture, 76);
    Require((format == 21 || format == 22) && texture[84] == 32,
            "CJ clothing requires an uncompressed 32-bit D3D9 texture");
    // Only validate that the declared pixel data fits in the TXD itself.
    const auto actual = U32(texture, 88);
    const auto expected = std::uint64_t{U16(texture, 80)} * U16(texture, 82) * 4;
    Require(actual && actual == expected && actual <= texture.size() - 92, "invalid BGRA pixel data");
}
}
