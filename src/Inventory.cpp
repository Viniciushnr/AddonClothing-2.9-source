#include "Inventory.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <string_view>

namespace clothing::inventory {
namespace {
constexpr std::uint64_t HashBasis = 14695981039346656037ull;
constexpr std::uint64_t HashPrime = 1099511628211ull;

std::wstring Lower(std::wstring text) {
    for (auto& c : text) c = static_cast<wchar_t>(std::towlower(c));
    return text;
}

std::optional<std::uint64_t> Stamp(const fs::path& save) {
    if (!IsGameSlot(save)) return std::nullopt;
    std::ifstream file(save, std::ios::binary);
    std::array<char, 8192> block;
    auto hash = HashBasis;
    std::uintmax_t total = 0;
    while (file) {
        file.read(block.data(), block.size());
        const auto count = file.gcount();
        total += static_cast<std::uintmax_t>(count);
        // The vanilla PC save is 202752 bytes. Allow larger saves from compatible mods.
        if (total > 16 * 1024 * 1024) return std::nullopt;
        for (std::streamsize i = 0; i < count; ++i)
            hash = (hash ^ static_cast<unsigned char>(block[i])) * HashPrime;
    }
    return file.eof() && !file.bad() && total ? std::optional(hash) : std::nullopt;
}

bool ValidId(std::string_view id) {
    return !id.empty() && id.size() <= 64 && std::ranges::all_of(id, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
    });
}

std::optional<Outfit> ReadSidecar(const fs::path& sidecar, std::uint64_t stamp) {
    std::ifstream in(sidecar, std::ios::binary);
    std::string header;
    std::uint64_t expected{};
    if (!(in >> std::setw(32) >> header >> expected) || header != "addon-clothing-2" || expected != stamp)
        return std::nullopt;
    Outfit result;
    for (std::string type, id; in >> std::setw(16) >> type >> std::setw(65) >> id;) {
        // A valid entry ends after at most 64 ID characters. Discard the rest of a malformed row.
        if (!ValidId(id)) {
            in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            continue;
        }
        if (type == "bought") result.bought.insert(std::move(id));
        else if (type == "equipped") result.equipped.push_back(std::move(id));
        else if (type == "torso") result.oldTorso = std::move(id);
    }
    return result;
}

bool WriteSidecar(const fs::path& sidecar, std::uint64_t stamp, const Outfit& outfit) {
    // Reserve through Win32 to keep a stale or concurrent temporary file from being overwritten.
    wchar_t name[MAX_PATH];
    const auto directory = sidecar.parent_path();
    if (!GetTempFileNameW(directory.c_str(), L"acl", 0, name)) return false;
    const fs::path temp(name);
    bool success{};
    try {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << "addon-clothing-2 " << stamp << '\n';
        for (const auto& id : outfit.bought)
            if (ValidId(id)) out << "bought " << id << '\n';
        for (const auto& id : outfit.equipped)
            if (outfit.bought.contains(id) && ValidId(id)) out << "equipped " << id << '\n';
        if (outfit.bought.contains(outfit.oldTorso) && ValidId(outfit.oldTorso))
            out << "torso " << outfit.oldTorso << '\n';
        out.close();
        success = out && MoveFileExW(temp.c_str(), sidecar.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    } catch (const std::exception&) {
        DeleteFileW(temp.c_str());
        throw;
    }
    if (!success) DeleteFileW(temp.c_str());
    return success;
}
}

bool IsGameSlot(const fs::path& save) {
    const auto name = Lower(save.filename().wstring());
    if (name.size() != 10 || !name.starts_with(L"gtasasf") || !name.ends_with(L".b")) return false;
    return name[7] >= L'1' && name[7] <= L'8';
}

fs::path AdjacentPath(const fs::path& save) {
    auto sidecar = save;
    sidecar += L".addon-clothing.txt";
    return sidecar;
}

fs::path PreviousPath(const fs::path& save, const fs::path& gameRoot) {
    auto hash = HashBasis;
    for (auto c : Lower(save.parent_path().wstring())) hash = (hash ^ c) * HashPrime;
    return gameRoot / L"AddonClothing/saves" /
        (Lower(save.filename().wstring()) + L"-" + std::to_wstring(hash) + L".txt");
}

Outfit Read(const fs::path& save, const fs::path& gameRoot) {
    if (!IsGameSlot(save)) return {};
    const auto adjacent = AdjacentPath(save);
    const auto previous = PreviousPath(save, gameRoot);
    std::error_code error;
    if (!fs::is_regular_file(adjacent, error) && !fs::is_regular_file(previous, error)) return {};
    const auto stamp = Stamp(save);
    if (!stamp) return {};
    if (auto out = ReadSidecar(adjacent, *stamp)) return std::move(*out);
    if (auto out = ReadSidecar(previous, *stamp)) return std::move(*out);
    return {};
}

bool Write(const fs::path& save, const Outfit& outfit) {
    const auto stamp = Stamp(save);
    if (!stamp) return false;
    return WriteSidecar(AdjacentPath(save), *stamp, outfit);
}
}
