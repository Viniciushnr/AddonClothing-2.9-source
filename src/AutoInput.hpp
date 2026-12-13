#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <vector>

namespace clothing::automatic {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using View = std::span<const Byte>;
namespace fs = std::filesystem;

inline constexpr std::size_t MaxAsset = 32 * 1024 * 1024;

struct Variant { fs::path name; std::function<Bytes()> read; fs::path looseFile; };
struct Pack { Variant model; std::vector<Variant> variants; };
Bytes ReadFile(const fs::path& path, std::size_t limit);
Pack ReadPack(const fs::path& path);
void CheckModel(View data);
void CheckTexture(View data);
std::uint16_t U16(View data, std::size_t offset);
std::uint32_t U32(View data, std::size_t offset);
}
